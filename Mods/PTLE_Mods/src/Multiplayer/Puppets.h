#pragma once

#include "Multiplayer.h"

#include "ptle/math/Vector3f.h"

class EInstance;


// The puppets : the other players' Evil Harrys, spawned, kept track of across levels
// and placed where their player is. How they move and pose is in PuppetAnims, the
// items they hold in PuppetItems, and the game code kept off them in PuppetFixes.

void SpawnPuppet( Peer* peer );

void ForgetPuppets();
void NoteLevelLeaving( uint32_t newLevel );
void CheckLevelLeaving( ERLevel* myWorld );
void ReplaceStalledPuppets();
void DropLostPuppets();

	/// Where the puppet should stand : its player's position, or the animation viewer's pin.
bool GetPuppetTargetPosition( Vector3f* out, Peer* peer );

	/// One of the puppets we spawned, driven or not (an Evil Harry the game spawned isn't).
bool IsAnyPuppet( EInstance* beast );

void InstallPuppetTickHook();
void InstallPuppetRenderHook();


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern int g_puppetsSpawned;   // For the autotest.
extern bool g_puppetSolid;   // Autotest flips it to compare.

#endif
