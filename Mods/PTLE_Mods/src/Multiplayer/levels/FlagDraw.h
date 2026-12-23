#pragma once

#include <stdint.h>


struct IDirect3DDevice9;
struct LevelFlag;


// The checkpoints' and the finish's flags. The game has no flag model, so they're drawn
// here, in the game's own picture and depth.

	/// True when it's time : once a frame, as the game starts drawing the world on the
	/// screen. Then AddFlag for each, and FinishFlags draws them.
bool StartFlags( IDirect3DDevice9* dev );

	/// A red flag halfway up its pole, that goes to the top and turns green once it's grabbed
	/// (grabbedAt : GetTickCount, 0 : not yet). The finish's is a black and white checkerboard.
void AddFlag( const LevelFlag& flag, bool finish, uint32_t grabbedAt );

void FinishFlags( IDirect3DDevice9* dev );
