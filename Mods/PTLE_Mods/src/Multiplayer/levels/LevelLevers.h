#pragma once

#include <stdint.h>


class EIHarry;
struct CustomLevel;


// The game's own levers in a custom level (LevelFile.h : lever). The game does all of the flipping :
// Harry steps up to it, takes hold of it and throws it over with the right stick. A lever's signal is
// kept the same as the lever is.

	/// A lever's id among the game's objects.
uint32_t LeverID( int index );

	/// The game has made them anew : none is flipped yet.
void LeversAreNew();

	/// He's about to be put somewhere else : held on to, a lever would leave him standing there holding nothing.
void LetGoOfLever( EIHarry* harry );

	/// Every tick, before the signals : what he flipped, and those that aren't as their signals are (he
	/// came back to life, or started over).
void LeversTick( const CustomLevel& level );
