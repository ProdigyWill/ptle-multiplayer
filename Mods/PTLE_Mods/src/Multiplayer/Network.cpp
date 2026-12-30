#include "Network.h"

#include "Multiplayer.h"
#include "Puppets.h"
#include "PuppetAnims.h"
#include "PuppetItems.h"
#include "Outfits.h"
#include "Characters.h"
#include "Projectiles.h"
#include "AnimViewer.h"

#include "version.h"
#include "net/protocol.h"
#include "net/remote.h"
#include "net/snapshot.h"
#include "net/transport.h"
#include "util/MatrixUtils.h"
#include "util/MemoryWriter.h"
#include "util/MemoryReader.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/Hits.h"
#include "levels/CustomLevels.h"
#include "levels/LevelRoom.h"
#include "tests.h"

#include "gizmod/Gizmod.h"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/levels/level_info.h"

#include <Windows.h>

#include <math.h>
#include <time.h>
#include <string.h>


char g_myVersion[MAX_VERSION + 1] = MP_VERSION;          // Sent to the others (tests : PTLE_MP_FAKEVERSION, another one).
char g_myName[MAX_NAME + 1] = "Harry";
int g_myNameLen = 5;
char g_roomName[64] = "";
char g_serverName[128] = "";
uint32_t g_lastInfoSent = 0;
uint32_t g_lastNetUpdate = 0;

// --------------------------------------------------------------------------------
// Two threads use the network : the game's (each Harry tick), and the drawing one
// (NetUpdateFromDrawing) while Harry doesn't tick, and for the skin page's buttons. When
// he ticks again, the game's thread can come back while the drawing one is still in
// there. So whatever changes the transport, the peers, the players' info or the skin
// transfers holds this lock. The game's thread waits for it (one update at most); the
// drawing thread only tries.
// Note : nothing done while holding it may wait for the other thread.
// --------------------------------------------------------------------------------

static CRITICAL_SECTION g_netLock;   // A thread that has it can take it again (NetUpdate -> JoinRoom -> ResetHistory).

class NetLock
{
public:
	NetLock()
	{
		EnterCriticalSection( &g_netLock );
		TestEnterNetwork();
	}

	~NetLock()
	{
		TestLeaveNetwork();
		LeaveCriticalSection( &g_netLock );
	}
};

static_assert( sizeof(MP_VERSION) - 1 <= MAX_VERSION, "version too long" );



// Leaving a level (see NoteLevelLeaving) : the old one still runs and is shown.
bool g_levelLeaving = false;
volatile DWORD g_harryTickAt = 0;          // GetTickCount at Harry's last tick.
static const DWORD PAUSED_AFTER_MS = 300;  // Harry not ticking this long (not for a load) : the game is paused.
uint32_t g_tickLevel = 0;          // The level's CRC at Harry's last tick (the one shown).

// The level Harry is in, as far as the others are concerned : the game's CRC is
// the new level's as soon as a load is announced, but the old one still runs (and
// Harry in it) a couple of seconds. Saying we were in the new one then showed us
// to its players at our place in the old one (2026-11-16, Twin Outposts -> Turtle
// Monument : Harry running in the middle of the level, nowhere near the loadzone);
// saying we were still in the old one showed the game pulling Harry about in the
// loadzone (rubber-banding). So none : we're hidden until we're in the new one.
// A custom level counts as one of its own (LevelForTheOthers).
uint32_t ShownLevel()
{
	return g_levelLeaving ? 0 : LevelForTheOthers( Gizmod::getCurrentLevelCRC() );
}

PlayerSnapshot g_local;                        // Static storage keeps Matrix4f 16-byte aligned.
bool g_haveLocal = false;

// One per player id the relay hands out (its rooms hold 8). Each other player in
// the room gets their own puppet; with echo (or the loopback), our own id gets one
// too and replays us.

Peer g_peers[MAX_PEERS];
PlayerInfo g_players[MAX_PEERS];

// The peer being ticked or drawn. Between those : the main peer, the one the autotest
// works on (the first player heard from).
static int g_mainId = -1;

Peer* MainPeer()
{
	return &g_peers[g_mainId >= 0 ? g_mainId : 0];
}



// Who is in the room (from their PACKET_INFO), kept across levels. Presence goes by
// those packets (sent even while a player's game is loading or paused), not by
// snapshots.
static const uint32_t INFO_INTERVAL_MS = 1000;
static const uint32_t INFO_TIMEOUT_MS = 15000;
static const uint8_t INFO_PAUSED = 0x01;   // PACKET_INFO's flags.
static const uint8_t PROP_LOCKED = 0x01;   // PACKET_INFO's prop hunt flags.
static const uint8_t PROP_TURNED = 0x02;   // The disguise faces its own way (its placement, last in the packet).
static const float PLACEMENT_YAW_UNITS  = 65536.0F / 6.2831853F;   // The yaw in 16 bits, a full turn.
static const float PLACEMENT_MOVE_UNITS = 2048.0F;                  // The move in 16 bits (signed : under 16 units).
static const uint32_t PAUSE_GRACE_MS = 3000;   // Unpaused, but no snapshot yet : still kept this long.



