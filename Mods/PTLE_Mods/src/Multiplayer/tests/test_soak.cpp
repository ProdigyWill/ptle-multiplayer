// Prop hunt played at random (PTLE_MP_SOAKTEST=1, two games or more in one room) : every second
// or so each one swaps its role, changes its disguise, locks, turns or moves it, walks, jumps,
// goes to another player and attacks, dies, changes its outfit or skin, its game mode or its level, or
// opens the menu, goes to a custom level (PTLE_MP_COURSE), races in it or leaves it. Nothing may crash or get stuck, and everyone in a level is seen there.

#include "tests/autotest.h"

#include "Characters.h"
#include "Input.h"
#include "MenuPages.h"
#include "Outfits.h"
#include "menu.h"

#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/PropHunt.h"

#include "levels/CustomLevels.h"
#include "levels/LevelRace.h"

#include "gizmod/Gizmod.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x4B55F0, void, HarryTeleport, EIHarry*, Matrix4f*, bool, float );
GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );   // As Gizmod's "Go to" menu.
static void* const WORLD_LOADER = (void*) 0x917028;

static const DWORD SOAK_MS = 90000, SETTLES_MS = 8000;
static const uint32_t LEVELS[] = { 0xEA667977, 0x70EBFCA3, 0x69F0CDE2 };   // Abandoned Cavern, Altar of Huitaca, Battered Bridge.

static int g_wrongs = 0;
static int g_courses = 0, g_finds = 0, g_deaths = 0, g_loads = 0, g_locks = 0, g_attacks = 0, g_actions = 0;

static void Wrong( const char* what )
{
	g_wrongs++;
	mp_log( "[AT] Soak : %s : WRONG (a %s, disguise %d, %s, level 0x%.8X, %d hearts, %d actions in)\n", what, g_hsMyRole == ROLE_HIDER ? "prop" : "hunter",
		g_phDisguise, g_phLocked ? "locked" : "free", ShownLevel(), Gizmod::getHarry() ? Gizmod::getHarry()->m_healthValue : -1, g_actions );
}

static int Pick( int count )
{
	return rand() % count;
}

// Shown, and not the last level's puppet (that one may be freed already).
static bool IsShown( int player )
{
	const Peer& p = g_peers[player];
	return g_players[player].present && p.target && p.puppet.beast && !PeerInLimbo( &p );
}


// --------------------------------------------------------------------------------
// The keys it holds, until the next thing it does.
// --------------------------------------------------------------------------------

static WORD g_held[3];

static void LetGoOfKeys()
{
	for ( WORD& key : g_held ) {
		if ( key ) SendKey( key, false );
		key = 0;
	}
}

static void Hold( WORD first, WORD second = 0 )
{
	LetGoOfKeys();
	g_held[0] = first;
	g_held[1] = second;
	for ( WORD key : g_held ) if ( key ) SendKey( key, true );
}


// --------------------------------------------------------------------------------
// What it does.
// --------------------------------------------------------------------------------

// Beside another player who's here, and hits them.
static void Attack( EIHarry* harry )
{
	int here[MAX_PEERS], count = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( IsShown( i ) ) here[count++] = i;
	if ( !count ) return;
	const Vector3f& at = g_peers[here[Pick( count )]].puppet.beast->EIBeast::m_position;
	Matrix4f m = harry->m_transformMatrix;
	m.data[3][0] = at.x + 1.5F;
	m.data[3][1] = at.y;
	m.data[3][2] = at.z + 0.5F;
	HarryTeleport( harry, &m, false, 1.0F );
	Hold( VK_NUMPAD4 );
	g_attacks++;
}

// To a custom level, or what the menu offers in one. (Prop hunt ends there, and comes back after.)
static void DoCustomLevel()
{
	static char course[MAX_PATH] = "";
	if ( !course[0] && !GetEnvironmentVariableA( "PTLE_MP_COURSE", course, sizeof(course) ) ) return;
	const int what = Pick( 4 );
	if ( !PlayingLevel() ) {
		mp_log( "[AT] Soak : off to the course, %s.\n", g_phLocked ? "locked" : "free" );
		AskForLevel( LEVEL_START, course );
		g_courses++;
	}
	else if ( what == 0 ) AskForLevel( LEVEL_RACE );
	else if ( what == 1 ) AskForLevel( LEVEL_RESTART );
	else AskForLevel( LEVEL_LEAVE );
}

