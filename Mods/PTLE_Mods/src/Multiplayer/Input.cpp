#include "Input.h"

#include "Multiplayer.h"
#include "MenuPages.h"
#include "Render.h"

#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Placement.h"
#include "levels/LevelMusic.h"
#include "levels/LevelRace.h"
#include "tests.h"

#include "injector/injector.hpp"

#include <Windows.h>
#include <dinput.h>

#include <string.h>


// Swapping roles without the menu : hold the controller button or the key, then
// either direction of the d-pad or either arrow key (Multiplayer.ini, [Keys]
// RoleSwapButton, RoleSwapKey). While it's held, the d-pad and the arrows don't
// reach the game : no item comes out.
int g_swapButton = 4;            // DirectInput button : the fifth, L1 / LB.
int g_swapKey = 0x2A;            // DirectInput key code : Left Shift.

// Showing or hiding the player list without the menu ([Keys] PlayerListButton,
// PlayerListKey) : none by default, as the game uses every button. The one chosen
// doesn't reach the game.
int g_listButton = -1;
int g_listKey = -1;

// --------------------------------------------------------------------------------
// Hotkeys & menu typing.
// --------------------------------------------------------------------------------
// Key presses come from the game window's messages (GameWndProc_Hook) and are
// counted as requests, which the game's tick takes in HandleHotkeys().
volatile LONG g_reqMenu = 0;

volatile LONG g_menuKeys[MK_COUNT];          // Presses, counted as they come (ProcessMenuKey).
volatile LONG g_menuOpen = 0;                // For the key messages and the keyboard poll.

// Typing into the menu (a name, a colour) : characters from the key messages (PollTyping).
static SRWLOCK g_typedLock = SRWLOCK_INIT;
static char g_typedChars[64];
volatile LONG g_menuTyping = 0, g_menuPaste = 0, g_menuCopy = 0;

void AddTyped( char c )
{
	AcquireSRWLockExclusive( &g_typedLock );
	size_t n = strlen( g_typedChars );
	if ( n + 1 < sizeof(g_typedChars) ) { g_typedChars[n] = c; g_typedChars[n + 1] = 0; }
	ReleaseSRWLockExclusive( &g_typedLock );
}

void TakeTyped( char* out, size_t size )
{
	AcquireSRWLockExclusive( &g_typedLock );
	strcpy_s( out, size, g_typedChars );
	g_typedChars[0] = 0;
	ReleaseSRWLockExclusive( &g_typedLock );
}


static WNDPROC g_gameWndProc = 0;

static bool PollTyping( int vk );
static bool RecordMenuMouseWheel( short delta );

static void Keydown( int vk, bool repeat );
static bool MouseWheel( short delta );

// The game window's messages : key presses go to the hotkeys, the menu and its typing
// (and not to the game while the menu is open); the mouse wheel scrolls the menu.
static LRESULT CALLBACK GameWndProc_Hook( HWND wnd, UINT msg, WPARAM wp, LPARAM lp )
{
	switch ( msg )
	{
	case WM_KEYDOWN:
		Keydown( wp, (lp & 0x40000000) != 0 );   // Bit 30 : the key was already down (auto-repeat).
		if ( g_menuOpen )
			return 0;   // The menu has the keyboard.
		break;

	case WM_MOUSEWHEEL:
		if ( MouseWheel(GET_WHEEL_DELTA_WPARAM(wp)) )
			return 0;
		break;

	default:
		break;
	}
	return CallWindowProcA( g_gameWndProc, wnd, msg, wp, lp );
}

// TODO: late init
// Currently checked every tick.
void HookGameWindowProc()
{
	static bool installed = false;
	if ( installed ) return;

	HWND hwnd = *HWND_GAME_WINDOW;
	if ( !hwnd ) return;

	installed = true;

	g_gameWndProc = (WNDPROC) GetWindowLongPtrA( hwnd, GWLP_WNDPROC );
	SetWindowLongPtrA( hwnd, GWLP_WNDPROC, (LONG_PTR) GameWndProc_Hook );

	mp_log( "[MP] Game window 0x%.8X : mouse wheel hooked.\n", hwnd );
}


//
// Win32 clipboard utils.
//

