// Distance (PTLE_MP_DISTTEST=1, 2, 3) : how far away the puppet is still drawn.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepDistance( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;

	switch ( g_phase )
	{
	case 500: {   // Distance : the puppet stands further and further ahead of the camera.
		if ( g_distTest >= 2 ) {   // Two games : 2 runs away from the start, 3 stays and watches the other's puppet.
			static DWORD lastLog = 0; static int posesAt = 0; static float maxDepthDrawn = 0.0F, minAlphaDrawn = 9.0F;
			DWORD t = now - phaseStart;
			if ( g_distTest == 2 && step == 0 && t >= 12000 ) { mp_log( "[AT] Distance : running away.\n" ); InterlockedExchange( &g_holdMs, 14000 ); InterlockedExchange( &g_holdKey, 'W' ); step = 1; }
			EIEvilHarryP* b = MainPeer()->puppet.beast;
			if ( g_distTest == 3 && b && now - lastLog >= 250 ) {
				lastLog = now;
				const Matrix4f& cam = g_cameraWorld;
				float dx = b->EIBeast::m_position.x - cam.data[3][0], dy = b->EIBeast::m_position.y - cam.data[3][1], dz = b->EIBeast::m_position.z - cam.data[3][2];
				float d = sqrtf( dx * dx + dy * dy + dz * dz );
				int renders = g_puppetPoseCopies - posesAt; posesAt = g_puppetPoseCopies;
				float a = b->m_opacityFinal;
				if ( renders > 0 && t > 12000 ) { if ( d > maxDepthDrawn ) maxDepthDrawn = d; if ( a < minAlphaDrawn ) minAlphaDrawn = a; }
				mp_log( "[AT] Distance %5u ms : the other's puppet %.1f from the camera, rendered %d, game fade %.2f, +1C %.2f +20 %.2f +24 %.2f +28 %.2f, tag depth %.1f\n",
					t, d, renders, g_lastPuppetFade, a, b->m_opacity2, b->m_opacity3, b->m_alphaUser, MainPeer()->puppet.tagDepth );
			}
			if ( g_distTest == 3 && ((step == 0 && t >= 15000) || (step == 1 && t >= 20000) || (step == 2 && t >= 25000)) ) {
				char name[32]; sprintf_s( name, "distw_%d", step ); RequestSnapshot( name ); step++;
			}
			if ( t >= (g_distTest == 2 ? 45000u : 35000u) ) {
				bool ok = g_distTest == 2 || (maxDepthDrawn > 150.0F && minAlphaDrawn > 0.9F);
				if ( g_distTest == 3 ) mp_log( "[AT] Distance : the other was rendered up to %.1f from the camera, alpha at least %.2f : %s\n", maxDepthDrawn, minAlphaDrawn, ok ? "ok" : "WRONG" );
				InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			}
			break;
		}
		static const float DISTANCES[] = { 20.0F, 60.0F, 100.0F, 140.0F, 180.0F, 220.0F, 260.0F, 300.0F, 400.0F, 800.0F, 1500.0F, 3000.0F };
		static const int NUM = sizeof(DISTANCES) / sizeof(DISTANCES[0]);
		static int posesAtStart = 0, passesAtStart = 0;
		DWORD t = now - phaseStart;
		if ( step >= NUM ) { InterlockedExchange( &g_autotestDone, 1 ); break; }
		if ( t < 100 ) {
			const Matrix4f& cam = g_cameraWorld;   // It looks down its -Z.
			float fx = -cam.data[2][0], fy = -cam.data[2][1];
			float l = sqrtf( fx * fx + fy * fy );
			if ( l > 0.01F ) { g_puppetOffset.x = fx / l * DISTANCES[step]; g_puppetOffset.y = fy / l * DISTANCES[step]; }
			snapped = false;
		}
		else if ( t >= 2000 && t < 2100 ) { posesAtStart = g_puppetPoseCopies; passesAtStart = g_tagPasses[1]; }
		else if ( t >= 3000 && !snapped ) {
			char name[32];
			sprintf_s( name, "dist_%03d", (int) DISTANCES[step] );
			RequestSnapshot( name );
			mp_log( "[AT] Distance %.0f ahead of Harry : render called %d times in 1 s (%d to the screen), tag depth %.1f, tag %s; ticked %d times, last %u ms ago; the game's fade %.2f (%ld calls, kept 1 : %ld time(s)).\n", DISTANCES[step],
				g_puppetPoseCopies - posesAtStart, g_tagPasses[1] - passesAtStart, MainPeer()->puppet.tagDepth, MainPeer()->puppet.tagFrame == g_presentCount ? "noted" : "not noted",
				MainPeer()->puppet.ticks, GetTickCount() - MainPeer()->puppet.lastTick, g_lastPuppetFade, g_puppetFadeCalls, g_fadesStopped );
			snapped = true;
		}
		else if ( t >= 3500 ) { step++; phaseStart = now; }
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
