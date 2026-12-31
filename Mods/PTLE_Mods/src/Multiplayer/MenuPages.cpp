#include "MenuPages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Render.h"
#include "Characters.h"
#include "Input.h"
#include "MenuPad.h"
#include "pages/Pages.h"

#include "version.h"
#include "overlay.h"
#include "menu.h"
#include "levels/LevelHud.h"
#include "levels/LevelsMenu.h"
#include "tests.h"

#include <Windows.h>

#include <math.h>
#include <string.h>


// --------------------------------------------------------------------------------
// The menu (F1).
// --------------------------------------------------------------------------------

Menu g_menu;

static const char MENU_PLAYBACKDELAY_DESC[] =
	"How far behind live the others are shown. Auto : as much as each one's connection needs, up to half a second "
	"(the Players page shows it). Shorter : closer to live, but jerkier on a bad connection. Longer : smoother.";

static const char MENU_NAMETAGSFADE_DESC[] =
	"How far from the camera the others' names start to fade. The players themselves stay in view.";

static const char MENU_NAMETAGSGONE_DESC[] =
	"How far from the camera the others' names are gone completely.";

// The menu's input this frame : its keys, typed text, the clipboard, the mouse (in
// the overlay's pixels : the window may be scaled) and the wheel. False : the game
// hides Windows' pointer, so the menu draws its own.
static bool ReadMenuInput( MenuInput& in, float sw, float sh )
{
	ZeroMemory( &in, sizeof(in) );
	in.up = InterlockedExchange( &g_menuKeys[MK_UP], 0 );
	in.down = InterlockedExchange( &g_menuKeys[MK_DOWN], 0 );
	in.left = InterlockedExchange( &g_menuKeys[MK_LEFT], 0 );
	in.right = InterlockedExchange( &g_menuKeys[MK_RIGHT], 0 );
	in.accept = InterlockedExchange( &g_menuKeys[MK_ACCEPT], 0 );
	in.back = InterlockedExchange( &g_menuKeys[MK_BACK], 0 );
	in.nextPage = InterlockedExchange( &g_menuKeys[MK_NEXT], 0 );
	in.prevPage = InterlockedExchange( &g_menuKeys[MK_PREV], 0 );
	in.del = InterlockedExchange( &g_menuKeys[MK_DELETE], 0 );
	in.pageUp = InterlockedExchange( &g_menuKeys[MK_PGUP], 0 );
	in.pageDown = InterlockedExchange( &g_menuKeys[MK_PGDN], 0 );
	in.shiftLeft = InterlockedExchange( &g_menuKeys[MK_SLEFT], 0 );
	in.shiftRight = InterlockedExchange( &g_menuKeys[MK_SRIGHT], 0 );
	static char typed[64], pasted[128];
	TakeTyped( typed, sizeof(typed) );
	in.typed = typed[0] ? typed : 0;
	in.copy = InterlockedExchange( &g_menuCopy, 0 ) != 0;
	if ( InterlockedExchange( &g_menuPaste, 0 ) && ReadClipboard( pasted, sizeof(pasted) ) ) in.pasted = pasted;

	// The mouse, in the overlay's pixels (the window may be scaled).
	bool cursorShown = true;
	if ( !TestMenuInput(&in, pasted, sizeof(pasted)) ) {
		HWND wnd = *HWND_GAME_WINDOW;
		POINT p;
		RECT rc;
		if ( wnd && GameHasFocus() && GetCursorPos(&p) && ScreenToClient(wnd, &p) && GetClientRect(wnd, &rc) && rc.right > 0 && rc.bottom > 0 ) {
			in.mouseX = p.x * sw / rc.right;
			in.mouseY = p.y * sh / rc.bottom;
			in.mouseInside = p.x >= 0 && p.y >= 0 && p.x < rc.right && p.y < rc.bottom;
			in.mouseDown = in.mouseInside && (GetAsyncKeyState( VK_LBUTTON ) & 0x8000) != 0;
		}
		CURSORINFO ci;
		ci.cbSize = sizeof(ci);
		cursorShown = GetCursorInfo( &ci ) && (ci.flags & CURSOR_SHOWING);
	}
	static float lastX = -1.0F, lastY = -1.0F;
	static bool lastDown = false;
	in.mouseMoved = in.mouseInside && (in.mouseX != lastX || in.mouseY != lastY);
	in.mouseClicked = in.mouseDown && !lastDown;
	if ( in.mouseClicked ) NoteMenuKeyboard();
	lastX = in.mouseX; lastY = in.mouseY; lastDown = in.mouseDown;

	// The wheel : whole notches (smaller steps add up).
	static LONG wheelRest = 0;
	wheelRest += InterlockedExchange( &g_menuWheel, 0 );
	in.wheel = wheelRest / WHEEL_DELTA;
	wheelRest -= in.wheel * WHEEL_DELTA;

	return cursorShown;
}

// Name tags, the player list and the playback delay.
static void DisplayPage()
{
	bool changed = false;
	g_menu.Section( "Name tags" );
	changed |= g_menu.Toggle( "Show name tags", &g_showTags, "The others' names, over their heads." );
	if ( g_menu.Slider("Start fading at", &g_tagFadeFrom, 0, TAG_FADE_MAX - TAG_FADE_STEP, TAG_FADE_STEP, MENU_NAMETAGSFADE_DESC) ) {
		if ( g_tagFadeTo < g_tagFadeFrom + TAG_FADE_STEP )
			g_tagFadeTo = g_tagFadeFrom + TAG_FADE_STEP;
		changed = true;
	}
	if ( g_menu.Slider("Gone at", &g_tagFadeTo, TAG_FADE_STEP, TAG_FADE_MAX, TAG_FADE_STEP, MENU_NAMETAGSGONE_DESC) ) {
		if ( g_tagFadeFrom > g_tagFadeTo - TAG_FADE_STEP )
			g_tagFadeFrom = g_tagFadeTo - TAG_FADE_STEP;
		changed = true;
	}
	g_menu.Section( "Player list" );
	changed |= g_menu.Toggle( "Show while playing", &g_showList, "Keeps the list of players in the top right corner of the screen." );
	g_menu.Section( "The others' moves" );
	changed |= g_menu.Choice( "Playback delay", &g_delayIndex, DELAY_NAMES, countof(DELAY_NAMES), MENU_PLAYBACKDELAY_DESC );
	if ( changed ) SaveSettings();
}