bool ReadClipboard( char* out, size_t size )
{
	out[0] = 0;
	if ( !OpenClipboard( 0 ) ) return false;

	HANDLE h = GetClipboardData( CF_TEXT );
	const char* text = h ? (const char*) GlobalLock( h ) : 0;
	if ( text ) {
		strncpy_s( out, size, text, _TRUNCATE );
		GlobalUnlock( h );
	}
	CloseClipboard();
	return out[0] != 0;
}

void WriteClipboard( const char* text )
{
	size_t n = strlen( text ) + 1;
	HGLOBAL h = GlobalAlloc( GMEM_MOVEABLE, n );
	if ( !h ) return;

	memcpy( GlobalLock(h), text, n );
	GlobalUnlock( h );
	if ( OpenClipboard(0) ) {
		EmptyClipboard();
		if ( !SetClipboardData(CF_TEXT, h) )
			GlobalFree( h );
		CloseClipboard();
	}
	else
		GlobalFree( h );
}



// The keys that type : digits, letters (Shift : capitals), space, , . - ' # ( ) !, backspace.
static inline bool TypingAcceptedKey( int vk )
{
	return
		(vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
		|| vk == VK_SPACE || vk == VK_OEM_COMMA || vk == VK_OEM_PERIOD || vk == VK_OEM_MINUS || vk == VK_OEM_7 || vk == VK_BACK;
}

// A key pressed while the menu is open : Ctrl + V / C paste and copy; otherwise, when a
// text field is being typed in, the character it makes (a US layout). True if it's a
// key that types.
static bool PollTyping( int vk )
{
	if ( !IsMenuOpen() || !GameHasFocus() ) return false;

	const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

	if ( !TypingAcceptedKey(vk) ) return false;

	if ( ctrl ) {
		if ( vk == 'V' ) InterlockedIncrement( &g_menuPaste );
		if ( vk == 'C' ) InterlockedIncrement( &g_menuCopy );
	}
	else if ( g_menuTyping ) {
		char c = 0;
		if      ( vk == VK_OEM_COMMA )  c = ',';
		else if ( vk == VK_OEM_PERIOD ) c = '.';
		else if ( vk == VK_OEM_MINUS )  c = '-';
		else if ( vk == VK_OEM_7 )      c = '\'';
		else if ( vk == '1' && shift )  c = '!';
		else if ( vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9 ) c = (char) ('0' + vk - VK_NUMPAD0);
		else if ( vk == '3' && shift )  c = '#';
		else if ( vk == '9' && shift )  c = '(';
		else if ( vk == '0' && shift )  c = ')';
		else if ( vk >= 'A' && vk <= 'Z' ) c = (char) (vk - 'A' + (shift ? 'A' : 'a'));
		else c = (char) vk;
		AddTyped( c );
	}

	return true;
}

// In-game hotkeys.
volatile LONG g_reqViewer = 0, g_reqStar = 0, g_reqPrev = 0, g_reqNext = 0, g_reqPrev10 = 0, g_reqNext10 = 0,
g_reqReplay = 0, g_reqStarredOnly = 0, g_reqBrowser = 0;
volatile LONG g_harryTicks = 0;

// F1 (and, in developer builds, the animation viewer's keys) : a request for the
// game's tick, only while the game window is in front.
static void ProcessHotkey( int vk )
{
#ifdef PTLE_MP_DEVTOOLS
	// The animation viewer's keys (F10 opens it; F11 [ ] \ ' only matter while it's open),
	// and the disguise browser's (F9, then [ ]).
	static const int NUM_KEYS = 8;
	const int keys[NUM_KEYS] = { VK_F1, VK_F10, VK_F9, VK_F11, VK_OEM_4, VK_OEM_6, VK_OEM_5, VK_OEM_7 };
	const char* names[NUM_KEYS] = { "F1", "F10", "F9", "F11", "[", "]", "\\", "'" };
	volatile LONG* reqs[NUM_KEYS] = { &g_reqMenu,
		&g_reqViewer, &g_reqBrowser, &g_reqStar, &g_reqPrev, &g_reqNext, &g_reqReplay, &g_reqStarredOnly };
#else
	static const int NUM_KEYS = 1;   // (The animation viewer is for Debug builds only.)
	const int keys[NUM_KEYS] = { VK_F1 };
	const char* names[NUM_KEYS] = { "F1" };
	volatile LONG* reqs[NUM_KEYS] = { &g_reqMenu };
#endif

	for ( int i = 0; i < NUM_KEYS; i++ ) {
		if ( keys[i] != vk ) continue;

		if ( GameHasFocus() ) {
			volatile LONG* req = reqs[i];
			const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;   // Shift + [ ] : by ten.
			if ( shift && req == &g_reqPrev ) req = &g_reqPrev10;
			if ( shift && req == &g_reqNext ) req = &g_reqNext10;
			InterlockedIncrement( req );
			if ( i <= 5 ) mp_log( "[MP] %s pressed (Harry ticks so far : %ld).\n", names[i], g_harryTicks );
		}
		else if ( i <= 5 ) {
			mp_log( "[MP] %s ignored : game window not focused.\n", names[i] );
		}
	}
}

// The menu's keys, while it's open : counted in their MenuInput slot. With Shift, Tab
// and the arrows count as their Shift versions.
static void ProcessMenuKey( int vk, bool repeat )
{
	static const int NUM_MENU_VK = 10;
	static const int MENU_VK[NUM_MENU_VK] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_TAB, VK_DELETE, VK_PRIOR, VK_NEXT };
	static const int MENU_SLOT[NUM_MENU_VK] = { MK_UP, MK_DOWN, MK_LEFT, MK_RIGHT, MK_ACCEPT, MK_BACK, MK_NEXT, MK_DELETE, MK_PGUP, MK_PGDN };

	if ( !g_menuOpen || !GameHasFocus() ) return;

	const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
	for ( int i = 0; i < NUM_MENU_VK; i++ ) {
		if ( MENU_VK[i] != vk ) continue;

		const bool repeats = i < 4 || i >= 8;   // Held, the arrows and Page Up / Down repeat.
		if ( repeat && !repeats )
			continue;

		int slot = MENU_SLOT[i];
		if ( shift && slot == MK_NEXT ) slot = MK_PREV;
		if ( shift && slot == MK_LEFT ) slot = MK_SLEFT;
		if ( shift && slot == MK_RIGHT ) slot = MK_SRIGHT;
		InterlockedIncrement( &g_menuKeys[slot] );
	}
}

