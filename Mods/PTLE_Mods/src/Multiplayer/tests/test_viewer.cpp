// Animation viewer (PTLE_MP_VIEWERTEST=1) : its keys pressed in turn, a picture after each.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepAnimViewer( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 300: {   // Animation viewer : keys pressed in turn, a picture after each.
		static const struct { DWORD at; volatile LONG* key; const char* shot; } SCRIPT[] = {
			{ 1500, &g_reqViewer, 0 },      { 3000, 0, "viewer_1_open" },
			{ 3500, &g_reqNext10, 0 },      { 5000, 0, "viewer_2_plus10" },
			{ 5500, &g_reqStarredOnly, 0 }, { 7000, 0, "viewer_3_starred" },
			{ 7500, &g_reqNext, 0 },        { 9000, 0, "viewer_4_next_starred" },
			{ 9500, &g_reqStar, 0 },        { 10500, 0, "viewer_5_unstarred" },
			{ 11000, &g_reqStar, 0 },       { 11500, &g_reqReplay, 0 },
			{ 12000, &g_reqViewer, 0 },     { 13500, 0, "viewer_6_closed" },
		};
		static const int NUM = sizeof(SCRIPT) / sizeof(SCRIPT[0]);
		if ( step >= NUM ) {
			bool ok = !g_animViewer && g_animNoteCount > 0;
			mp_log( "[AT] Viewer : %s (%d clips).\n", ok ? "closed again" : "FAIL : still open or no clips", g_animNoteCount );
			InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
			break;
		}
		if ( now - phaseStart < SCRIPT[step].at ) break;
		if ( SCRIPT[step].key ) InterlockedIncrement( SCRIPT[step].key );
		if ( SCRIPT[step].shot ) {
			RequestSnapshot( SCRIPT[step].shot );
			const AnimNote* n = g_animIndex < g_animNoteCount ? &g_animNotes[g_animIndex] : 0;
			mp_log( "[AT] Viewer %s : open %d, clip #%d 0x%.8X star %d, playing 0x%.8X on layer %d.\n", SCRIPT[step].shot,
				(int) g_animViewer, n ? n->num : -1, n ? n->crc : 0, n ? (int) n->star : -1,
				g_viewerPeer ? g_viewerPeer->puppet.mirrorClip : 0, MainPeer()->puppet.beast ? MainPeer()->puppet.beast->m_animIndex : -1 );
		}
		step++;
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
