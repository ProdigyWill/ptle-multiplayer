// Emotes (PTLE_MP_EMOTETEST=1 to 9) : how they play and end, the wheel by controller and by keyboard.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

static int g_testWheelFrom = 0;                // The list's top before a wheel notch.


void StepEmotes( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 1300: {   // Emotes, one game : how they play and end, the wheel by controller and by keyboard.
		static int failures = 0;
		static DWORD lastLog = 0, mark = 0;
		DWORD t = now - phaseStart;
		struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Emote : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
		static int victory, jig, breakdance, running, dizzy, pickaxe, zen, death, bdFinish;
		static uint32_t arrowFrames = 0;
		static bool sawEnding[2];
		// Harry's pose not moving (the same bones as last time) : the longest stretch, while watched.
		static bool watch = false;
		static float poseSum = 0.0F;
		static DWORD stillFrom = 0, longestStill = 0;
		{
			int bones = 0;
			Matrix4f* pose = GetPose( &harry->m_animController, &bones );
			float sum = 0.0F;
			for ( int b = 0; pose && b < bones && b < MAX_CHAR_BONES; b++ )
				for ( int r = 0; r < 4; r++ ) for ( int c = 0; c < 4; c++ ) sum += pose[b].data[r][c] * (float) (1 + b * 16 + r * 4 + c);
			if ( sum != poseSum || !stillFrom ) { poseSum = sum; stillFrom = now; }
			if ( watch && now - stillFrom > longestStill ) longestStill = now - stillFrom;
		}
		if ( g_emoteState.active && g_emoteState.ending >= 0 ) sawEnding[g_emoteState.ending] = true;
		if ( g_emoteState.active && now - lastLog >= 500 ) {
			lastLog = now;
			AnimLayer* l = GetAnimLayer( harry, EMOTE_LAYERS[g_emoteState.slot] );
			int layer = -1; float w = 0;
			uint32_t clip = GetPlayingClip( harry, &layer, &w );
			mp_log( "[AT] Emote %s : clip 0x%.8X, frame %.3f, clock %.3f, play %d; Harry shows 0x%.8X (layer %d, %.2f), the puppet 0x%.8X.\n",
				EMOTES[g_emoteState.emote].name, g_emoteState.clip, l ? l->m_frame : 0.0F, l ? l->m_time : 0.0F, g_emoteState.plays,
				clip, layer, w, MainPeer()->puppet.mirrorClip );
		}
		if ( step == 0 && t >= 1500 ) {
			g_wheelCount = 2;
			for ( int w = 0; w < MAX_WHEELS; w++ ) MakeDefaultWheel( w );
			victory = FindEmoteByName( "Victory Dance" ); jig = FindEmoteByName( "Jig" ); breakdance = FindEmoteByName( "Breakdance" );
			running = FindEmoteByName( "Running Man" ); dizzy = FindEmoteByName( "Dizzy Walk" ); pickaxe = FindEmoteByName( "Pickaxe Spin" ); zen = FindEmoteByName( "Teleport Zen" ); death = FindEmoteByName( "Death" ); bdFinish = FindEmoteByName( "Breakdance Finish" );
			mp_log( "[AT] Emote : %d emotes in the catalogue.\n", NUM_EMOTES );
			bool all = true;
			for ( int s = 0; s < WHEEL_SLOTS; s++ ) all &= g_emoteWheels[0].slot[s] >= 0 && (s >= 6 || g_emoteWheels[1].slot[s] >= 0);
			Local::Check( "the default wheels' emotes are all in the catalogue", all && NUM_EMOTES > 200 );
			Local::Check( "Breakdance is a chain, with an ending", breakdance >= 0 && EMOTES[breakdance].intro != 0 && EMOTES[breakdance].ending[0] && EMOTES[breakdance].ending[1] && g_emoteWheels[0].slot[3] == breakdance );
			Local::Check( "Jig plays once, Running Man loops", jig >= 0 && !EMOTES[jig].loops && running >= 0 && EMOTES[running].loops );
			// The ini : saved, changed, loaded back.
			char ini[MAX_PATH];
			GetTempPathA( MAX_PATH, ini );
			strcat_s( ini, "ptle-emote-test.ini" );
			DeleteFileA( ini );
			EmoteWheel saved[MAX_WHEELS];
			g_wheelCount = 3;
			strcpy_s( g_emoteWheels[2].name, "Mine, all | mine" );
			g_emoteWheels[2].slot[5] = dizzy;
			SaveEmoteWheels( ini );
			memcpy( saved, g_emoteWheels, sizeof(saved) );
			strcpy_s( g_emoteWheels[2].name, "Mine, all / mine" );   // As it comes back.
			memcpy( saved[2].name, g_emoteWheels[2].name, sizeof(saved[2].name) );
			for ( int w = 0; w < MAX_WHEELS; w++ )
				MakeDefaultWheel( w );
			g_wheelCount = 0;
			LoadEmoteWheels( ini );
			Local::Check( "the wheels go through the ini", g_wheelCount == 3 && [&]() {
				for ( int w = 0; w < 3; w++ ) if ( strcmp( saved[w].name, g_emoteWheels[w].name ) || memcmp( saved[w].slot, g_emoteWheels[w].slot, sizeof(saved[w].slot) ) ) return false;
				return true; }() );
			char line[256] = "";
			GetPrivateProfileStringA( "Emotes", "Wheel1", "", line, sizeof(line), ini );
			mp_log( "[AT] Emote : Wheel1=%s\n", line );
			DeleteFileA( ini );
			g_wheelCount = 2;
			MakeDefaultWheel( 2 );
			RequestPlayEmote( victory );
			watch = true; longestStill = 0;
			step = 1; phaseStart = now;
		}
		else if ( step == 1 ) {
			if ( t >= 1200 && t < 1300 ) RequestSnapshot( "emote_1_victory" );
			if ( t > 300 && !g_emoteState.active ) {
				mp_log( "[AT] Emote : Victory Dance lasted %u ms.\n", t );
				Local::Check( "Victory Dance plays to its end", t >= 2000 );
				step = 2; phaseStart = now;
			}
			else if ( t > 20000 ) { Local::Check( "Victory Dance ends", false ); step = 2; phaseStart = now; }
		}
		else if ( step == 2 && t >= 1000 ) {
			int layer = -1; float w = 0;
			uint32_t clip = GetPlayingClip( harry, &layer, &w );
			mp_log( "[AT] Emote : after it, Harry shows 0x%.8X (layer %d, %.2f).\n", clip, layer, w );
			Local::Check( "the game's own animation is back", clip && layer < EMOTE_LAYERS[0] );
			mp_log( "[AT] Emote : Victory Dance and after, Harry's longest still : %u ms.\n", longestStill );
			Local::Check( "no freeze in Victory Dance, nor at its end", longestStill < 200 );
			RequestSnapshot( "emote_2_after" );
			RequestPlayEmote( jig );
			step = 101; phaseStart = now;
		}
		else if ( step == 101 && (!g_emoteState.active && t > 300 || t > 20000) ) {
			Local::Check( "Jig plays once", !g_emoteState.active );
			RequestPlayEmote( running );
			longestStill = 0;
			mark = 0;
			step = 3; phaseStart = now;
		}
		else if ( step == 3 && t >= 12000 && t < 12500 && !mark ) { mark = 1; SendKey( VK_NUMPAD7, true ); }
		else if ( step == 3 && t >= 12500 && t < 13000 && mark == 1 ) {
			mark = 2;
			SendKey( VK_NUMPAD7, false );
			Local::Check( "turning the camera (numpad 7) doesn't end it", g_emoteState.active && g_emoteState.emote == running );
		}
		else if ( step == 3 && t >= 16000 ) {   // Long enough for one of Harry's idles (it fades every layer out).
			AnimLayer* mine = GetAnimLayer( harry, EMOTE_LAYERS[g_emoteState.slot] );
			mp_log( "[AT] Emote : Running Man, %d plays; longest still %u ms.\n", g_emoteState.plays, longestStill );
			Local::Check( "Running Man loops on, through Harry's idles", g_emoteState.active && g_emoteState.emote == running && g_emoteState.plays >= 8 && mine && mine->m_ticked && longestStill < 200 );
			RequestSnapshot( "emote_2b_running" );
			watch = false;
			SendKey( 'W', true );
			step = 4; phaseStart = now;
		}
		else if ( step == 4 && (!g_emoteState.active || t > 3000) ) {
			Local::Check( "a key ends it", !g_emoteState.active );
			SendKey( 'W', false );
			step = 5; phaseStart = now;
		}
		else if ( step == 5 && t >= 2500 ) {
			RequestPlayEmote( breakdance );
			mark = 0;
			watch = true; longestStill = 0;
			step = 6; phaseStart = now;
		}
		else if ( step == 6 ) {
			if ( !mark && g_emoteState.active && g_emoteState.clip == EMOTES[breakdance].clip ) { mark = t; mp_log( "[AT] Emote : Breakdance's loop after %u ms.\n", t ); }
			if ( t >= 5000 && t < 5100 ) RequestSnapshot( "emote_3_breakdance" );
			if ( t >= 7000 ) {
				Local::Check( "Breakdance : its intro, then its loop", mark && g_emoteState.active && g_emoteState.clip == EMOTES[breakdance].clip );
				mp_log( "[AT] Emote : Breakdance, longest still %u ms.\n", longestStill );
				Local::Check( "no freeze from its intro to its loop", longestStill < 200 );
				watch = false;
				sawEnding[0] = sawEnding[1] = false;
				memset( g_testPad, 0, sizeof(g_testPad) );
				for ( int i = 0; i < 4; i++ ) *(DWORD*) (g_testPad + PAD_HAT + 4 * i) = 0xFFFFFFFF;
				g_testPadOn = true;
				step = 7; phaseStart = now;
			}
		}
		else if ( step == 7 && t >= 300 ) { g_testPad[PAD_BUTTONS + 2] = 0x80; mark = 0; step = 8; phaseStart = now; }
		else if ( step == 8 && t >= 300 && !mark ) {
			mark = 1;
			RequestSnapshot( "emote_3b_ending" );
			Local::Check( "a button : Breakdance's ending, the game not getting the button", g_emoteState.active && g_emoteState.ending >= 0 && !(((uint8_t*) 0x940B78)[PAD_BUTTONS + 2] & 0x80) );
		}
		else if ( step == 8 && (!g_emoteState.active || t > 8000) ) {
			mp_log( "[AT] Emote : Breakdance's ending over after %u ms.\n", t );
			Local::Check( "both its ending clips play, then it's over", !g_emoteState.active && sawEnding[0] && sawEnding[1] );
			g_testPad[PAD_BUTTONS + 2] = 0;
			RequestPlayEmote( pickaxe );
			step = 110; phaseStart = now;
		}
		// Pickaxe Spin : the left stick (its ending, Harry held), then a button skips it.
		else if ( step == 110 && t >= 2000 && t < 2300 ) g_testPad[PAD_BUTTONS + ((const int*) PAD_BINDINGS)[14] - 11] = 0x80;
		else if ( step == 110 && t >= 2300 && t < 4000 ) g_testPad[PAD_BUTTONS + ((const int*) PAD_BINDINGS)[14] - 11] = 0;
		else if ( step == 110 && t >= 4000 ) {
			Local::Check( "turning the camera (its button) doesn't end it", g_emoteState.active && g_emoteState.emote == pickaxe );
			*(LONG*) (g_testPad + 0) = 1000;
			step = 111; phaseStart = now;
		}
		else if ( step == 111 && t >= 300 ) {
			Local::Check( "the left stick : Pickaxe Spin's ending, Harry held", g_emoteState.active && g_emoteState.ending >= 0 && *(LONG*) 0x940B78 != 1000 );
			g_testPad[PAD_BUTTONS + 3] = 0x80;
			step = 112; phaseStart = now;
		}
		else if ( step == 112 && t >= 300 ) {
			Local::Check( "a button skips the ending", !g_emoteState.active );
			g_testPad[PAD_BUTTONS + 3] = 0;
			*(LONG*) (g_testPad + 0) = 0;
			step = 130; phaseStart = now;
		}
		// Holds : Teleport Zen floats till you move (then finishes); Death lies there (then gets up).
		else if ( step == 130 && t >= 2500 ) {
			RequestPlayEmote( zen );
			step = 131;
			phaseStart = now;
		}
		else if ( step == 131 && t >= 10000 ) {
			AnimLayer* l = g_emoteState.active ? GetAnimLayer( harry, EMOTE_LAYERS[g_emoteState.slot] ) : 0;
			float f = l ? l->m_frame : -1.0F;
			mp_log( "[AT] Emote : Teleport Zen at frame %.1f, %d plays.\n", f, g_emoteState.plays );
			Local::Check( "Teleport Zen floats on, smiling (its frames 246 - 288, there and back)", g_emoteState.active && g_emoteState.holding && f >= 245.9F && f <= 288.1F && g_emoteState.plays >= 2 );
			RequestSnapshot( "emote_11_zen" );
			SendKey( 'W', true );
			step = 132; phaseStart = now;
		}
		else if ( step == 132 && t >= 300 ) {
			Local::Check( "W : it finishes, Harry staying put", g_emoteState.active && g_emoteState.finishing && g_emoteState.ending < 0 );
			step = 133; phaseStart = now;
		}
		else if ( step == 133 && (!g_emoteState.active || t > 6000) ) {
			mp_log( "[AT] Emote : Teleport Zen finished after %u ms more.\n", t + 300 );
			Local::Check( "then it's over", !g_emoteState.active );
			SendKey( 'W', false );
			step = 134; phaseStart = now;
		}
		else if ( step == 134 && t >= 2500 ) { RequestPlayEmote( death ); step = 135; phaseStart = now; }
		else if ( step == 135 && t >= 7000 ) {
			Local::Check( "Death : Harry lies there", g_emoteState.active && g_emoteState.emote == death && g_emoteState.holding );
			RequestSnapshot( "emote_12_death" );
			SendKey( 'W', true );
			step = 136; phaseStart = now;
		}
		else if ( step == 136 && t >= 700 ) {
			Local::Check( "W : he gets up (Falling Recovery), staying put", g_emoteState.active && g_emoteState.ending == 0 && g_emoteState.clip == EMOTES[death].ending[0] );
			RequestSnapshot( "emote_13_getup" );
			step = 137; phaseStart = now;
		}
		else if ( step == 137 && (!g_emoteState.active || t > 6000) ) {
			Local::Check( "then it's over", !g_emoteState.active );
			SendKey( 'W', false );
			step = 138; phaseStart = now;
		}
		// Breakdance Finish (on its own) : its pose stays, till you move.
		else if ( step == 138 && t >= 2500 ) { RequestPlayEmote( bdFinish ); step = 139; phaseStart = now; }
		else if ( step == 139 && (g_emoteState.holding || t > 10000) ) { step = 140; phaseStart = now; }
		else if ( step == 140 && t >= 2000 ) {
			Local::Check( "Breakdance Finish stays at its end", bdFinish >= 0 && g_emoteState.active && g_emoteState.emote == bdFinish && g_emoteState.holding );
			RequestSnapshot( "emote_14_bdfinish" );
			SendKey( 'W', true );
			step = 141; phaseStart = now;
		}
		else if ( step == 141 && (!g_emoteState.active || t > 3000) ) {
			mp_log( "[AT] Emote : Breakdance Finish over after %u ms.\n", t );
			Local::Check( "W : it fades out", !g_emoteState.active && t < 500 );
			SendKey( 'W', false );
			step = 9; phaseStart = now;
		}
		// The wheel, by controller : its button, the right stick to the right (Running Man), R1 twice, let go.
		else if ( step == 9 && t >= 2500 ) { g_testPad[PAD_BUTTONS + g_emoteButton] = 0x80; step = 10; phaseStart = now; }
		else if ( step == 10 && t >= 300 ) {
			*(LONG*) (g_testPad + 0x0C) = 1000; *(LONG*) (g_testPad + 0x18) = 1000;
			arrowFrames = (uint32_t) g_testArrowFrames;
			SendKey( VK_RIGHT, true );   // As JoyToKey sends it, from the same stick.
			step = 11; phaseStart = now;
		}
		else if ( step == 11 && t >= 400 ) {
			Local::Check( "its button + the right stick : the wheel, Running Man picked", EmoteWheelShown() && g_wheelUi.byPad && g_wheelUi.hover == 2 );
			Local::Check( "the game doesn't get the right stick (nor the slider it can be on)", *(LONG*) (0x940B78 + 0x0C) == 0 && *(LONG*) (0x940B78 + 0x18) == 0 );
			Local::Check( "nor the arrows (JoyToKey's right stick)", (uint32_t) g_testArrowFrames == arrowFrames );
			RequestSnapshot( "emote_4_wheel" );
			step = 12; phaseStart = now;
		}
		else if ( step == 12 && t >= 300 ) { g_testPad[PAD_BUTTONS + PAD_R1] = 0x80; step = 13; phaseStart = now; }
		else if ( step == 13 && t >= 300 ) {
			Local::Check( "R1 : the next wheel", g_wheelIndex == 1 && EmoteWheelShown() );
			RequestSnapshot( "emote_5_wheel2" );
			g_testPad[PAD_BUTTONS + PAD_R1] = 0;
			step = 14; phaseStart = now;
		}
		else if ( step == 14 && t >= 300 ) { g_testPad[PAD_BUTTONS + PAD_R1] = 0x80; step = 15; phaseStart = now; }
		else if ( step == 15 && t >= 300 ) {
			Local::Check( "R1 again : back to the first", g_wheelIndex == 0 );
			g_testPad[PAD_BUTTONS + PAD_R1] = 0;
			step = 16; phaseStart = now;
		}
		else if ( step == 16 && t >= 300 ) { g_testPad[PAD_BUTTONS + g_emoteButton] = 0; step = 17; phaseStart = now; }
		else if ( step == 17 && t >= 300 ) {
			Local::Check( "nor after, while it's still pushed", *(LONG*) (0x940B78 + 0x0C) == 0 && *(LONG*) (0x940B78 + 0x18) == 0 && (uint32_t) g_testArrowFrames == arrowFrames );
			SendKey( VK_RIGHT, false );
			*(LONG*) (g_testPad + 0x0C) = 0;
			*(LONG*) (g_testPad + 0x18) = 0;
			Local::Check( "letting go of its button plays it", !g_wheelUi.open && g_emoteState.active && g_emoteState.emote == running );
			step = 18; phaseStart = now;
		}
		else if ( step == 18 && t >= 2000 ) { *(LONG*) (g_testPad + 0) = 1000; step = 19; phaseStart = now; }
		else if ( step == 19 && (!g_emoteState.active || t > 3000) ) {
			Local::Check( "the left stick ends it", !g_emoteState.active );
			*(LONG*) (g_testPad + 0) = 0;
			step = 150; phaseStart = now;
		}
		// The right stick held to the right, then the wheel's button, then the stick let go : the wheel's
		// centre is where the stick rests, so it points nowhere (not to the left).
		else if ( step == 150 && t >= 1000 ) { *(LONG*) (g_testPad + 0x0C) = 1000; step = 151; phaseStart = now; }
		else if ( step == 151 && t >= 500 ) { g_testPad[PAD_BUTTONS + g_emoteButton] = 0x80; step = 152; phaseStart = now; }
		else if ( step == 152 && t >= 300 ) { *(LONG*) (g_testPad + 0x0C) = 0; step = 153; phaseStart = now; }
		else if ( step == 153 && t >= 600 ) {
			Local::Check( "the right stick held as the wheel opens, then let go : the wheel points nowhere", g_wheelUi.open && g_wheelUi.hover == -1 );
			g_testPad[PAD_BUTTONS + g_emoteButton] = 0;
			step = 154; phaseStart = now;
		}
		else if ( step == 154 && t >= 300 ) {
			Local::Check( "and letting go of its button plays nothing", !g_wheelUi.open && !g_emoteState.active );
			g_testPadOn = false;
			step = 20; phaseStart = now;
		}
		// By keyboard : T, Tab (the second wheel), 2 (Dizzy Walk).
		else if ( step == 20 && t >= 2500 ) { SendKey( 'T', true ); step = 21; phaseStart = now; }
		else if ( step == 21 && t >= 400 ) {
			Local::Check( "T : the wheel", EmoteWheelShown() && !g_wheelUi.byPad );
			RequestSnapshot( "emote_6_keyboard" );
			arrowFrames = (uint32_t) g_testArrowFrames;
			SendKey( VK_RIGHT, true );
			step = 120; phaseStart = now;
		}
		else if ( step == 120 && t >= 300 ) {
			Local::Check( "Right arrow : the slot on the right, the game not getting it", g_wheelUi.hover == 2 && (uint32_t) g_testArrowFrames == arrowFrames );
			SendKey( VK_TAB, true );
			step = 22; phaseStart = now;
		}
		else if ( step == 22 && t >= 200 ) {
			SendKey( VK_TAB, false );
			Local::Check( "Tab : the next wheel", g_wheelIndex == 1 );
			SendKey( '2', true );
			step = 23; phaseStart = now;
		}
		else if ( step == 23 && t >= 200 ) {
			SendKey( '2', false );
			SendKey( VK_RIGHT, false );
			Local::Check( "2 plays the second slot at once", !EmoteWheelShown() && g_emoteState.active && g_emoteState.emote == dizzy );
			SendKey( 'T', false );
			step = 24; phaseStart = now;
		}
		else if ( step == 24 && t >= 1500 ) {
			Local::Check( "letting go of T after it plays nothing more", g_emoteState.active && g_emoteState.emote == dizzy );
			RequestSnapshot( "emote_7_dizzy" );
			SendKey( 'W', true );   // Walking : it ends, and no other starts.
			step = 25; phaseStart = now;
		}
		else if ( step == 25 && t >= 600 ) {
			Local::Check( "walking ended it", !g_emoteState.active );
			RequestPlayEmote( jig );
			step = 26; phaseStart = now;
		}
		else if ( step == 26 && t >= 300 ) {
			Local::Check( "no emote while walking", !g_emoteState.active );
			SendKey( 'W', false );
			step = 27; phaseStart = now;
		}
		// The Emotes page : the ring (moving an emote round, emptying a slot), choosing an
		// emote (Esc backs out; search, the list), the preview puppet.
		else if ( step == 27 && t >= 1500 ) { SetMenuOpen( true ); step = 28; phaseStart = now; }
		else if ( step == 28 && t >= 500 ) {
			g_menu.TabCenter( g_menu.PageIndex( "Emotes" ), &g_testMouse.x, &g_testMouse.y );
			g_testMouse.active = true; g_testMouse.down = true;
			step = 29; phaseStart = now;
		}
		else if ( step == 29 && t >= 300 ) { g_testMouse.down = false; step = 30; phaseStart = now; }
		else if ( step == 30 && t >= 300 ) {
			g_testMouse.active = false;
			Local::Check( "the Emotes page", g_menu.CurrentPage() == g_menu.PageIndex( "Emotes" ) );
			InterlockedExchangeAdd( &g_menuKeys[MK_DOWN], 2 );
			InterlockedExchangeAdd( &g_menuKeys[MK_RIGHT], 2 );
			step = 31; phaseStart = now;
		}
		else if ( step == 31 && t >= 400 ) {
			Local::Check( "Down, Down, Right, Right : the ring, on slot 3", g_ringSlot == 2 && g_emoteWheels[0].slot[2] == running );
			RequestSnapshot( "emote_8_page" );
			InterlockedIncrement( &g_menuKeys[MK_SRIGHT] );
			step = 32; phaseStart = now;
		}
		else if ( step == 32 && t >= 400 ) {
			Local::Check( "Shift + Right moves it round", g_ringSlot == 3 && g_emoteWheels[0].slot[3] == running && g_emoteWheels[0].slot[2] == breakdance );
			InterlockedIncrement( &g_menuKeys[MK_SLEFT] );
			step = 33; phaseStart = now;
		}
		else if ( step == 33 && t >= 400 ) {
			Local::Check( "Shift + Left puts it back", g_ringSlot == 2 && g_emoteWheels[0].slot[2] == running && g_emoteWheels[0].slot[3] == breakdance );
			InterlockedIncrement( &g_menuKeys[MK_DELETE] );
			step = 34; phaseStart = now;
		}
		else if ( step == 34 && t >= 400 ) {
			Local::Check( "Delete empties it", g_emoteWheels[0].slot[2] < 0 );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 35; phaseStart = now;
		}
		else if ( step == 35 && t >= 400 ) {
			Local::Check( "Enter : choosing an emote", g_chooser );
			InterlockedIncrement( &g_menuKeys[MK_BACK] );
			step = 36; phaseStart = now;
		}
		else if ( step == 36 && t >= 400 ) {
			Local::Check( "Esc : back to the wheel, the menu still open", !g_chooser && g_menu.IsOpen() );
			g_emoteWheels[0].slot[2] = FindEmoteByName( "Idle" );   // Not a favourite : the list goes to All, on it.
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 37; phaseStart = now;
		}
		else if ( step == 37 && t >= 2500 ) {
			Local::Check( "the list starts on the slot's emote (in All), the preview plays it", g_emoteCategory == 1 && g_previewWant == FindEmoteByName( "Idle" ) && g_emotePreview && g_viewerPeer && g_viewerPeer->puppet.beast );
			RequestSnapshot( "emote_9_chooser" );
			InterlockedIncrement( &g_menuKeys[MK_PGDN] );
			step = 38; phaseStart = now;
		}
		else if ( step == 38 && t >= 1500 ) {
			Local::Check( "Page Down : further down the list, the preview follows", g_listCursor > 8 && g_previewWant != FindEmoteByName( "Idle" ) );
			RequestSnapshot( "emote_10_pagedown" );
			// The mouse wheel (a real message to the game window), the pointer over the list : a notch down.
			g_testWheelFrom = g_listScroll;
			g_menu.ListCenter( &g_testMouse.x, &g_testMouse.y );
			g_testMouse.active = true; g_testMouse.down = false;
			PostMessageA( *HWND_GAME_WINDOW, WM_MOUSEWHEEL, MAKEWPARAM( 0, (WORD) (SHORT) -WHEEL_DELTA ), 0 );
			step = 380; phaseStart = now;
		}
		else if ( step == 380 && t >= 600 ) {
			mp_log( "[AT] Emote : wheel, the list's top %d -> %d, current %d.\n", g_testWheelFrom, g_listScroll, g_listCursor );
			Local::Check( "the mouse wheel scrolls the list, the row under the pointer is the current one",
				g_listScroll == g_testWheelFrom + 3 && g_listCursor >= g_listScroll + 3 && g_listCursor <= g_listScroll + 4 );
			g_testMouse.active = false;
			g_listCursor = 0;   // Back to the top ("Empty slot"), then Up : out of the list, to Category, then Search.
			InterlockedIncrement( &g_menuKeys[MK_UP] );
			step = 39; phaseStart = now;
		}
		else if ( step == 39 && t >= 300 ) { InterlockedIncrement( &g_menuKeys[MK_UP] ); step = 40; phaseStart = now; }
		else if ( step == 40 && t >= 300 ) { InterlockedIncrement( &g_menuKeys[MK_ACCEPT] ); step = 41; phaseStart = now; }
		else if ( step == 41 && t >= 300 ) {
			Local::Check( "Enter on Search : typing", g_menu.IsTyping() );
			for ( const char* c = "Dizzy W"; *c; c++ ) AddTyped( *c );
			step = 42; phaseStart = now;
		}
		else if ( step == 42 && t >= 300 ) {
			Local::Check( "typed : it searches as it goes", strcmp( g_emoteSearch, "Dizzy W" ) == 0 );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 43; phaseStart = now;
		}
		else if ( step == 43 && t >= 300 ) { InterlockedIncrement( &g_menuKeys[MK_DOWN] ); step = 44; phaseStart = now; }
		else if ( step == 44 && t >= 300 ) { InterlockedIncrement( &g_menuKeys[MK_DOWN] ); step = 45; phaseStart = now; }
		else if ( step == 45 && t >= 300 ) { InterlockedIncrement( &g_menuKeys[MK_DOWN] ); step = 46; phaseStart = now; }
		else if ( step == 46 && t >= 1500 ) {
			Local::Check( "Down, Down, Down : the list, its first match", g_previewWant == dizzy );
			RequestSnapshot( "emote_11_search" );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 47; phaseStart = now;
		}
		else if ( step == 47 && t >= 400 ) {
			Local::Check( "Enter : it's in the slot, back to the wheel", g_emoteWheels[0].slot[2] == dizzy && !g_chooser );
			RequestSnapshot( "emote_12_chosen" );
			MakeDefaultWheel( 0 );
			InterlockedIncrement( &g_menuKeys[MK_BACK] );
			step = 48; phaseStart = now;
		}
		else if ( step == 48 && t >= 1000 ) {
			Local::Check( "Esc closes the menu, the preview's puppet is parked", !g_menu.IsOpen() && !g_emotePreview && g_parkedPeer );
			RequestSnapshot( "emote_13_closed" );
			step = 49; phaseStart = now;
		}
		// Harry's idle variations : bored at once (his time idle past when he'd get bored), he stays idle.
		else if ( step == 49 && t >= 200 ) {
			uint8_t* h = (uint8_t*) harry;
			bool idle = *(int16_t*) (h + HARRY_STATE) == HARRY_STATE_IDLE;
			if ( idle || t >= 5000 ) {   // Else not standing yet.
				if ( idle ) *(float*) (h + HARRY_STATE_TIME) = *(float*) (h + HARRY_IDLE_BORED) + 1.0F;
				Local::Check( "Harry stands idle", idle );
				step = 50; phaseStart = now;
			}
		}
		else if ( step == 50 ) {
			int16_t state = *(int16_t*) ((uint8_t*) harry + HARRY_STATE);
			bool variation = state > HARRY_STATE_IDLE && state <= HARRY_LAST_IDLE_VARIATION;
			if ( variation || t >= 1500 ) {
				mp_log( "[AT] Emote : Harry's state %d, %.1f s idle.\n", state, *(float*) ((uint8_t*) harry + HARRY_STATE_TIME) );
				Local::Check( "bored, Harry plays no idle variation", !variation );
				InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
			}
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
