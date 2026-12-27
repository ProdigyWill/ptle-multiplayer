#include "LevelClock.h"

#include "LevelRoom.h"
#include "Multiplayer.h"
#include "Network.h"

#include "net/transport.h"
#include "util/MemoryReader.h"
#include "util/MemoryWriter.h"

#include <Windows.h>

#include <stdlib.h>


static const uint32_t ASK_FAST_MS = 100, ASK_MS = 1000;   // The first few answers quickly, then once a second.
static const int      FAST_ASKS   = 5;
static const int      AGREED_WITH = 3;                    // Answers, before any is believed : the first may have waited while the level loaded.
static const int      KEPT        = 8;                    // The last answers, to pick the quickest of.
static const uint32_t TOO_LATE_MS = 2000;
static const int64_t  JUMP_MS     = 300;                  // Further off than this it's set at once; closer, it's eased there.
static const int      EASE        = 20;                   // One ms in this many : the pieces don't visibly hurry.
static const uint32_t ALONE_MS    = 2500;                 // In the room this long without a word about our level : we're first in it.

struct Answer
{
	uint32_t roundTrip;
	int64_t  offset;     // What to add to our own clock.
};

static SRWLOCK g_lock = SRWLOCK_INIT;
static int64_t g_offset = 0;            // Added to our own clock now...
static int64_t g_wanted = 0;            // ...and what it's eased towards.
static uint32_t g_easedAt = 0;
static int      g_follows = -1;         // Whose clock we go by (-1 : our own).
static Answer   g_answers[KEPT];
static int      g_answerCount = 0;      // In all, from that player.
static uint32_t g_lastAsk = 0;
static bool     g_inRoom = false;
static uint32_t g_inRoomSince = 0;
static uint32_t g_level = 0;            // The one the rank is for (its hash).

#ifdef PTLE_MP_EMBEDTESTS
int g_testClockShift = 0;
#endif


// Our own : the computer's time at first, then steady (Windows may set its clock while we play).
static uint64_t OwnClockMs()
{
	static uint64_t startedAt = 0, ticksThen = 0, frequency = 0;
	static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
	BOOL first = FALSE;
	LARGE_INTEGER ticks;
	QueryPerformanceCounter( &ticks );
	InitOnceBeginInitialize( &once, 0, &first, 0 );
	if ( first ) {
		FILETIME now;
		LARGE_INTEGER perSecond;
		GetSystemTimeAsFileTime( &now );
		QueryPerformanceFrequency( &perSecond );
		startedAt = (((uint64_t) now.dwHighDateTime << 32) | now.dwLowDateTime) / 10000;
		ticksThen = ticks.QuadPart;
		frequency = perSecond.QuadPart;
		InitOnceComplete( &once, 0, 0 );
	}
	uint64_t ms = startedAt + (ticks.QuadPart - ticksThen) * 1000 / frequency;
#ifdef PTLE_MP_EMBEDTESTS
	ms += g_testClockShift;
#endif
	return ms;
}

uint64_t LevelClockMs()
{
	AcquireSRWLockShared( &g_lock );
	const int64_t offset = g_offset;
	ReleaseSRWLockShared( &g_lock );
	return OwnClockMs() + offset;
}

bool LevelClockAgreed()
{
	LevelState mine;
	if ( !g_networked || !g_transport || g_transport->PlayerId() < 0 || !MyLevelState( mine ) ) return true;   // Nobody to agree with.
	if ( !mine.clockRank ) return false;
	AcquireSRWLockShared( &g_lock );
	const bool agreed = g_follows < 0 || g_answerCount >= AGREED_WITH;
	ReleaseSRWLockShared( &g_lock );
	return agreed;
}

void ResetLevelClock()
{
	AcquireSRWLockExclusive( &g_lock );
	g_follows     = -1;
	g_answerCount = 0;
	g_inRoom      = false;
	g_level       = 0;
	ReleaseSRWLockExclusive( &g_lock );
}


// --------------------------------------------------------------------------------
// Whose it is. Everyone says how they rank : 1 is the first there, and whoever arrives
// ranks after all they find. The lowest rank's clock counts (then the lowest player id), so
// a newcomer never moves the pieces under the others, and when the first leaves, the next
// one's clock already agrees.
// --------------------------------------------------------------------------------

static uint16_t RankAmong( uint32_t hash, uint32_t inRoomFor )
{
	uint16_t highest = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( PlayerLevelState( i, theirs ) && theirs.hash == hash && theirs.clockRank > highest ) highest = theirs.clockRank;
	}
	if ( !highest ) return inRoomFor >= ALONE_MS ? 1 : 0;
	return highest < 0xFFFF ? highest + 1 : highest;
}

