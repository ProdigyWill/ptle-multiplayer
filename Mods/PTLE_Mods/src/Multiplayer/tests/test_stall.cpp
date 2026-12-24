// The game's thread stalling (PTLE_MP_STALLTEST=1; one game) : as in a level load or a
// pause, the drawing thread takes over the network after 250 ms, and the game's thread comes
// back while it's still in there. Only one of them may be using it at any moment.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

static const int   STALLS     = 40;
static const DWORD STALL_MS   = 300;   // More than the 250 ms after which the drawing thread takes over.
static const DWORD BETWEEN_MS = 300;   // Playing normally between two.
static const DWORD SLOW_MS    = 40;    // What the drawing thread's updates are made to last : the game's
                                       // thread comes back during most of them, not once in a while.
static const int   JOIN_EVERY = 8;     // Stalls between two joins (as from the menu).

static volatile LONG g_gameThread = 0;      // Watching, when set.
static DWORD         g_slowDrawing = 0, g_slowGame = 0;
static volatile LONG g_netUser    = 0;      // The thread using the network...
static int           g_netDepth   = 0;      // ...and how many times over (only that thread touches it).
static volatile DWORD g_enterAt   = 0;      // When Enter was last pressed in the menu (GetTickCount).
static const DWORD AFTER_ENTER_MS = 200;    // What it asks for is done by then.
volatile LONG g_netClashes     = 0;
volatile LONG g_netDrawingUses = 0;

void WatchNetwork( DWORD slowDrawing, DWORD slowGame )
{
	g_slowDrawing = slowDrawing;
	g_slowGame    = slowGame;
	InterlockedExchange( &g_gameThread, (LONG) GetCurrentThreadId() );
}

void NoteMenuEnter()
{
	g_enterAt = GetTickCount();
}

void TestEnterNetwork()
{
	if ( !g_gameThread ) return;

	const LONG me   = (LONG) GetCurrentThreadId();
	const LONG user = InterlockedCompareExchange( &g_netUser, me, 0 );
	if ( user && user != me ) {
		InterlockedIncrement( &g_netClashes );
		return;
	}
	if ( g_netDepth++ > 0 ) return;
	if ( me != g_gameThread ) {
		InterlockedIncrement( &g_netDrawingUses );
		if ( g_slowDrawing ) Sleep( g_slowDrawing );
	}
	else if ( g_slowGame && GetTickCount() - g_enterAt < AFTER_ENTER_MS ) Sleep( g_slowGame );
}

void TestLeaveNetwork()
{
	if ( g_netUser != (LONG) GetCurrentThreadId() ) return;   // (Nobody, or the one it clashed with.)
	if ( --g_netDepth == 0 ) InterlockedExchange( &g_netUser, 0 );
}

void StepStall( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	static int failures = 0, stalls = 0, joins = 0;
	static uint32_t sentBefore = 0;
	static char asked[32] = "";
	struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Stall : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
	const DWORD t = now - phaseStart;

	switch ( step )
	{
	case 0:
		WatchNetwork( SLOW_MS, 0 );
		sentBefore = g_netStats.sent;
		step = 1;
		break;
	case 1:   // Stall, play a moment, again. (Outside the network code, as a load is.)
		if ( t < BETWEEN_MS ) break;
		if ( stalls == STALLS ) { step = 2; phaseStart = now; break; }
		if ( stalls % JOIN_EVERY == JOIN_EVERY - 1 ) {
			sprintf_s( asked, "stall %d", ++joins );
			AskToJoin( "", asked, g_myName, false );
		}
		stalls++;
		Sleep( STALL_MS );
		phaseStart = GetTickCount();
		break;
	case 2:   // A second of play, to see it all still works.
		if ( t < 1000 ) break;
		mp_log( "[AT] Stall : %d stalls, %d joins, the drawing thread used the network %d time(s), %d clash(es), %u snapshots sent.\n",
			stalls, joins, g_netDrawingUses, g_netClashes, g_netStats.sent - sentBefore );
		Local::Check( "the drawing thread took over during the stalls", g_netDrawingUses >= STALLS / 2 );
		Local::Check( "never two threads in the network at once", g_netClashes == 0 );
		Local::Check( "the last room asked for was joined", strcmp( g_roomName, asked ) == 0 && !JoinAsked() );
		Local::Check( "the puppet still follows its player", GetPuppetTarget( MainPeer() ) != 0 );
		InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		step = 3;
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
