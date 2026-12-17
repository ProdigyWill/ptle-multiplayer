// Death (PTLE_MP_DEATHTEST=1) : Harry dies beside his puppet and comes back; the puppet must survive it.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepDeath( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 400: {   // Death : Harry dies beside his puppet, comes back; the puppet must survive it (or be replaced).
		static DWORD lastLog = 0;
		if ( (step == 0 && now - phaseStart >= 3000) || (step == 1 && now - phaseStart >= 16000) ) {
			mp_log( "[AT] Death : killing Harry.\n" );
			harry->m_healthValue = 0;
			step++;
		}
		if ( now - lastLog >= 250 ) {
			lastLog = now;
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			mp_log( "[AT] Death %5u ms : Harry 0x%.8X health %d world 0x%.8X level 0x%.8X | puppet 0x%.8X pickaxes 0x%.8X 0x%.8X\n",
				now - phaseStart, harry, harry->m_healthValue, harry->m_world, Gizmod::getCurrentLevelCRC(),
				b, b ? (uint32_t) b->m_pickaxeModel0 : 0, b ? (uint32_t) b->m_pickaxeModel1 : 0 );
		}
		if ( now - phaseStart >= 30000 ) {
			RequestSnapshot( "death_after" );
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			bool ok = b && b->m_pickaxeModel0 && b->m_pickaxeModel1 && g_puppetsSpawned == 1;
			mp_log( "[AT] Death : %s (puppet 0x%.8X, %d spawned in all).\n", ok ? "survived, puppet kept" : "FAIL", b, g_puppetsSpawned );
			InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
