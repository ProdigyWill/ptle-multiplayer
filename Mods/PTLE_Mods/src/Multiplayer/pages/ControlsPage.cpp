#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Input.h"
#include "Emotes.h"
#include "MenuPad.h"
#include "MenuPages.h"

#include "overlay.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>


// The bindings : the Controls page waits for the next key or button.
enum { BIND_NONE, BIND_BUTTON, BIND_KEY };
static int g_binding = BIND_NONE;
static bool g_bindArmed = false;   // Everything was let go since (the Enter that started it doesn't count).

static int* g_bindTarget = 0;      // The setting it goes in (g_swapButton, g_emoteKey, ...).

bool MenuWaitsForBinding() { return g_binding != BIND_NONE; }

static void StartBinding( int what, int* target ) { g_binding = what; g_bindTarget = target; g_bindArmed = false; }

// What a binding is for, in the log.
static const char* BindingName( const int* target )
{
	if ( target == &g_swapButton || target == &g_swapKey ) return "Role swap";
	if ( target == &g_listButton || target == &g_listKey ) return "Player list";
	if ( target == &g_menuButton ) return "Menu";
	return "Emote wheel";
}

// The player list's can be none, and the menu's its usual two buttons : Backspace while it waits.
static bool MayBeNone( const int* target ) { return target == &g_listButton || target == &g_listKey || target == &g_menuButton; }

// A Windows key's DirectInput code (its scan code, + 0x80 for the extended ones).
int VkToDik( int vk )
{
	switch ( vk ) {
	case VK_UP: return 0xC8; case VK_DOWN: return 0xD0; case VK_LEFT: return 0xCB; case VK_RIGHT: return 0xCD;
	case VK_RCONTROL: return 0x9D; case VK_RMENU: return 0xB8; case VK_INSERT: return 0xD2; case VK_DELETE: return 0xD3;
	case VK_HOME: return 0xC7; case VK_END: return 0xCF; case VK_PRIOR: return 0xC9; case VK_NEXT: return 0xD1;
	case VK_DIVIDE: return 0xB5; case VK_RSHIFT: return 0x36;
	}
	return (int) MapVirtualKeyA( vk, MAPVK_VK_TO_VSC ) & 0x7F;
}

const char* KeyName( int dik )
{
	static char name[4][40];
	static int next = 0;
	char* out = name[next++ & 3];
	LONG lp = ((dik & 0x7F) << 16) | ((dik & 0x80) ? (1 << 24) : 0);
	if ( dik <= 0 ) strcpy_s( out, 40, "None" );
	else if ( dik == 0x2A ) strcpy_s( out, 40, "Left Shift" );
	else if ( dik == 0x36 ) strcpy_s( out, 40, "Right Shift" );
	else if ( dik == 0x1D ) strcpy_s( out, 40, "Left Ctrl" );
	else if ( dik == 0x9D ) strcpy_s( out, 40, "Right Ctrl" );
	else if ( dik == 0x38 ) strcpy_s( out, 40, "Left Alt" );
	else if ( dik == 0xB8 ) strcpy_s( out, 40, "Right Alt" );
	else if ( !GetKeyNameTextA( lp, out, 40 ) ) sprintf_s( out, 40, "key %d", dik );
	return out;
}

void ButtonShortName( int button, char (&out)[40] )
{
	if ( button == 4 )      strcpy_s( out, "L1 / LB" );
	else if ( button == 5 ) strcpy_s( out, "R1 / RB" );
	else if ( button == 8 ) strcpy_s( out, "Select" );
	else sprintf_s( out, "Button %d", button + 1 );
}

const char* PadButtonName( int button )
{
	static char name[4][40];
	static int next = 0;
	char* out = name[next++ & 3];
	if ( button < 0 ) strcpy_s( out, 40, "None" );
	else if ( button == 4 ) strcpy_s( out, 40, "L1 / LB (button 5)" );
	else if ( button == 5 ) strcpy_s( out, 40, "R1 / RB (button 6)" );
	else if ( button == 8 ) strcpy_s( out, 40, "Select / Share (button 9)" );
	else sprintf_s( out, 40, "button %d", button + 1 );
	return out;
}

void PollBinding()
{
	if ( g_binding == BIND_NONE ) return;
	bool escape = (GetAsyncKeyState( VK_ESCAPE ) & 0x8000) != 0;
	bool backspace = (GetAsyncKeyState( VK_BACK ) & 0x8000) != 0;
	if ( g_bindArmed && backspace && MayBeNone( g_bindTarget ) ) {
		*g_bindTarget = -1;
		mp_log( "[MP] %s : none.\n", BindingName( g_bindTarget ) );
		g_binding = BIND_NONE;
		SaveSettings();
		return;
	}
	if ( g_binding == BIND_KEY ) {
		int down = -1;
		for ( int vk = 0x08; vk < 0xFF; vk++ ) {
			if ( vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || (vk >= VK_LBUTTON && vk <= VK_XBUTTON2 && vk != VK_CANCEL) ) continue;   // (Their left / right ones count.)
			if ( GetAsyncKeyState( vk ) & 0x8000 ) { down = vk; break; }
		}
		if ( !g_bindArmed ) { g_bindArmed = down < 0; return; }
		if ( g_padSeenAny && (g_gamepadSeen.rgbButtons[MenuBackButton()] & 0x80) ) { g_binding = BIND_NONE; return; }   // (Started with the controller by mistake.)
		if ( down < 0 ) return;
		if ( down == VK_ESCAPE ) { g_binding = BIND_NONE; return; }
		if ( down == VK_LEFT || down == VK_RIGHT || down == VK_UP || down == VK_DOWN ) return;   // They're the directions.
		*g_bindTarget = VkToDik( down );
		mp_log( "[MP] %s key : %s (%d).\n", BindingName( g_bindTarget ), KeyName( *g_bindTarget ), *g_bindTarget );
	}
	else {
		int down = -1;
		for ( int b = 0; g_padSeenAny && b < 32; b++ ) {
			if ( g_gamepadSeen.rgbButtons[b] & 0x80 ) {
				down = b;
				break;
			}
		}
		if ( !g_bindArmed ) {
			g_bindArmed = down < 0 && !escape;
			return;
		}
		if ( escape ) {
			g_binding = BIND_NONE;
			return;
		}
		if ( down < 0 ) return;
		*g_bindTarget = down;
		mp_log( "[MP] %s button : %d.\n", BindingName( g_bindTarget ), down + 1 );
	}
	g_binding = BIND_NONE;
	SaveSettings();
}

