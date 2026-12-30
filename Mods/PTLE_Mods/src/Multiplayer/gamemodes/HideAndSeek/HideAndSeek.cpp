#include "HideAndSeek.h"

#include "Multiplayer.h"
#include "tests.h"

#include "net/transport.h"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>


int      g_hsMyRole = ROLE_SEEKER;      // Everyone starts as a seeker.
uint32_t g_hsMyHideMs = 0;              // Total hide time.

HsCaughtOut g_caughtOut = { -1, 0, 0, 0 };


bool PlayingHs()
{
	return g_gameMode == MODE_HIDE_AND_SEEK;
}

bool PlayingRoles()
{
	return g_gameMode == MODE_HIDE_AND_SEEK || g_gameMode == MODE_PROP_HUNT;
}

static uint32_t g_catchNumber = 0;             // Ours (a random start : another session's don't look the same).
static uint32_t g_lastCatchHeard[MAX_PEERS];   // Each hider's last catch number heard.


//
// Hide & seek time as a hider.
//

// The hide time's file : %LOCALAPPDATA%\PTLE Multiplayer\hide-time.txt, the total in
// milliseconds (the autotests keep theirs in hide-time-autotest.txt, or
// hide-time-autotest-<instance>.txt : several test games can run at once).
void HideTimePath( char* path )
{
	path[0] = 0;
	if ( !GetDataDir(path) ) return;
	if ( !g_autotest ) {
		strcat_s( path, MAX_PATH, "\\hide-time.txt" );
		return;
	}

	char instance[32];
	DWORD n = GetEnvironmentVariableA( "PTLE_MP_INSTANCE", instance, sizeof(instance) );
	strcat_s( path, MAX_PATH, "\\hide-time-autotest" );
	if ( n > 0 && n < sizeof(instance) ) {
		strcat_s( path, MAX_PATH, "-" );
		strcat_s( path, MAX_PATH, instance );
	}
	strcat_s( path, MAX_PATH, ".txt" );
}

static bool g_hideTimeLoaded = false;
static uint32_t g_hideSavedMs = 0;

static void SetMyRole( int role )
{
	if ( role == g_hsMyRole ) return;
	g_hsMyRole = role;
	mp_log( "[HS] Now a %s (hide time %u ms).\n", role == ROLE_HIDER ? "hider" : "seeker", g_hsMyHideMs );
	SaveHideTime();
}


void HsSetRole( int role )
{
	SetMyRole( role );
}

void HsToggleRole( const char* how )
{
	SetMyRole( g_hsMyRole == ROLE_HIDER ? ROLE_SEEKER : ROLE_HIDER );
	mp_log( "[HS] Role swapped (%s).\n", how );
	Toast( g_hsMyRole == ROLE_HIDER ? "You are now a hider" : "You are now a seeker" );
}

void HsResetHideTime()
{
	g_hsMyHideMs = 0;
	SaveHideTime();
}

void HsReceiveCaught( int player, int seeker, int seq, int me )
{
	if ( g_lastCatchHeard[player] == seq ) return;   // A resend.

	g_lastCatchHeard[player] = seq;
	g_players[player].role = ROLE_SEEKER;   // (Their next info says so too.)
	TestHsHeardCatch( player, seeker );

	const char* playerName = PlayerName( player );
	const char* seekerName = PlayerName( seeker );
	const char* caught = g_gameMode == MODE_PROP_HUNT ? "found" : "caught";

	mp_log( "[HS] Player %d (\"%s\") was %s by player %d (\"%s\").\n", player, playerName, caught, seeker, seekerName );
	if ( player == me ) { }
	else if ( seeker == me )
		Toast( "You %s %s!", caught, playerName );
	else {
		char hider[MAX_NAME + 1];
		strcpy_s( hider, playerName );
		Toast( "%s %s %s", seekerName, caught, hider );
	}
}

static bool g_levelJustLoaded = false;
static uint32_t g_arrivedAt = 0;   // GetTickCount when the last safe time began.
static uint32_t g_safeUntil = 0;   // ... and when it ends.

void HsLevelLoaded()
{
	g_levelJustLoaded = true;
}

uint32_t HsArrivedAt()
{
	return g_arrivedAt;
}

static ERLevel* g_lastWorld = 0;   // As of Harry's last tick.
static bool g_wasDead = false;

// How Harry has arrived somewhere since his last tick, or 0 : a level loaded (a loadzone,
// or a respawn : the game loads the same level again, and Harry's world may stay the
// same), his world changed (the load events don't cover every way in), or he's alive
// again after a death.
static const char* HowArrived( const EIHarry* harry )
{
	if ( g_levelJustLoaded )                      return "level loaded";
	if ( harry->m_world != g_lastWorld )          return "new world";
	if ( g_wasDead && harry->m_healthValue > 0 )  return "alive again";
	return 0;
}

// Note : a hit is read before HsUpdate begins the safe time, in the first tick after he arrives.
bool HsArrivalSafe( const EIHarry* harry )
{
	return HowArrived( harry ) || (int32_t) (g_safeUntil - GetTickCount()) > 0;   // (Signed : GetTickCount wraps.)
}