volatile LONG g_menuWheel = 0;          // WHEEL_DELTA a notch (a touchpad's steps can be smaller).
static bool RecordMenuMouseWheel( short delta )
{
	if ( g_menuOpen ) {
		InterlockedExchangeAdd( &g_menuWheel, delta );
		return true;
	}
	return false;
}

// Every key press (WM_KEYDOWN). repeat : the key is held (Windows' auto-repeat).
static void Keydown( int vk, bool repeat )
{
	if ( !repeat )   // Held, F1 would open and close the menu over and over.
		ProcessHotkey( vk );
	if ( !repeat && !IsMenuOpen() && GameHasFocus() )
		MusicToolKey( vk );
	ProcessMenuKey( vk, repeat );
	PollTyping( vk );
}
static bool MouseWheel( short delta )
{
	return RecordMenuMouseWheel( delta );
}



//
// Input hooks (keyboard + gamepad).
//


// The game polls the keyboard (0x6E8A80, called from 0x663BBE) through DirectInput
// in foreground mode : the keys down now at 0x940EC0, a frame earlier at 0x940C90
// (all up while the window isn't in front). In background autotests the keys come
// from the test instead, whatever window is in front.
static const int DIRECTINPUT_NUM_KEYS = 256;
static uint8_t* const g_directInputKeysCurrent = (uint8_t*) 0x940EC0;
static uint8_t* const g_directInputKeysLast = (uint8_t*) 0x940C90;

static const uint32_t POLL_KEYBOARD_CALL = 0x663BBE, POLL_GAMEPAD_CALL = 0x663BAD;

// The state is a DIJOYSTATE2 (0x110 bytes, 0x940B78 + index * 0x110; the game
// keeps the one before at 0x940DA8 + ...) : the d-pad is the hat at +0x20 (hundredths
// of a degree, 0xFFFF... : centred), the buttons at +0x30.
DIJOYSTATE2 g_gamepadSeen;          // The last state polled (the Keys page reads its buttons).
bool g_padSeenAny = false;

