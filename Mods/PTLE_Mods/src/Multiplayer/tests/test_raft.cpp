// Raft (PTLE_MP_RAFTTEST=1) : Harry paddles one side and turns; the puppet faces where he faces.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepRaft( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 1100: {   // Raft : Harry paddles one side and turns; the puppet faces where he faces, not where he drifts.
		DWORD t = now - phaseStart;
		EIEvilHarryP* b = MainPeer()->puppet.beast;
		const PlayerSnapshot* tg = GetPuppetTarget( MainPeer() );
		if ( !b || !tg ) break;
		static float startYaw, maxDiff, maxDrift, lastYaw, turned; static int samples;
		float hYaw = atan2f( -harry->m_transformMatrix.data[1][1], -harry->m_transformMatrix.data[1][0] );
		float tYaw = atan2f( -tg->transform.data[1][1], -tg->transform.data[1][0] );
		const Matrix4f& w = b->m_worldMatrix;
		float pYaw = atan2f( w.data[1][1], w.data[1][0] ) + g_forwardLocalAngle - MP_PI / 2.0F;   // (SetBeastWorld : row 1 = heading - forward + 90 deg.)
		auto wrap = []( float a ) { while ( a > MP_PI ) a -= 2.0F * MP_PI; while ( a < -MP_PI ) a += 2.0F * MP_PI; return a; };
		if ( step == 0 ) {
			if ( t < 6000 ) break;   // (He wades in by himself.)
			const Matrix4f& cam = g_cameraWorld;
			float fx = -cam.data[2][0], fy = -cam.data[2][1];
			float l = sqrtf( fx * fx + fy * fy );
			if ( l > 0.01F ) { g_puppetOffset.x = fx / l * 10.0F; g_puppetOffset.y = fy / l * 10.0F; }
			bool raft = InventoryItem::setItemInHand( InventoryItem::RAFT );
			mp_log( "[AT] Raft : in hand : %s; Harry at (%.1f, %.1f, %.1f) facing %.0f deg.\n", raft ? "yes" : "NO", harry->m_position.x, harry->m_position.y, harry->m_position.z, hYaw * 180.0F / MP_PI );
			step = 1; phaseStart = now;
		}
		else if ( step == 1 ) {
			if ( t < 4000 ) break;
			RequestSnapshot( "raft_0_before" );
			startYaw = lastYaw = hYaw; turned = 0; maxDiff = maxDrift = 0; samples = 0;
			InterlockedExchange( &g_holdMs, 4500 ); InterlockedExchange( &g_holdKey, VK_UP );   // The right arm paddles (right stick up).
			step = 2; phaseStart = now;
		}
		else if ( step == 2 || step == 3 ) {
			turned += fabsf( wrap( hYaw - lastYaw ) ); lastYaw = hYaw;
			if ( t > 500 ) {   // (The puppet's target lags a quarter second.)
				maxDiff = max( maxDiff, fabsf( wrap( pYaw - tYaw ) ) );
				samples++;
			}
			if ( MainPeer()->puppet.moveSpeed > 0.03F ) maxDrift = max( maxDrift, fabsf( wrap( atan2f( MainPeer()->puppet.velY, MainPeer()->puppet.velX ) - tYaw ) ) );
			if ( step == 2 && t >= 5200 ) { RequestSnapshot( "raft_1_turned" ); InterlockedExchange( &g_holdMs, 4500 ); InterlockedExchange( &g_holdKey, 'W' ); step = 3; phaseStart = now; }
			else if ( step == 3 && t >= 5200 ) {
				RequestSnapshot( "raft_2_turned_back" );
				bool ok = turned * 180.0F / MP_PI > 45.0F && samples > 100 && maxDiff * 180.0F / MP_PI < 10.0F;
				mp_log( "[AT] Raft : Harry turned %.0f deg in all (now %.0f from the start); the puppet faced up to %.1f deg off him (%d samples); his drift was up to %.0f deg off his facing : %s\n",
					turned * 180.0F / MP_PI, wrap( hYaw - startYaw ) * 180.0F / MP_PI, maxDiff * 180.0F / MP_PI, samples, maxDrift * 180.0F / MP_PI, ok ? "ok" : "WRONG" );
				InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			}
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