int CleanName( const char* in, int length, char* out )
{
	int n = 0;
	for ( int i = 0; i < length && n < MAX_NAME; i++ ) {
		char c = in[i];
		if ( c >= 32 && c <= 126 ) out[n++] = c;
	}
	while ( n > 0 && out[n - 1] == ' ' ) n--;
	out[n] = 0;
	return n;
}

const char* LevelName( uint32_t crc )
{
	if ( !crc ) return "loading";
	if ( const char* custom = CustomLevelName( crc ) ) return custom;
	uint32_t id = level_get_by_crc( crc );
	return id == (uint32_t) -1 ? "somewhere" : level_get_name( id );
}



Peer* FindPeerFromBeast( const EIEvilHarryP* beast )
{
	for ( int i = 0; i < MAX_PEERS; i++ )
		if ( g_peers[i].puppet.beast == beast )
			return &g_peers[i];
	return 0;
}

// Hands a puppet (and its locomotion state, all of its Puppet) to another peer.
static void MovePuppet( Peer* from, Peer* to )
{
	to->puppet = from->puppet;
	from->puppet.beast = 0;
}

void InitPeers()
{
	InitializeCriticalSection( &g_netLock );
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		g_peers[i].puppet.limboTicks = -1;
	}
}

static void ResetPeer( Peer* p, int id )   // Forgets them (their puppet is left alone).
{
	p->id = id;
	p->heard = false;
	p->delayMs = 0;
	p->lastHeard = 0;
	p->lastLevel = 0;
	p->keptPaused = false;
	p->pausedSeen = 0;
	p->remote.Reset();
	p->target = 0;
	p->puppet.lastSpawnTry = 0;
	p->puppet.forcedState = -1;
	p->puppet.lastLoggedState = p->puppet.lastRequested = -2;
	p->puppet.tagFrame = 0;
}



int g_delayIndex = DELAY_AUTO;   // Multiplayer.ini : Delay.

// The network side.
Transport* g_transport = 0;
bool g_networked = false;                      // Through a server (not the loopback).
static uint32_t g_sendSequence = 0;
// Snapshots go out at most this often (30 per second : the game runs at 60, the
// receiver blends between them). A little under, so frame timing jitter at 60 fps
// doesn't skip one.
static const uint32_t SEND_INTERVAL_MS = 33 - 8;
static uint32_t g_lastSentTime = 0;
// Recorded this long ago or more : Harry stopped ticking before it could be sent (a
// pause, a level loading). Sent now, it would look to the others as if it had taken
// that long to reach them, and their Auto delay would jump : the next one goes instead.
// (Longer than a slow game's frame, 4 a second : only real stalls drop one.)
static const uint32_t STALE_SNAPSHOT_MS = 250;
static const uint32_t REMOTE_SILENT_MS = 5000; // Then : forget them.
static const uint32_t NET_STALL_MS = 100;      // Not read for this long (every tick, normally) : we stalled.
NetStats g_netStats;

// The local snapshot written last : Harry's item draws (after his tick) add to it.
PlayerSnapshot* LatestSnapshot()
{
	return g_haveLocal ? &g_local : 0;
}

void ResetHistory()
{
	NetLock lock;
	g_haveLocal = false;
	for ( int i = 0; i < MAX_PEERS; i++ ) ResetPeer( &g_peers[i], i );
	g_mainId = -1;
}



// --------------------------------------------------------------------------------
// Joining a room (at the start, and from the menu).
// --------------------------------------------------------------------------------

// Transports left behind : deleted a moment later, once their address lookup is done. Not
// at once : the other thread reads our id or the ping from g_transport without the lock,
// and may just have picked up the old one.
struct RetiredTransport
{
	Transport* transport;
	uint32_t   since;
};
static const uint32_t RETIRED_MS = 1000;
static RetiredTransport g_retired[8];
static int g_retiredCount = 0;
static bool g_echo = false;

static void DeleteRetired( uint32_t now )
{
	for ( int i = 0; i < g_retiredCount; ) {
		if ( now - g_retired[i].since >= RETIRED_MS && g_retired[i].transport->CanDelete() ) {
			delete g_retired[i].transport;
			g_retired[i] = g_retired[--g_retiredCount];
		}
		else i++;
	}
}

static void Retire( Transport* t )
{
	t->Leave();
	if ( g_retiredCount == (int) countof(g_retired) ) return;   // Left as it is. Only a player joining again and again within
	                                                            // a second, or servers that can't be found, gets there.
	g_retired[g_retiredCount].transport = t;
	g_retired[g_retiredCount].since     = NetNowMs();
	g_retiredCount++;
}

