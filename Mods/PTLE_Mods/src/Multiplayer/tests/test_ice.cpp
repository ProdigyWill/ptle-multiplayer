// Ice (PTLE_MP_ICETEST=1, 2, 3) : the puppet thrown from water, and in cold water, mustn't freeze.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

static bool g_puppetCubeSeen = false;   // ICETEST=2 : the puppet's ice cube was in the level, or frozen, at a step.

void StepIce( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 800: {   // Ice : the puppet is put in "thrown from water" (what swimming did), then back to idle.
		DWORD t = now - phaseStart;
		EIEvilHarryP* b = MainPeer()->puppet.beast;
		if ( !b ) { InterlockedExchange( &g_autotestDone, 2 ); break; }
		if ( g_iceTest >= 2 ) {   // 2 : Harry walks into the cold water beside the puppet; 3 : the puppet stands out in it.
			if ( step == 0 ) {
				if ( t < 2000 ) break;
				RequestSnapshot( "ice_0_before" );
				if ( g_iceTest == 3 ) {   // The puppet out in the pool ahead (the camera looks down its -Z); Harry stays on the shore.
					const Matrix4f& cam = g_cameraWorld;
					float fx = -cam.data[2][0], fy = -cam.data[2][1];
					float l = sqrtf( fx * fx + fy * fy );
					if ( l > 0.01F ) { g_puppetOffset.x = fx / l * 14.0F; g_puppetOffset.y = fy / l * 14.0F; }
				}
				else { InterlockedExchange( &g_holdMs, 5000 ); InterlockedExchange( &g_holdKey, 'W' ); }   // Harry walks into the water and freezes.
				step = 1; phaseStart = now;
			}
			else if ( step >= 1 && step <= 8 ) {
				if ( t < 1200 ) break;
				char name[32];
				sprintf_s( name, "ice_%d_walk", step );
				RequestSnapshot( name );
				uint8_t* pc = (uint8_t*) b->m_playerIceCube;
				uint8_t* hc = (uint8_t*) Gizmod::getHarry()->m_playerIceCube;
				if ( pc && (*(uint32_t*) (pc + 0xC) || pc[0x2F5]) ) g_puppetCubeSeen = true;   // In the level, or frozen.
				mp_log( "[AT] Ice %d : puppet at (%.1f, %.1f, %.1f) in state %d, freezes stopped %ld; puppet's cube 0x%.8X (world 0x%.8X, frozen %d, parent 0x%.8X), Harry's 0x%.8X (world 0x%.8X, frozen %d, parent 0x%.8X), clip 0x%.8X.\n", step,
					b->EIBeast::m_position.x, b->EIBeast::m_position.y, b->EIBeast::m_position.z, b->m_stateIndexCurrent, g_puppetFreezesStopped,
					(uint32_t) pc, pc ? *(uint32_t*) (pc + 0xC) : 0, pc ? pc[0x2F5] : -1, pc ? *(uint32_t*) (pc + 0x1B4) : 0,
					(uint32_t) hc, hc ? *(uint32_t*) (hc + 0xC) : 0, hc ? hc[0x2F5] : -1, hc ? *(uint32_t*) (hc + 0x1B4) : 0,
					MainPeer()->target ? MainPeer()->target->clipCRC : 0 );
				step++; phaseStart = now;
			}
			else {
				// The puppet's ice cube must never have been in the level, nor frozen. Harry's
				// freeze sometimes puts the puppet in "thrown from water" too (the pool alone
				// doesn't), and sometimes not (seen about half the time, nothing else changed) :
				// so whether a freeze was stopped is only logged. ICETEST=1 forces that state and
				// checks it's stopped every time.
				bool ok = g_allowPuppetFreeze || g_iceTest == 3 || !g_puppetCubeSeen;
				mp_log( "[AT] Ice : the puppet kept out of the ice (the game tried to freeze it %ld times) : %s\n", g_puppetFreezesStopped, ok ? "ok" : "WRONG" );
				InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			}
			break;
		}
		if ( step == 0 ) {
			if ( t < 2000 ) break;
			RequestSnapshot( "ice_0_before" );
			g_autoLocomotion = false;
			MainPeer()->puppet.forcedState = FindStateIndex( b, "thrown from water" );
			mp_log( "[AT] Ice : forcing state %d (\"thrown from water\").\n", MainPeer()->puppet.forcedState );
			step = 1; phaseStart = now;
		}
		else if ( step == 1 ) {
			if ( t < 1500 ) break;
			bool ok = g_allowPuppetFreeze || g_puppetFreezesStopped > 0;
			mp_log( "[AT] Ice : puppet in state %d, freezes stopped %ld : %s\n", b->m_stateIndexCurrent, g_puppetFreezesStopped, ok ? "ok" : "WRONG" );
			RequestSnapshot( "ice_1_forced" );
			g_autoLocomotion = true;
			step = 2; phaseStart = now;
			if ( !ok ) InterlockedExchange( &g_autotestDone, 2 );
		}
		else if ( step == 2 ) {
			if ( t < 2500 ) break;
			mp_log( "[AT] Ice : back in state %d.\n", b->m_stateIndexCurrent );
			RequestSnapshot( "ice_2_after" );
			step = 3; phaseStart = now;
		}
		else if ( t > 1000 ) InterlockedExchange( &g_autotestDone, 1 );
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
