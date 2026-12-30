#include "MenuPad.h"

#include "Emotes.h"
#include "Input.h"
#include "MenuPages.h"

#include <Windows.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


int g_menuButton = -1;

static const int NUM_BUTTONS = 32;
static const int BUTTON_L1 = 4, BUTTON_R1 = 5, BUTTON_SELECT = 8;

// PAD_BINDINGS indices (registry gp0_N), as on the keyboard : numpad 2, 4, 6, 7, 9 and Esc.
static const int BIND_JUMP = 8, BIND_ATTACK = 10, BIND_RUN = 11, BIND_CAMERA = 14, BIND_PAUSE = 16;
static const int BIND_FIRST_BUTTON = 11;       // A binding is a button's number + this (less : an axis).

static const float STICK_MIN    = 0.6F;        // Closer to the middle, the left stick rests.
static const DWORD REPEAT_AFTER = 400, REPEAT_EVERY = 80;   // A direction held (ms).
static const DWORD SLOW_FRAME   = 200;         // The game stood still this long (a page reading its files, ms).
static const DWORD SAME_PRESS   = 120;         // An arrow key and the d-pad this close are one press (ms).

static volatile LONG g_byPad = 0;
static volatile LONG g_dir = -1;               // The direction held now (MK_UP to MK_RIGHT, -1 : none).
static volatile DWORD g_dirAt[4]   = { 0, };   // When the controller last gave each (GetTickCount)...
static volatile DWORD g_arrowAt[4] = { 0, };   // ...and the arrow keys.
static volatile DWORD g_rightStickAt = 0;      // The right stick was last away from its middle.


// The button the game has for something, or another if it has none (an axis, nothing).
static int GameButton( int bind, int otherwise )
{
	const int b = ((const int*) PAD_BINDINGS)[bind] - BIND_FIRST_BUTTON;
	return b >= 0 && b < NUM_BUTTONS ? b : otherwise;
}

int MenuBackButton()
{
	return GameButton( BIND_RUN, 2 );
}

// Without a button of its own, the menu opens with two : the role swap's held, then the emote
// wheel's. The same one for both (R1 + L1 can open the wheel) : Select, or L1 if it's Select.
static bool Combination( int* hold, int* press )
{
	*hold  = g_swapButton;
	*press = g_emoteButton;
	if ( *press == *hold ) *press = *hold == BUTTON_SELECT ? BUTTON_L1 : BUTTON_SELECT;
	return *hold >= 0 && *hold < NUM_BUTTONS && *press >= 0 && *press < NUM_BUTTONS;
}

void MenuButtonName( char (&out)[80] )
{
	char name[40], holdName[40];
	int hold, press;
	if ( g_menuButton >= 0 ) {
		ButtonShortName( g_menuButton, name );
		strcpy_s( out, name );
	}
	else if ( Combination( &hold, &press ) ) {
		ButtonShortName( hold, holdName );
		ButtonShortName( press, name );
		sprintf_s( out, "%s + %s", holdName, name );
	}
	else strcpy_s( out, "None" );
}

bool PadGivesArrow( int slot )
{
	return g_dir == slot || (g_dirAt[slot] && GetTickCount() - g_dirAt[slot] < SAME_PRESS);
}

void NoteMenuArrow( int slot )
{
	g_arrowAt[slot] = GetTickCount();
	const bool stick = g_rightStickAt && GetTickCount() - g_rightStickAt < SAME_PRESS;   // (JoyToKey : the right stick's.)
	InterlockedExchange( &g_byPad, stick ? 1 : 0 );
}

bool MenuUsedByPad()
{
	return g_byPad != 0;
}

void NoteMenuKeyboard()
{
	InterlockedExchange( &g_byPad, 0 );
}

static void Press( int slot )
{
	InterlockedExchange( &g_byPad, 1 );
	InterlockedIncrement( &g_menuKeys[slot] );
}

// The d-pad's direction, or the left stick's (-1 : neither).
static int Direction( const DIJOYSTATE2& pad )
{
	const DWORD hat = pad.rgdwPOV[0];
	if ( LOWORD( hat ) != 0xFFFF ) {
		if ( hat >= 31500 || hat <= 4500 ) return MK_UP;
		return hat < 13500 ? MK_RIGHT : hat <= 22500 ? MK_DOWN : MK_LEFT;
	}

	static bool big = false;   // The axes go 0 .. 65535, not -1000 .. 1000 (as in Emote_Gamepad).
	if ( abs( pad.lX ) > 1100 || abs( pad.lY ) > 1100 ) big = true;
	const float x = big ? (pad.lX - 32767) / 32767.0F : pad.lX / 1000.0F;
	const float y = big ? (pad.lY - 32767) / 32767.0F : pad.lY / 1000.0F;   // (Down : positive.)
	if ( x * x + y * y < STICK_MIN * STICK_MIN ) return -1;
	if ( fabsf( x ) > fabsf( y ) ) return x > 0.0F ? MK_RIGHT : MK_LEFT;
	return y > 0.0F ? MK_DOWN : MK_UP;
}

// The right stick doesn't move in the menu, but JoyToKey can make arrow keys of it : those are
// the controller's too, whichever of the two comes first.
static void NoteRightStick( const DIJOYSTATE2& pad )
{
	if ( !RightStickLeans( pad ) ) return;

	const DWORD now = GetTickCount();
	g_rightStickAt = now;
	for ( int slot = 0; slot < 4; slot++ )
		if ( g_arrowAt[slot] && now - g_arrowAt[slot] < SAME_PRESS ) InterlockedExchange( &g_byPad, 1 );
}