void JoinRoom( const char* server, const char* room, const char* name, bool echo )
{
	NetLock lock;

	// The room we were in : the others there see us leave; we forget them (their
	// puppets stay, hidden, for whoever has their place in the next room).
	ResetSharing();
	ResetLevelRoom();
	Transport* left = g_transport;   // Replaced below, never 0 in between : the other thread reads it.
	if ( left ) Retire( left );
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		g_players[i].present = false;
		g_players[i].name[0] = 0;
		PhForgetHits( i );
	}
	g_caughtOut.left = 0;   // (Who caught us is in the old room.)
	ResetHistory();

	g_myNameLen = CleanName( name, (int) strlen(name), g_myName );
	if ( !g_myName[0] ) {
		strcpy_s( g_myName, "Harry" );
		g_myNameLen = 5;
	}
	strncpy_s( g_roomName, room[0] ? room : "default", _TRUNCATE );
	strncpy_s( g_serverName, server, _TRUNCATE );
	g_echo = echo;
	g_lastInfoSent = 0;   // The new room hears about us at once.
	if ( server[0] ) {
		g_networked = true;
		g_transport = CreateUdpTransport( server, g_roomName, g_myName, echo );
		mp_log( "[NET] Server %s, room \"%s\", name \"%s\"%s.\n", server, g_roomName, g_myName, echo ? ", echo" : "" );
	}
	else {
		// Loopback (the puppet replays us), with simulated network conditions
		// from PTLE_MP_NETSIM="latency,jitter,loss" (ms, ms, fraction).
		g_networked = false;
		NetSimulation sim = { 0, 0, 0.0F };
		char simEnv[64] = { 0, };
		if ( GetEnvironmentVariableA( "PTLE_MP_NETSIM", simEnv, sizeof(simEnv) ) ) {
			sscanf_s( simEnv, "%d,%d,%f", &sim.latencyMs, &sim.jitterMs, &sim.loss );
		}
		g_transport = CreateLoopbackTransport( sim );
		mp_log( "[NET] No server : loopback (latency %d ms, jitter %d ms, loss %.0f%%).\n", sim.latencyMs, sim.jitterMs, sim.loss * 100.0F );
	}
}

bool JoinedWithEcho()
{
	return g_echo;
}

// The room the menu asked for. Handed over whole, by its pointer : no lock to wait for.
struct JoinRequest
{
	char server[128];
	char room[64];
	char name[MAX_NAME + 1];
	bool echo;
};
static JoinRequest* volatile g_joinAsked = 0;

static JoinRequest* SwapJoinRequest( JoinRequest* request )
{
	return (JoinRequest*) InterlockedExchangePointer( (void* volatile*) &g_joinAsked, request );
}

void AskToJoin( const char* server, const char* room, const char* name, bool echo )
{
	JoinRequest* request = new JoinRequest;
	strncpy_s( request->server, server, _TRUNCATE );
	strncpy_s( request->room, room, _TRUNCATE );
	strncpy_s( request->name, name, _TRUNCATE );
	request->echo = echo;
	delete SwapJoinRequest( request );
}

static volatile LONG g_joining = 0;   // Taken from g_joinAsked, not joined yet.

bool JoinAsked()
{
	return g_joinAsked || g_joining;
}

static void JoinAskedRoom()
{
	if ( !g_joinAsked ) return;
	InterlockedExchange( &g_joining, 1 );   // Before it's taken : JoinAsked stays true throughout.
	JoinRequest* request = SwapJoinRequest( 0 );
	if ( request ) {
		JoinRoom( request->server, request->room, request->name, request->echo );
		if ( g_networked ) Toast( "Joining room \"%s\"", g_roomName );
		else Toast( "Not online : playing alone" );
		delete request;
	}
	InterlockedExchange( &g_joining, 0 );
}

// Sends the local snapshot once it's complete (the tick after it was recorded :
// item draws come after the tick).
static void SendLocalSnapshot()
{
	NetLock lock;
	if ( !g_haveLocal || !g_transport ) return;
	int me = g_transport->PlayerId();
	if ( me < 0 ) return;   // Not in a room yet.
	if ( NetNowMs() - g_local.time >= STALE_SNAPSHOT_MS ) return;
	if ( g_netStats.sent && g_local.time - g_lastSentTime < SEND_INTERVAL_MS ) return;
	g_lastSentTime = g_local.time;

	uint8_t packet[MAX_PACKET];
	int length = EncodeSnapshot( g_local, (uint8_t) me, ++g_sendSequence, packet, sizeof(packet) );
	if ( !length ) {
		if ( !g_netStats.tooBig++ ) mp_log( "[NET] Snapshot doesn't fit in a packet (%d bones, %d item bones).\n", g_local.bones, g_local.itemBones );
		return;
	}
	g_transport->Send( packet, length );
	g_netStats.sent++;
	g_netStats.sentBytes += length;
	if ( (uint32_t) length > g_netStats.maxBytes ) g_netStats.maxBytes = length;

	TestCheckPacking( g_local );
}

