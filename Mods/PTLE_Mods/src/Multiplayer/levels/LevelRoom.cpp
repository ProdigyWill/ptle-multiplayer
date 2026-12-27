#include "LevelRoom.h"

#include "LevelClock.h"
#include "LevelRace.h"
#include "LevelShare.h"
#include "Multiplayer.h"
#include "Network.h"

#include "net/protocol.h"
#include "net/transport.h"
#include "util/MemoryReader.h"
#include "util/MemoryWriter.h"

#include "ptle/levels/level_info.h"

#include <Windows.h>

#include <string.h>


static const uint32_t STATE_INTERVAL_MS  = 1000;
static const uint32_t STATE_AGAIN_MS     = 100;     // At the least between two, however much changes.
static const uint32_t STATE_SILENT_MS    = 10000;   // Not a word about it for this long : they aren't in it.
static const int      TIMES_LEFT         = 3;       // Having left is said this often, in case one is lost.
static const uint8_t  FLAG_THERE         = 0x01;

static SRWLOCK g_lock = SRWLOCK_INIT;

static LevelState g_mine;                  // (Static : all 0, in none.)
static bool     g_changed  = false;        // Since it was last sent.
static uint32_t g_lastSent = 0;
static int      g_leftToSay = 0;

struct Heard
{
	LevelState state;
	uint32_t   at;            // NetNowMs.
	uint32_t   invitation;    // The last of theirs we noted.
};
static Heard g_heard[MAX_PEERS];

static int      g_invitedBy = -1;
static uint32_t g_invitedAt = 0;


// --------------------------------------------------------------------------------
// Ours.
// --------------------------------------------------------------------------------

void EnterLevel( const CustomLevel& level, bool invite )
{
	AcquireSRWLockExclusive( &g_lock );
	g_mine            = LevelState();
	g_mine.hash       = level.hash;
	g_mine.size       = (uint32_t) level.text.size();
	g_mine.invitation = invite ? NetNowMs() | 1 : 0;
	strcpy_s( g_mine.name, level.name );
	strcpy_s( g_mine.author, level.author );
	g_changed = true;
	ReleaseSRWLockExclusive( &g_lock );
}

void ArrivedInLevel()
{
	AcquireSRWLockExclusive( &g_lock );
	g_mine.there = g_mine.hash != 0;
	g_changed    = true;
	ReleaseSRWLockExclusive( &g_lock );
}

void LeftLevel()
{
	AcquireSRWLockExclusive( &g_lock );
	if ( g_mine.hash ) g_leftToSay = TIMES_LEFT;
	g_mine = LevelState();
	ReleaseSRWLockExclusive( &g_lock );
}

void SetMyClockRank( uint16_t rank )
{
	AcquireSRWLockExclusive( &g_lock );
	g_changed |= g_mine.clockRank != rank;
	g_mine.clockRank = rank;
	ReleaseSRWLockExclusive( &g_lock );
}

void SetMyRace( const RaceNews& race )
{
	AcquireSRWLockExclusive( &g_lock );
	g_mine.race = race;
	g_changed   = true;
	ReleaseSRWLockExclusive( &g_lock );
}

bool MyLevelState( LevelState& out )
{
	AcquireSRWLockShared( &g_lock );
	out = g_mine;
	ReleaseSRWLockShared( &g_lock );
	return out.hash != 0;
}


// --------------------------------------------------------------------------------
// The others'.
// --------------------------------------------------------------------------------

// (With the lock.)
static bool InLevel( int player )
{
	const Heard& h = g_heard[player];
	return h.state.hash && g_players[player].present && NetNowMs() - h.at < STATE_SILENT_MS;
}

bool PlayerLevelState( int player, LevelState& out )
{
	if ( player < 0 || player >= MAX_PEERS ) return false;
	AcquireSRWLockShared( &g_lock );
	const bool in = InLevel( player );
	if ( in ) out = g_heard[player].state;
	ReleaseSRWLockShared( &g_lock );
	return in;
}

