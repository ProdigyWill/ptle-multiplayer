// The F1 menu (PTLE_MP_MENUTEST=1) : keys, the mouse, a controller, and Harry standing still
// meanwhile.

#include "tests/autotest.h"

#include "Settings.h"
#include "Characters.h"
#include "Emotes.h"
#include "MenuPad.h"

#include "ptle/levels/level_info.h"
#include "version.h"

#ifdef PTLE_MP_EMBEDTESTS


// Settings from before the emote wheel moved off L1.
static bool OldWheelButtons()
{
	char ini[MAX_PATH];
	sprintf_s( ini, "%s\\old.ini", g_logDir );
	DeleteFileA( ini );
	const bool fresh = ReadWheelButton( ini, -1, 4 ) == 8;
	WritePrivateProfileStringA( "Keys", "EmoteButton", "4", ini );
	const bool moved = ReadWheelButton( ini, -1, 4 ) == 8;
	const bool taken = ReadWheelButton( ini, 8, 4 ) == 4;     // The player list has button 9.
	WritePrivateProfileStringA( "Keys", "EmoteButton", "6", ini );
	const bool chosen = ReadWheelButton( ini, -1, 4 ) == 6;
	WritePrivateProfileStringA( "Keys", "EmoteWheelButton", "4", ini );
	return fresh && moved && taken && chosen && ReadWheelButton( ini, -1, 4 ) == 4;   // Chosen since.
}

static const char TYPED_ROOM[] = "Test_room:1 @2";   // With characters a US layout's letters and digits don't make.