// True for SAFE_ARRIVAL_MS after Harry arrives. Counted from his first tick after, so the
// loading screen doesn't use any of it up.
static bool JustArrived( EIHarry* harry )
{
	const uint32_t now = GetTickCount();
	const char* how = HowArrived( harry );
	if ( how ) {
		g_arrivedAt = now;
		g_safeUntil = now + SAFE_ARRIVAL_MS;
		mp_log( "[HS] Arrived (%s) : a hider is safe from seekers for %u ms.\n", how, SAFE_ARRIVAL_MS );
	}
	g_levelJustLoaded = false;
	g_lastWorld = harry->m_world;
	g_wasDead   = harry->m_healthValue <= 0;

	return (int32_t) (g_safeUntil - now) > 0;   // (Signed : GetTickCount wraps.)
}

void HsCaughtBy( EIHarry* harry, int seeker )
{
	const char* caught = g_gameMode == MODE_PROP_HUNT ? "found" : "caught";
	Toast( "%s %s you!", PlayerName( seeker ), caught );
	if ( !g_catchNumber )
		g_catchNumber = GetTickCount() | 1;
	g_caughtOut.seeker = seeker;
	g_caughtOut.number = ++g_catchNumber;
	g_caughtOut.left = CAUGHT_SENDS;
	g_caughtOut.lastSent = 0;
	SetMyRole( ROLE_SEEKER );
	harry->m_healthValue = 0;
}

// A hider touched by a seeker (their puppet, as we show it) : Harry dies the game's
// way (he comes back at the last loadzone), and we're a seeker from now on.
static void CheckCaught( EIHarry* harry )
{
	int me = g_transport ? g_transport->PlayerId() : -1;

	// Note : JustArrived first, so it sees every tick whatever the role.
	if ( JustArrived(harry) ) return;
	if ( !PlayingHs() || g_hsMyRole != ROLE_HIDER || me < 0 || harry->m_healthValue <= 0 ) return;

	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const PlayerInfo& info = g_players[i];
		const Peer& p = g_peers[i];
		// (Prop hunt's hunters have the same role, but hit what they find.)
		if ( i == me || !info.present || info.mode != MODE_HIDE_AND_SEEK || info.role != ROLE_SEEKER ) continue;
		if ( !p.puppet.beast || PeerInLimbo(&p) || !p.target ) continue;

		const Vector3f& s = p.puppet.beast->EIBeast::m_position;
		const float dx = s.x - harry->m_position.x, dy = s.y - harry->m_position.y, dz = s.z - harry->m_position.z;
		const float d = sqrtf( dx * dx + dy * dy + dz * dz );
		if ( d >= CATCH_DISTANCE ) continue;

		mp_log( "[HS] Caught by player %d (\"%s\"), %.2f away : Harry dies.\n", i, info.name, d );
		HsCaughtBy( harry, i );
		return;
	}
}

// Each of Harry's ticks : a hider's time goes on. A gap (loading, the pause menu :
// Harry doesn't tick then) doesn't count.
static void HideTick()
{
	LoadHideTime();
	static uint32_t last = 0;
	const uint32_t now = GetTickCount();
	const uint32_t dt = now - last;
	last = now;

	if ( g_hsMyRole != ROLE_HIDER ) return;

	if ( PlayingRoles() && dt < 250 )
		g_hsMyHideMs += dt;
	if ( g_hsMyHideMs - g_hideSavedMs >= 5000 )
		SaveHideTime();   // Every 5 s while hiding.
}

void HsUpdate( EIHarry* harry )
{
	HideTick();
	CheckCaught( harry );
	TestHsTick( harry );
}

void HsEnter()
{

}

void HsExit()
{
	SetMyRole( ROLE_SEEKER );   // Back as a seeker, next time.
}

// 754000 ms : "12:34"; an hour or more : "1:02:03".
void FormatHideTime( uint32_t ms, char* out, size_t size )
{
	uint32_t s = ms / 1000;
	if ( s >= 3600 ) sprintf_s( out, size, "%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60 );
	else sprintf_s( out, size, "%u:%02u", s / 60, s % 60 );
}

void LoadHideTime()
{
	if ( g_hideTimeLoaded ) return;

	g_hideTimeLoaded = true;
	char path[MAX_PATH];
	HideTimePath( path );
	FILE* f = 0;
	if ( path[0] && fopen_s(&f, path, "r") == 0 && f ) {
		unsigned long ms = 0;
		if ( fscanf_s(f, "%lu", &ms) == 1 ) g_hsMyHideMs = (uint32_t) ms;
		fclose( f );
	}
	g_hideSavedMs = g_hsMyHideMs;
	mp_log( "[HS] Hide time : %u ms (%s).\n", g_hsMyHideMs, path );
}

void SaveHideTime()
{
	if ( !g_hideTimeLoaded ) return;

	char path[MAX_PATH], temp[MAX_PATH];
	HideTimePath( path );
	if ( !path[0] ) return;

	sprintf_s( temp, "%s.new", path );
	FILE* f = 0;
	if ( fopen_s(&f, temp, "w") != 0 || !f ) return;

	fprintf( f, "%u\n", g_hsMyHideMs );
	fclose( f );
	if ( MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) )
		g_hideSavedMs = g_hsMyHideMs;
}


// Hide and seek : a hider's name tag and whereabouts are hidden from everyone else
// (other hiders too : they'd know where to look once they're seekers). Prop hunt's
// props likewise.
bool HiddenFromMe( int id )
{
	int me = g_transport ? g_transport->PlayerId() : -1;
	return id != me && g_players[id].role == ROLE_HIDER;
}
