// Animation survey (PTLE_MP_ANIMSURVEY=1) : every clip loaded on Harry and Evil Harry, played on the puppet and filmed.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

static const int MAX_ANIM_CLIPS = 1024;
static struct { uint32_t crc; int owner; int layer; } g_animClips[MAX_ANIM_CLIPS];
static int g_animClipCount = 0;
static LONG lastHarryTicks = 0;


void StepAnimSurvey( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	int&   phase      = g_phase;
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;

	switch ( phase )
	{
	case 200: {   // Animation survey : list the clips.
		if ( now - phaseStart < 2000 ) break;
		if ( g_haveCamera ) {   // Beside Harry as the camera sees him : along its right axis.
			float rx = g_cameraWorld.data[0][0], ry = g_cameraWorld.data[0][1];
			float l = sqrtf( rx * rx + ry * ry );
			if ( l > 0.01F ) { g_puppetOffset.x = rx / l * 7.0F; g_puppetOffset.y = ry / l * 7.0F; }
		}
		g_animClipCount = 0;
		EICharacter* owners[2] = { harry, MainPeer()->puppet.beast };
		const char* ownerNames[2] = { "harry", "evil harry" };
		for ( int o = 0; o < 2; o++ ) {
			if ( !owners[o] ) continue;
			int layers = 0;
			for ( int key = 0; key < 4096; key++ ) {
				if ( o == 1 && (key == MIRROR_LAYERS[0] || key == MIRROR_LAYERS[1]) ) continue;
				AnimLayer* layer = GetAnimLayer( owners[o], key );
				if ( !layer ) continue;
				layers++;
				uint32_t crc = GetLayerClipCRC( layer );
				if ( !crc ) continue;
				bool seen = false;
				for ( int i = 0; i < g_animClipCount && !seen; i++ ) seen = g_animClips[i].crc == crc;
				if ( seen || g_animClipCount >= MAX_ANIM_CLIPS ) continue;
				g_animClips[g_animClipCount].crc = crc;
				g_animClips[g_animClipCount].owner = o;
				g_animClips[g_animClipCount].layer = key;
				g_animClipCount++;
			}
			mp_log( "[AT] ANIM : %s has %d animation layers.\n", ownerNames[o], layers );
		}
		mp_log( "[AT] ANIM : %d different clips to film.\n", g_animClipCount );
		for ( int i = 0; i < g_animClipCount; i++ ) {
			mp_log( "[AT] ANIM %03d : clip 0x%.8X (%s, layer %d)\n", i, g_animClips[i].crc, ownerNames[g_animClips[i].owner], g_animClips[i].layer );
		}
		phase = 201; phaseStart = now; step = 0;
		break;
	}

	case 201:   // Animation survey : next clip.
		if ( step >= g_animClipCount ) {
			g_animPreviewCRC = 0;
			mp_log( "[AT] ANIM : done, %d clips filmed.\n", g_animClipCount );
			InterlockedExchange( &g_autotestDone, 1 );
			break;
		}
		g_animPreviewCRC = g_animClips[step].crc;
		phase = 202; phaseStart = now; snapped = false;
		lastHarryTicks = 0;   // Frames taken of this clip.
		break;

	case 202: {   // Animation survey : film it.
		static const int FRAMES = 6;
		static const DWORD FIRST_FRAME_MS = 200, FRAME_GAP_MS = 500;
		if ( lastHarryTicks >= FRAMES ) { step++; phase = 201; break; }
		if ( now - phaseStart < FIRST_FRAME_MS + (DWORD) lastHarryTicks * FRAME_GAP_MS || g_cropPending ) break;
		// Around the puppet : its name tag point is just above its head.
		const Peer* pe = MainPeer();
		float cx = 880.0F, top = 300.0F;
		if ( pe->puppet.beast && pe->puppet.tagFrame ) { cx = pe->puppet.tagX; top = pe->puppet.tagY - 200.0F; }
		g_crop.left = (LONG) (cx - 260.0F); g_crop.right = g_crop.left + 520;
		g_crop.top = (LONG) top; g_crop.bottom = g_crop.top + 620;
		sprintf_s( g_cropName, "anim_%03d_f%d", step, (int) lastHarryTicks );
		InterlockedExchange( &g_cropPending, 1 );
		lastHarryTicks++;
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
