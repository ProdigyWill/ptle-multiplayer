#pragma once

#include <stdint.h>


class EIHarry;
class Vector3f;
struct CustomLevel;


// The game's own particle effects, placed by a custom level, and what throws its projectiles
// (LevelFile.h : effect, thrower).

	/// An effect's id among the game's objects.
uint32_t EffectID( int index );

	/// Every tick, after the signals : which effects are on, and what's thrown now.
void LevelEffectsTick( const CustomLevel& level, EIHarry* harry );

	/// What becomes of a hit on Harry : nothing special (there's no thrower over him), it's ignored, his shield
	/// takes it, or it throws him back (that way). None of what a thrower throws takes a heart.
enum Rain { RAIN_NONE, RAIN_IGNORED, RAIN_ON_SHIELD, RAIN_THROWS_BACK };
Rain WhatRainsOnHim( EIHarry* harry, Vector3f* back );
