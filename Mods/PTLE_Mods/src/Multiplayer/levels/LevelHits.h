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

	/// He's in the ice, or on his way in or out. The same after a shock : it's the ice's states, without the ice.
bool IsFrozen( const EIHarry* harry );

	/// Where the game puts him down again after the ice or a shock : he falls on it from that high. (The game's
	/// own is 100. Under a roof one would look into the stone over it.)
static const float DROP_HEIGHT = 100.0F;
void SetSafePlace( EIHarry* harry, const Vector3f& place, float from = DROP_HEIGHT );

	/// Every tick : he's as long on his way down from less high as from the game's own.
void DropTick( EIHarry* harry );

	/// The game's own height again.
void ForgetSafePlace();

void InstallHitHooks();

	/// A shock, as in the game's electric water : he's flipped up into the air, and comes down at his safe place.
bool Shock( EIHarry* harry );

	/// That's what he's in the air from (IsFrozen is true as well), and he's on his way down.
bool IsDroppedByShock( const EIHarry* harry );
