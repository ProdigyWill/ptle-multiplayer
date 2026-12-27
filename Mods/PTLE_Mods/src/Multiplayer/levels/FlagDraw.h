#pragma once

#include "LevelFile.h"

#include <stdint.h>

#include <vector>


struct IDirect3DDevice9;


// The checkpoints' and the finish's flags. The game has no flag model, so they're drawn
// here, in the game's own picture and depth.
//
// Note : the game ticks on one thread and draws on another. ShowFlags is for the first,
// DrawFlags for the second, which only sees the copy ShowFlags made.

struct ShownFlag
{
	LevelFlag flag;
	bool finish;
	uint32_t grabbedAt;   // When Harry grabbed it (GetTickCount, 0 : not yet).
};

	/// The flags to draw from now on (none : an empty list). A checkpoint's is red, halfway up
	/// its pole, and goes to the top and turns green once it's grabbed. The finish's is a
	/// black and white checkerboard.
void ShowFlags( const std::vector<ShownFlag>& flags );

	/// Before each thing the game draws in the world : draws them, once a frame.
void DrawFlags( IDirect3DDevice9* dev );

	/// As a frame ends, before it's shown.
void FlagsFrameEnds( IDirect3DDevice9* dev );

#ifdef PTLE_MP_EMBEDTESTS
extern volatile LONG g_flagFrames, g_flagFramesMissed;   // Frames with the flags, and without them in between.
extern volatile LONG g_flagFramesWrong;                  // With another camera than the level's (its sky's).
#endif
