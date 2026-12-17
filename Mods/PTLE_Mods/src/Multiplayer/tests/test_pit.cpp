// Pitfall (PTLE_MP_PITTEST=1 to 5) : Harry, or the puppet, eaten by a pitfall; the puppet must come back.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepPit( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;

	switch ( g_phase )
	{
	case 1000: {   // Pitfall : Harry walks into the pit and is eaten; he comes back, the puppet must follow him back.
		if ( g_pitTest >= 4 ) {   // Two games : 4 walks into the pit, 5 stays at the start and watches the other's puppet.
			static DWORD lastLog = 0;
			static int drawsAt = 0, ticksAt = 0;
			DWORD t = now - phaseStart;
			if ( g_pitTest == 4 && step == 0 && t >= 15000 ) {
				mp_log( "[AT] Pit : walking into the pit.\n" );
				InterlockedExchange( &g_holdMs, 6000 ); InterlockedExchange( &g_holdKey, 'W' );
				step = 1;
			}
			if ( now - lastLog >= 500 ) {
				lastLog = now;
				const Vector3f& h = harry->m_position;
				EIEvilHarryP* b = MainPeer()->puppet.beast;
				const PlayerSnapshot* tg = GetPuppetTarget( MainPeer() );
				mp_log( "[AT] Pit %5u ms : Harry (%.1f, %.1f, %.1f) health %d | other's puppet 0x%.8X at (%.1f, %.1f, %.1f), their place %s (%.1f, %.1f, %.1f), ticked %d (last %u ms ago), drawn %d\n",
					t, h.x, h.y, h.z, harry->m_healthValue, b, b ? b->EIBeast::m_position.x : 0.0F, b ? b->EIBeast::m_position.y : 0.0F, b ? b->EIBeast::m_position.z : 0.0F,
					tg ? "known" : "unknown", tg ? tg->position.x : 0.0F, tg ? tg->position.y : 0.0F, tg ? tg->position.z : 0.0F,
					MainPeer()->puppet.ticks, GetTickCount() - MainPeer()->puppet.lastTick, g_puppetPoseCopies );
			}
			if ( g_pitTest == 5 && ( t == 0 || (t >= 20000 && t < 20100) || (t >= 24000 && t < 24100) || (t >= 32000 && t < 32100) ) && !snapped ) { }
			if ( g_pitTest == 5 && step == 0 && t >= 21000 ) { RequestSnapshot( "pit_w1_eating" ); step = 1; }
			if ( g_pitTest == 5 && step == 1 && t >= 26000 ) { RequestSnapshot( "pit_w2_eaten" ); step = 2; }
			if ( step == 2 && t >= 40000 ) { RequestSnapshot( "pit_w3_back" ); drawsAt = g_puppetPoseCopies; ticksAt = MainPeer()->puppet.ticks; step = 3; }
			if ( g_pitTest == 4 && step == 1 && t >= 40000 ) step = 3;
			if ( step == 3 && t >= (g_pitTest == 4 ? 55000u : 45000u) ) {   // (The eater stays a while : the watcher checks while it's still here.)
				EIEvilHarryP* b = MainPeer()->puppet.beast;
				const PlayerSnapshot* tg = GetPuppetTarget( MainPeer() );
				float d = 999.0F;
				if ( b && tg ) { float dx = b->EIBeast::m_position.x - tg->position.x, dy = b->EIBeast::m_position.y - tg->position.y, dz = b->EIBeast::m_position.z - tg->position.z; d = sqrtf( dx * dx + dy * dy + dz * dz ); }
				int draws = g_puppetPoseCopies - drawsAt, ticks = MainPeer()->puppet.ticks - ticksAt;
				bool ok = g_pitTest == 4 || (b && d < 6.0F && draws > 30 && ticks > 30);
				mp_log( "[AT] Pit : %s (the other's puppet 0x%.8X %.1f from their place, drawn %d and ticked %d times in 5 s, %d spawned in all).\n",
					ok ? "the other is shown" : "FAIL", b, d, draws, ticks, g_puppetsSpawned );
				if ( g_pitTest == 5 ) RequestSnapshot( "pit_w4_after" );
				InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			}
			break;
		}
		static DWORD lastLog = 0;
		static int drawsAt = 0;
		DWORD t = now - phaseStart;
		if ( step == 0 && t >= 2000 ) {
			RequestSnapshot( "pit_0_before" );
			mp_log( "[AT] Pit : walking forward.\n" );
			InterlockedExchange( &g_holdMs, g_pitTest == 3 ? 1500 : g_pitTest == 2 ? 3800 : 6000 ); InterlockedExchange( &g_holdKey, 'W' );
			step = 1;
		}
		if ( g_pitTest == 3 && step >= 1 && t >= 6000 && t < 12000 ) {
			// Another player eaten by the pit, as we receive it : down into it (it opened
			// on their screen, not here), from the ground to 60 below in 2 s, and held.
			float depth = t < 8000 ? (t - 6000) / 2000.0F * 60.0F : 60.0F;
			const Vector3f& h = harry->m_position;
			g_puppetOffset.x = -0.1F - h.x; g_puppetOffset.y = 633.6F - h.y; g_puppetOffset.z = -8.9F - depth - h.z;
		}
		if ( g_pitTest == 3 ) {
			g_testStallPuppet = t >= 8000 && t < 16000;   // Caught by the pit (here, as if).
			if ( g_testStallPuppet && !g_testStalled ) g_testStalled = MainPeer()->puppet.beast;
			if ( !MainPeer()->puppet.beast && !PeerInLimbo(MainPeer()) && t >= 8000 ) {
				mp_log( "[AT] Pit : the caught puppet was dropped : spawning another.\n" );
				SpawnPuppet( MainPeer() );
			}
		}
		if ( g_pitTest == 3 && t >= 12000 && (g_puppetOffset.y != 0.0F || g_puppetOffset.z != 0.0F) ) {
			mp_log( "[AT] Pit : the eaten player is back (puppet jumps to Harry).\n" );
			g_puppetOffset.x = g_puppetOffset.y = g_puppetOffset.z = 0.0F;
		}
		if ( g_pitTest == 2 && step >= 1 && t >= 12000 && g_puppetOffset.y != 0.0F ) {
			mp_log( "[AT] Pit : the puppet's player is back (puppet jumps to Harry).\n" );
			g_puppetOffset.y = 0.0F;
		}
		if ( step == 1 && t >= (g_pitTest == 3 ? 9000u : 5000u) ) { RequestSnapshot( "pit_1_eaten" ); step = 2; }
		if ( step == 2 && t >= 20000 ) { RequestSnapshot( "pit_2_back" ); drawsAt = g_puppetPoseCopies; step = 3; }
		if ( now - lastLog >= 250 && t < 30000 ) {
			lastLog = now;
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			const Vector3f& h = harry->m_position;
			mp_log( "[AT] Pit %5u ms : Harry (%.1f, %.1f, %.1f) health %d | puppet 0x%.8X limbo 0x%.8X at (%.1f, %.1f, %.1f) state %d, target %s, drawn %d\n",
				t, h.x, h.y, h.z, harry->m_healthValue, b, PeerInLimbo(MainPeer()),
				b ? b->EIBeast::m_position.x : 0.0F, b ? b->EIBeast::m_position.y : 0.0F, b ? b->EIBeast::m_position.z : 0.0F,
				b ? b->m_stateIndexCurrent : -1, GetPuppetTarget( MainPeer() ) ? "yes" : "no", g_puppetPoseCopies );
		}
		if ( step == 3 && t >= 25000 ) {
			RequestSnapshot( "pit_3_after" );
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			float dx = 0, dy = 0, dz = 0;
			if ( b ) { dx = b->EIBeast::m_position.x - harry->m_position.x; dy = b->EIBeast::m_position.y - harry->m_position.y; dz = b->EIBeast::m_position.z - harry->m_position.z; }
			float d = sqrtf( dx * dx + dy * dy + dz * dz );
			int draws = g_puppetPoseCopies - drawsAt;
			bool ok = b && d < 6.0F && draws > 30 && (g_pitTest != 3 || g_puppetsSpawned == 2);
			mp_log( "[AT] Pit : %s (puppet 0x%.8X %.1f from Harry, drawn %d times in 5 s, %d spawned in all).\n", ok ? "puppet back with Harry" : "FAIL", b, d, draws, g_puppetsSpawned );
			InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
