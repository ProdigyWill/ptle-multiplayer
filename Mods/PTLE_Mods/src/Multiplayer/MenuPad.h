#pragma once

#include "Multiplayer.h"

#include <dinput.h>


// The F1 menu with a controller. The d-pad or the left stick moves, the game's own jump
// button selects and its run button goes back, L1 and R1 go through the pages.


	/// The button that opens and closes the menu; -1 : the emote wheel's (Select if they're
	/// the same), while the role swap's is held. ([Keys] MenuButton)
extern int g_menuButton;

	/// Each poll of the controller, before anything else : opens the menu, or gives it what's
	/// pressed. The button that opened it is taken out of pad.
void MenuPad( DIJOYSTATE2* pad );

	/// The controller is pressing this direction of the menu's (MK_UP to MK_RIGHT), or just
	/// was. JoyToKey and the like make an arrow key of it too, which mustn't count again.
bool PadGivesArrow( int slot );
	/// An arrow key counted for the menu (the other way round : it may come first). It's the
	/// keyboard's, unless the right stick is being moved.
void NoteMenuArrow( int slot );

	/// The menu was last used with the controller : its footer says the controller's buttons.
bool MenuUsedByPad();
void NoteMenuKeyboard();

	/// What opens the menu on a controller ("L1 / LB + Select"), "None" if nothing does.
void MenuButtonName( char (&out)[80] );
	/// The controller button that goes back.
int MenuBackButton();