void LogNetStats()
{
	const NetStats& n = g_netStats;
	int shown = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_peers[i].heard ) shown++;
	mp_log( "[NET] Sent %u snapshots (avg %u bytes, max %u, %u too big). Bad %u. Ping %d ms. Max packing error %.4f. Delay %s. %d player(s) :\n",
		n.sent, n.sent ? n.sentBytes / n.sent : 0, n.maxBytes, n.tooBig, n.badPackets,
		g_transport ? g_transport->RoundTripMs() : -1, n.maxPackingError, DELAY_NAMES[g_delayIndex], shown );
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const Peer& p = g_peers[i];
		if ( !p.heard ) continue;
		const RemotePlayer& r = p.remote;
		mp_log( "[NET]   Player %d : received %u, lost %u, late %u, reordered %u. Playback : blended %u, held %u, delay %d ms. Puppet %s.\n",
			p.id, r.received, r.Lost(), r.late, r.reordered, r.blended, r.held, p.delayMs,
			p.puppet.beast ? "shown" : p.target ? "not spawned" : "not here" );
	}
}

// --------------------------------------------------------------------------------
// Packets in.
// --------------------------------------------------------------------------------

// What every packet reader needs to know about this update.
struct Arrival
{
	PacketHeader header;
	const uint8_t* packet;
	int length;
	uint32_t now;
	int me;          // Our player id (-1 : not in a room yet).
	bool echo;       // The server sends our own packets back : they're a player too.
	bool timely;     // Read as it came (see NetUpdate).
};

static bool FromOurselves( const Arrival& a )   // Our own packet, not to be shown.
{
	return a.header.player == a.me && !a.echo;
}

// A player left the room.
static void ReceiveLeave( const Arrival& a )
{
	const int player = a.header.player;
	if ( g_peers[player].heard || g_players[player].present ) {
		mp_log( "[NET] Player %d left.\n", player );
		if ( g_players[player].present ) Toast( "%s left", PlayerName(player) );
		ResetPeer( &g_peers[player], player );   // Their puppet stays hidden (no target).
	}
	ForgetTransfer( player );
	ForgetLevelPlayer( player );
	PhForgetHits( player );
	g_players[player].present = false;
	g_players[player].name[0] = 0;
}

// Hide and seek : a hider says a seeker caught them.
static void ReceiveCaught( const Arrival& a )
{
	if ( FromOurselves(a) ) return;
	if ( a.length < PACKET_HEADER_SIZE + 1 || a.packet[PACKET_HEADER_SIZE] >= MAX_PEERS ) { g_netStats.badPackets++; return; }

	HsReceiveCaught( a.header.player, a.packet[PACKET_HEADER_SIZE], a.header.sequence, a.me );
}

// A sling rock or TNT a player fired (Projectiles.cpp).
static void ReceiveShotPacket( const Arrival& a )
{
	if ( FromOurselves(a) ) return;
	if ( !ReceiveShot( a.header.player, a.header.sequence, a.packet, a.length ) ) g_netStats.badPackets++;
}

// Prop hunt : a hunter says they hit a prop.
static void ReceiveHit( const Arrival& a )
{
	if ( FromOurselves(a) ) return;
	if ( a.length < PACKET_HEADER_SIZE + 1 || a.packet[PACKET_HEADER_SIZE] >= MAX_PEERS ) { g_netStats.badPackets++; return; }

	PhReceiveHit( a.header.player, a.packet[PACKET_HEADER_SIZE], a.header.sequence, a.me );
}

