#pragma once


class EIHarry;
struct CustomLevel;
struct LevelPiece;


// What the pieces of a custom level do once the game has made them (LevelObjects.h).

	/// Every tick : the moving and spinning pieces, where they are now, and which of the
	/// vanishing ones are there. The same for everyone in the level (LevelClock.h), but for
	/// those that crumble : they go by our own Harry.
void MovePieces( const CustomLevel& level, EIHarry* harry );

	/// Those that crumbled are back at once, and those whose signal is over (he's back at a flag).
void MendPieces( const CustomLevel& level );

	/// All as at first, what he took too. (He starts over.)
void ForgetPieces();

int TreasuresFound();

	/// Where a piece is that many ms from now.
void PiecePosition( const LevelPiece& piece, int aheadMs, float position[3] );

	/// Is that piece there (not blinked away or crumbled) ?
bool PieceIsThere( int index );

	/// Will it be, that many ms from now ? (Only its blinking : a crumbling one goes by who steps on it.)
bool PieceThereIn( const LevelPiece& piece, int aheadMs );

	/// Is that piece there, just under this place ?
bool PieceUnder( int index, EIHarry* harry, const float position[3] );

	/// Once, at the start : pieces that aren't there let everything through.
void InstallPieceHooks();

	/// Is Harry touching a deadly piece ?
bool TouchesDeadly( const CustomLevel& level, EIHarry* harry );

	/// Is there a safe piece to stand on, just under this place ?
bool GroundBelow( const CustomLevel& level, EIHarry* harry, const float position[3] );

#ifdef PTLE_MP_EMBEDTESTS

	/// Would he touch that piece if he stood there, that many ms from now ?
bool PieceWouldTouch( const LevelPiece& piece, int index, EIHarry* harry, const Vector3f& at, int aheadMs );

#endif
