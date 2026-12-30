#include "LevelShare.h"

#include "CustomLevels.h"
#include "LevelLibrary.h"
#include "LevelRoom.h"
#include "Multiplayer.h"
#include "Network.h"

#include "net/transport.h"

#include "util/MemoryReader.h"
#include "util/MemoryWriter.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>


// --------------------------------------------------------------------------------
// A level's text goes in chunks. Whoever wants it asks one player for up to 32 of them :
//
//	LEVEL_REQUEST   u8 whom, u32 the file's CRC, u16 a chunk, 4 x u32 which of the 128 from there
//	LEVEL_DATA      u32 the file's CRC, u32 its size, u16 the chunk, its bytes (LEVEL_CHUNK, fewer in the last)
//
// and asks for what didn't come along with the next ones. The answers go to the whole room : several players
// getting the same level all use them.
// --------------------------------------------------------------------------------

#ifndef PTLE_MP_EMBEDTESTS
static const int LEVEL_CHUNK = 1280;
#endif
static const int      ASKED_AT_ONCE  = 32;
static const int      WHICH_WORDS    = 4;       // How far past a lost chunk a request reaches, in 32s.
static const uint32_t GIVE_EVERY_MS  = 32;      // Between two chunks we give : little beside our moves.
static const uint32_t GIVE_LATE_MS   = 100;     // Later than this for one, we don't catch up.
static const uint32_t ASK_AGAIN_MS   = 650;     // Nothing came of what was asked.
static const uint32_t STOPPED_MS     = 300;     // Some came, then nothing more : the end was lost.
static const uint32_t OUT_OF_ORDER_MS = 80;     // The last one came : the others may still, this long.
static const uint32_t ASK_OTHER_MS   = 3000;    // Nothing at all from this player : another who's in the level.
static const uint32_t GIVE_UP_MS     = 10000;

static SRWLOCK g_lock = SRWLOCK_INIT;

// The one we're getting.
struct Getting
{
	bool     on = false;
	uint32_t hash = 0, size = 0;
	char     name[MAX_LEVEL_NAME + 1] = "";
	int      from = -1;                         // The player asked (-1 : none yet).
	uint32_t fromSince = 0;                     // When they were first asked, or last gave something.
	uint32_t lastAsked = 0, lastCame = 0;
	uint32_t asked = 0;                         // How many of the last ones asked for haven't come...
	int      lastOne = 0;                       // ...and the last of them.
	std::string text;
	std::vector<bool> have;
	int      left = 0;                          // Chunks.
};
static Getting g_getting;
static char g_error[128] = "";

// The one we give, and what each player still wants of it.
struct Wanted { uint16_t first; uint32_t which[WHICH_WORDS]; };
static uint32_t    g_offerHash = 0;
static std::string g_offerText;
static Wanted      g_wanted[MAX_PEERS];
static int         g_lastGivenTo = 0;
static uint32_t    g_lastGiven = 0;

#ifdef PTLE_MP_EMBEDTESTS
volatile long g_testSpoilChunks = 0;
static bool g_testNobody = false;   // TestDownload's : no player to look for.
#endif


static int ChunkCount( uint32_t size )
{
	return (size + LEVEL_CHUNK - 1) / LEVEL_CHUNK;
}

static int ChunkSize( uint32_t size, int chunk )
{
	const int left = (int) size - chunk * LEVEL_CHUNK;
	return left < LEVEL_CHUNK ? left : LEVEL_CHUNK;
}

// --------------------------------------------------------------------------------
// Getting one.
// --------------------------------------------------------------------------------

static void StartGetting( const char* name, uint32_t hash, uint32_t size )
{
	const uint32_t now = NetNowMs();
	AcquireSRWLockExclusive( &g_lock );
	g_getting      = Getting();
	g_getting.on   = true;
	g_getting.hash = hash;
	g_getting.size = size;
	g_getting.left = ChunkCount( size );
	g_getting.text.assign( size, 0 );
	g_getting.have.assign( g_getting.left, false );
	g_getting.lastCame = g_getting.fromSince = now;
	strcpy_s( g_getting.name, name );
	g_error[0] = 0;
	ReleaseSRWLockExclusive( &g_lock );
	mp_log( "[LV] Getting \"%s\" (file 0x%.8X, %u bytes).\n", name, hash, size );
}

void JoinLevel( uint32_t hash )
{
	std::string path;
	if ( FindLevel( hash, path ) ) {
		AskForLevel( LEVEL_JOIN, path.c_str() );
		return;
	}
	int ids[MAX_PEERS];
	LevelState level;
	if ( PlayersInLevel( hash, ids ) && PlayerLevelState( ids[0], level ) ) StartGetting( level.name, hash, level.size );
	else Toast( "Nobody is in that level any more" );
}

