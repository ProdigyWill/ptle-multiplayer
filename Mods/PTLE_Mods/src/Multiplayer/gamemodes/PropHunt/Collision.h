#pragma once

class EIEvilHarryP;
struct PlayerSnapshot;


	/// Give the puppet its disguise's bounds before the hunter's next attack.
void PhPlaceHitbox( int id, EIEvilHarryP* puppet, const PlayerSnapshot* body );

	/// Use a disguise's shape for the game's segment and swept sphere tests.
void InstallPropCollisionHooks();