// Who a player is and where (see SendInfo for the layout).
static void ReceiveInfo( const Arrival& a )
{
	if ( FromOurselves(a) ) return;
	if ( a.length < PACKET_HEADER_SIZE + 5 ) { g_netStats.badPackets++; return; }

	const int player = a.header.player;
	PlayerInfo& info = g_players[player];
	MemoryReader r( a.packet, a.length );   // Only what was received : reads past it fail.
	r.seek( PACKET_HEADER_SIZE );

	// Level.
	r.read<uint32_t>( info.level );

	// Player name.
	int nameLength; r.read<uint8_t>(nameLength);
	if ( PACKET_HEADER_SIZE + 5 + nameLength > a.length ) { g_netStats.badPackets++; return; }
	char name[MAX_NAME + 1];
	CleanName( (const char*) r.getDataPtr(), nameLength, name );
	r.seek( nameLength );

	// Outfit & retro colors.
	r.read<uint8_t>( info.outfit );
	if ( info.outfit >= NUM_OUTFITS ) info.outfit = 0;
	r.read( info.colors, sizeof(info.colors) );

	// Version string.
	char version[MAX_VERSION + 1] = "";
	int versionLength = 0; r.read<uint8_t>( versionLength );
	if ( versionLength > MAX_VERSION || (int) r.getPtr() + versionLength > a.length ) { g_netStats.badPackets++; return; }
	CleanName( (const char*) r.getDataPtr(), versionLength, version );
	r.seek( versionLength );

	bool versionNews = !info.present || strcmp( info.version, version ) != 0;
	strcpy_s( info.version, version );

	// Gamemode role.
	r.read<uint8_t>( info.role );
	if ( info.role >= ROLE_NONE ) info.role = ROLE_NONE;

	// Hide & seek hide duration.
	info.hideMs = 0;
	if ( info.role == ROLE_HIDER || info.role == ROLE_SEEKER ) {
		r.read<uint32_t>( info.hideMs );
	}

	// Flags (paused, ...).
	uint8_t flags = 0; r.read<uint8_t>( flags );
	info.paused = (flags & INFO_PAUSED);

	// Game mode. Note : versions before prop hunt don't send it, and only had hide and seek.
	uint8_t mode = info.role != ROLE_NONE ? MODE_HIDE_AND_SEEK : MODE_OFF;
	r.read<uint8_t>( mode );
	info.mode = mode < NUM_MODES ? mode : MODE_OFF;   // A mode from a newer version : not one we play.

	// Prop hunt : the disguise and the lock.
	info.disguise = NO_DISGUISE; r.read<uint8_t>( info.disguise );
	uint8_t prop = 0; r.read<uint8_t>( prop );
	info.locked = (prop & PROP_LOCKED) != 0;

	// A custom skin. Old senders and unknown formats clear it.
	info.hasCharacter = false;
	info.sharing = false;
	info.characterPath = 0;
	if ( r.getPtr() + 4 + CHARACTER_ID_SIZE <= a.length && !memcmp(r.getDataPtr(), "SKN1", 4) ) {
		r.seek( 4 );
		info.hasCharacter = true;
		r.read( info.characterId, CHARACTER_ID_SIZE );
		info.characterPath = FindCharacter( info.characterId );
		uint8_t share = 0; r.read<uint8_t>( share );
		info.sharing = share == 1;
	}

	// Prop hunt : where the disguise is, from its player (none sent : on them).
	info.placement = PropPlacement();
	if ( r.getPtr() + 12 <= a.length && !memcmp(r.getDataPtr(), "PLC1", 4) ) {
		r.seek( 4 );
		int yaw = 0, x = 0, y = 0, z = 0;
		r.read<uint16_t>( yaw );
		r.read<int16_t>( x );
		r.read<int16_t>( y );
		r.read<int16_t>( z );
		info.placement.turned = (prop & PROP_TURNED) != 0;
		info.placement.yaw    = yaw / PLACEMENT_YAW_UNITS;
		info.placement.x      = fmaxf( -NUDGE_MAX, fminf( NUDGE_MAX, x / PLACEMENT_MOVE_UNITS ) );
		info.placement.y      = fmaxf( -NUDGE_MAX, fminf( NUDGE_MAX, y / PLACEMENT_MOVE_UNITS ) );
		info.placement.z      = fmaxf( -RISE_MAX, fminf( RISE_MAX, z / PLACEMENT_MOVE_UNITS ) );
	}

	// What a shared skin is called there. Note : any bytes can come, and only a clean name is kept.
	char skinName[MAX_SKIN_NAME + 1] = "";
	if ( r.getPtr() + 5 <= a.length && !memcmp(r.getDataPtr(), "NAM1", 4) ) {
		r.seek( 4 );
		int skinLength = 0;
		r.read<uint8_t>( skinLength );
		if ( (int) r.getPtr() + skinLength <= a.length ) CleanSkinName( (const char*) r.getDataPtr(), skinLength, skinName );
	}
	strcpy_s( info.skinName, info.sharing ? skinName : "" );

	info.lastInfo = a.now;

	// Update presence.
	if ( !info.present || strcmp(info.name, name) != 0 ) {
		mp_log( "[NET] Player %d is \"%s\", in %s.\n", player, name, LevelName(info.level) );
		if ( !info.present && player != a.me ) Toast( "%s joined", name );
		strcpy_s( info.name, name );
		info.present = true;
	}
	if ( versionNews ) {
		mp_log( "[NET] Player %d has version %s.\n", player, version[0] ? version : "(older, none sent)" );
		if ( player != a.me && strcmp(version, MP_VERSION) != 0 )
			Toast( "%s has %s%s (you : %s)", name, version[0] ? "version " : "an older version", version, MP_VERSION );
	}
}

