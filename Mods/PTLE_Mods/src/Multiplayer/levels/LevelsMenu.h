#pragma once


// The menu's Custom levels page (F1) : join the players in one, start one, race, leave.

static const char LEVELS_PAGE_NAME[] = "Custom levels";

void LevelsPage();
	/// Another page is shown, or the menu was closed. (Told, not worked out from the time since the last
	/// frame : one can be slow, and the menu closed and opened again in less.)
void LevelsPageLeft();

#ifdef PTLE_MP_EMBEDTESTS
extern volatile long g_testSlowPage;   // The page's next frame takes this much longer (ms), then it's 0.
#endif