bool g_inputBlocked = false;          // Should all input to the game be blocked (e.g. when F1 menu brought up).

// Custom in-game handlers (when not in menu).
static void CustomGameInput_Keyboard( uint8_t* keys );
static void CustomGameInput_Gamepad( DIJOYSTATE2* pad );


// DirectInput key code of a virtual key (the arrows are "extended" keys).
uint8_t KeyToDIK( WORD vk )
{
	switch ( vk ) {
	case VK_UP:    return 0xC8;
	case VK_DOWN:  return 0xD0;
	case VK_LEFT:  return 0xCB;
	case VK_RIGHT: return 0xCD;
	}
	return (uint8_t) MapVirtualKeyA( vk, MAPVK_VK_TO_VSC );
}


// Keys and buttons held while the input was blocked, or down at the first poll after,
// stay hidden from the game until they're let go : otherwise the Esc (or B) that
// closes the menu reaches the game as a press the moment it closes (and Esc opens the
// pause book). (The menu may close before the game polls the key that closed it.)
static bool g_keyHeldBlocked[DIRECTINPUT_NUM_KEYS];
static bool g_buttonHeldBlocked[128];

static void HideHeldKeys( uint8_t* keys, bool* held, int count, bool* wasBlocked )
{
	for ( int i = 0; i < count; i++ ) {
		bool down = (keys[i] & 0x80) != 0;
		if ( g_inputBlocked || *wasBlocked ) held[i] = down;
		else if ( !down ) held[i] = false;
		if ( held[i] ) keys[i] = 0;
	}
	*wasBlocked = g_inputBlocked;
}

// Replaces the game's keyboard poll. While the menu is open the game sees no key;
// otherwise the emote and role swap keys take theirs out first.
static const auto POLL_KEYBOARD_ORIGINAL = (void (*)()) 0x6E8A80;
static void PollKeyboard_Hook()
{
	if ( !TestPollKeyboard(POLL_KEYBOARD_ORIGINAL, g_directInputKeysCurrent, g_directInputKeysLast) )
		POLL_KEYBOARD_ORIGINAL();

	static bool keysWereBlocked = false;
	HideHeldKeys( g_directInputKeysCurrent, g_keyHeldBlocked, DIRECTINPUT_NUM_KEYS, &keysWereBlocked );
	if ( g_inputBlocked ) {
		memset( g_directInputKeysCurrent, 0, DIRECTINPUT_NUM_KEYS );
	}
	else {
		CustomGameInput_Keyboard( g_directInputKeysCurrent );
		// (Not through HideHeldKeys : forward held at "Go!" has to count.)
		if ( HeldAtStart() ) memset( g_directInputKeysCurrent, 0, DIRECTINPUT_NUM_KEYS );
	}

	TestSawKeys( g_directInputKeysCurrent );
}

// The same for the controller. Returning 0 : the game sees no controller this frame.
static const auto POLL_GAMEPAD_ORIGINAL = (DIJOYSTATE2* (__cdecl*)(int)) 0x6E8660;
static DIJOYSTATE2* __cdecl PollGamepad_Hook( int index )
{
	DIJOYSTATE2* state = TestPollGamepad( index, POLL_GAMEPAD_ORIGINAL(index) );
	if ( !state ) return 0;

	memcpy( &g_gamepadSeen, state, sizeof(DIJOYSTATE2) );
	g_padSeenAny = true;

	static bool buttonsWereBlocked = false;
	HideHeldKeys( state->rgbButtons, g_buttonHeldBlocked, (int) sizeof(state->rgbButtons), &buttonsWereBlocked );
	if ( g_inputBlocked ) {
		return 0;
	}
	else {
		CustomGameInput_Gamepad( state );   // The game's (g_gamepadSeen stays as the controller is).
		TestSawGamepad( state );
		return HeldAtStart() ? 0 : state;
	}
}

