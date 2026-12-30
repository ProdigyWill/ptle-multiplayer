// Joining another room (PTLE_MP_ROOMTEST, two games) : 2 leaves for another room, where
// it's alone, tries a full one until there's a place, then comes back under another name; 1
// stays, and sees it go and come back.

#include "tests/autotest.h"

#include "gamemodes/PropHunt/Hits.h"

#ifdef PTLE_MP_EMBEDTESTS

static const char RENAMED[] = "renamed-b";

// A room full of players that are only connections.
static const char PACKED[] = "packed";
static Transport* g_packed[MAX_PEERS];
static Transport* g_packedLeft[MAX_PEERS];

static bool PackRoom()   // Each tick. True : they're all in.
{
	bool in = true;
	for ( Transport*& t : g_packed ) {
		if ( !t ) t = CreateUdpTransport( g_serverName, PACKED, "packed", false );
		uint8_t packet[MAX_PACKET];
		t->Update();
		while ( t->Receive( packet, sizeof(packet) ) > 0 ) { }
		in &= t->PlayerId() >= 0;
	}
	return in;
}

static void KeepPacked()
{
	uint8_t packet[MAX_PACKET];
	for ( Transport* t : g_packed ) {
		if ( !t ) continue;
		t->Update();
		while ( t->Receive( packet, sizeof(packet) ) > 0 ) { }
	}
}

static void LeavePacked( int slot )
{
	if ( !g_packed[slot] ) return;
	g_packed[slot]->Leave();
	g_packedLeft[slot] = g_packed[slot];   // (Not closed yet : the relay still says who left.)
	g_packed[slot]     = 0;
}

// The others in the room.
static int Others()
{
	const int me = g_transport ? g_transport->PlayerId() : -1;
	int n = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_players[i].present && i != me ) n++;
	return n;
}

static bool SomeoneNamed( const char* name )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_players[i].present && strcmp( g_players[i].name, name ) == 0 ) return true;
	return false;
}

// Hits still being said, to every place in the room but ours.
static void QueueHits()
{
	const int me = g_transport ? g_transport->PlayerId() : -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		if ( i == me ) continue;
		g_hitOut[i].number   = 1;
		g_hitOut[i].left     = HIT_SENDS;
		g_hitOut[i].lastSent = NetNowMs();
	}
}

static int HitsQueued()
{
	int n = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_hitOut[i].left > 0 ) n++;
	return n;
}

void StepRooms( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	static int failures = 0;
	static char room[64] = "";
	struct Local {
		static void Check( const char* what, bool ok ) { mp_log( "[AT] Rooms : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; }
		static void Next( int& step, DWORD& phaseStart, DWORD now ) { step++; phaseStart = now; }
	};
	const DWORD t = now - phaseStart;

	if ( step == 0 ) {   // Both : the other one is here.
		if ( !room[0] ) strcpy_s( room, g_roomName );
		if ( Others() == 1 ) { Local::Check( "the other game is in the room", true ); Local::Next( step, phaseStart, now ); }
		else if ( t > 40000 ) { Local::Check( "the other game is in the room", false ); step = 99; }
		return;
	}
	if ( g_roomTest == 1 ) {   // Stays : sees 2 leave, then come back renamed.
		if ( step == 1 ) {
			static int theirs = -1;
			for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_players[i].present && i != (g_transport ? g_transport->PlayerId() : -1) ) theirs = i;
			if ( Others() == 0 ) {
				Local::Check( "2 left for another room", true );
				Local::Check( "a hit on 2 isn't said to whoever comes next", theirs >= 0 && g_hitOut[theirs].left == 0 && HitsQueued() > 0 );
				Local::Next( step, phaseStart, now );
			}
			else if ( t > 40000 ) { Local::Check( "2 left for another room", false ); step = 99; }
			else QueueHits();
		}
		else if ( step == 2 ) {
			if ( SomeoneNamed( RENAMED ) ) { Local::Check( "2 is back, under its new name", true ); step = 99; phaseStart = now; }
			else if ( t > 40000 ) { Local::Check( "2 is back, under its new name", false ); step = 99; phaseStart = now; }
		}
	}
	else {   // 2 : another room, alone; then back, renamed.
		if ( step == 1 && t >= 15000 ) {   // (Together a while first : the pair's check counts the snapshots received.)
			mp_log( "[AT] Rooms : joining another room.\n" );
			QueueHits();
			const bool queued = HitsQueued() > 0;
			JoinRoom( g_serverName, "elsewhere", g_myName, false );
			Local::Check( "hits aren't taken to another room", queued && HitsQueued() == 0 );
			Local::Next( step, phaseStart, now );
		}
		else if ( step == 2 && t >= 8000 ) {
			const int me = g_transport ? g_transport->PlayerId() : -1;
			Local::Check( "in the other room, alone", me >= 0 && Others() == 0 && strcmp( g_roomName, "elsewhere" ) == 0 );
			Local::Next( step, phaseStart, now );
		}
		else if ( step == 3 ) {   // A full room.
			if ( PackRoom() ) {
				JoinRoom( g_serverName, PACKED, g_myName, false );
				Local::Next( step, phaseStart, now );
			}
			else if ( t > 10000 ) { Local::Check( "a room can be filled", false ); step = 99; phaseStart = now; }
		}
		else if ( step == 4 ) {
			KeepPacked();
			if ( t < 2000 ) return;
			uint32_t color;
			int ping;
			const char* status = RoomStatus( &color, &ping );
			mp_log( "[AT] Rooms : in a full room, the menu says \"%s\".\n", status );
			Local::Check( "a full room : it says so", g_transport->PlayerId() < 0 && g_transport->Refusal() == REJECT_ROOM_FULL && strstr( status, "full" ) );
			LeavePacked( 3 );
			Local::Next( step, phaseStart, now );
		}
		else if ( step == 5 ) {
			KeepPacked();
			const bool in = g_transport->PlayerId() == 3;
			if ( !in && t < 8000 ) return;
			Local::Check( "someone left : we're in, by ourselves", in && !g_transport->Refusal() );
			for ( int i = 0; i < MAX_PEERS; i++ ) LeavePacked( i );
			mp_log( "[AT] Rooms : back to \"%s\", renamed.\n", room );
			JoinRoom( g_serverName, room, RENAMED, false );
			Local::Next( step, phaseStart, now );
		}
		else if ( step == 6 ) {
			if ( Others() == 1 ) {
				Local::Check( "back in the room with the other game", strcmp( g_roomName, room ) == 0 && strcmp( g_myName, RENAMED ) == 0 );
				step = 99; phaseStart = now;
			}
			else if ( t > 40000 ) { Local::Check( "back in the room with the other game", false ); step = 99; phaseStart = now; }
		}
	}
	// Together again a while (the pair's check counts snapshots between its 10 s stats lines),
	// and the other game may still be checking.
	if ( step != 99 || now - phaseStart < 25000 ) return;
	for ( Transport*& t : g_packedLeft ) {   // (In the room : their address lookups are over.)
		delete t;
		t = 0;
	}
	InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
}

#endif // PTLE_MP_EMBEDTESTS
