#include "LevelRace.h"

#include "LevelClock.h"
#include "LevelFile.h"
#include "LevelPieces.h"
#include "LevelPlace.h"
#include "LevelRoom.h"
#include "Multiplayer.h"
#include "Network.h"
#include "PuppetAnims.h"

#include "net/transport.h"

#include "ptle/EIHarry.h"

#include <Windows.h>

#include <math.h>
#include <string.h>

#include <algorithm>


static const int64_t  COUNTDOWN_MS = 4500;     // Getting ready, then 3, 2, 1.
static const int64_t  LATE_MS      = 20000;    // Someone who was still loading, or dying, joins in up to this late.
static const int64_t  EARLY_MS     = 10000;    // A start further ahead than this isn't one of ours.
static const int64_t  SETTLE_MS    = 1000;     // A finish is announced this much later : by then the others' are known too.
static const float    SIDE_BY_SIDE = 3.5F;

struct Racer
{
	int      player;
	char     name[32];
	uint32_t finishedIn;
	bool     announced;
};

static SRWLOCK  g_lock = SRWLOCK_INIT;
static RaceNews g_race;                 // Ours (startsAt 0 : in none).
static Racer    g_finished[MAX_RACERS]; // Those who have, us too, the first first.
static int      g_finishedCount = 0;
static int      g_myPlace = 0;
static uint32_t g_placedAt = 0;


const char* PlaceName( int place )
{
	static const char* const NAMES[] = { "?", "1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th" };
	return NAMES[place > 0 && place < (int) countof(NAMES) ? place : 0];
}

static int MyId()
{
	const int id = g_transport ? g_transport->PlayerId() : -1;
	return id >= 0 ? id : 0;
}

static bool SameRace( const RaceNews& a, const RaceNews& b )
{
	return a.startsAt == b.startsAt && a.starter == b.starter;
}

static bool Later( const RaceNews& a, const RaceNews& b )
{
	return a.startsAt != b.startsAt ? a.startsAt > b.startsAt : a.starter > b.starter;
}

static void SetRace( const RaceNews& race )
{
	AcquireSRWLockExclusive( &g_lock );
	g_race          = race;
	g_finishedCount = 0;
	g_myPlace       = 0;
	ReleaseSRWLockExclusive( &g_lock );
	SetMyRace( race );
}

void LeaveRace()
{
	SetRace( RaceNews() );
}

bool StartRace()
{
	if ( !LevelClockAgreed() ) return false;
	RaceNews race;
	race.starter    = (uint8_t) MyId();
	race.startsAt   = LevelClockMs() + COUNTDOWN_MS;
	race.finishedIn = 0;
	SetRace( race );
	mp_log( "[LV] We start a race.\n" );
	return true;
}

// The latest one the others in our level are in, if it's later than ours and we can still join.
static bool RaceToJoin( const LevelState& mine, RaceNews& race )
{
	const uint64_t now = LevelClockMs();
	bool found = false;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( i == MyId() || !PlayerLevelState( i, theirs ) || theirs.hash != mine.hash || !theirs.race.startsAt ) continue;
		const int64_t toStart = (int64_t) (theirs.race.startsAt - now);
		if ( toStart > EARLY_MS || toStart < -LATE_MS ) continue;
		if ( !Later( theirs.race, race ) ) continue;
		race  = theirs.race;
		found = true;
	}
	race.finishedIn = 0;
	return found;
}

// (With the lock.) Where we came in, for the screen.
static void TellMyPlace( int place )
{
	if ( place == g_myPlace ) return;
	g_myPlace  = place;
	g_placedAt = GetTickCount();
}

// (With the lock.) By time, then by player id : the same order for everyone.
static void AddFinisher( int player, const char* name, uint32_t finishedIn )
{
	for ( int i = 0; i < g_finishedCount; i++ )
		if ( g_finished[i].player == player ) return;
	if ( g_finishedCount >= MAX_RACERS ) return;

	Racer& racer = g_finished[g_finishedCount++];
	racer.player     = player;
	racer.finishedIn = finishedIn;
	racer.announced  = false;
	strncpy_s( racer.name, name, _TRUNCATE );
	std::sort( g_finished, g_finished + g_finishedCount, []( const Racer& a, const Racer& b ) {
		return a.finishedIn != b.finishedIn ? a.finishedIn < b.finishedIn : a.player < b.player;
	} );

	// We may have been told ours before we heard of a faster one (a lost packet) : told again.
	for ( int i = 0; i < g_finishedCount; i++ )
		if ( g_finished[i].announced && g_finished[i].player == MyId() ) TellMyPlace( i + 1 );
}

static void HearFinishers( const LevelState& mine, uint64_t now )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( i == MyId() || !PlayerLevelState( i, theirs ) || theirs.hash != mine.hash || !theirs.race.finishedIn ) continue;
		if ( theirs.race.startsAt + theirs.race.finishedIn > now + SETTLE_MS ) continue;   // Not yet : it isn't so.
		AcquireSRWLockExclusive( &g_lock );
		if ( SameRace( theirs.race, g_race ) ) AddFinisher( i, PlayerName( i ), theirs.race.finishedIn );
		ReleaseSRWLockExclusive( &g_lock );
	}
}