// TODO: should be core.
void InstallInputHooks()
{
	static const uint8_t POLL_ORIGINAL[1] = { 0xE8 };
	if ( memcmp((void*) POLL_KEYBOARD_CALL, POLL_ORIGINAL, 1) == 0 )
		injector::MakeCALL( POLL_KEYBOARD_CALL, &PollKeyboard_Hook );
	else
		mp_log( "[MP] The keyboard poll call isn't what we expect : keys reach the game while the menu is open.\n" );

	static const uint8_t PAD_ORIGINAL[5] = { 0xE8, 0xAE, 0x4A, 0x08, 0x00 };   // call 0x6E8660.
	if ( memcmp( (void*) POLL_GAMEPAD_CALL, PAD_ORIGINAL, 5 ) == 0 )
		injector::MakeCALL( POLL_GAMEPAD_CALL, &PollGamepad_Hook );
	else
		mp_log( "[MP] The gamepad poll call isn't what we expect : the gamepad reaches the game while the menu is open.\n" );
}



// Role swap controls (see g_swapKey) : the swap key held, then an arrow. Down swaps
// the role (hide and seek, prop hunt). Prop hunt : left and right go through the
// disguises, up locks or frees the prop. From then until both are let go, the arrows
// are hidden from the game (no item comes out).
//
// The controller's d-pad can come as keys too (JoyToKey and the like map it to the item
// keys, numpad 5 and an arrow) : while the controller's swap button is in use, those keys
// are hidden from the game as well.
static const int KEY_BIND_ITEMS = 18;   // KEY_BINDINGS index (registry k0_18) : the item key, numpad 5.
static const DWORD PAD_GONE_MS = 250;   // No poll of it for this long : the controller is gone, and hides nothing.
static bool g_padSwapMasking = false;   // RoleSwap_Gamepad hides the d-pad now...
static DWORD g_padSwapAt = 0;           // ...since its last poll (GetTickCount).

static void RoleSwap_Keyboard( uint8_t* keys )
{
	if ( g_padSwapMasking && GetTickCount() - g_padSwapAt < PAD_GONE_MS ) {
		for ( int i = 0; i < 4; i++ )
			keys[DIK_ARROWS[i]] = 0;
		const int items = ((const int*) KEY_BINDINGS)[KEY_BIND_ITEMS];
		if ( items > 0 && items < 256 ) keys[items] = 0;
	}

	bool held = g_swapKey > 0 && g_swapKey < 256 && (keys[g_swapKey] & 0x80);
	bool left = (keys[0xCB] & 0x80) != 0, right = (keys[0xCD] & 0x80) != 0;
	bool up = (keys[0xC8] & 0x80) != 0, down = (keys[0xD0] & 0x80) != 0;
	bool any = false;
	for ( int i = 0; i < 4; i++ ) any |= (keys[DIK_ARROWS[i]] & 0x80) != 0;
	static bool wasLeft = false, wasRight = false, wasUp = false, wasDown = false, masking = false;
	if ( !PlayingRoles() ) {
		wasLeft = left;
		wasRight = right;
		wasUp = up;
		wasDown = down;
		masking = false;
		return;
	}
	if ( held && PlayingHs() && down && !wasDown )
		HsToggleRole( "keyboard" );
	if ( held && PlayingPropHunt() ) {
		if ( down && !wasDown ) PhToggleRole( "keyboard" );
		if ( left && !wasLeft ) PhCycleDisguise( -1, "keyboard" );
		if ( right && !wasRight ) PhCycleDisguise( 1, "keyboard" );
		if ( up && !wasUp ) PhToggleLock( "keyboard" );
	}
	wasLeft = left; wasRight = right; wasUp = up; wasDown = down;
	if ( held ) masking = true;
	if ( masking ) {
		if ( !held && !any )
			masking = false;
		else
			for ( int i = 0; i < 4; i++ )
				keys[DIK_ARROWS[i]] = 0;
	}
}