// A player's pose this tick : into their playback (RemotePlayer).
static void ReceiveSnapshot( const Arrival& a )
{
	static PlayerSnapshot incoming;   // Static : big, and 16-byte aligned.
	if ( FromOurselves(a) ) return;
	if ( !DecodeSnapshot(a.packet, a.length, &incoming) ) { g_netStats.badPackets++; return; }

	const int player = a.header.player;
	Peer* peer = &g_peers[player];
	if ( !peer->heard ) {
		peer->heard = true;
		mp_log( "[NET] Showing player %d.\n", player );
		if ( g_mainId < 0 ) {
			// A puppet spawned before anyone was heard from (the autotest) is
			// peer 0's : it now shows this player.
			Peer* first = &g_peers[0];
			if ( player != 0 && first->puppet.beast && !first->heard && !peer->puppet.beast && !PeerInLimbo(peer) ) MovePuppet( first, peer );
			g_mainId = player;
		}
	}
	peer->remote.Add( incoming, a.header.sequence, a.now, a.timely );
	peer->lastHeard = a.now;
	peer->lastLevel = incoming.level;
	if ( peer->keptPaused ) {
		peer->keptPaused = false;
		mp_log( "[NET] Player %d goes on.\n", player );
	}
}

// Everything that arrived since the last update.
static void ReceivePackets( uint32_t now, bool timely, int me )
{
	uint8_t packet[MAX_PACKET];
	int length;
	Arrival a;
	a.packet = packet;
	a.now    = now;
	a.me     = me;
	a.echo   = g_transport->Echoes();
	a.timely = timely;
	while ( (length = g_transport->Receive(packet, sizeof(packet))) > 0 ) {
		a.length = length;
		if ( !DecodeHeader(packet, length, &a.header) ) { g_netStats.badPackets++; continue; }
		if ( a.header.player >= MAX_PEERS ) { g_netStats.badPackets++; continue; }
		switch ( a.header.type )
		{
		case PACKET_SKIN:
			ReceiveSkin( a.me, a.header.player, a.header.sequence, packet + PACKET_HEADER_SIZE, length - PACKET_HEADER_SIZE, now );
			break;
		case PACKET_LEAVE:    ReceiveLeave( a );    break;
		case PACKET_CAUGHT:   ReceiveCaught( a );   break;
		case PACKET_HIT:      ReceiveHit( a );      break;
		case PACKET_INFO:     ReceiveInfo( a );     break;
		case PACKET_SNAPSHOT: ReceiveSnapshot( a ); break;
		case PACKET_SHOT:     ReceiveShotPacket( a ); break;
		case PACKET_LEVEL:
			ReceiveLevelPacket( a.me, a.header.player, packet + PACKET_HEADER_SIZE, length - PACKET_HEADER_SIZE, now );
			break;
		}
	}
}


// --------------------------------------------------------------------------------
// Packets out (snapshots : SendLocalSnapshot).
// --------------------------------------------------------------------------------

// We were caught (hide and seek) : said a few times, in case one is lost.
static void SendCaught( int me, uint32_t now )
{
	if ( me < 0 || g_caughtOut.left <= 0 || now - g_caughtOut.lastSent < CAUGHT_RESEND_MS ) return;
	g_caughtOut.left--;
	g_caughtOut.lastSent = now;
	uint8_t caught[PACKET_HEADER_SIZE + 1];
	EncodeHeader( PACKET_CAUGHT, (uint8_t) me, g_caughtOut.number, caught );
	caught[PACKET_HEADER_SIZE] = (uint8_t) g_caughtOut.seeker;
	g_transport->Send( caught, sizeof(caught) );
}

// We hit a prop (prop hunt) : said a few times, in case one is lost.
static void SendHits( int me, uint32_t now )
{
	if ( me < 0 ) return;
	for ( int prop = 0; prop < MAX_PEERS; prop++ ) {
		PhHitOut& out = g_hitOut[prop];
		if ( out.left <= 0 || now - out.lastSent < HIT_RESEND_MS ) continue;
		out.left--;
		out.lastSent = now;
		uint8_t hit[PACKET_HEADER_SIZE + 1];
		EncodeHeader( PACKET_HIT, (uint8_t) me, out.number, hit );
		hit[PACKET_HEADER_SIZE] = (uint8_t) prop;
		g_transport->Send( hit, sizeof(hit) );
	}
}

static bool g_infoSoon = false;

void SendInfoSoon()
{
	g_infoSoon = true;
}

