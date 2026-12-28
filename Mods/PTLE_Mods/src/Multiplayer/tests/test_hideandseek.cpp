// Hide and seek (PTLE_MP_HSTEST=1 for one game, 2 to 7 for two) : roles, hide time, catches, safe arrivals.
// The one-game test also checks prop hunt's role swap.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepHideAndSeek( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 1200: {   // Hide and seek, one game : a hider's time goes on, a seeker's stops; the room hears it; the file keeps it.
		static int failures = 0;
		static uint32_t startMs = 0, stopMs = 0;
		DWORD t = now - phaseStart;
		struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] HS : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
		int me = g_transport ? g_transport->PlayerId() : -1;
		if ( step == 0 && t >= 2000 ) {
			g_testHideReport = true;
			g_gameMode = MODE_HIDE_AND_SEEK;
			Local::Check( "everyone starts as a seeker", g_hsMyRole == ROLE_SEEKER );
			startMs = g_hsMyHideMs;
			HsSetRole( ROLE_HIDER );
			step = 1;
		}
		else if ( step == 1 && t >= 7000 ) {
			uint32_t gained = g_hsMyHideMs - startMs;
			mp_log( "[AT] HS : 5 s as a hider : %u ms more.\n", gained );
			Local::Check( "a hider's time goes on", gained >= 4000 && gained <= 6000 );
			bool heard = me >= 0 && g_players[me].present && g_players[me].role == ROLE_HIDER && g_hsMyHideMs - g_players[me].hideMs < 2500;
			mp_log( "[AT] HS : the room hears : role %d, %u ms (me %d).\n", me >= 0 ? g_players[me].role : -1, me >= 0 ? g_players[me].hideMs : 0, me );
			Local::Check( "the room hears our role and time", heard );
			RequestSnapshot( "hs_1_hider" );
			HsSetRole( ROLE_SEEKER );
			stopMs = g_hsMyHideMs;
			step = 2;
		}
		else if ( step == 2 && t >= 10000 ) {
			Local::Check( "a seeker's time stops (and stays)", g_hsMyHideMs == stopMs && stopMs > startMs );
			char path[MAX_PATH];
			HideTimePath( path );
			FILE* f = 0;
			unsigned long saved = 0;
			if ( fopen_s( &f, path, "r" ) == 0 && f ) { fscanf_s( f, "%lu", &saved ); fclose( f ); }
			Local::Check( "the file keeps it", saved == g_hsMyHideMs );
			RequestSnapshot( "hs_2_seeker" );
			step = 3;
		}
		// The shortcuts (we're a seeker now). Items on the hotbar first, so the arrows have
		// something to bring out : Right alone does, Shift + Right swaps and doesn't.
		static int itemBefore = -1;
		if ( step == 3 && t >= 11000 ) {
			for ( int slot = 0; slot < 4; slot++ ) InventoryItem::setItemInHotbar( slot, slot == 3 ? InventoryItem::TORCH : InventoryItem::PICKAXES );
			itemBefore = GetHeldItem( harry );
			InterlockedExchange( &g_testArrowFrames, 0 );
			SendKey( VK_RIGHT, true ); step = 4;
		}
		else if ( step == 4 && t >= 11300 ) { SendKey( VK_RIGHT, false ); step = 5; }
		else if ( step == 5 && t >= 13000 ) {
			int item = GetHeldItem( harry );
			mp_log( "[AT] HS : Right arrow alone : held item %d -> %d, the game got it in %d polls.\n", itemBefore, item, g_testArrowFrames );
			Local::Check( "the Right arrow alone reaches the game", g_testArrowFrames > 0 );
			itemBefore = item;
			InterlockedExchange( &g_testArrowFrames, 0 );
			SendKey( VK_LSHIFT, true ); step = 6;
		}
		else if ( step == 6 && t >= 13300 ) { SendKey( VK_DOWN, true ); step = 7; }
		else if ( step == 7 && t >= 13600 ) { SendKey( VK_DOWN, false ); step = 8; }
		else if ( step == 8 && t >= 13900 ) { SendKey( VK_LSHIFT, false ); step = 9; }
		else if ( step == 9 && t >= 15500 ) {
			int item = GetHeldItem( harry );
			Local::Check( "Left Shift + Down : a hider", g_hsMyRole == ROLE_HIDER );
			mp_log( "[AT] HS : with Shift, the game got the Down arrow in %d polls.\n", g_testArrowFrames );
			Local::Check( "and the arrow didn't reach the game (no item)", g_testArrowFrames == 0 && item == itemBefore );
			RequestSnapshot( "hs_7_shortcut_hud" );
			// The controller : L1 held, the d-pad's down.
			memset( g_testPad, 0, sizeof(g_testPad) );
			for ( int i = 0; i < 4; i++ ) *(DWORD*) (g_testPad + PAD_HAT + 4 * i) = 0xFFFFFFFF;
			g_testPadOn = true;
			InterlockedExchange( &g_testHatFrames, 0 );
			step = 10;
		}
		else if ( step == 10 && t >= 16000 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0x80; step = 11; }
		else if ( step == 11 && t >= 16300 ) { *(DWORD*) (g_testPad + PAD_HAT) = 18000; step = 12; }
		else if ( step == 12 && t >= 16600 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF; step = 13; }
		else if ( step == 13 && t >= 16900 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0; step = 14; }
		else if ( step == 14 && t >= 18500 ) {
			int item = GetHeldItem( harry );
			Local::Check( "L1 + d-pad down : a seeker again", g_hsMyRole == ROLE_SEEKER );
			mp_log( "[AT] HS : with L1, the game got the d-pad in %d polls.\n", g_testHatFrames );
			Local::Check( "and the d-pad didn't reach the game (no item)", g_testHatFrames == 0 && item == itemBefore );
			InterlockedExchange( &g_testHatFrames, 0 );
			*(DWORD*) (g_testPad + PAD_HAT) = 9000;   // The d-pad alone : it does reach the game.
			step = 15;
		}
		else if ( step == 15 && t >= 18800 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF; step = 16; }
		else if ( step == 16 && t >= 20500 ) {
			mp_log( "[AT] HS : d-pad right alone : the game got it in %d polls (held item %d -> %d).\n", g_testHatFrames, itemBefore, GetHeldItem( harry ) );
			Local::Check( "the d-pad alone reaches the game", g_testHatFrames > 0 );
			// Prop hunt : L1 held, the d-pad's down.
			g_gameMode = MODE_PROP_HUNT;
			Local::Check( "prop hunt : still a hunter (a seeker)", g_hsMyRole == ROLE_SEEKER );
			itemBefore = GetHeldItem( harry );
			InterlockedExchange( &g_testHatFrames, 0 );
			step = 17;
		}
		else if ( step == 17 && t >= 21000 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0x80; step = 18; }
		else if ( step == 18 && t >= 21300 ) { *(DWORD*) (g_testPad + PAD_HAT) = 18000; step = 19; }
		else if ( step == 19 && t >= 21600 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF; step = 20; }
		else if ( step == 20 && t >= 21900 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0; step = 21; }
		else if ( step == 21 && t >= 23500 ) {
			int item = GetHeldItem( harry );
			Local::Check( "prop hunt : L1 + d-pad down : a prop", g_hsMyRole == ROLE_HIDER );
			Local::Check( "and the d-pad didn't reach the game (no item)", g_testHatFrames == 0 && item == itemBefore );
			bool heard = me >= 0 && g_players[me].present && g_players[me].mode == MODE_PROP_HUNT && g_players[me].role == ROLE_HIDER;
			Local::Check( "the room hears prop hunt and our role", heard );
			RequestSnapshot( "hs_8_prop_hunt" );
			g_testPad[PAD_BUTTONS + g_swapButton] = 0x80;   // L1 held as the controller goes : the arrows are the keyboard's again.
			step = 27;
		}
		else if ( step == 27 && t >= 23800 ) { g_testPadOn = false; step = 28; }
		else if ( step == 28 && t >= 24300 ) { InterlockedExchange( &g_testArrowFrames, 0 ); SendKey( VK_RIGHT, true ); step = 29; }
		else if ( step == 29 && t >= 24600 ) {
			SendKey( VK_RIGHT, false );
			Local::Check( "the controller gone with L1 held : the arrows reach the game", g_testArrowFrames > 0 );
			step = 30;
		}
		else if ( step == 30 && t >= 25000 ) { SendKey( VK_LSHIFT, true ); step = 22; }
		// The keyboard : Left Shift + Down.
		else if ( step == 22 && t >= 25300 ) { SendKey( VK_DOWN, true ); step = 23; }
		else if ( step == 23 && t >= 25600 ) { SendKey( VK_DOWN, false ); step = 24; }
		else if ( step == 24 && t >= 25900 ) { SendKey( VK_LSHIFT, false ); step = 25; }
		else if ( step == 25 && t >= 27500 ) {
			Local::Check( "prop hunt : Left Shift + Down : a hunter again", g_hsMyRole == ROLE_SEEKER );
			g_gameMode = MODE_OFF;
			step = 26;
		}
		else if ( step == 26 && t >= 28500 ) {
			Local::Check( "game mode off : the timer and the HUD stop", !PlayingRoles() );
			InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		}
		break;
	}

	case 1210: {   // Hide and seek, two games : 2 runs off and hides; 3 (a seeker) makes the same run later, into 2 : caught.
		static int failures = 0;
		static uint32_t hiddenAt = 0, caughtMs = 0;
		static DWORD lastLog = 0, caughtAt = 0, heardAt = 0;
		static int startHealth = 0;
		DWORD t = now - phaseStart;
		// The last step : finished a little after it's reached (the other game may still be checking).
		struct Finish { static void After( DWORD now, int failures ) {
			static DWORD at = 0;
			if ( !at ) at = now;
			else if ( now - at >= 3000 ) InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		} };
		g_puppetOffset.x = 0.0F;   // Puppets where the players are, as in play (not beside them).
		g_gameMode = g_hsTest == 4 ? MODE_PROP_HUNT : MODE_HIDE_AND_SEEK;   // 4 : the "seeker" plays prop hunt (a hunter), not this.
		bool expectCatch = g_hsTest == 2;
		struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] HS : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
		int me = g_transport ? g_transport->PlayerId() : -1;
		if ( now - lastLog >= 500 ) {
			lastLog = now;
			mp_log( "[AT] HS %5u ms : %s, %u ms hidden, health %d, nearest seeker %.1f\n", t, g_hsMyRole == ROLE_HIDER ? "hider" : "seeker", g_hsMyHideMs, harry->m_healthValue, g_testNearestSeeker );
		}
		// Safe on arrival : 6 hides, then dies and comes back where the level starts, onto 7 (a
		// seeker standing there).
		if ( g_hsTest == 6 ) {
			static DWORD diedAt = 0, arrivedAt = 0;
			static float minNear = -1.0F;
			if ( step == 0 && t >= 12000 ) { mp_log( "[AT] HS : running off.\n" ); InterlockedExchange( &g_holdMs, 2500 ); InterlockedExchange( &g_holdKey, 'W' ); step = 1; }
			else if ( step == 1 && t >= 17000 ) { HsSetRole( ROLE_HIDER ); step = 2; }
			else if ( step == 2 && t >= 20000 ) {
				Local::Check( "hiding, away from the seeker", g_hsMyRole == ROLE_HIDER && g_testNearestSeeker > CATCH_DISTANCE );
				mp_log( "[AT] HS : dying, to come back onto the seeker.\n" );
				diedAt = now;
				harry->m_healthValue = 0;
				step = 3;
			}
			else if ( step == 3 && harry->m_healthValue > 0 && (int32_t) (HsArrivedAt() - diedAt) > 0 ) {
				arrivedAt = HsArrivedAt();
				mp_log( "[AT] HS : back, %u ms after dying.\n", arrivedAt - diedAt );
				step = 4;
			}
			else if ( step == 3 && t >= 50000 ) { Local::Check( "arrived again", false ); step = 6; }
			else if ( step == 4 ) {
				if ( g_testNearestSeeker >= 0.0F && (minNear < 0.0F || g_testNearestSeeker < minNear) ) minNear = g_testNearestSeeker;
				if ( g_hsMyRole != ROLE_HIDER ) { Local::Check( "not caught right after arriving", false ); step = 6; }
				else if ( now - arrivedAt >= SAFE_ARRIVAL_MS - 300 ) {
					mp_log( "[AT] HS : nearest the seeker came while safe : %.2f\n", minNear );
					Local::Check( "the seeker was close while we were safe", minNear >= 0.0F && minNear < CATCH_DISTANCE );
					Local::Check( "not caught right after arriving", true );
					RequestSnapshot( "hs_7_safe" );
					step = 5;
				}
			}
			else if ( step == 5 && g_hsMyRole == ROLE_SEEKER ) {
				mp_log( "[AT] HS : caught %u ms after arriving.\n", now - arrivedAt );
				Local::Check( "caught once the safe time is up", now - arrivedAt >= SAFE_ARRIVAL_MS );
				step = 6;
			}
			else if ( step == 5 && now - arrivedAt >= 15000 ) { Local::Check( "caught once the safe time is up", false ); step = 6; }
			else if ( step == 6 ) Finish::After( now, failures );
		}
		else if ( g_hsTest == 7 ) {   // The seeker for 6 : stays where the level starts.
			if ( step == 0 && (g_testCaughtBy >= 0 || t >= 60000) ) {
				Local::Check( "we hear that we caught them", g_testCaughtBy == me && g_testCaughtHider >= 0 && g_testCaughtHider != me );
				step = 1;
			}
			else if ( step == 1 ) Finish::After( now, failures );
		}
		else if ( g_hsTest == 2 || g_hsTest == 5 ) {
			if ( step == 0 && t >= 12000 ) { mp_log( "[AT] HS : running off.\n" ); InterlockedExchange( &g_holdMs, 2500 ); InterlockedExchange( &g_holdKey, 'W' ); step = 1; }
			else if ( step == 1 && t >= 17000 ) {
				startHealth = harry->m_healthValue;
				HsSetRole( ROLE_HIDER );
				hiddenAt = g_hsMyHideMs;
				step = 2;
			}
			else if ( step == 2 && t >= 22000 ) {
				if ( expectCatch ) Local::Check( "a seeker far off doesn't catch", g_hsMyRole == ROLE_HIDER && g_testNearestSeeker > CATCH_DISTANCE );
				else Local::Check( "someone not playing isn't a seeker", g_hsMyRole == ROLE_HIDER && g_testNearestSeeker < 0.0F );
				int other = -1;
				for ( int i = 0; i < MAX_PEERS; i++ ) if ( i != me && g_players[i].present ) other = i;
				if ( expectCatch ) Local::Check( "we see the seeker's name tag", other >= 0 && !HiddenFromMe( other ) );
				Local::Check( "the hide time goes on", g_hsMyHideMs - hiddenAt >= 4000 );
				RequestSnapshot( "hs_3_hiding" );
				step = 3;   // Waiting for the seeker.
			}
			else if ( step == 3 && !expectCatch && t >= 45000 ) { Local::Check( "not caught by someone not playing", g_hsMyRole == ROLE_HIDER ); step = 5; }
			else if ( step == 3 && g_hsMyRole == ROLE_SEEKER && !caughtAt ) {
				if ( !expectCatch ) { Local::Check( "not caught by someone not playing", false ); step = 5; break; }
				caughtAt = now; caughtMs = g_hsMyHideMs;
				Local::Check( "touching the seeker catches us, Harry dies", harry->m_healthValue <= 0 );
				RequestSnapshot( "hs_4_caught" );
				step = 4;
			}
			else if ( step == 3 && t >= 45000 ) { Local::Check( "caught once the seeker came", false ); step = 5; }
			else if ( step == 4 && now - caughtAt >= 10000 ) {   // (Back in about 4 s.)
				Local::Check( "back after dying, health full again", harry->m_healthValue > 0 && harry->m_healthValue >= startHealth );
				Local::Check( "a caught hider's time stops", g_hsMyHideMs == caughtMs );
				RequestSnapshot( "hs_5_back" );
				step = 5;
			}
			else if ( step == 5 ) Finish::After( now, failures );
		}
		else {   // 3 : the seeker. Both games start on the same spot, facing the same way : the same run ends where 2 is.
			if ( step == 0 && t >= 30000 ) {
				int other = -1;
				for ( int i = 0; i < MAX_PEERS; i++ ) if ( i != me && g_players[i].present ) other = i;
				Local::Check( "the hider's name and whereabouts are hidden from us", other >= 0 && HiddenFromMe( other ) );
				RequestSnapshot( "hs_6_seeker_view" );
				mp_log( "[AT] HS : seeking (the hider's run).\n" ); InterlockedExchange( &g_holdMs, 2500 ); InterlockedExchange( &g_holdKey, 'W' ); step = 1;
			}
			else if ( step == 1 && g_testCaughtBy >= 0 && !heardAt ) heardAt = now;
			// 3 : a second after the catch is heard (60 s at most); 4 : the run is long over (no catch to hear).
			else if ( step == 1 && (g_hsTest == 4 ? t >= 45000 : (heardAt && now - heardAt >= 1000) || t >= 60000) ) {
				if ( g_hsTest == 4 ) Local::Check( "not playing : no catch", g_testCaughtBy < 0 );
				else {
					Local::Check( "we hear that we caught them", g_testCaughtBy == me && g_testCaughtHider >= 0 && g_testCaughtHider != me );
					Local::Check( "the caught one is a seeker now", g_testCaughtHider >= 0 && g_players[g_testCaughtHider].role == ROLE_SEEKER );
					Local::Check( "their name shows again", g_testCaughtHider >= 0 && !HiddenFromMe( g_testCaughtHider ) );
				}
				step = 2;
			}
			else if ( step == 2 ) Finish::After( now, failures );
		}
		break;
	}
	}
}