// The same with the controller (g_swapButton and the d-pad).
static void RoleSwap_Gamepad( DIJOYSTATE2* state )
{
	DWORD& hat = state->rgdwPOV[0];
	bool centred = LOWORD( hat ) == 0xFFFF;
	int dir = 0;   // -1 : left, 1 : right, 2 : down, 3 : up.
	if ( !centred && hat > 4500 && hat < 13500 ) dir = 1;
	if ( !centred && hat >= 13500 && hat <= 22500 ) dir = 2;
	if ( !centred && hat > 22500 && hat < 31500 ) dir = -1;
	if ( !centred && (hat >= 31500 || hat <= 4500) ) dir = 3;
	bool held = g_swapButton >= 0 && g_swapButton < 128 && (state->rgbButtons[g_swapButton] & 0x80);
	static int lastDir = 0;
	static bool masking = false;
	if ( !PlayingRoles() ) {
		lastDir = dir;
		masking = g_padSwapMasking = false;
		return;
	}
	if ( held && dir != lastDir ) {
		if ( PlayingHs() && dir == 2 ) HsToggleRole( "controller" );
		if ( PlayingPropHunt() && dir == 2 ) PhToggleRole( "controller" );
		if ( PlayingPropHunt() && (dir == -1 || dir == 1) ) PhCycleDisguise( dir, "controller" );
		if ( PlayingPropHunt() && dir == 3 ) PhToggleLock( "controller" );
	}
	lastDir = dir;
	if ( held ) masking = true;
	if ( masking ) {   // Until the d-pad is let go too : no item when the button goes first.
		if ( !held && centred ) masking = false;
		else hat = 0xFFFFFFFF;
	}
	g_padSwapMasking = masking;
	g_padSwapAt = GetTickCount();
}

// The player list key or button : a press shows or hides the list (F1's "Show
// while playing"), and it doesn't reach the game.
static void PlayerListPress( bool down, bool* wasDown, const char* from )
{
	if ( down && !*wasDown ) {
		g_showList = !g_showList;
		mp_log( "[MP] Player list %s (%s).\n", g_showList ? "shown" : "hidden", from );
		SaveSettings();
	}
	*wasDown = down;
}

static void PlayerList_Keyboard( uint8_t* keys )
{
	static bool wasDown = false;
	if ( g_listKey <= 0 || g_listKey >= 256 ) return;
	PlayerListPress( (keys[g_listKey] & 0x80) != 0, &wasDown, "keyboard" );
	keys[g_listKey] = 0;
}

static void PlayerList_Gamepad( DIJOYSTATE2* state )
{
	static bool wasDown = false;
	if ( g_listButton < 0 || g_listButton >= 128 ) return;
	PlayerListPress( (state->rgbButtons[g_listButton] & 0x80) != 0, &wasDown, "controller" );
	state->rgbButtons[g_listButton] = 0;
}

// Prop hunt's lock : like an emote's hold, every key but the camera's (and the role
// swap's) is kept from the game, so Harry stays where he is. The arrows turn, raise and
// lower the prop, and with the swap key the movement keys move it a little (Placement.h).
static const int KEY_BIND_MOVE = 0;           // KEY_BINDINGS index : the left stick's up, down, left, right.
static const int KEY_BIND_CAMERA = 14;        // The camera's two keys (L2, R2). Both held, the arrows look around.

static bool KeyBoundDown( const uint8_t* keys, int bind )
{
	const int k = ((const int*) KEY_BINDINGS)[bind];
	return k > 0 && k < 256 && (keys[k] & 0x80);
}

static void PropLock_Keyboard( uint8_t* keys )
{
	static bool moveReady = false;   // Locked while walking, the keys still held don't move the prop : let go first.
	if ( !PhHoldsHarry() ) {
		moveReady = false;
		return;
	}

	const bool swap = g_swapKey > 0 && g_swapKey < 256 && (keys[g_swapKey] & 0x80);
	float turn = 0.0F, x = 0.0F, y = 0.0F, z = 0.0F;
	if ( !KeyBoundDown( keys, KEY_BIND_CAMERA ) || !KeyBoundDown( keys, KEY_BIND_CAMERA + 1 ) ) {   // (RoleSwap_Keyboard hid them if they're its.)
		if ( keys[0xCB] & 0x80 ) turn -= 1.0F;
		if ( keys[0xCD] & 0x80 ) turn += 1.0F;
		if ( keys[0xC8] & 0x80 ) z += 1.0F;
		if ( keys[0xD0] & 0x80 ) z -= 1.0F;
		for ( int i = 0; i < 4; i++ )
			keys[DIK_ARROWS[i]] = 0;
	}
	if ( swap ) {
		if ( KeyBoundDown( keys, KEY_BIND_MOVE ) )     y += 1.0F;
		if ( KeyBoundDown( keys, KEY_BIND_MOVE + 1 ) ) y -= 1.0F;
		if ( KeyBoundDown( keys, KEY_BIND_MOVE + 2 ) ) x -= 1.0F;
		if ( KeyBoundDown( keys, KEY_BIND_MOVE + 3 ) ) x += 1.0F;
	}
	bool moving = false;
	for ( int i = 0; i < 4; i++ ) moving |= KeyBoundDown( keys, KEY_BIND_MOVE + i );
	if ( !moving ) moveReady = true;
	if ( !moveReady ) x = y = 0.0F;
	PhPlacementInput( false, turn, x, y, z );

	for ( int k = 1; k < 256; k++ )
		if ( k != g_swapKey && !KeyKeepsEmote( k ) ) keys[k] = 0;
}

