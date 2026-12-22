// Level survey (PTLE_MP_SURVEY=1, 2, 3) : visits levels and spawns Evil Harry in each, to see where his model loads and draws.

#include "tests/autotest.h"
#include "Characters.h"
#include "Render.h"
#include "ptle/levels/level_info.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );

static int g_surveyLoaded = 0, g_surveyDrawn = 0;
static LONG lastHarryTicks = 0;


static int g_fades[2], g_shown[2];

void TestZoneFrame()
{
	if ( !g_levelLeaving || g_rendFrame != g_presentCount ) return;
	int leg = g_tickLevel == levelCRC::CRASH_SITE ? 0 : 1;
	if ( TestLocalSkinDrawn() ) g_shown[leg]++;
	if ( g_fades[leg] % 6 == 0 ) {
		char shot[32];
		sprintf_s( shot, "fade_%d_%03d", leg, g_fades[leg] );
		RequestSnapshot( shot );
	}
	g_fades[leg]++;
}

// Start in the cave, then walk through the real load zone both ways.
static void StepZone( DWORD now )
{
	DWORD elapsed = now - g_phaseStart;
	switch ( g_step ) {
	case 0:
		// The opening arena has no previous area variable.
		ScheduleWorldLoad( (void*) 0x917028, levelCRC::PLANE_COCKPIT, false );
		break;
	case 1: {
		if ( elapsed < 4500 ) return;
		uint32_t* previous = find_previous_area_memory();
		if ( !previous ) {
			mp_log( "[AT] No previous area for the cave entrance.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return;
		}
		*previous = levelCRC::PLANE_COCKPIT;
		ScheduleWorldLoad( (void*) 0x917028, levelCRC::CRASH_SITE, false );
		break;
	}
	case 2:
	case 3:
	case 4: {
		if ( elapsed < 6500 ) return;
		bool returning = g_step == 3;
		if ( g_levelLeaving || g_tickLevel != (returning ? levelCRC::PLANE_COCKPIT : levelCRC::CRASH_SITE) ) {
			mp_log( "[AT] Wrong level at cave step %d.\n", g_step );
			InterlockedExchange( &g_autotestDone, 2 );
			return;
		}
		if ( g_step == 4 ) {
			bool ok = true;
			for ( int i = 0; i < 2; i++ ) {
				mp_log( "[AT] Leaving %s : skin drawn in %d of %d frames.\n", i ? "Plane Cockpit" : "Crash Site", g_shown[i], g_fades[i] );
				if ( !g_fades[i] || g_shown[i] != g_fades[i] ) ok = false;
			}
			InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			return;
		}
		RequestSnapshot( returning ? "cockpit" : "crash_site" );
		InterlockedExchange( &g_holdMs, 2950 );
		InterlockedExchange( &g_holdKey, 'S' );
		break;
	}
	}
	g_phaseStart = now;
	g_step++;
}


void StepLevelSurvey( EIHarry* harry, DWORD now )
{
	if ( g_zoneTest ) {
		StepZone( now );
		return;
	}

	// The step state the tests share (autotest.h).
	int&   phase      = g_phase;
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;

	switch ( phase )
	{
	case 100: {   // Survey : go to the next level.
		if ( now - phaseStart < 3000 ) break;
		if ( step >= NUM_SURVEY_LEVELS ) {
			mp_log( "[AT] SURVEY : Evil Harry's model loaded in %d of %d levels, drawn in %d.\n", g_surveyLoaded, NUM_SURVEY_LEVELS, g_surveyDrawn );
			InterlockedExchange( &g_autotestDone, 1 );
			break;
		}
		mp_log( "[AT] SURVEY : going to %s (0x%.8X).\n", SURVEY_LEVELS[step].name, SURVEY_LEVELS[step].crc );
		ScheduleWorldLoad( (void*) 0x917028, SURVEY_LEVELS[step].crc, false );
		phase = 101; phaseStart = now;
		break;
	}

	case 101:   // Survey : wait for the level, let it settle, spawn.
		if ( Gizmod::getCurrentLevelCRC() != SURVEY_LEVELS[step].crc ) {
			if ( now - phaseStart > 60000 ) {
				mp_log( "[AT] SURVEY %s : FAILED TO LOAD (still in 0x%.8X).\n", SURVEY_LEVELS[step].name, Gizmod::getCurrentLevelCRC() );
				step++; phase = 100; phaseStart = now;
			}
			break;
		}
		if ( !snapped ) { snapped = true; phaseStart = now; break; }   // Arrived : settle from now.
		if ( now - phaseStart < 10000 ) break;
		SpawnPuppet( MainPeer() );
		phase = 102; phaseStart = now;
		lastHarryTicks = g_puppetPoseCopies;
		memset( &g_tagDiag, 0, sizeof(g_tagDiag) );
		g_tagDiagOn = true;
		ResetCharacterPasses();
		break;

	case 102:   // Survey : look.
		{
			// PTLE_MP_MODELFILM=1 : the first second as consecutive frames, to see flicker.
			static const bool film = GetEnvironmentVariableA( "PTLE_MP_MODELFILM", 0, 0 ) > 1;
			static int filmed = 0, filmStep = -1;
			if ( filmStep != step ) filmStep = step, filmed = 0;
			if ( film && filmed < 24 && !g_cropPending ) {
				g_crop = { 240, 420, 1040, 1020 };
				sprintf_s( g_cropName, "water_%02d_%02d", step, filmed++ );
				InterlockedExchange( &g_cropPending, 1 );
			}
		}
		if ( now - phaseStart < 3000 ) break;
		{
			bool loaded = MainPeer()->puppet.beast && MainPeer()->puppet.beast->m_beastType;
			int draws = g_puppetPoseCopies - (int) lastHarryTicks;
			if ( loaded ) g_surveyLoaded++;
			if ( draws > 0 ) g_surveyDrawn++;
			mp_log( "[AT] SURVEY %s : spawned %s, model %s, drawn %d times in 3 s.\n", SURVEY_LEVELS[step].name,
				MainPeer()->puppet.beast ? "yes" : "NO", loaded ? "loaded" : "MISSING", draws );
			g_tagDiagOn = false;
			LogCharacterPasses( SURVEY_LEVELS[step].name );
			mp_log( "[AT] TAGS %s : renderer view set up to %u times a frame; its eye (%.1f, %.1f, %.1f), the look-at camera's (%.1f, %.1f, %.1f).\n", SURVEY_LEVELS[step].name, g_rendSetsMax,
				g_rendCam.data[3][0], g_rendCam.data[3][1], g_rendCam.data[3][2], g_cameraWorld.data[3][0], g_cameraWorld.data[3][1], g_cameraWorld.data[3][2] );
			g_rendSetsMax = 0;
			g_rendTwiceLogged = 0;
			const TagDiag& d = g_tagDiag;
			mp_log( "[AT] TAGS %s : %d frames, %.2f look-ats a frame (max %d); puppet drawn to the screen %d times (%ux%u), elsewhere %d (%ux%u); tag noted %d, behind the camera %d.\n",
				SURVEY_LEVELS[step].name, d.frames, d.frames ? (float) d.lookAts / d.frames : 0.0F, d.maxLookAts,
				d.drawsOnScreen, d.screenW, d.screenH, d.drawsElsewhere, d.elseW, d.elseH, d.noted, d.behind );
			char shot[64];
			sprintf_s( shot, "survey_%02d_%s", step, SURVEY_LEVELS[step].name );
			RequestSnapshot( shot );
		}
		step++; phase = 100; phaseStart = now; snapped = false;
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
