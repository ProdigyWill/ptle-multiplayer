// Aim (PTLE_MP_AIMTEST=1, 2) : Harry aims (Down held) with the puppet ahead; its name tag.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepAim( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 900: {   // Aim : the puppet ahead; Harry takes the TNT and aims it (Down held), then back.
		DWORD t = now - phaseStart;
		IDirect3DDevice9* dev = *(IDirect3DDevice9**) RENDERER_DEVICE;
		float tx = -1.0F, ty = -1.0F, td = 0.0F;
		bool shown = dev && PlaceNameTag( *MainPeer(), dev, &tx, &ty, &td );
		const float* eye = &g_cameraWorld.data[3][0];
		if ( step == 0 ) {
			if ( t < 100 ) {
				const Matrix4f& cam = g_cameraWorld;
				float fx = -cam.data[2][0], fy = -cam.data[2][1];
				float l = sqrtf( fx * fx + fy * fy );
				if ( l > 0.01F ) { g_puppetOffset.x = fx / l * 25.0F; g_puppetOffset.y = fy / l * 25.0F; }
				bool tnt = InventoryItem::setItemInHand( g_aimTest == 2 ? InventoryItem::RAFT : InventoryItem::TNT );
				mp_log( "[AT] Aim : %s in hand : %s.\n", g_aimTest == 2 ? "raft" : "TNT", tnt ? "yes" : "NO" );
			}
			if ( t < 3000 ) break;
			mp_log( "[AT] Aim : before, camera 0x%.8X eye (%.1f, %.1f, %.1f), tag %s at (%.0f, %.0f).\n", g_cameraSite, eye[0], eye[1], eye[2], shown ? "shown" : "NOT shown", tx, ty );
			RequestSnapshot( "aim_0_before" );
			g_aimItemDraws = g_puppetItemDraws;
			if ( g_aimTest == 2 ) g_testSkipHarryItemDraw = true;
			InterlockedExchange( &g_holdMs, 6000 ); InterlockedExchange( &g_holdKey, VK_DOWN );
			step = 1; phaseStart = now;
		}
		else if ( step == 1 ) {
			// The swing into aiming : the tag should glide, not jump up and down.
			static float lastY, lastDy; static int reversals, samples; static float maxStep;
			if ( t < 100 ) { lastY = ty; lastDy = 0; reversals = samples = 0; maxStep = 0; }
			else if ( shown && t < 2000 ) {
				float dy = ty - lastY;
				if ( fabsf( dy ) > 2.0F ) {
					if ( lastDy != 0 && ( dy > 0 ) != ( lastDy > 0 ) ) reversals++;
					lastDy = dy;
				}
				if ( fabsf( dy ) > maxStep ) maxStep = fabsf( dy );
				lastY = ty; samples++;
			}
			if ( t < 3000 ) break;
			mp_log( "[AT] Aim : swing into aiming : %d samples, tag turned up/down %d time(s), biggest step %.0f px.\n", samples, reversals, maxStep );
			mp_log( "[AT] Aim : looking (Down held), camera 0x%.8X eye (%.1f, %.1f, %.1f), tag %s at (%.0f, %.0f).\n", g_cameraSite, eye[0], eye[1], eye[2], shown ? "shown" : "NOT shown", tx, ty );
			RequestSnapshot( "aim_1_looking" );
			mp_log( "[AT] Aim : the puppet's item drawn %d times while looking (%d before)%s.\n", g_puppetItemDraws - g_aimItemDraws, g_aimItemDraws,
				g_testSkipHarryItemDraw ? ", Harry's not drawn" : "" );
			if ( g_aimTest == 2 && g_puppetItemDraws - g_aimItemDraws < 60 ) { mp_log( "[AT] FAIL : the raft vanished for the others.\n" ); InterlockedExchange( &g_autotestDone, 2 ); }
			g_testSkipHarryItemDraw = false;
			{
				const float* re = &g_rendCam.data[3][0];
				mp_log( "[AT] Aim : renderer 0x%.8X view set %u time(s) (up to %u a frame), last frame %u (now %u), eye (%.1f, %.1f, %.1f)\n",
					g_rendSelf, g_rendSets, g_rendSetsMax, g_rendFrame, g_presentCount, re[0], re[1], re[2] );
			}
			step = 2; phaseStart = now;
		}
		else if ( step == 2 ) {
			if ( t < 5000 ) break;
			mp_log( "[AT] Aim : after, camera 0x%.8X eye (%.1f, %.1f, %.1f), tag %s at (%.0f, %.0f).\n", g_cameraSite, eye[0], eye[1], eye[2], shown ? "shown" : "NOT shown", tx, ty );
			RequestSnapshot( "aim_2_after" );
			for ( int i = 0; i < NUM_CAMERA_LOOKAT_CALLS; i++ )
				if ( g_cameraSiteCount[i] ) mp_log( "[AT] Aim : camera call 0x%.8X built %d camera(s).\n", CAMERA_LOOKAT_CALLS[i], g_cameraSiteCount[i] );
			InterlockedExchange( &g_autotestDone, 1 );
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