int PlayersInLevel( uint32_t hash, int ids[] )
{
	int count = 0;
	AcquireSRWLockShared( &g_lock );
	for ( int i = 0; hash && i < MAX_PEERS; i++ ) {
		if ( !InLevel( i ) || g_heard[i].state.hash != hash ) continue;
		if ( ids ) ids[count] = i;
		count++;
	}
	ReleaseSRWLockShared( &g_lock );
	return count;
}

uint32_t LevelKey( uint32_t hash )
{
	uint32_t key = hash;
	while ( !key || level_get_by_crc( key ) != (uint32_t) -1 ) key++;
	return key;
}

const char* CustomLevelName( uint32_t key )
{
	static char names[MAX_PEERS + 1][MAX_LEVEL_NAME + 1];   // Its own for each player : a caller may still be showing one.
	const char* found = 0;
	AcquireSRWLockExclusive( &g_lock );
	if ( g_mine.hash && LevelKey( g_mine.hash ) == key ) {
		strcpy_s( names[MAX_PEERS], g_mine.name );
		found = names[MAX_PEERS];
	}
	for ( int i = 0; i < MAX_PEERS && !found; i++ ) {
		if ( !g_heard[i].state.hash || LevelKey( g_heard[i].state.hash ) != key ) continue;
		strcpy_s( names[i], g_heard[i].state.name );
		found = names[i];
	}
	ReleaseSRWLockExclusive( &g_lock );
	return found;
}

bool LevelInvitation( Invitation& out )
{
	AcquireSRWLockShared( &g_lock );
	const bool on = g_invitedBy >= 0 && InLevel( g_invitedBy ) && g_heard[g_invitedBy].state.hash != g_mine.hash;
	if ( on ) {
		out.player = g_invitedBy;
		out.level  = g_heard[g_invitedBy].state;
		out.age    = NetNowMs() - g_invitedAt;
	}
	ReleaseSRWLockShared( &g_lock );
	return on;
}

void ForgetLevelPlayer( int player )
{
	AcquireSRWLockExclusive( &g_lock );
	g_heard[player] = Heard();
	if ( g_invitedBy == player ) g_invitedBy = -1;
	ReleaseSRWLockExclusive( &g_lock );
}

void ResetLevelRoom()
{
	AcquireSRWLockExclusive( &g_lock );
	for ( Heard& h : g_heard ) h = Heard();
	g_invitedBy      = -1;
	g_mine.clockRank = 0;
	g_changed        = true;
	ReleaseSRWLockExclusive( &g_lock );
	LeaveRace();   // (Without the lock : it sets g_mine's race too.)
	ResetLevelClock();
	ResetLevelShare();
}


// --------------------------------------------------------------------------------
// The packets.
// --------------------------------------------------------------------------------

static bool ReadText( MemoryReader& r, int length, char* out, int size )
{
	uint8_t n = 0;
	if ( !r.read<uint8_t>( n ) || (int) r.getPtr() + n > length ) return false;
	CleanLevelName( (const char*) r.getDataPtr(), n, out, size );
	r.seek( n );
	return true;
}

static bool ReadState( const uint8_t* data, int length, LevelState& s )
{
	MemoryReader r( data, length );
	uint8_t flags = 0;
	if ( !r.read<uint32_t>( s.hash ) ) return false;
	if ( !s.hash ) return true;   // In none : nothing more is sent.
	if ( !r.read<uint32_t>( s.size ) || !r.read<uint8_t>( flags ) || !r.read<uint32_t>( s.invitation ) ) return false;
	if ( !r.read<uint16_t>( s.clockRank ) || !r.read<uint8_t>( s.race.starter ) ) return false;
	if ( !r.read<uint64_t>( s.race.startsAt ) || !r.read<uint32_t>( s.race.finishedIn ) ) return false;
	s.there = (flags & FLAG_THERE) != 0;
	if ( !ReadText( r, length, s.name, sizeof(s.name) ) || !ReadText( r, length, s.author, sizeof(s.author) ) ) return false;
	if ( !s.name[0] ) strcpy_s( s.name, "No name" );
	return s.size > 0 && s.size <= MAX_LEVEL_SIZE;
}

