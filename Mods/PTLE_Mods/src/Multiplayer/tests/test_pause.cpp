// Pausing (PTLE_MP_PAUSETEST=1, 2; two games) : one pauses mid-run, the other watches its puppet.
// Its ping check needs a server far away : RELAY_ARGS="--pong-delay 60" bash suite.sh (a local
// relay answers within the same network update, so a pong never waits there).

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


static int s_pauseFailures = 0;   // The pausing game's.

void StepPause( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 1220: {   // Pausing, two games : 1 runs and pauses mid-run (8 s), 2 watches the other's puppet.
		DWORD t = now - phaseStart;
		g_puppetOffset.x = 0.0F;   // Puppets where the players are, as in play.
		if ( g_pauseTest == 1 ) {
			if ( step == 0 && t >= 15000 ) { mp_log( "[AT] Pause : running.\n" ); InterlockedExchange( &g_holdMs, 1500 ); InterlockedExchange( &g_holdKey, 'W' ); step = 1; }
			else if ( step == 1 && t >= 16300 ) {
				mp_log( "[AT] Pause : pausing mid-run (Harry at %.2f, %.2f).\n", harry->m_position.x, harry->m_position.y );
				InterlockedExchange( &g_tapLaterAt, (LONG) (GetTickCount() + 8000) );
				InterlockedExchange( &g_tapLaterKey, VK_ESCAPE );
				InterlockedExchange( &g_tapKey, VK_ESCAPE );
				step = 2;
			}
			else if ( step == 2 && t >= 17500 ) {
				// Paused, the network is read every 250 ms : a pong waits in the socket, and
				// mustn't count as a slow connection (the player list's bars).
				int ping = g_transport ? g_transport->RoundTripMs() : -1;
				mp_log( "[AT] Pause : going on (Harry at %.2f, %.2f). Ping after the pause : %d ms : %s\n", harry->m_position.x, harry->m_position.y,
					ping, ping >= 0 && ping < 100 ? "ok" : "WRONG" );
				if ( ping < 0 || ping >= 100 ) s_pauseFailures++;
				step = 3;
			}
			else if ( step == 3 && t >= 40000 ) InterlockedExchange( &g_autotestDone, s_pauseFailures ? 2 : 1 );
		}
		else {
			// Every tick : what we have of the other (their snapshot's time and place) and where their puppet is.
			static int failures = 0, backs = 0;
			static uint32_t lastT = 0, pausedT = 0;
			static DWORD lastChange = 0, pausedAt = 0, resumedAt = 0;
			struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Pause : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
			const PlayerSnapshot* tg = GetPuppetTarget( MainPeer() );
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			if ( tg ) {
				if ( lastT && (int32_t) (tg->time - lastT) < 0 ) backs++;   // Played back in time : the replay loop.
				if ( tg->time != lastT ) lastChange = now;
				lastT = tg->time;
			}
			if ( step == 0 && t >= 10000 && tg && now - lastChange >= 1000 ) {
				pausedAt = now; pausedT = lastT;
				mp_log( "[AT] Pause : the other stopped (paused).\n" );
				RequestSnapshot( "pause_1_stopped" );
				step = 1;
			}
			else if ( step == 1 && now - pausedAt >= 5500 ) {
				Local::Check( "5.5 s into their pause, their puppet is still shown, still", tg && b && lastT == pausedT && MainPeer()->keptPaused );
				RequestSnapshot( "pause_2_kept" );
				step = 2;
			}
			else if ( step == 2 && tg && (int32_t) (lastT - pausedT) > 0 ) { resumedAt = now; mp_log( "[AT] Pause : the other goes on.\n" ); step = 3; }
			else if ( step == 3 && now - resumedAt >= 1500 ) {
				Local::Check( "they go on from there", tg && b && now - lastChange < 500 );
				// Their snapshot from just before the pause isn't sent after it (it would look
				// 8 s late) : their playback delay stays short.
				mp_log( "[AT] Pause : their playback delay after the pause : %d ms.\n", MainPeer()->delayMs );
				Local::Check( "their delay didn't jump after the pause", MainPeer()->delayMs < 300 );
				RequestSnapshot( "pause_3_after" );
				step = 4;
			}
			else if ( step == 4 || t >= 50000 ) {
				Local::Check( "the test got through (pause seen, then the end of it)", step == 4 );
				Local::Check( "no replay : their playback never went back in time", backs == 0 );
				mp_log( "[AT] Pause : %d time(s) back.\n", backs );
				InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
				step = 5;
			}
			if ( t >= 10000 && step < 4 && (step != 1 || now - pausedAt < 300 || now - pausedAt > 5300) ) {
				mp_log( "[AT] Watch %5u ms : target %s t %u (%.2f, %.2f, %.2f) clip 0x%.8X | puppet %s (%.2f, %.2f) | held %u blended %u, poses %d\n",
					t, tg ? "yes" : "no", tg ? tg->time : 0, tg ? tg->position.x : 0.0F, tg ? tg->position.y : 0.0F, tg ? tg->position.z : 0.0F, tg ? tg->clipCRC : 0,
					b ? "yes" : "no", b ? b->EIBeast::m_position.x : 0.0F, b ? b->EIBeast::m_position.y : 0.0F,
					MainPeer()->remote.held, MainPeer()->remote.blended, g_puppetPoseCopies );
			}
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