void GetLevelDownload( LevelDownload& out )
{
	AcquireSRWLockShared( &g_lock );
	const int count = (int) g_getting.have.size();
	out.on      = g_getting.on;
	out.percent = count ? (count - g_getting.left) * 100 / count : 0;
	strcpy_s( out.name, g_getting.name );
	strcpy_s( out.error, g_error );
	ReleaseSRWLockShared( &g_lock );
}

void CancelLevelDownload()
{
	AcquireSRWLockExclusive( &g_lock );
	g_getting = Getting();
	ReleaseSRWLockExclusive( &g_lock );
}

void ForgetDownloadError()
{
	AcquireSRWLockExclusive( &g_lock );
	g_error[0] = 0;
	ReleaseSRWLockExclusive( &g_lock );
}

static void Fail( const char* name, const char* why )
{
	mp_log( "[LV] Didn't get \"%s\" : %s.\n", name, why );
	AcquireSRWLockExclusive( &g_lock );
	g_getting = Getting();
	_snprintf_s( g_error, _TRUNCATE, "%s : %s.", name, why );
	ReleaseSRWLockExclusive( &g_lock );
	Toast( "Couldn't get \"%.40s\"", name );
}

// Everything came : checked, saved, and we go there.
static void Finish( const Getting& got )
{
	std::string path;
	char error[128];
	if ( !SaveReceivedLevel( got.text, got.hash, path, error, sizeof(error) ) ) {
		Fail( got.name, error );
		return;
	}
	mp_log( "[LV] Got \"%s\" : saved as %s.\n", got.name, path.c_str() );
	AskForLevel( LEVEL_JOIN, path.c_str() );
}

void ReceiveLevelData( int player, const uint8_t* data, int length, uint32_t now )
{
	MemoryReader r( data, length );
	uint32_t hash = 0, size = 0;
	uint16_t chunk = 0;
	if ( !r.read<uint32_t>( hash ) || !r.read<uint32_t>( size ) || !r.read<uint16_t>( chunk ) ) return;
	const int bytes = length - (int) r.getPtr();

	Getting done;
	AcquireSRWLockExclusive( &g_lock );
	Getting& g = g_getting;
	if ( g.on && hash == g.hash && size == g.size && chunk < g.have.size() && !g.have[chunk] && bytes == ChunkSize( size, chunk ) ) {
		memcpy( &g.text[chunk * LEVEL_CHUNK], r.getDataPtr(), bytes );
		g.have[chunk] = true;
		g.left--;
		g.lastCame = now;
		if ( player == g.from ) g.fromSince = now;
		if ( g.asked > 0 ) g.asked--;
		if ( !g.left ) {
			done = g;
			g = Getting();
		}
	}
	ReleaseSRWLockExclusive( &g_lock );
	if ( done.on ) Finish( done );
}

// The next of the players in that level after this one (-1 : nobody is).
static int NextSource( uint32_t hash, int after )
{
	int ids[MAX_PEERS];
	const int count = PlayersInLevel( hash, ids );
	for ( int i = 0; i < count; i++ )
		if ( ids[i] > after ) return ids[i];
	return count ? ids[0] : -1;
}

// Whether to ask now : what was asked came, or won't. (Chunks are given in order, so the last one
// here means the ones still missing are late or lost.)
static bool TimeToAsk( const Getting& g, uint32_t now )
{
	if ( !g.asked ) return true;

	const bool     some  = (int32_t) (g.lastCame - g.lastAsked) > 0;
	const uint32_t quiet = now - (some ? g.lastCame : g.lastAsked);
	if ( !some ) return quiet >= ASK_AGAIN_MS;
	return quiet >= (g.have[g.lastOne] ? OUT_OF_ORDER_MS : STOPPED_MS);
}

static void AskForChunks()
{
	AcquireSRWLockShared( &g_lock );
	// (Read with the lock : the menu may have just started this one, after the update began.)
	const uint32_t now      = NetNowMs();
	const bool     on       = g_getting.on;
	const uint32_t hash     = g_getting.hash;
	const int      from     = g_getting.from;
	const bool     silent   = now - g_getting.fromSince >= ASK_OTHER_MS;
	const bool     tooLong  = now - g_getting.lastCame >= GIVE_UP_MS;
	char name[MAX_LEVEL_NAME + 1];
	strcpy_s( name, g_getting.name );
	ReleaseSRWLockShared( &g_lock );
	if ( !on ) return;
	if ( tooLong ) {
		Fail( name, "no answer from the players in it" );
		return;
	}

	int source = from;
	LevelState theirs;
	if ( from < 0 || silent || !PlayerLevelState( from, theirs ) || theirs.hash != hash ) source = NextSource( hash, from );
#ifdef PTLE_MP_EMBEDTESTS
	if ( g_testNobody ) return;
#endif
	if ( source < 0 ) {
		Fail( name, "nobody is in it any more" );
		return;
	}

	uint8_t request[7 + 4 * WHICH_WORDS];
	MemoryWriter w( request, sizeof(request) );
	AcquireSRWLockExclusive( &g_lock );
	Getting& g = g_getting;
	const bool changed = g.on && g.hash == hash && source != g.from;
	const bool ask     = g.on && g.hash == hash && (changed || TimeToAsk( g, now ));
	if ( changed || (ask && silent) ) g.fromSince = now;
	g.from = source;
	if ( ask ) {
		int first = 0;
		while ( g.have[first] ) first++;
		uint32_t which[WHICH_WORDS] = { 0, };
		g.asked = 0;
		for ( int i = 0; i < 32 * WHICH_WORDS && first + i < (int) g.have.size() && g.asked < ASKED_AT_ONCE; i++ ) {
			if ( g.have[first + i] ) continue;
			which[i / 32] |= 1U << (i % 32);
			g.lastOne = first + i;
			g.asked++;
		}
		g.lastAsked = now;
		w.write<uint8_t>( (uint8_t) source );
		w.write<uint32_t>( hash );
		w.write<uint16_t>( (uint16_t) first );
		for ( uint32_t word : which ) w.write<uint32_t>( word );
	}
	ReleaseSRWLockExclusive( &g_lock );
	if ( ask ) SendLevelPacket( LEVEL_REQUEST, request, w.getPtr() );
}

