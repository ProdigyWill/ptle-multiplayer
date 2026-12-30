#pragma once

#include "Multiplayer.h"


// A prop's controls, under its role (Render.cpp) : only those it hasn't used yet since the game
// started, and only for a while. Whoever knows them never sees them again.

	/// Draws them, their top left at x, y. h : the text's height. Each frame we're a prop.
void DrawPropHelp( float x, float y, float h );

#ifdef PTLE_MP_EMBEDTESTS
const char* TestPropHelp();
#endif