static int WhoseClock( int me, const LevelState& mine )
{
	int best = me;
	uint16_t rank = mine.clockRank ? mine.clockRank : 0xFFFF;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( i == me || !PlayerLevelState( i, theirs ) || theirs.hash != mine.hash || !theirs.clockRank ) continue;
		if ( theirs.clockRank < rank || (theirs.clockRank == rank && i < best) ) {
			best = i;
			rank = theirs.clockRank;
		}
	}
	return best == me ? -1 : best;
}

// (With the lock.)
static void Ease( uint32_t now )
{
	const int64_t off = g_wanted - g_offset;
	if ( llabs( off ) > JUMP_MS ) {
		g_offset  = g_wanted;
		g_easedAt = now;
		return;
	}
	const int64_t step = (now - g_easedAt) / EASE;
	if ( !step ) return;
	g_easedAt = now;
	if ( llabs( off ) <= step ) g_offset = g_wanted;
	else g_offset += off > 0 ? step : -step;
}

void UpdateLevelClock( int me, uint32_t now )
{
	LevelState mine;
	const bool in = MyLevelState( mine );

	AcquireSRWLockExclusive( &g_lock );
	if ( !g_inRoom ) {
		g_inRoom      = true;
		g_inRoomSince = now;
	}
	const uint32_t inRoomFor = now - g_inRoomSince;
	const bool newLevel = g_level != mine.hash;
	g_level = mine.hash;
	Ease( now );
	ReleaseSRWLockExclusive( &g_lock );
	if ( !in ) return;

	if ( newLevel || !mine.clockRank ) {
		mine.clockRank = RankAmong( mine.hash, inRoomFor );
		SetMyClockRank( mine.clockRank );
	}
	const int follows = WhoseClock( me, mine );

	AcquireSRWLockExclusive( &g_lock );
	const bool changed = follows != g_follows;
	if ( changed ) {
		g_follows     = follows;
		g_answerCount = 0;
		g_wanted      = g_offset;
	}
	const bool ask = follows >= 0 && now - g_lastAsk >= (g_answerCount < FAST_ASKS ? ASK_FAST_MS : ASK_MS);
	if ( ask ) g_lastAsk = now;
	ReleaseSRWLockExclusive( &g_lock );

	if ( changed && follows >= 0 ) mp_log( "[LV] The level's clock is player %d's.\n", follows );
	if ( changed && follows < 0 )  mp_log( "[LV] The level's clock is ours.\n" );
	if ( !ask ) return;
	uint8_t data[5];
	MemoryWriter w( data, sizeof(data) );
	w.write<uint8_t>( (uint8_t) follows );
	w.write<uint32_t>( now );
	SendLevelPacket( LEVEL_CLOCK_ASK, data, w.getPtr() );
}


// --------------------------------------------------------------------------------
// Asking : u8 whom, u32 when (the asker's NetNowMs, sent back). The answer adds u64 the
// clock. It's put halfway between the question and the answer, so the quicker the better.
// --------------------------------------------------------------------------------

void ReceiveClockAsk( int me, int player, const uint8_t* data, int length )
{
	if ( length < 5 || data[0] != me ) return;
	uint8_t answer[13];
	MemoryWriter w( answer, sizeof(answer) );
	w.write<uint8_t>( (uint8_t) player );
	w.write( data + 1, 4 );
	w.write<uint64_t>( LevelClockMs() );
	SendLevelPacket( LEVEL_CLOCK_ANSWER, answer, w.getPtr() );
}

void ReceiveClockAnswer( int me, int player, const uint8_t* data, int length )
{
	MemoryReader r( data, length );
	uint8_t whom = 0;
	uint32_t asked = 0;
	uint64_t clock = 0;
	if ( !r.read<uint8_t>( whom ) || !r.read<uint32_t>( asked ) || !r.read<uint64_t>( clock ) || whom != me ) return;

	const uint32_t roundTrip = NetNowMs() - asked;
	if ( roundTrip > TOO_LATE_MS ) return;
	AcquireSRWLockExclusive( &g_lock );
	if ( player == g_follows ) {
		Answer& a = g_answers[g_answerCount % KEPT];
		a.roundTrip = roundTrip;
		a.offset    = (int64_t) (clock + roundTrip / 2 - OwnClockMs());
		g_answerCount++;
		const Answer* best = &g_answers[0];
		for ( int i = 1; i < KEPT && i < g_answerCount; i++ )
			if ( g_answers[i].roundTrip < best->roundTrip ) best = &g_answers[i];
		if ( g_answerCount == AGREED_WITH ) mp_log( "[LV] Our clock was %lld ms off player %d's.\n", (long long) (best->offset - g_offset), player );
		if ( g_answerCount >= AGREED_WITH ) g_wanted = best->offset;
		if ( g_answerCount >= AGREED_WITH && g_answerCount <= FAST_ASKS ) g_offset = g_wanted;   // We've only just come : no need to ease.
	}
	ReleaseSRWLockExclusive( &g_lock );
}