void CancelBinding()
{
	g_binding = BIND_NONE;
}

void BindingFooter()
{
	g_menu.SetKeys( "Esc : cancel", g_binding == BIND_KEY ? "Run : cancel" : "Esc : cancel" );
}

// What a binding row shows : the button or key, or that it's waiting for one.
static const char* BoundPad( int* target ) { return g_binding == BIND_BUTTON && g_bindTarget == target ? "Press a button" OVERLAY_ELLIPSIS : PadButtonName( *target ); }
static const char* BoundKey( int* target ) { return g_binding == BIND_KEY && g_bindTarget == target ? "Press a key" OVERLAY_ELLIPSIS : KeyName( *target ); }
static bool Waiting( int* target ) { return g_binding != BIND_NONE && g_bindTarget == target; }

// The keys and buttons : the fixed ones, and the ones that can be changed.
void ControlsPage()
{
	g_menu.Section( "Menu" );
	g_menu.Shortcut( "Open or close this menu", "F1" );
	char opens[80];
	MenuButtonName( opens );
	if ( g_menu.Button( "Open or close : controller", Waiting( &g_menuButton ) ? BoundPad( &g_menuButton ) : opens,
		"In the menu : the d-pad or the left stick moves, jump goes into a page and selects, run goes back, L1 and R1 change pages. "
		"Enter, then press a button to open it with that one alone (Backspace : the two buttons again).", Waiting( &g_menuButton ) ) ) StartBinding( BIND_BUTTON, &g_menuButton );
#ifdef PTLE_MP_DEVTOOLS
	g_menu.Shortcut( "Animation viewer ([ ] \\ ' and F11 inside it)", "F10" );
#endif
	g_menu.Section( "Game modes" );
	if ( g_menu.Button( "Swap roles : controller, hold", BoundPad( &g_swapButton ),
		"Hold it and press down on the d-pad to switch roles. A prop : left or right, a disguise; up, locked in place. "
		"Locked : the left stick moves it while you hold this, the d-pad alone turns, raises and lowers it. "
		"Enter, then press the button to use.", Waiting( &g_swapButton ) ) ) StartBinding( BIND_BUTTON, &g_swapButton );
	if ( g_menu.Button( "Swap roles : keyboard, hold", BoundKey( &g_swapKey ),
		"Hold it and press the down arrow to switch roles. A prop : left or right, a disguise; up, locked in place. "
		"Locked : the movement keys move it while you hold this, the arrows alone turn, raise and lower it. "
		"Enter, then press the key to use.", Waiting( &g_swapKey ) ) ) StartBinding( BIND_KEY, &g_swapKey );
	g_menu.Section( "Emote wheel" );
	if ( g_menu.Button( "Controller : hold", BoundPad( &g_emoteButton ),
		"Hold it for the emote wheel, point the right stick at an emote and let go to play it. R1 : the next wheel. "
		"Enter, then press the button to use.", Waiting( &g_emoteButton ) ) ) StartBinding( BIND_BUTTON, &g_emoteButton );
	if ( g_menu.Toggle( "Controller : needs R1 too", &g_emoteNeedsR1,
		"On : the wheel opens only with R1 held as well (the wheel's button + R1), so the button alone does nothing new. "
		"R1 pressed again while it's open : the next wheel." ) ) SaveSettings();
	if ( g_menu.Button( "Keyboard : hold", BoundKey( &g_emoteKey ),
		"Hold it for the emote wheel, point the mouse or the arrows at an emote (or press 1 - 8) and let go to play it. "
		"Tab : the next wheel. Enter, then press the key to use.", Waiting( &g_emoteKey ) ) ) StartBinding( BIND_KEY, &g_emoteKey );
	g_menu.Section( "Player list" );
	if ( g_menu.Button( "Show or hide : controller", BoundPad( &g_listButton ),
		"A press shows or hides the list of players while playing; the game doesn't get it. "
		"Enter, then press the button to use (Backspace : none).", Waiting( &g_listButton ) ) ) StartBinding( BIND_BUTTON, &g_listButton );
	if ( g_menu.Button( "Show or hide : keyboard", BoundKey( &g_listKey ),
		"A press shows or hides the list of players while playing; the game doesn't get it. "
		"Enter, then press the key to use (Backspace : none).", Waiting( &g_listKey ) ) ) StartBinding( BIND_KEY, &g_listKey );
}
