#pragma once

#include <stdint.h>


class EIHarry;
struct CustomLevel;


// The game's own particle effects, placed by a custom level, and what throws its projectiles
// (LevelFile.h : effect, thrower).

	/// An effect's id among the game's objects.
uint32_t EffectID( int index );

	/// Every tick, after the signals : which effects are on, and what's thrown now.
void LevelEffectsTick( const CustomLevel& level, EIHarry* harry );
