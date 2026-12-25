#pragma once


class EIHarry;
class Vector3f;


// What a custom level's pieces do to Harry, as the game's own things do it. Each takes a heart.
// False : it was his last, and nothing else happens (he goes back to his flag).

	/// Hit and thrown that way, as by a porcupine.
bool ThrowBack( EIHarry* harry, Vector3f away );

	/// In a block of ice, as in the game's icy water : it falls down at that place and breaks.
bool Freeze( EIHarry* harry, const Vector3f& place );

	/// He's in the ice, or on his way in or out.
bool IsFrozen( const EIHarry* harry );