static void DoSomething( EIHarry* harry, DWORD now, DWORD inLevelFor )
{
	static const WORD WALK[] = { 'W', 'A', 'S', 'D' }, ARROWS[] = { VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN };
	g_actions++;
	LetGoOfKeys();
	if ( g_menu.IsOpen() ) { InterlockedIncrement( &g_reqMenu ); return; }
	const int what = Pick( 43 );
	if ( what < 5 )       Hold( VK_LSHIFT, VK_DOWN );                  // The role.
	else if ( what < 12 ) Hold( VK_LSHIFT, ARROWS[Pick( 2 )] );        // Another disguise.
	else if ( what < 16 ) Hold( VK_LSHIFT, PhIsProp() ? VK_UP : VK_DOWN );   // The lock.
	else if ( what < 19 ) Hold( ARROWS[Pick( 4 )] );                   // Turns or raises it.
	else if ( what < 21 ) Hold( VK_LSHIFT, WALK[Pick( 4 )] );          // Moves it.
	else if ( what < 25 ) Hold( WALK[Pick( 4 )], Pick( 2 ) ? VK_NUMPAD2 : 0 );
	else if ( what < 32 ) { if ( PhHoldsHarry() ) Hold( VK_NUMPAD4 ); else Attack( harry ); }
	else if ( what < 33 ) Hold( VK_NUMPAD1 );                          // An item.
	else if ( what < 34 ) { harry->m_healthValue = 0; g_deaths++; }
	else if ( what < 35 ) SetGameMode( Pick( 3 ) );
	else if ( what < 36 ) {
		static const char* const SKINS[] = { "Orbit", "Scout", "Off" };   // (PTLE_MP_CHARACTERDIR's.)
		if ( Pick( 2 ) ) ChooseCharacter( SKINS[Pick( 3 )] );
		else { g_myOutfit = Pick( NUM_OUTFITS ); ApplyMyOutfit(); }
	}
	else if ( what < 37 ) InterlockedIncrement( &g_reqMenu );
	else if ( what < 38 && inLevelFor > 15000 && now - HsArrivedAt() > 2000 ) {   // (No door is that close.)
		const uint32_t level = LEVELS[Pick( _countof( LEVELS ) )];
		if ( level == Gizmod::getCurrentLevelCRC() ) return;
		mp_log( "[AT] Soak : off to 0x%.8X.\n", level );
		ScheduleWorldLoad( WORLD_LOADER, level, false );
	}
	else if ( what > 39 ) { if ( inLevelFor > 6000 ) DoCustomLevel(); }
	else if ( g_gameMode != MODE_PROP_HUNT && !PlayingLevel() ) SetGameMode( MODE_PROP_HUNT );
}


// --------------------------------------------------------------------------------
// What has to be so, whatever it does.
// --------------------------------------------------------------------------------

static void CheckMyself( EIHarry* harry, DWORD now )
{
	// (The network may be read by the other thread between two ticks : not for one alone.)
	static int  odd = 0;
	static bool told = false;
	const bool wrong = !PhIsProp() && (g_phDisguise != NO_DISGUISE || g_phLocked);
	odd = wrong ? odd + 1 : 0;
	if ( odd == 5 && !told ) { told = true; Wrong( "disguised or locked, and not a prop" ); }
	static int hunting = 0;
	hunting = PlayingLevel() && PlayingPropHunt() ? hunting + 1 : 0;
	if ( hunting == 5 ) Wrong( "prop hunt in a custom level" );
	if ( ShownLevel() && g_phDisguise != NO_DISGUISE && g_phDisguise >= NumDisguises( Gizmod::getCurrentLevelCRC() ) && !g_levelLeaving ) {
		static bool said = false;
		if ( !said ) Wrong( "a disguise this level doesn't have" );
		said = true;
	}

	// Locked : he stays where he is.
	static bool held = false, moved = false;
	static Vector3f at;
	if ( PhHoldsHarry() && harry->m_healthValue > 0 && !g_levelLeaving ) {
		if ( !held ) { at = harry->m_position; g_locks++; }
		held = true;
		const float off = fabsf( harry->m_position.x - at.x ) + fabsf( harry->m_position.y - at.y ) + fabsf( harry->m_position.z - at.z );
		if ( off > 0.5F && !moved ) { moved = true; Wrong( "locked, and he moved" ); }
	}
	else held = moved = false;

	// Dead : he comes back.
	static DWORD diedAt = 0;
	if ( harry->m_healthValue > 0 ) diedAt = 0;
	else if ( !diedAt ) diedAt = now;
	else if ( diedAt != 1 && now - diedAt > 25000 ) { diedAt = 1; Wrong( "dead, and he doesn't come back" ); }

	const Vector3f& p = harry->m_position;
	static bool lost = false;
	if ( !lost && !(fabsf( p.x ) < 100000.0F && fabsf( p.y ) < 100000.0F && fabsf( p.z ) < 100000.0F) ) { lost = true; Wrong( "he's nowhere" ); }
}