// The same with the controller : the left stick as it was when the lock began (the
// left thumb was on the d-pad), no buttons but the camera's and the swap's, no d-pad. The
// d-pad turns, raises and lowers the prop, the swap button with the left stick moves it.
static const float NUDGE_STICK_MIN = 0.35F;   // Closer to the middle than this, the stick rests.

static void PropLock_Gamepad( DIJOYSTATE2* pad )
{
	static bool big = false;   // The axes go 0 .. 65535, not -1000 .. 1000 (as in Emote_Gamepad).
	if ( abs( pad->lX ) > 1100 || abs( pad->lY ) > 1100 ) big = true;

	static bool wasHeld = false, moveReady = false;   // (moveReady : as with the keyboard.)
	static LONG rest[2];
	const bool hold = PhHoldsHarry();
	if ( hold && !wasHeld ) {
		moveReady = false;
		rest[0] = pad->lX;
		rest[1] = pad->lY;
	}
	wasHeld = hold;
	if ( !hold ) return;

	const DWORD hat = pad->rgdwPOV[0];   // (Centred if the role swap took it.)
	float turn = 0.0F, x = 0.0F, y = 0.0F, z = 0.0F;
	if ( LOWORD( hat ) != 0xFFFF && hat > 4500 && hat < 13500 )  turn = 1.0F;
	if ( LOWORD( hat ) != 0xFFFF && hat > 22500 && hat < 31500 ) turn = -1.0F;
	if ( LOWORD( hat ) != 0xFFFF && (hat >= 31500 || hat <= 4500) )  z = 1.0F;
	if ( LOWORD( hat ) != 0xFFFF && hat >= 13500 && hat <= 22500 ) z = -1.0F;
	x = big ? (pad->lX - 32767) / 32767.0F : pad->lX / 1000.0F;
	y = big ? (32767 - pad->lY) / 32767.0F : pad->lY / -1000.0F;
	if ( x * x + y * y < NUDGE_STICK_MIN * NUDGE_STICK_MIN ) {
		x = y = 0.0F;
		moveReady = true;
	}
	const bool swap = g_swapButton >= 0 && g_swapButton < 128 && (pad->rgbButtons[g_swapButton] & 0x80);
	if ( !swap || !moveReady ) x = y = 0.0F;
	PhPlacementInput( true, turn, x, y, z );

	pad->lX = rest[0];
	pad->lY = rest[1];
	for ( int b = 0; b < 32; b++ )
		if ( b != g_swapButton && !IsCameraButton( b ) ) pad->rgbButtons[b] = 0;
	pad->rgdwPOV[0] = 0xFFFFFFFF;
}

// What the mod takes from the game's input when the menu isn't open : the player
// list, emotes, the role swap, then prop hunt's lock.
static void CustomGameInput_Keyboard( uint8_t* keys )
{
	PlayerList_Keyboard( keys );
	Emote_Keyboard( keys );
	RoleSwap_Keyboard( keys );
	PropLock_Keyboard( keys );
}

static void CustomGameInput_Gamepad( DIJOYSTATE2* pad )
{
	PlayerList_Gamepad( pad );
	Emote_Gamepad( pad );
	RoleSwap_Gamepad( pad );
	PropLock_Gamepad( pad );
}
