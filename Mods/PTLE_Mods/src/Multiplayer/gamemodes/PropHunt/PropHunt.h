#pragma once


// Prop hunt (the "PTLE Multiplayer: Prop Hunt Plan" doc). Built like hide and seek :
// no rounds and no host, each player chooses their own role. Props hide, hunters
// find them. The roles and the hide time are hide and seek's (HideAndSeek.h) : a
// hunter is ROLE_SEEKER, a prop ROLE_HIDER, and a prop's hide time is its score.
//
// TODO : disguises (the level's objects, cycled with the swap key + left or right),
// the lock key, and hits (a hit prop dies and becomes a hunter). See the doc's build
// phases.


// Definitions.

bool PlayingPropHunt();   // The game mode is prop hunt.

	/// Prop to hunter or back, with a message. how : what did it, for the log.
void PhToggleRole( const char* how );

	/// The game mode ends (another one chosen in F1) : we're a hunter again.
void PhExit();