static void ReceiveState( int player, const uint8_t* data, int length, uint32_t now )
{
	LevelState state = LevelState();
	if ( !ReadState( data, length, state ) ) return;

	AcquireSRWLockExclusive( &g_lock );
	Heard& h = g_heard[player];
	const bool moved = h.state.hash != state.hash;
	h.state = state;
	h.at    = now;
	const bool invited = state.invitation && state.invitation != h.invitation && state.hash != g_mine.hash;
	h.invitation = state.invitation;
	if ( invited ) {
		g_invitedBy = player;
		g_invitedAt = now;
	}
	ReleaseSRWLockExclusive( &g_lock );

	if ( moved && state.hash ) mp_log( "[LV] Player %d is in \"%s\" (file 0x%.8X).\n", player, state.name, state.hash );
	if ( moved && !state.hash ) mp_log( "[LV] Player %d left their custom level.\n", player );
	if ( invited ) mp_log( "[LV] Player %d invites us to \"%s\".\n", player, state.name );
}

void SendLevelPacket( LevelPacket what, const void* data, int length )
{
	const int me = g_transport ? g_transport->PlayerId() : -1;
	uint8_t packet[MAX_PACKET];
	if ( me < 0 || PACKET_HEADER_SIZE + 1 + length > (int) sizeof(packet) ) return;
	EncodeHeader( PACKET_LEVEL, (uint8_t) me, 0, packet );
	packet[PACKET_HEADER_SIZE] = what;
	memcpy( packet + PACKET_HEADER_SIZE + 1, data, length );
	g_transport->Send( packet, PACKET_HEADER_SIZE + 1 + length );
}

static void SendState( const LevelState& s )
{
	uint8_t data[32 + 2 * 256];
	MemoryWriter w( data, sizeof(data) );
	w.write<uint32_t>( s.hash );
	if ( s.hash ) {
		const uint8_t name = (uint8_t) strlen( s.name ), author = (uint8_t) strlen( s.author );
		w.write<uint32_t>( s.size );
		w.write<uint8_t>( s.there ? FLAG_THERE : 0 );
		w.write<uint32_t>( s.invitation );
		w.write<uint16_t>( s.clockRank );
		w.write<uint8_t>( s.race.starter );
		w.write<uint64_t>( s.race.startsAt );
		w.write<uint32_t>( s.race.finishedIn );
		w.write<uint8_t>( name );
		w.write( s.name, name );
		w.write<uint8_t>( author );
		w.write( s.author, author );
	}
	SendLevelPacket( LEVEL_STATE, data, w.getPtr() );
}

void ReceiveLevelPacket( int me, int player, const uint8_t* data, int length, uint32_t now )
{
	if ( player == me || length < 1 ) return;   // (Our own, when the server sends them back.)
	const uint8_t what = data[0];
	data++;
	length--;
	switch ( what )
	{
	case LEVEL_STATE:        ReceiveState( player, data, length, now );              break;
	case LEVEL_REQUEST:      ReceiveLevelRequest( me, player, data, length );        break;
	case LEVEL_DATA:         ReceiveLevelData( player, data, length, now );          break;
	case LEVEL_CLOCK_ASK:    ReceiveClockAsk( me, player, data, length );            break;
	case LEVEL_CLOCK_ANSWER: ReceiveClockAnswer( me, player, data, length );         break;
	}
}

void UpdateLevelRoom( int me, uint32_t now )
{
	if ( me < 0 ) return;
	UpdateLevelClock( me, now );
	UpdateLevelShare( now );

	AcquireSRWLockExclusive( &g_lock );
	const LevelState mine = g_mine;
	const uint32_t   since = now - g_lastSent;
	const bool       left  = !mine.hash && g_leftToSay > 0;
	const bool       due   = mine.hash ? since >= STATE_INTERVAL_MS || (g_changed && since >= STATE_AGAIN_MS) : left && since >= STATE_AGAIN_MS;
	if ( due ) {
		g_lastSent = now;
		g_changed  = false;
		if ( left ) g_leftToSay--;
	}
	ReleaseSRWLockExclusive( &g_lock );
	if ( due ) SendState( mine );
}