// Who we are and where, once a second. In order : level, name, outfit, retro colors,
// version, role (and hide time with one), flags, game mode, disguise, prop flags, custom
// skin (with one), the disguise's placement (if it's turned or moved), the skin's name (while
// it's shared). Note : new fields go last, so older versions still read the ones they know. The
// last three start with a tag : a version that doesn't know one skips it.
static void SendInfo( int me, uint32_t now, uint32_t level )
{
	if ( me < 0 || (now - g_lastInfoSent < INFO_INTERVAL_MS && !g_infoSoon) ) return;
	g_lastInfoSent = now;
	g_infoSoon = false;
	uint8_t info[PACKET_HEADER_SIZE + 5 + MAX_NAME + 1 + sizeof(g_myColors) + 1 + MAX_VERSION + 9 + 4 + CHARACTER_ID_SIZE + 1 + 4 + 8 + 4 + 1 + MAX_SKIN_NAME];
	MemoryWriter w(info, sizeof(info));

	const uint32_t where = g_haveLocal ? level : 0;

	EncodeHeader( PACKET_INFO, (uint8_t) me, 0, info ); w.seek(PACKET_HEADER_SIZE);
	w.write<uint32_t>( where );
	w.write<uint8_t>( g_myNameLen );
	w.write( g_myName, g_myNameLen );
	w.write<uint8_t>( g_myWornOutfit );
	w.write( g_myColors, sizeof(g_myColors) );

	const int v = (int) strlen( g_myVersion );
	w.write<uint8_t>( v );
	w.write( g_myVersion, v );

	LoadHideTime();

	w.write<uint8_t>( PlayingRoles() ? g_hsMyRole : ROLE_NONE );   // ROLE_NONE : no hide time follows.
	if ( PlayingRoles() ) {
		w.write<uint32_t>( g_hsMyHideMs );
	}

	const bool paused = g_haveLocal && where && !g_levelLeaving && GetTickCount() - g_harryTickAt > PAUSED_AFTER_MS;
	w.write<uint8_t>( paused ? INFO_PAUSED : 0 );
	w.write<uint8_t>( g_gameMode );
	w.write<uint8_t>( (uint8_t) g_phDisguise );
	const PropPlacement& placement = PhMyPlacement();
	w.write<uint8_t>( (g_phLocked ? PROP_LOCKED : 0) | (placement.turned ? PROP_TURNED : 0) );

	const uint8_t* character = CharacterId();
	if ( character ) {
		w.write( "SKN1", 4 );
		w.write( character, CHARACTER_ID_SIZE );
		uint8_t share = SharingCharacter() ? 1 : 0;
		w.write( &share, 1 );
	}
	if ( placement.turned || placement.x != 0.0F || placement.y != 0.0F || placement.z != 0.0F ) {
		w.write( "PLC1", 4 );
		w.write<uint16_t>( (uint16_t) (int) (placement.yaw * PLACEMENT_YAW_UNITS) );
		w.write<int16_t>( (int16_t) (placement.x * PLACEMENT_MOVE_UNITS) );
		w.write<int16_t>( (int16_t) (placement.y * PLACEMENT_MOVE_UNITS) );
		w.write<int16_t>( (int16_t) (placement.z * PLACEMENT_MOVE_UNITS) );
	}
	if ( character && SharingCharacter() ) {
		const char* name = CharacterName();
		const int n = (int) strnlen( name, MAX_SKIN_NAME );
		w.write( "NAM1", 4 );
		w.write<uint8_t>( n );
		w.write( name, n );
	}

	g_transport->Send( info, w.getPtr() );
}


// --------------------------------------------------------------------------------
// Each tick.
// --------------------------------------------------------------------------------

// Players we've had no PACKET_INFO from for a while : gone from the room.
static void ForgetLostPlayers( uint32_t now )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		PlayerInfo& info = g_players[i];
		if ( info.present && now - info.lastInfo > INFO_TIMEOUT_MS ) {
			mp_log( "[NET] No news from player %d (\"%s\") for %u s : they're gone.\n", i, info.name, INFO_TIMEOUT_MS / 1000 );
			Toast( "%s left (connection lost)", info.name );
			info.present = false;
			info.name[0] = 0;
			ForgetLevelPlayer( i );
			PhForgetHits( i );
		}
	}
}

// Picks what each puppet shows this tick (Peer::target), and forgets players whose
// snapshots stopped (unless they're paused).
static void UpdatePlayback( uint32_t now, uint32_t level )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		Peer* peer = &g_peers[i];

		// Silent but paused, here : kept, still (their last snapshot), not forgotten.
		const PlayerInfo& pi = g_players[i];
		const bool silent = peer->heard && now - peer->lastHeard > REMOTE_SILENT_MS;
		bool paused = pi.present && pi.paused && pi.level && pi.level == peer->lastLevel;
		if ( paused ) peer->pausedSeen = now;
		else if ( peer->keptPaused && now - peer->pausedSeen < PAUSE_GRACE_MS ) paused = true;

		if ( silent && paused && !peer->keptPaused ) {
			peer->keptPaused = true;
			mp_log( "[NET] Player %d is paused : kept where they are.\n", i );
		}
		if ( silent && !paused ) {
			mp_log( "[NET] Nothing from player %d for %u s : forgetting them.\n", i, REMOTE_SILENT_MS / 1000 );
			ResetPeer( peer, i );
		}
		const int autoMs = peer->remote.AutoDelayMs( now );   // Followed even when not chosen : ready when it is.
		peer->delayMs = g_delayIndex == DELAY_AUTO ? autoMs : DELAY_CHOICES[g_delayIndex];
		peer->target = peer->remote.Update( now, peer->delayMs );
		if ( peer->target && (!level || peer->target->level != level) ) peer->target = 0;   // Another level : not shown.
	}
}

