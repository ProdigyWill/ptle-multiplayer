#pragma once

#include "tests/autotest.h"

#include "levels/LevelFile.h"


// What the custom level tests share (test_levelrun.cpp).

#ifdef PTLE_MP_EMBEDTESTS

extern int g_wrong;   // Checks failed so far.

void Check( const char* what, bool ok );
	/// Is Harry at that place ?
bool At( EIHarry* harry, const LevelFlag& flag );
	/// Our pieces in the level as it is now.
int CountPieces();

	/// The menu, with the mouse : its Custom levels tab, a selectable row, an item of the list.
static const int PROP_HUNT_PAGE = 2, LEVELS_PAGE = 9;
void OpenPage();
void ClickRow( int row );
void ClickItem( int item );
	/// Called each tick : ends a click once the drawing thread has surely seen it.
void LetGo();

#endif