// The nearest seeker (while we hide) and, each second, the hide time and where the
// others' puppets are.
void TestHsTick( EIHarry* harry )
{
	if ( !g_autotest ) return;

	const int me = g_transport ? g_transport->PlayerId() : -1;
	g_testNearestSeeker = -1.0F;
	if ( PlayingHs() && g_hsMyRole == ROLE_HIDER && me >= 0 && harry->m_healthValue > 0 ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			const PlayerInfo& info = g_players[i];
			const Peer& p = g_peers[i];
			if ( i == me || !info.present || info.mode != MODE_HIDE_AND_SEEK || info.role != ROLE_SEEKER || !p.puppet.beast || PeerInLimbo(&p) || !p.target ) continue;

			const Vector3f& s = p.puppet.beast->EIBeast::m_position;
			const float dx = s.x - harry->m_position.x, dy = s.y - harry->m_position.y, dz = s.z - harry->m_position.z;
			const float d = sqrtf( dx * dx + dy * dy + dz * dz );
			if ( g_testNearestSeeker < 0.0F || d < g_testNearestSeeker )
				g_testNearestSeeker = d;
		}
	}

	static uint32_t lastReport = 0;
	const uint32_t now = GetTickCount();
	if ( !g_testHideReport || now - lastReport < 1000 ) return;

	lastReport = now;
	mp_log( "[AT] HS : %s, hide time %u ms.\n", g_hsMyRole == ROLE_HIDER ? "hider" : "seeker", g_hsMyHideMs );
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const Peer& p = g_peers[i];
		if ( i == me || !p.puppet.beast || PeerInLimbo(&p) ) continue;

		const Vector3f& s = p.puppet.beast->EIBeast::m_position;
		mp_log( "[AT] HS : player %d's puppet is (%.2f, %.2f, %.2f) from Harry.\n", i, s.x - harry->m_position.x, s.y - harry->m_position.y, s.z - harry->m_position.z );
	}
}

void TestHsHeardCatch( int hider, int seeker )
{
	g_testCaughtBy = seeker;
	g_testCaughtHider = hider;
}

#endif // PTLE_MP_EMBEDTESTS
