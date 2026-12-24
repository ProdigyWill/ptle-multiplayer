#pragma once


class EIHarry;
struct CustomLevel;
struct LevelPiece;


// What the pieces of a custom level do once the game has made them (LevelObjects.h).

	/// Every tick : the moving and spinning pieces, where they are now. The same for everyone
	/// in the level (LevelClock.h).
void MovePieces( const CustomLevel& level );

	/// Where a piece is that many ms from now.
void PiecePosition( const LevelPiece& piece, int aheadMs, float position[3] );

	/// Is Harry touching a deadly piece ?
bool TouchesDeadly( const CustomLevel& level, EIHarry* harry );

	/// Is there a safe piece to stand on, just under this place ?
bool GroundBelow( const CustomLevel& level, EIHarry* harry, const float position[3] );