// The menu's pages. Each setting is one row here.
void DrawMenu( float sw, float sh, float h )
{
	MenuInput in;
	const bool cursorShown = ReadMenuInput( in, sw, sh );

	if ( !g_menu.IsOpen() ) CancelBinding();
	if ( MenuWaitsForBinding() ) {   // Waiting for a key or a button : the menu doesn't get them.
		PollBinding();
		in.up = in.down = in.left = in.right = in.accept = in.back = in.nextPage = in.prevPage = 0;
		in.del = in.pageUp = in.pageDown = in.shiftLeft = in.shiftRight = in.wheel = 0;
		in.mouseClicked = false;
	}
	uint32_t statusColor;
	int ping;
	const char* status = RoomStatus( &statusColor, &ping );
	g_menu.SetNarrow( ChoosingEmote() );
	g_menu.SetPad( MenuUsedByPad() );
	g_menu.Begin( in, sw, sh, h, "Multiplayer", MP_VERSION, status, statusColor );
	if ( MenuWaitsForBinding() ) BindingFooter();
	if ( g_menu.Page( "Players", "See who's in the room and where they are.", ICON_PLAYERS ) )
		PlayersPage();
	if ( g_menu.Page("Connection", "Your name, the room you play in, and the server it's on.", ICON_CONNECTION) )
		ConnectionPage();
	else ConnectionPageLeft();   // (Shown again : what we joined with, not what was left typed.)
	g_menu.Group( "Appearance", ICON_APPEARANCE );
	if ( g_menu.Page("Outfits", CharacterId() ? "Friends without your custom skin see this outfit." : "Choose your outfit and customize Retro Harry's colors.") )
		OutfitsPage();
	if ( g_menu.Page("Custom skins", "Choose a skin and share it with your room.") )
		SkinMenu();
	g_menu.EndGroup();
	// Game modes : one page each, under a heading. One on at a time (g_gameMode); each
	// page's Enabled turns its own on, or all off.
	g_menu.Group( "Game modes", ICON_MODES );
	if ( g_menu.Page("Hide and seek", "Hiders hide, seekers find them. Your hide time adds up while you're a hider.") )
		HideAndSeekPage();
	if ( g_menu.Page("Prop hunt", "Props hide as things in the level, hunters find them. Their hide time adds up meanwhile.") )
		PropHuntPage();
	g_menu.EndGroup();
	bool emotes = g_menu.Page( "Emotes", ChoosingEmote() ? "Choose an emote for the slot." : "Your emote wheels : hold the wheel's key or button in the game, point, let go.", ICON_EMOTES );
	if ( emotes )
		EmotesPage();
	else EmotesPageLeft();
	if ( g_menu.Page("Display", "Name tags, the player list, and how the others move.", ICON_DISPLAY) )
		DisplayPage();
	if ( g_menu.Page("Controls", "Keys and buttons. Enter on one, then press the one to use.", ICON_CONTROLS) )
		ControlsPage();
	// Last : the levels aren't only for playing together, and may become a mod of their own.
	if ( g_menu.Page(LEVELS_PAGE_NAME, "Levels made for this mod. Pick one, and the room can join you in it.", ICON_LEVELS) )
		LevelsPage();
	else LevelsPageLeft();
	g_menu.End();
	InterlockedExchange( &g_menuTyping, g_menu.IsTyping() ? 1 : 0 );
	if ( const char* copy = g_menu.CopyText() )
		WriteClipboard( copy );

	// Our own pointer where the game hides Windows'.
	if ( in.mouseInside && !cursorShown ) {
		const float x = floorf( in.mouseX ), y = floorf( in.mouseY ), s = floorf( h * 0.75F );
		OverlayTriangle( x - 1.5F, y - 3.0F, x - 1.5F, y + s + 3.0F, x + s * 0.8F + 3.0F, y + s * 0.72F + 1.0F, 0xC0000000 );
		OverlayTriangle( x, y, x, y + s, x + s * 0.72F, y + s * 0.7F, 0xFFFFFFFF );
	}
}

// Tells the key handlers and the input polls whether the menu is open (it closes
// itself on Esc : this notices).
void SyncMenuOpen()
{
	bool open = g_menu.IsOpen();
	if ( (g_menuOpen != 0) == open ) return;

	if ( open )
		for ( int i = 0; i < MK_COUNT; i++ )
			InterlockedExchange( &g_menuKeys[i], 0 );

	InterlockedExchange( &g_menuOpen, open ? 1 : 0 );
	g_inputBlocked = open;
	mp_log( "[MP] Menu %s.\n", open ? "opened" : "closed" );
}

void SetMenuOpen( bool open )
{
	if ( open == g_menu.IsOpen() ) return;
	if ( open ) {
		LevelsPageLeft();   // (It may be the page shown first, again.)
		g_menu.Open( MenuUsedByPad() );
		if ( InvitationCardShown() ) g_menu.GoTo( LEVELS_PAGE_NAME );   // Its key was "F1 : join".
		g_wheelUi.open = false;
	}
	else {
		g_menu.Close();
	}
	SyncMenuOpen();
}
