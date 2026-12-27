#pragma once


class AABB;
class EIHarry;


// Taking a piece by hand, as he takes the game's idols : he moves his arm (the right stick, or
// the arrow keys), and what the hand reaches he takes and looks at for a moment.

	/// Is his arm out, with his hand at that box ?
bool HandIsAt( EIHarry* harry, const AABB& box );

	/// He takes it : the game's own move, without an idol of the game's (it would be in his save).
void TakeInHand( EIHarry* harry );

	/// Is he still at it ?
bool HoldsPiece( EIHarry* harry );

	/// Where what he holds is now, as an idol lies in his hand.
void PutInHand( EIHarry* harry, float position[3], float rotation[4] );

	/// Whatever he was taking, he isn't any more (he's put back at a flag).
void LetGoOfPiece();
