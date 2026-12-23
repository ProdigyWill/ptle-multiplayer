#pragma once


class EIHarry;
struct CustomLevel;


// What the pieces of a custom level do once the game has made them (LevelObjects.h).

	/// Every tick : the moving and spinning pieces, where they are now. The same for all
	/// players, as far as their computers' clocks agree.
void MovePieces( const CustomLevel& level );

	/// Is Harry touching a deadly piece ?
bool TouchesDeadly( const CustomLevel& level, EIHarry* harry );