// A direction : once as it's pressed, then again and again while it's held. shift : as with
// the Shift key (a wheel's slot moves round). True : one was given.
static bool GiveDirection( int dir, bool shift )
{
	static DWORD next = 0, lastPoll = 0;
	const DWORD now = GetTickCount();
	if ( now - lastPoll > SLOW_FRAME ) next = now + REPEAT_AFTER;   // (That time isn't one of holding it : nothing showed yet.)
	lastPoll = now;
	const bool begins = dir != g_dir;
	InterlockedExchange( &g_dir, dir );
	if ( dir < 0 ) return false;

	g_dirAt[dir] = now;
	if ( !begins && (int) (now - next) < 0 ) return false;
	next = now + (begins ? REPEAT_AFTER : REPEAT_EVERY);
	static const char* NAMES[4] = { "up", "down", "left", "right" };
	if ( begins ) mp_log( "[MP] Menu : controller %s.\n", NAMES[dir] );
	if ( begins && g_arrowAt[dir] && now - g_arrowAt[dir] < SAME_PRESS ) {   // (Its arrow key came first.)
		InterlockedExchange( &g_byPad, 1 );
		return false;
	}

	if ( shift && dir == MK_LEFT )       Press( MK_SLEFT );
	else if ( shift && dir == MK_RIGHT ) Press( MK_SRIGHT );
	else                                 Press( dir );
	return true;
}

void MenuPad( DIJOYSTATE2* pad )
{
	static bool before[NUM_BUTTONS] = { false, };
	static int  hidden = -1;            // Opened the menu, or closed it : the game doesn't get it until it's let go.
	static bool swapUsed = false;       // The role swap's button was held for something else than its page.
	static bool centred = false;        // The d-pad and the stick were let go since the menu opened (he may have been running).
	static bool waitRelease = false;    // After choosing a button on the Controls page : its press isn't the menu's.

	bool down[NUM_BUTTONS], pressed[NUM_BUTTONS], released[NUM_BUTTONS], any = false;
	for ( int b = 0; b < NUM_BUTTONS; b++ ) {
		down[b]     = (pad->rgbButtons[b] & 0x80) != 0;
		pressed[b]  = down[b] && !before[b];
		released[b] = !down[b] && before[b];
		before[b]   = down[b];
		any        |= down[b];
	}
	if ( MenuWaitsForBinding() ) waitRelease = true;
	else if ( !any )             waitRelease = false;

	const bool single = g_menuButton >= 0 && g_menuButton < NUM_BUTTONS;
	int hold = -1, opener = g_menuButton;
	const bool ready = single || (Combination( &hold, &opener ) && down[hold]);
	if ( ready && pressed[opener] && !waitRelease ) {
		InterlockedExchange( &g_byPad, 1 );
		InterlockedIncrement( &g_reqMenu );
		hidden   = opener;
		swapUsed = true;
	}
	if ( hidden >= 0 && !down[hidden] ) hidden = -1;
	if ( hidden >= 0 ) pad->rgbButtons[hidden] = 0;
	if ( single ) pad->rgbButtons[g_menuButton] = 0;   // (Never the game's.)

	for ( int b = 0; b < NUM_BUTTONS && g_menuOpen; b++ )
		if ( pressed[b] ) mp_log( "[MP] Menu : controller button %d.\n", b + 1 );

	const bool swapHeld = g_swapButton >= 0 && g_swapButton < NUM_BUTTONS && down[g_swapButton];
	if ( !g_menuOpen || waitRelease || hidden >= 0 ) {
		InterlockedExchange( &g_dir, -1 );
		if ( !g_menuOpen ) {
			swapUsed = swapHeld;   // (Held as it opens : not a page.)
			centred  = false;
		}
		return;
	}

	NoteRightStick( *pad );
	const int dir = Direction( *pad );
	if ( dir < 0 ) centred = true;
	if ( centred ) swapUsed |= GiveDirection( dir, swapHeld );
	else g_dirAt[dir] = GetTickCount();   // (Nor the arrow key JoyToKey makes of it.)

	// A button does one thing, the first of these it's for : the game may have jump on R1.
	const struct { int button, key; } ACTIONS[] = {
		{ GameButton( BIND_JUMP, 1 ),         MK_ACCEPT },
		{ MenuBackButton(),                   MK_BACK },
		{ GameButton( BIND_ATTACK, -1 ),      MK_DELETE },
		{ GameButton( BIND_CAMERA, -1 ),      MK_PGUP },
		{ GameButton( BIND_CAMERA + 1, -1 ),  MK_PGDN },
		{ GameButton( BIND_PAUSE, -1 ),       MK_COUNT },   // (No key : it closes the menu.)
	};
	bool used[NUM_BUTTONS] = { false, };
	for ( const auto& action : ACTIONS ) {
		if ( action.button < 0 || used[action.button] ) continue;
		used[action.button] = true;
		if ( !pressed[action.button] ) continue;
		if ( action.key == MK_COUNT ) InterlockedIncrement( &g_reqMenu );
		else                          Press( action.key );
	}

	// The pages. The role swap's button (L1) goes to its page when it's let go : it may have
	// been held for something else.
	static const int PAGE_BUTTONS[2] = { BUTTON_L1, BUTTON_R1 }, PAGE_KEYS[2] = { MK_PREV, MK_NEXT };
	for ( int i = 0; i < 2; i++ ) {
		const int b = PAGE_BUTTONS[i];
		if ( used[b] ) continue;
		if ( b == g_swapButton ? released[b] && !swapUsed : pressed[b] ) Press( PAGE_KEYS[i] );
	}
	if ( !swapHeld ) swapUsed = false;
}