void StepMenu( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	// The menu : keys, the mouse, and Harry standing still meanwhile.
	case 600: {
		static Vector3f from;
		static int failures = 0;
		static const int START_DELAY = g_delayIndex;
		static const int START_FADE = g_tagFadeFrom;
		static uint8_t shirtBefore[3];
		static int downs = 0, fadeWas = 0, wheelWas = 0, walked = 0, jumpWas = 0;
		static int& JUMP_BINDING = ((int*) PAD_BINDINGS)[8];   // (As MenuPad.cpp's BIND_JUMP.)
		static const int LONG_NAME_SLOT = MAX_PEERS - 2;
		DWORD t = now - phaseStart;
		struct Local {
			static float Moved( EIHarry* h, const Vector3f& from ) {
				float dx = h->m_position.x - from.x, dy = h->m_position.y - from.y;
				return sqrtf( dx * dx + dy * dy );
			}
			static void Check( const char* what, bool ok ) {
				mp_log( "[AT] Menu : %s : %s\n", what, ok ? "ok" : "WRONG" );
				if ( !ok ) failures++;
			}
			static void HoldW() { InterlockedExchange( &g_holdMs, 1200 ); InterlockedExchange( &g_holdKey, 'W' ); }
			// A page showing, by its name; Tab (or Shift + Tab) as often as it takes to get to one.
			static bool On( const char* page ) { return g_menu.CurrentPage() >= 0 && g_menu.CurrentPage() == g_menu.PageIndex( page ); }
			static void TabTo( const char* page ) {
				const int presses = g_menu.PageIndex( page ) - g_menu.CurrentPage();
				InterlockedExchangeAdd( &g_menuKeys[presses > 0 ? MK_NEXT : MK_PREV], abs( presses ) );
			}
			static bool ModesOpen() { return g_menu.GroupOpen( g_menu.GroupIndex( "Game modes" ) ); }
			static bool LooksOpen() { return g_menu.GroupOpen( g_menu.GroupIndex( "Appearance" ) ); }
			static void PointAtPage( const char* page ) { g_menu.TabCenter( g_menu.PageIndex( page ), &g_testMouse.x, &g_testMouse.y ); }
			static bool TabShown( const char* page ) { float x, y; return g_menu.TabCenter( g_menu.PageIndex( page ), &x, &y ); }
			// Someone in the hide and seek table (only for its picture : nobody's online).
			static void AddPlayer( int slot, const char* name, uint32_t level, uint32_t hideMs, int mode = MODE_HIDE_AND_SEEK ) {
				PlayerInfo& p = g_players[slot];
				memset( &p, 0, sizeof(p) );
				strcpy_s( p.name, name );
				strcpy_s( p.version, MP_VERSION );
				p.level    = level;
				p.role     = ROLE_SEEKER;
				p.mode     = mode;
				p.hideMs   = hideMs;
				p.lastInfo = NetNowMs();
				p.present  = true;
			}
			// The controller : these buttons (-1 : none), the d-pad (-1 : let go) and the left stick.
			static void Pad( int a = -1, int b = -1, int hat = -1, LONG stickY = 0 ) {
				memset( g_testPad, 0, sizeof(g_testPad) );
				for ( int i = 0; i < 4; i++ ) *(DWORD*) (g_testPad + PAD_HAT + 4 * i) = 0xFFFFFFFF;
				if ( hat >= 0 ) *(DWORD*) (g_testPad + PAD_HAT) = (DWORD) hat;
				((DIJOYSTATE2*) g_testPad)->lY = stickY;
				if ( a >= 0 ) g_testPad[PAD_BUTTONS + a] = 0x80;
				if ( b >= 0 ) g_testPad[PAD_BUTTONS + b] = 0x80;
			}
			// The game's button for something (as MenuPad.cpp's).
			static int Bound( int bind ) { return ((const int*) PAD_BINDINGS)[bind] - 11; }
			// The arrow key JoyToKey makes of the d-pad.
			static void Arrow( int vk ) { SendMessageA( *HWND_GAME_WINDOW, WM_KEYDOWN, vk, 0 ); }
			// As Windows sends them to the game's window.
			static void Type( const char* text ) {
				for ( const char* c = text; *c; c++ ) SendMessageA( *HWND_GAME_WINDOW, WM_CHAR, (unsigned char) *c, 0 );
			}
		};
		switch ( step ) {
		case 0:
			step++; break;
		case 1:
			Local::Check( "the wheel's button, from older settings", OldWheelButtons() );
			InterlockedIncrement( &g_reqMenu ); step++; phaseStart = now; break;
		case 2:   // Open, on the first page.
			if ( t < 1000 ) break;
			Local::Check( "F1 opens it", g_menu.IsOpen() && Local::On( "Players" ) );
			RequestSnapshot( "menu_1_players" );
			Local::TabTo( "Hide and seek" ); step = 20; phaseStart = now; break;
		case 20:   // Game modes opened, on Hide and seek. Enter : enabled.
			if ( t < 700 ) break;
			g_gameMode = MODE_OFF;
			Local::Check( "Tab goes on to Hide and seek, under Game modes", Local::On( "Hide and seek" ) && Local::ModesOpen() );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] ); step = 24; phaseStart = now; break;
		case 24:   // Down to the role, right : a hider.
			if ( t < 400 ) break;
			Local::Check( "Enter on Enabled : Hide and seek on", g_gameMode == MODE_HIDE_AND_SEEK && g_menu.IsOpen() );
			InterlockedIncrement( &g_menuKeys[MK_DOWN] ); InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step = 25; phaseStart = now; break;
		case 25:
			if ( t < 400 ) break;
			Local::Check( "Right on the role : a hider", g_hsMyRole == ROLE_HIDER );
			InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step = 26; phaseStart = now; break;
		case 26:
			if ( t < 400 ) break;
			Local::Check( "Right again : a seeker", g_hsMyRole == ROLE_SEEKER );
			Local::Check( "Left Shift's key code and name", VkToDik( VK_LSHIFT ) == 0x2A && strcmp( KeyName( 0x2A ), "Left Shift" ) == 0 && VkToDik( VK_RCONTROL ) == 0x9D );
			g_gameMode = MODE_OFF;
			InterlockedIncrement( &g_menuKeys[MK_NEXT] ); step = 21; phaseStart = now; break;
		case 21:   // Tab : Prop hunt, still under Game modes. Enter : enabled.
			if ( t < 700 ) break;
			Local::Check( "Tab goes to Prop hunt (still under Game modes)", Local::On( "Prop hunt" ) && Local::ModesOpen() );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] ); step = 22; phaseStart = now; break;
		case 22:   // Down to the role, right : a prop.
			if ( t < 400 ) break;
			Local::Check( "Enter on Enabled : Prop hunt on", g_gameMode == MODE_PROP_HUNT && g_menu.IsOpen() );
			InterlockedIncrement( &g_menuKeys[MK_DOWN] ); InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step = 23; phaseStart = now; break;
		case 23:
			if ( t < 400 ) break;
			Local::Check( "Right on the role : a prop", g_hsMyRole == ROLE_HIDER );
			RequestSnapshot( "menu_1a_prop_hunt" );
			step = 110; phaseStart = now; break;
		case 110:   // A full room : more than the page holds.
			if ( t < 400 ) break;
			Local::Check( "alone, the page fits", g_menu.BelowView() == 0.0F );
			for ( int i = 1; i < MAX_PEERS; i++ ) {
				char name[16];
				sprintf_s( name, "Player %d", i + 1 );
				Local::AddPlayer( i, name, levelCRC::BITTENBINDER_CAMP, i * 61000, MODE_PROP_HUNT );
			}
			step = 111; phaseStart = now; break;
		case 111:   // Down : the last row (Reset my timer), then the players under it.
			if ( t < 400 ) break;
			Local::Check( "8 players : there's more below", g_menu.BelowView() > 0.0F );
			RequestSnapshot( "menu_1a2_prop_hunt_full" );
			downs = 0;
			step = 112; phaseStart = now; break;
		case 112:
			if ( t < 300 ) break;
			if ( g_menu.BelowView() > 0.0F && downs < 10 ) {
				InterlockedIncrement( &g_menuKeys[MK_DOWN] );
				downs++;
				phaseStart = now;
				break;
			}
			Local::Check( "Down goes on to the last player, the last row still selected", g_menu.BelowView() == 0.0F && downs > 1 && g_menu.CurrentRow() == 2 );
			RequestSnapshot( "menu_1a3_prop_hunt_end" );
			step = 113; phaseStart = now; break;
		case 113:
			if ( t < 400 ) break;
			InterlockedIncrement( &g_menuKeys[MK_DOWN] );
			step = 114; phaseStart = now; break;
		case 114: {
			if ( t < 600 ) break;
			float x, y;
			Local::Check( "Down again : the first row, in view", g_menu.CurrentRow() == 0 && g_menu.RowCenter( 0, &x, &y ) && g_menu.BelowView() > 0.0F );
			InterlockedIncrement( &g_menuKeys[MK_PGDN] );   // Enabled goes out of view.
			step = 115; phaseStart = now; break;
		}
		case 115:
		case 117: {
			if ( t < 600 ) break;
			const bool wheel = step == 117;
			float x, y;
			Local::Check( wheel ? "the wheel : Enabled is out of view" : "Page Down : Enabled is out of view", !g_menu.RowCenter( 0, &x, &y ) );
			Local::Check( "and the row selected is one that shows", g_menu.RowCenter( g_menu.CurrentRow(), &x, &y ) );
			g_testMouse.active = false;
			InterlockedIncrement( &g_menuKeys[wheel ? MK_RIGHT : MK_ACCEPT] );
			step++; phaseStart = now; break;
		}
		case 116:
		case 118:
			if ( t < 400 ) break;
			Local::Check( step == 116 ? "Enter doesn't change it there" : "nor does Right", g_gameMode == MODE_PROP_HUNT );
			g_gameMode = MODE_PROP_HUNT;
			if ( step == 116 ) {   // The same with the mouse's wheel, over the page list.
				g_menu.FocusRow( 0 );
				Local::PointAtPage( "Players" );
				g_testMouse.active = true;
				step = 119;
			}
			else {
				for ( int i = 1; i < MAX_PEERS; i++ ) memset( &g_players[i], 0, sizeof(g_players[i]) );
				g_menu.FocusRow( 1 );   // Back on the role.
				step = 18;
			}
			phaseStart = now; break;
		case 119:
			if ( t < 400 ) break;
			InterlockedExchangeAdd( &g_menuWheel, -5 * WHEEL_DELTA );
			step = 117; phaseStart = now; break;
		case 18:   // Up to Enabled, Enter : off, and a hunter again.
			if ( t < 400 ) break;
			InterlockedIncrement( &g_menuKeys[MK_UP] ); InterlockedIncrement( &g_menuKeys[MK_ACCEPT] ); step = 19; phaseStart = now; break;
		case 19:
			if ( t < 400 ) break;
			Local::Check( "Enabled off : prop hunt off, a hunter again", g_gameMode == MODE_OFF && g_hsMyRole == ROLE_SEEKER );
			Local::TabTo( "Outfits" ); step = 3; phaseStart = now; break;
		case 3:   // Appearance opens on Outfits. Visit Custom skins before editing Retro Harry.
			if ( t < 100 ) { g_myOutfit = RETRO_OUTFIT; break; }
			if ( t < 700 ) break;
			Local::Check( "Shift + Tab opens Outfits under Appearance, and closes Game modes", Local::On( "Outfits" ) && Local::LooksOpen() && !Local::ModesOpen()
				&& Local::TabShown( "Custom skins" ) && !Local::TabShown( "Hide and seek" ) && !Local::TabShown( "Prop hunt" ) );
			if ( GetEnvironmentVariableA("PTLE_MP_CHARACTERDIR", 0, 0) ) {
				Local::TabTo( "Custom skins" );
				step = 100;
			}
			else {
				for ( int i = 0; i < 3; i++ ) InterlockedIncrement( &g_menuKeys[MK_DOWN] );
				step = 30;
			}
			phaseStart = now;
			break;
		case 100:
		case 101:
		case 102:
		case 103:
		case 104: {
			// The local fixture folder has Orbit, Scout and a truncated skin.
			if ( t < 600 ) break;
			static const char* names[] = { "Off", "Orbit", "Scout", "Truncated", "Off" };
			static const int triangles[] = { 0, 6640, 3880, 0, 0 };
			int i = step - 100;
			if ( !i ) Local::Check( "Custom skins is under Appearance", Local::On( "Custom skins" ) && Local::LooksOpen() );
			Local::Check( names[i], !strcmp(CharacterName(), names[i]) && TestCharacterTriangles() == triangles[i]
				&& CharacterLoadFailed() == (i == 3) );
			if ( i == 1 ) {
				float x, y;
				Local::Check( "Rename is available for the selected skin", g_menu.RowCenter(1, &x, &y) );
				Local::Check( "Skin names reject paths, duplicates and reserved names", !SkinNameError("Sun Robot") &&
					SkinNameError("../Orbit") && SkinNameError("orbit") && SkinNameError("NUL") && SkinNameError("Off") &&
					SkinNameError(" Star") && SkinNameError("Star.") && SkinNameError("12345678901234567890123456789012") );
				char suggested[32];
				SuggestSkinName( suggested, "", "Kit" );
				Local::Check( "Default download name", !strcmp(suggested, "From Kit") );
			}
			// Capture the selection before sending the next key.
			static int captured = -1;
			if ( i != captured && (i == 1 || i == 2) ) {
				RequestSnapshot( i == 1 ? "menu_orbit" : "menu_scout" );
				captured = i;
				phaseStart = now;
				break;
			}
			if ( i < 4 ) {
				InterlockedIncrement( &g_menuKeys[MK_RIGHT] );
				step++;
			}
			else {
				InterlockedIncrement( &g_menuKeys[MK_PREV] );
				step = 105;
			}
			phaseStart = now;
			break;
		}
		case 105:
			if ( t < 350 ) break;
			Local::Check( "Back to Outfits", Local::On( "Outfits" ) );
			for ( int j = 0; j < 3; j++ ) InterlockedIncrement( &g_menuKeys[MK_DOWN] );
			step = 30; phaseStart = now; break;
		case 30:
			if ( t < 300 ) break;
			memcpy( shirtBefore, g_myColors[RETRO_SHIRT], 3 );
			InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step = 31; phaseStart = now; break;
		case 31:   // Skip Custom skins to reach Display.
			if ( t < 500 ) break;
			Local::Check( "Right picks the next shirt colour", memcmp( g_myColors[RETRO_SHIRT], shirtBefore, 3 ) != 0 );
			RequestSnapshot( "menu_1b_appearance" );
			step = 34; phaseStart = now; break;
		case 34:   // Down three times : the shirt's colour row. A pasted hex code.
			if ( t < 300 ) break;
			for ( int i = 0; i < 3; i++ ) InterlockedIncrement( &g_menuKeys[MK_DOWN] );
			step = 35; phaseStart = now; break;
		case 35:
			if ( t < 300 ) break;
			strcpy_s( g_testPaste, "#123456" );
			step = 36; phaseStart = now; break;
		case 36:   // Enter, then typed : "10, 20, 30".
			if ( t < 300 ) break;
			Local::Check( "Pasting #123456 sets the shirt", g_myColors[RETRO_SHIRT][0] == 0x12 && g_myColors[RETRO_SHIRT][1] == 0x34 && g_myColors[RETRO_SHIRT][2] == 0x56 );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 37; phaseStart = now; break;
		case 37:
			if ( t < 300 ) break;
			Local::Check( "Enter starts typing", g_menu.IsTyping() );
			for ( const char* c = "10, 20, 30"; *c; c++ ) AddTyped( *c );
			step = 38; phaseStart = now; break;
		case 38:
			if ( t < 300 ) break;
			RequestSnapshot( "menu_1c_typing" );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 39; phaseStart = now; break;
		case 39:
			if ( t < 400 ) break;
			Local::Check( "Typing 10, 20, 30 sets it", !g_menu.IsTyping() && g_myColors[RETRO_SHIRT][0] == 10 && g_myColors[RETRO_SHIRT][1] == 20 && g_myColors[RETRO_SHIRT][2] == 30 );
			RequestSnapshot( "menu_1d_colour" );
			step = 33; phaseStart = now; break;
		case 33:
			if ( t < 300 ) break;
			Local::TabTo( "Display" ); step = 32; phaseStart = now; break;
		case 32:
			if ( t < 700 ) break;
			Local::Check( "Tab goes on to Display", Local::On( "Display" ) );
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] ); step = 4; phaseStart = now; break;
		case 4:   // Down four times, right : the next playback delay.
			if ( t < 600 ) break;
			Local::Check( "Enter turns name tags off", !g_showTags );
			for ( int i = 0; i < 4; i++ ) InterlockedIncrement( &g_menuKeys[MK_DOWN] );
			step++; phaseStart = now; break;
		case 5:
			if ( t < 300 ) break;
			InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step++; phaseStart = now; break;
		case 6:   // Up three times, right : name tags start fading further away.
			if ( t < 500 ) break;
			Local::Check( "Right changes the playback delay", g_delayIndex == (START_DELAY + 1) % countof(DELAY_CHOICES) );
			for ( int i = 0; i < 3; i++ ) InterlockedIncrement( &g_menuKeys[MK_UP] );
			step = 61; phaseStart = now; break;
		case 61:
			if ( t < 300 ) break;
			InterlockedIncrement( &g_menuKeys[MK_RIGHT] ); step = 62; phaseStart = now; break;
		case 62:   // W held with the menu open : Harry stays.
			if ( t < 500 ) break;
			Local::Check( "Right moves where name tags start fading", g_tagFadeFrom == START_FADE + TAG_FADE_STEP && g_tagFadeTo > g_tagFadeFrom );
			RequestSnapshot( "menu_2_display" );
			from = harry->m_position; Local::HoldW(); step = 7; phaseStart = now; break;
		case 7:   // The mouse : click Controls' tab.
			if ( t < 1800 ) break;
			Local::Check( "Harry stays put while it's open", Local::Moved( harry, from ) < 0.5F );
			Local::PointAtPage( "Controls" );
			g_testMouse.active = true; g_testMouse.down = true; step++; phaseStart = now; break;
		case 8:   // Then the first row of the second page (name tags back on).
			if ( t < 500 ) break;
			g_testMouse.down = false;
			Local::Check( "Clicking a tab opens its page", Local::On( "Controls" ) );
			RequestSnapshot( "menu_3_keys" );
			step = 80; phaseStart = now; break;
		case 80:   // Click Game modes : it opens, on Hide and seek.
			if ( t < 500 ) break;
			g_menu.GroupCenter( g_menu.GroupIndex( "Game modes" ), &g_testMouse.x, &g_testMouse.y ); g_testMouse.down = true; step = 81; phaseStart = now; break;
		case 81:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 600 ) break;
			Local::Check( "Clicking Game modes opens it, on Hide and seek", Local::ModesOpen() && Local::On( "Hide and seek" ) );
			g_gameMode = MODE_HIDE_AND_SEEK;   // For the picture : the whole page,
			Local::AddPlayer( LONG_NAME_SLOT, "Somebody With A Very Long Name", levelCRC::ST_CLAIRE_EXCAVATION_CAMP_NIGHT, 0 );   // and long names, cut short
			Local::AddPlayer( LONG_NAME_SLOT + 1, "Blupee", levelCRC::BITTENBINDER_CAMP, 3723000 );                               // or not.
			step = 82; phaseStart = now; break;
		case 82:
			if ( t < 400 ) break;
			RequestSnapshot( "menu_1i_gamemodes" );
			step = 87; phaseStart = now; break;
		case 87:   // (The picture is taken a few frames later.)
			if ( t < 500 ) break;
			Local::PointAtPage( "Players" ); g_testMouse.down = true;   // The players too.
			step = 85; phaseStart = now; break;
		case 85:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 700 ) break;
			RequestSnapshot( "menu_1k_players" );
			step = 88; phaseStart = now; break;
		case 88:
			if ( t < 300 ) break;
			Local::PointAtPage( "Hide and seek" ); g_testMouse.down = true;   // Back to Hide and seek.
			step = 86; phaseStart = now; break;
		case 86:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 600 ) break;
			step = 83; phaseStart = now; break;
		case 83:   // Click it again : closed, no page showing.
			if ( t < 400 ) break;
			g_gameMode = MODE_OFF;
			for ( int i = LONG_NAME_SLOT; i < LONG_NAME_SLOT + 2; i++ ) memset( &g_players[i], 0, sizeof(g_players[i]) );
			g_menu.GroupCenter( g_menu.GroupIndex( "Game modes" ), &g_testMouse.x, &g_testMouse.y ); g_testMouse.down = true; step = 84; phaseStart = now; break;
		case 84:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 600 ) break;
			Local::Check( "Clicking Game modes again closes it, no page showing", !Local::ModesOpen() && g_menu.CurrentPage() < 0 );
			RequestSnapshot( "menu_1j_no_page" );
			step = 9; phaseStart = now; break;
		case 9:
			if ( t < 500 ) break;
			Local::PointAtPage( "Display" ); g_testMouse.down = true; step++; phaseStart = now; break;
		case 10:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 500 ) break;
			g_menu.RowCenter( 0, &g_testMouse.x, &g_testMouse.y );   // The first row.
			g_testMouse.down = true; step++; phaseStart = now; break;
		case 11:   // The Connection page : another room.
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 600 ) break;
			Local::Check( "Clicking a row changes it (name tags back on)", g_showTags );
			RequestSnapshot( "menu_4_mouse" );
			Local::PointAtPage( "Connection" ); g_testMouse.down = true;
			step = 90; phaseStart = now; break;
		case 90:   // Its Room field (the second row) : clicked, emptied, typed.
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 600 ) break;
			Local::Check( "Clicking Connection opens it", Local::On( "Connection" ) );
			g_menu.RowCenter( 1, &g_testMouse.x, &g_testMouse.y ); g_testMouse.down = true;
			step = 91; phaseStart = now; break;
		case 91:
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 500 ) break;
			Local::Check( "Clicking the Room field starts typing", g_menu.IsTyping() );
			for ( int i = 0; i < 20; i++ ) Local::Type( "\b" );
			Local::Type( TYPED_ROOM );
			step = 92; phaseStart = now; break;
		case 92:   // Enter, then Join (the fifth row : Name, Room, Server, Use the default server, Join).
			if ( t < 400 ) break;
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			step = 93; phaseStart = now; break;
		case 93:
			if ( t < 400 ) break;
			RequestSnapshot( "menu_7_connection" );
			g_menu.RowCenter( 4, &g_testMouse.x, &g_testMouse.y ); g_testMouse.down = true;
			step = 94; phaseStart = now; break;
		case 94:   // Esc closes it; Harry walks again.
			if ( t < 300 ) break;
			g_testMouse.down = false;
			if ( t < 800 ) break;
			Local::Check( "Join : in the room typed, still offline", strcmp( g_roomName, TYPED_ROOM ) == 0 && !g_networked && g_transport );
			g_testMouse.active = false;
			SendKey( VK_ESCAPE, true );   // Still held as the menu closes : the game mustn't take it (the pause book).
			InterlockedIncrement( &g_menuKeys[MK_BACK] ); step = 12; phaseStart = now; break;
		case 12:
			if ( t < 500 ) break;
			SendKey( VK_ESCAPE, false );
			if ( t < 1000 ) break;
			Local::Check( "Esc closes it", !g_menu.IsOpen() );
			from = harry->m_position; Local::HoldW(); step++; phaseStart = now; break;
		case 13:
			if ( t < 1800 ) break;
			Local::Check( "Harry walks again once it's closed (no pause book from its Esc)", Local::Moved( harry, from ) > 1.0F );
			RequestSnapshot( "menu_5_closed" );
			g_showList = true;   // For a picture of what shows while playing : the player list, a message, hide and seek's box.
			g_gameMode = MODE_HIDE_AND_SEEK;
			Local::AddPlayer( LONG_NAME_SLOT, "Somebody With A Very Long Name", levelCRC::ST_CLAIRE_EXCAVATION_CAMP_NIGHT, 0 );
			Local::AddPlayer( LONG_NAME_SLOT + 1, "Blupee", levelCRC::BITTENBINDER_CAMP, 3723000 );
			Toast( "Blupee joined" );
			step++; phaseStart = now; break;
		case 14:
			if ( t < 900 ) break;
			RequestSnapshot( "menu_6_hud" );
			step++; phaseStart = now; break;
		case 15:
			if ( t < 500 ) break;
			g_showList = false;
			g_gameMode = MODE_OFF;
			for ( int i = LONG_NAME_SLOT; i < LONG_NAME_SLOT + 2; i++ ) memset( &g_players[i], 0, sizeof(g_players[i]) );
			g_delayIndex = START_DELAY;
			g_tagFadeFrom = START_FADE;
			g_listKey = 0x26;   // Then the player list's key (L) and button (the tenth) : a press shows or hides it.
			InterlockedExchange( &g_holdMs, 300 ); InterlockedExchange( &g_holdKey, 'L' );
			step++; phaseStart = now; break;
		case 16:
			if ( t < 1200 ) break;
			Local::Check( "The player list key shows the list", g_showList );
			g_listButton = 9;
			memset( g_testPad, 0, sizeof(g_testPad) );
			for ( int i = 0; i < 4; i++ ) *(DWORD*) (g_testPad + PAD_HAT + 4 * i) = 0xFFFFFFFF;
			g_testPad[PAD_BUTTONS + 9] = 0x80;
			g_testPadOn = true;
			step++; phaseStart = now; break;
		case 17:
			if ( t < 300 ) break;
			g_testPad[PAD_BUTTONS + 9] = 0;
			if ( t < 1000 ) break;
			Local::Check( "The player list button hides it", !g_showList );
			g_listKey = g_listButton = -1;
			// Then the menu with the controller. First with L1 for the emote wheel too (R1 + L1) : Select's still free.
			wheelWas      = g_emoteButton;
			g_emoteButton = g_swapButton;
			g_emoteNeedsR1 = true;
			Local::Pad( g_swapButton );
			step = 140; phaseStart = now; break;
		case 140:
			if ( t < 300 ) break;
			Local::Pad( g_swapButton, 8 );
			step = 141; phaseStart = now; break;
		case 141:
			if ( t < 600 ) break;
			Local::Check( "L1 + Select opens it with L1 for the emote wheel too", g_menu.IsOpen() && !g_wheelUi.open && MenuUsedByPad() );
			Local::Check( "on the page list", g_menu.OnPageList() );
			Local::Pad();
			g_menu.GoTo( "Players" );
			walked = 0;
			step = 148; phaseStart = now; break;
		case 148:   // From Players, which has nothing to select, through the pages : into Display, and back.
		case 149: {
			static const struct { int hat, button; const char* page; int row; bool list; const char* what; } WALK[] = {
				{ 18000, -1, "Connection",    0, true,  "the d-pad down on Players : Connection" },
				{ 18000, -1, "Outfits",       0, true,  "down again : Outfits" },
				{ 0,     -1, "Connection",    0, true,  "up : the page before" },
				{ 18000, -1, "Outfits",       0, true,  "down : Outfits" },
				{ 18000, -1, "Custom skins",  0, true,  "down : Custom skins" },
				{ 18000, -1, "Hide and seek", 0, true,  "down : Hide and seek" },
				{ 18000, -1, "Prop hunt",     0, true,  "down : Prop hunt" },
				{ 18000, -1, "Emotes",        0, true,  "down : Emotes" },
				{ 18000, -1, "Display",       0, true,  "down : Display" },
				{ 9000,  -1, "Display",       0, false, "right : on its first row" },
				{ 18000, -1, "Display",       1, false, "down : its second row" },
				{ -1,    11, "Display",       1, true,  "run : back to the page list" },
				{ 18000, -1, "Controls",      0, true,  "down : Controls" },
				{ -1,     8, "Controls",      0, false, "jump : into it" },
				{ -1,    11, "Controls",      0, true,  "run : back to the page list again" },
				{ 18000, -1, "Custom levels", 0, true,  "down : Custom levels, the last" },
				{ 18000, -1, "Players",       0, true,  "down : round to Players" },
			};
			if ( step == 148 ) {
				if ( t < 250 ) break;
				Local::Pad( WALK[walked].button >= 0 ? Local::Bound( WALK[walked].button ) : -1, -1, WALK[walked].hat );
				step = 149; phaseStart = now; break;
			}
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 250 ) break;
			Local::Check( WALK[walked].what, g_menu.IsOpen() && Local::On( WALK[walked].page ) && g_menu.CurrentRow() == WALK[walked].row && g_menu.OnPageList() == WALK[walked].list );
			if ( walked == 8 ) RequestSnapshot( "menu_7_page_list" );
			if ( ++walked < countof(WALK) ) step = 148;
			else {
				Local::Pad( g_swapButton );
				step = 142;
			}
			phaseStart = now; break;
		}
		case 142:
			if ( t < 300 ) break;
			Local::Pad( g_swapButton, 8 );
			step = 143; phaseStart = now; break;
		case 143:
			if ( t < 600 ) break;
			Local::Check( "and closes it", !g_menu.IsOpen() );
			g_emoteButton  = wheelWas;
			g_emoteNeedsR1 = false;
			g_menu.GoTo( "Display" );
			Local::Pad( g_swapButton );   // The usual buttons : L1 held...
			step = 120; phaseStart = now; break;
		case 120:   // ...and Select.
			if ( t < 300 ) break;
			Local::Pad( g_swapButton, g_emoteButton );
			step = 121; phaseStart = now; break;
		case 121:
			if ( t < 600 ) break;
			Local::Check( "L1 + Select opens it, without the emote wheel", g_menu.IsOpen() && !g_wheelUi.open && MenuUsedByPad() );
			Local::Pad();
			step = 122; phaseStart = now; break;
		case 122:   // The d-pad down, and the arrow key JoyToKey makes of it.
			if ( t < 300 ) break;
			Local::Check( "letting go of them changes nothing (Display, its first row)", Local::On( "Display" ) && g_menu.CurrentRow() == 0 );
			Local::Pad( -1, -1, 18000 );
			step = 123; phaseStart = now; break;
		case 123:
			if ( t < 60 ) break;
			Local::Arrow( VK_DOWN );
			step = 124; phaseStart = now; break;
		case 124:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "the d-pad down and its arrow key : one row", g_menu.CurrentRow() == 1 );
			fadeWas = g_tagFadeFrom;
			Local::Pad( -1, -1, 9000 );   // Right, held : the slider goes on.
			step = 125; phaseStart = now; break;
		case 125:
			if ( t < 900 ) break;
			Local::Pad();
			Local::Check( "Right held goes on and on", g_tagFadeFrom >= fadeWas + 4 * TAG_FADE_STEP );
			step = 126; phaseStart = now; break;
		case 126:   // The arrow key first, this time.
			if ( t < 400 ) break;
			Local::Arrow( VK_DOWN );
			Local::Pad( -1, -1, 18000 );
			step = 127; phaseStart = now; break;
		case 127:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "the arrow key, then the d-pad : one row", g_menu.CurrentRow() == 2 );
			Local::Check( "and the footer still says the controller's buttons", MenuUsedByPad() );
			Local::Pad( -1, -1, -1, 1000 );   // The left stick.
			step = 128; phaseStart = now; break;
		case 128:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "the left stick down : one row", g_menu.CurrentRow() == 3 );
			RequestSnapshot( "menu_8_pad" );
			Local::Pad();
			((DIJOYSTATE2*) g_testPad)->lRz = -1000;   // The right stick up, and the arrow key JoyToKey makes of it.
			step = 144; phaseStart = now; break;
		case 144:
			if ( t < 60 ) break;
			Local::Arrow( VK_UP );
			step = 145; phaseStart = now; break;
		case 145:
			if ( t < 100 ) break;
			Local::Check( "the right stick's arrow key : one row, the footer still the controller's", g_menu.CurrentRow() == 2 && MenuUsedByPad() );
			Local::Pad();
			step = 146; phaseStart = now; break;
		case 146:
			if ( t < 400 ) break;
			Local::Arrow( VK_DOWN );
			step = 147; phaseStart = now; break;
		case 147:
			if ( t < 200 ) break;
			Local::Check( "an arrow key of the keyboard's : one row, the footer the keyboard's", g_menu.CurrentRow() == 3 && !MenuUsedByPad() );
			g_showList = false;
			Local::Pad( Local::Bound( 8 ) );
			step = 129; phaseStart = now; break;
		case 129:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "jump selects", g_showList );
			g_showList = false;
			Local::Pad( 5 );
			step = 130; phaseStart = now; break;
		case 130:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "R1 : the next page", g_menu.CurrentPage() == g_menu.PageIndex( "Display" ) + 1 );
			Local::Pad( 4 );
			step = 131; phaseStart = now; break;
		case 131:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "L1 : the page before", Local::On( "Display" ) );
			g_menu.GoTo( "Hide and seek" );   // Then with jump on R1, and on L1.
			g_gameMode = MODE_OFF;
			jumpWas = JUMP_BINDING;
			step = 150; phaseStart = now; break;
		case 150:
		case 152:
			if ( t < 400 ) break;
			JUMP_BINDING = (step == 150 ? 5 : 4) + 11;
			Local::Pad( step == 150 ? 5 : 4 );
			step++; phaseStart = now; break;
		case 151:
		case 153:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			JUMP_BINDING = jumpWas;
			Local::Check( step == 151 ? "jump on R1 : it selects, and stays on the page" : "jump on L1 : the same",
				Local::On( "Hide and seek" ) && g_gameMode == (step == 151 ? MODE_HIDE_AND_SEEK : MODE_OFF) );
			if ( step == 151 ) {
				g_menu.GoTo( "Hide and seek" );
				g_gameMode = MODE_HIDE_AND_SEEK;
				step = 152;
			}
			else {
				g_gameMode = MODE_OFF;
				g_menu.GoTo( "Controls" );
				step = 132;
			}
			phaseStart = now; break;
		case 132:   // Its first row that changes : what opens the menu. Jump, then a button for it.
			if ( t < 400 ) break;
			Local::Pad( Local::Bound( 8 ) );
			step = 133; phaseStart = now; break;
		case 133:
			if ( t < 100 ) break;
			Local::Pad();
			if ( t < 400 ) break;
			Local::Check( "jump on what opens the menu : it waits for a button", MenuWaitsForBinding() );
			Local::Pad( Local::Bound( 11 ) );   // The button that goes back.
			step = 134; phaseStart = now; break;
		case 134:
			if ( t < 200 ) break;
			Local::Pad();
			if ( t < 500 ) break;
			Local::Check( "run chosen for it, and the menu doesn't go back with it", g_menuButton == Local::Bound( 11 ) && g_menu.IsOpen() );
			g_menuButton = -1;
			RequestSnapshot( "menu_9_pad_controls" );
			step = 135; phaseStart = now; break;
		case 135:
			if ( t < 400 ) break;
			Local::Pad( Local::Bound( 11 ) );
			step = 136; phaseStart = now; break;
		case 136:
			if ( t < 200 ) break;
			Local::Pad();
			if ( t < 500 ) break;
			Local::Check( "run goes to the page list", g_menu.IsOpen() && g_menu.OnPageList() );
			Local::Pad( Local::Bound( 11 ) );
			step = 137; phaseStart = now; break;
		case 137:
			if ( t < 200 ) break;
			Local::Pad();
			if ( t < 500 ) break;
			Local::Check( "run again closes it", !g_menu.IsOpen() );
			g_testPadOn = false;
			g_tagFadeFrom = START_FADE;
			InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
			break;
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
