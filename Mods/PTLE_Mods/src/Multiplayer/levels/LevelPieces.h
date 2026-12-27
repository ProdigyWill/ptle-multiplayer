#pragma once

#include "LevelFile.h"


class EIHarry;
class EInstance;
class Vector3f;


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

enum PieceTouch { TOUCH_NOTHING, TOUCH_HURTS, TOUCH_FREEZES, TOUCH_DEADLY };

	/// Whether he holds the shield over his head. (Not when it's only in his hand.)
bool ShieldIsUp( const EIHarry* harry );

	/// Is Harry touching a deadly piece, under one that comes down on him, or at one that only
	/// hurts or freezes him ? (Then away is the way from it to him.)
PieceTouch TouchesDanger( const CustomLevel& level, EIHarry* harry, Vector3f* away );

	/// One of the game's things was hit by that : counted at the next tick if it's a piece that
	/// waits for it.
void PieceWasHit( EInstance* instance, HitBy by );

	/// Is there a safe piece to stand on, just under this place ?
bool GroundBelow( const CustomLevel& level, EIHarry* harry, const float position[3] );

#ifdef PTLE_MP_EMBEDTESTS

	/// Would he touch that piece if he stood there, that many ms from now ?
bool PieceWouldTouch( const LevelPiece& piece, int index, EIHarry* harry, const Vector3f& at, int aheadMs );

#endif