// Everyone who has been in our level for a while is shown, and only them.
static void CheckOthers( DWORD now )
{
	static const DWORD MISSING_MS = 3000;    // (They may have just left : we hear of it a moment later.)
	static DWORD since[MAX_PEERS], missing[MAX_PEERS], lastTick = 0;
	static bool  told[MAX_PEERS];
	if ( now - lastTick > 500 ) memset( since, 0, sizeof(since) );   // (We were loading, or dying.)
	lastTick = now;
	const int me = g_transport ? g_transport->PlayerId() : -1;
	const uint32_t level = ShownLevel();
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const bool here = i != me && g_players[i].present && level && g_players[i].level == level && g_peers[i].heard;
		if ( !here ) { since[i] = 0; told[i] = false; continue; }
		if ( !since[i] ) since[i] = now;
		if ( (g_peers[i].puppet.beast && g_peers[i].target) || now - since[i] < SETTLES_MS ) { missing[i] = now; continue; }
		if ( told[i] || now - missing[i] < MISSING_MS ) continue;
		told[i] = true;
		mp_log( "[AT] Soak : player %d : puppet 0x%p, target 0x%p.\n", i, g_peers[i].puppet.beast, g_peers[i].target );
		Wrong( "someone here isn't shown" );
	}
}

void StepSoak( EIHarry* harry, DWORD now )
{
	static DWORD begun = 0, nextAt = 0, inLevelSince = 0;
	static uint32_t level = 0;
	static int others = 0;
	if ( !begun ) {
		begun = now;
		const unsigned seed = GetCurrentProcessId() ^ now;
		srand( seed );
		mp_log( "[AT] Soak : begins (seed %u).\n", seed );
		g_puppetOffset.x = 0.0F;
		g_testCaughtBy   = -1;
		SetGameMode( MODE_PROP_HUNT );
	}
	if ( ShownLevel() != level ) {
		level = ShownLevel();
		inLevelSince = now;
		g_loads++;
	}
	if ( g_testCaughtBy >= 0 ) { g_finds++; g_testCaughtBy = -1; }

	CheckMyself( harry, now );
	CheckOthers( now );
	int seen = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) seen += IsShown( i );
	if ( seen > others ) others = seen;

	if ( now - begun > SOAK_MS ) {
		LetGoOfKeys();
		if ( others < 1 ) Wrong( "nobody was ever seen" );
		static bool pictured = false;
		if ( !pictured ) {
			pictured = true;
			mp_log( "[AT] Soak : %d actions, %d attacks, %d finds heard, %d deaths of its own, %d times locked, %d levels or lives, %d times to the course, %d others seen at once, %d wrong.\n",
				g_actions, g_attacks, g_finds, g_deaths, g_locks, g_loads, g_courses, others, g_wrongs );
			RequestSnapshot( "soak_end" );
		}
		if ( now - begun > SOAK_MS + 1000 ) InterlockedExchange( &g_autotestDone, g_wrongs ? 2 : 1 );
		return;
	}
	if ( now < nextAt || harry->m_healthValue <= 0 || g_levelLeaving ) return;
	nextAt = now + 250 + Pick( 1100 );
	DoSomething( harry, now, now - inLevelSince );
}

#endif // PTLE_MP_EMBEDTESTS