// Takes in what arrived and picks what the puppet shows this tick.
void NetUpdate()
{
	NetLock lock;
	JoinAskedRoom();
	uint32_t now = NetNowMs();
	DeleteRetired( now );
	if ( !g_transport ) return;
	// A while since we last read (a level loading, the game paused) : what's waiting
	// piled up, so it doesn't count as having come late (the Auto playback delay).
	const bool timely = !g_lastNetUpdate || now - g_lastNetUpdate <= NET_STALL_MS;
	g_lastNetUpdate = now;
	if ( !timely ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) g_peers[i].remote.Stalled();
	}
	g_transport->Update();
	const int me = g_transport->PlayerId();   // (Before reading : a welcome read now counts from the next update.)
	ReceivePackets( now, timely, me );

	const uint32_t level = ShownLevel();
	ForgetLostPlayers( now );
	UpdateTransfers( me, now );
	UpdateLevelRoom( me, now );
	SendCaught( me, now );
	SendHits( me, now );
	SendShots( me, now );
	SendInfo( me, now, level );
	UpdatePlayback( now, level );

	static uint32_t lastStats = now;
	if ( now - lastStats >= 10000 ) {
		lastStats = now;
		LogNetStats();
	}
}

static const uint32_t HARRY_STALLED_MS = 250;   // No update for this long : Harry isn't ticking.

void NetUpdateFromDrawing()
{
	if ( !TryEnterCriticalSection( &g_netLock ) ) return;   // The game's thread is in there : next frame.
	DoSkinAction();
	// (Compared while holding the lock : the game's thread can't move g_lastNetUpdate past
	// the time just read, which looked like a very long stall.)
	if ( NetNowMs() - g_lastNetUpdate > HARRY_STALLED_MS ) NetUpdate();
	LeaveCriticalSection( &g_netLock );
}



void PushLocalSnapshot( EIHarry* harry )
{
	KeepUndrawnItem( harry );
	SendLocalSnapshot();   // The previous one, complete now.

	int worn = 0;
	for ( int i = 1; i < NUM_OUTFITS; i++ ) {
		if ( harry->m_modelCRC == OUTFITS[i].model ) {
			worn = i;
			break;
		}
	}
	if ( worn != g_myWornOutfit || !g_haveLocal ) mp_log( "[MP] Harry wears the %s outfit (model 0x%.8X; chosen : %s).\n", OUTFITS[worn].name, harry->m_modelCRC, g_myOutfit < 0 ? "Default" : OUTFITS[g_myOutfit].name );
	g_myWornOutfit = worn;
	ApplyMyOutfit();

	PlayerSnapshot& s = g_local;
	s.time          = NetNowMs();
	s.level         = ShownLevel();
	s.transform     = harry->m_transformMatrix;
	s.position      = harry->m_position;
	s.rotationEuler = harry->m_rotationEuler;
	s.onGround      = harry->m_onGround;
	static float groundZ = 0.0F;
	if ( s.onGround ) groundZ = s.position.z;
	s.lift = s.onGround ? 0.0F : max( 0.0F, s.position.z - groundZ );

	int layer = -1;
	s.clipCRC = GetPlayingClip( harry, &layer, &s.clipWeight );
	static uint32_t lastPlayed = 0;   // Only the hold-pose layer is up : keep the clip before it.
	if ( s.clipCRC ) lastPlayed = s.clipCRC; else s.clipCRC = lastPlayed;
	static uint32_t lastClip = 0;
	if ( s.clipCRC != lastClip ) {
		mp_log( "[MP] Harry plays clip 0x%.8X (layer %d, weight %.2f, %s).\n",
			s.clipCRC, layer, s.clipWeight, harry->m_onGround ? "ground" : "air" );
		lastClip = s.clipCRC;
	}

	s.heldItem = GetHeldItem( harry );
	s.drawnSlot = -1;   // Set if Harry draws an item this frame (NoteHarryItemDraw).
	s.itemBones = 0;

	// Harry is posed by now (his pose stamp is this frame's).
	s.bones = 0;
	Matrix4f inverse;
	if ( MatInverseAffine(harry->m_transformMatrix, &inverse) ) {
		int nbones = 0;
		Matrix4f* pose = GetPose( &harry->m_animController, &nbones );
		if ( pose && nbones > 0 && nbones <= MAX_CHAR_BONES ) {
			MatsMul( pose, nbones, inverse, s.pose );
			s.bones = nbones;
		}
		MatMul( harry->m_matRHandHold, inverse, &s.handR );
		MatMul( harry->m_matLHand, inverse, &s.handL );
	}
	static int lastItem = -1;
	if ( s.heldItem != lastItem ) {
		mp_log( "[MP] Harry holds item %d.\n", s.heldItem );
		lastItem = s.heldItem;
	}

	g_haveLocal = true;
}

const PlayerSnapshot* GetPuppetTarget( const Peer* peer )
{
	if ( !peer->target && IsViewerPeer(peer) && g_haveLocal ) return &g_local;
	return peer->target;
}