#ifdef PTLE_MP_EMBEDTESTS
void TestDownload( const char* name, uint32_t hash, uint32_t size )
{
	g_testNobody = true;
	StartGetting( name, hash, size );
}
#endif


// --------------------------------------------------------------------------------
// Giving ours.
// --------------------------------------------------------------------------------

void OfferLevel( const CustomLevel* level )
{
	AcquireSRWLockExclusive( &g_lock );
	g_offerHash = level ? level->hash : 0;
	g_offerText = level ? level->text : std::string();
	memset( g_wanted, 0, sizeof(g_wanted) );
	ReleaseSRWLockExclusive( &g_lock );
}

void ReceiveLevelRequest( int me, int player, const uint8_t* data, int length )
{
	MemoryReader r( data, length );
	uint8_t whom = 0;
	uint32_t hash = 0;
	Wanted wanted = { 0, };
	if ( !r.read<uint8_t>( whom ) || !r.read<uint32_t>( hash ) || !r.read<uint16_t>( wanted.first ) || whom != me ) return;
	for ( uint32_t& word : wanted.which )
		if ( !r.read<uint32_t>( word ) ) return;

	AcquireSRWLockExclusive( &g_lock );
	if ( hash && hash == g_offerHash ) g_wanted[player] = wanted;
	ReleaseSRWLockExclusive( &g_lock );
}

// The next chunk a player wants (-1 : none), taken off their list.
static int TakeWanted( Wanted& wanted, int chunks )
{
	for ( int i = 0; i < 32 * WHICH_WORDS; i++ ) {
		uint32_t& word = wanted.which[i / 32];
		const uint32_t bit = 1U << (i % 32);
		if ( !(word & bit) ) continue;

		word &= ~bit;
		if ( wanted.first + i < chunks ) return wanted.first + i;
	}
	return -1;
}

// One chunk, to the players who asked in turn.
static void GiveChunk( uint32_t now )
{
	uint8_t data[10 + LEVEL_CHUNK];
	MemoryWriter w( data, sizeof(data) );
	AcquireSRWLockExclusive( &g_lock );
	if ( g_offerHash && now - g_lastGiven >= GIVE_EVERY_MS ) {
		const uint32_t size = (uint32_t) g_offerText.size();
		for ( int i = 1; i <= MAX_PEERS && !w.getPtr(); i++ ) {
			const int player = (g_lastGivenTo + i) % MAX_PEERS;
			const int chunk  = TakeWanted( g_wanted[player], ChunkCount( size ) );
			if ( chunk < 0 ) continue;

			w.write<uint32_t>( g_offerHash );
			w.write<uint32_t>( size );
			w.write<uint16_t>( (uint16_t) chunk );
			w.write( &g_offerText[chunk * LEVEL_CHUNK], ChunkSize( size, chunk ) );
			// (From when it was due : from now, each one waited for a tick more than it had to.)
			g_lastGiven   = now - g_lastGiven < GIVE_LATE_MS ? g_lastGiven + GIVE_EVERY_MS : now;
			g_lastGivenTo = player;
		}
	}
	ReleaseSRWLockExclusive( &g_lock );
	if ( !w.getPtr() ) return;
#ifdef PTLE_MP_EMBEDTESTS
	if ( g_testSpoilChunks > 0 ) {
		InterlockedDecrement( &g_testSpoilChunks );
		data[w.getPtr() - 1] ^= 1;
	}
#endif
	SendLevelPacket( LEVEL_DATA, data, w.getPtr() );
}

void UpdateLevelShare( uint32_t now )
{
	AskForChunks();
	GiveChunk( now );
}

void ResetLevelShare()
{
	AcquireSRWLockExclusive( &g_lock );
	g_getting = Getting();
	memset( g_wanted, 0, sizeof(g_wanted) );
	ReleaseSRWLockExclusive( &g_lock );
}