static void AnnounceFinishers( uint64_t now )
{
	Racer racer;
	int place = 0;
	AcquireSRWLockExclusive( &g_lock );
	for ( int i = 0; i < g_finishedCount && !place; i++ ) {
		Racer& r = g_finished[i];
		if ( r.announced || (int64_t) (now - g_race.startsAt - r.finishedIn) < SETTLE_MS ) continue;
		r.announced = true;
		racer = r;
		place = i + 1;
	}
	const bool me = place && racer.player == MyId();
	if ( me ) TellMyPlace( place );
	ReleaseSRWLockExclusive( &g_lock );
	if ( !place ) return;

	mp_log( "[LV] Race : %s finished %s.\n", me ? "we" : racer.name, PlaceName( place ) );
	if ( !me ) Toast( "%s finished %s", racer.name, PlaceName( place ) );
}

bool HeldAtStart()
{
	AcquireSRWLockShared( &g_lock );
	const uint64_t startsAt = g_race.startsAt;
	ReleaseSRWLockShared( &g_lock );
	const uint64_t now = LevelClockMs();
	return now < startsAt && startsAt - now <= EARLY_MS;   // (Never longer than a countdown, should the clock jump.)
}

bool RaceTick( EIHarry* harry )
{
	LevelState mine;
	if ( !MyLevelState( mine ) ) return false;

	// One of ours that's new (StartRace) counts as begun here too.
	static RaceNews begun;
	RaceNews race = mine.race;
	if ( harry->m_healthValue > 0 && LevelClockAgreed() && RaceToJoin( mine, race ) ) {
		mp_log( "[LV] Player %d's race.\n", race.starter );
		SetRace( race );
	}
	const bool begins = race.startsAt && !SameRace( race, begun );
	begun = race;

	const uint64_t now = LevelClockMs();
	if ( !race.startsAt ) return false;
	HearFinishers( mine, now );
	AnnounceFinishers( now );
	return begins;
}

void FinishRace()
{
	LevelState mine;
	if ( !MyLevelState( mine ) || !mine.race.startsAt || mine.race.finishedIn ) return;
	const int64_t after = (int64_t) (LevelClockMs() - mine.race.startsAt);
	if ( after <= 0 ) return;

	AcquireSRWLockExclusive( &g_lock );
	g_race.finishedIn = (uint32_t) after;
	AddFinisher( MyId(), g_myName, g_race.finishedIn );
	const RaceNews race = g_race;
	ReleaseSRWLockExclusive( &g_lock );
	SetMyRace( race );
}

void RaceStartPlace( const CustomLevel& level, EIHarry* harry, float position[3] )
{
	memcpy( position, level.start.position, 3 * sizeof(float) );

	// In a row across his way, by player id : the first in the middle, the next right and
	// left of him in turn.
	int ids[MAX_PEERS], before = 0;
	const int count = PlayersInLevel( level.hash, ids );
	for ( int i = 0; i < count; i++ ) if ( ids[i] < MyId() ) before++;
	if ( !before ) return;
	const float side  = ((before + 1) / 2) * (before % 2 ? SIDE_BY_SIDE : -SIDE_BY_SIDE);
	const float angle = level.start.turn * MP_PI / 180.0F;
	const float beside[3] = { position[0] + cosf( angle ) * side, position[1] + sinf( angle ) * side, position[2] };
	const float above[3] = { beside[0], beside[1], beside[2] + 2.0F };
	if ( GroundBelow( level, harry, beside ) || (level.place && PlaceGroundBelow( *level.place, above, 10.0F )) ) memcpy( position, beside, sizeof(beside) );
}

void GetRace( RaceView& out )
{
	memset( &out, 0, sizeof(out) );
	LevelState mine;
	const bool in = MyLevelState( mine );
	const uint64_t now = LevelClockMs();
	int racing = 1;
	for ( int i = 0; in && i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( i != MyId() && PlayerLevelState( i, theirs ) && theirs.hash == mine.hash && theirs.race.startsAt && SameRace( theirs.race, mine.race ) && !theirs.race.finishedIn ) racing++;
	}

	AcquireSRWLockShared( &g_lock );
	out.on = in && g_race.startsAt != 0;
	if ( out.on ) {
		out.startsAt = g_race.startsAt;
		out.toStart  = (int) (int64_t) (g_race.startsAt - now);
		out.myPlace  = g_myPlace;
		out.placedAt = g_placedAt;
		out.finished = g_finishedCount;
		out.running  = g_race.finishedIn ? racing - 1 : racing;
		for ( int i = 0; i < g_finishedCount; i++ ) strcpy_s( out.order[i], g_finished[i].name );
	}
	ReleaseSRWLockShared( &g_lock );
}
