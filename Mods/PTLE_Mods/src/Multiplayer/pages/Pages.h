#pragma once

// The F1 menu's pages, one file each : what DrawMenu (MenuPages.cpp) declares between a
// g_menu.Page and the next. (Display is there; Custom skins is in SkinTransfer.cpp, Custom
// levels in levels/LevelsMenu.cpp.)


void PlayersPage();
void HideAndSeekPage();
void PropHuntPage();
void OutfitsPage();
void EmotesPage();
void ControlsPage();
void ConnectionPage();

	/// The Emotes page shows its list of emotes (the menu is narrow then, beside the preview).
bool ChoosingEmote();
	/// Another page is shown : the next time, it begins again.
void EmotesPageLeft();
void ConnectionPageLeft();

	/// While the Controls page waits for a key or a button (MenuWaitsForBinding) : each frame,
	/// takes the one pressed.
void PollBinding();
void CancelBinding();
	/// The footer meanwhile.
void BindingFooter();
	/// A controller button, with its number (ButtonShortName, MenuPages.h : without).
const char* PadButtonName( int button );
