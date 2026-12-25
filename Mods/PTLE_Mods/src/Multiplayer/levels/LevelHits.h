#pragma once


class EIHarry;
class Vector3f;


// What a custom level's pieces do to Harry, as the game's own things do it. Each takes a heart.
// False : it was his last, and nothing else happens (he goes back to his flag).

	/// Hit and thrown that way, as by a porcupine.
bool ThrowBack( EIHarry* harry, Vector3f away );

	/// He has just been hit by something of the game's, and can't be again for a moment : he can now.
void LetHimBeHit( EIHarry* harry );

	/// He's on his way down from that, or getting up.
bool IsThrownBack( const EIHarry* harry );

	/// In a block of ice, as in the game's icy water : it falls down at that place and breaks.
bool Freeze( EIHarry* harry, const Vector3f& place );

	/// He's in the ice, or on his way in or out.
bool IsFrozen( const EIHarry* harry );
