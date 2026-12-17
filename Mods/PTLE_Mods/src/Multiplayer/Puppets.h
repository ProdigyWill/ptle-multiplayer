#pragma once

#include "ptle/math/Vector3f.h"

#include <Windows.h>
#include <stdint.h>

class EIEvilHarryP;
class EInstance;
class ERLevel;
struct Peer;


// The puppets : the other players' Evil Harrys, spawned, kept track of across levels
// and placed where their player is. How they move and pose is in PuppetAnims, the
// items they hold in PuppetItems, and the game code kept off them in PuppetFixes.

// A player's puppet, and how it's shown : part of their Peer (Multiplayer.h), handed
// to another peer as a whole when they take it over (MovePuppet).
struct Puppet
{
	EIEvilHarryP* beast;
	int           shownOutfit;         // The outfit its model is (-1 : whatever the game gave it).
	uint32_t      shownCharacter;      // The character it's dressed as, instead (0 : none; see Characters.h).
	uint32_t      limboSince;
	int           limboTicks;          // Negative if not in limbo.
	uint32_t      lastSpawnTry;
	int           forcedState;

	// Locomotion (see UpdateLocomotion).
	int idleState, runLayer, idleLayer, sprintLayer, airLayer;
	float velX, velY;                  // Smoothed, units per tick.
	float moveSpeed;
	float heading;                     // Direction of travel, atan2( y, x ).
	bool moving, sprinting;
	float peakSpeed;                   // Fastest speed of the current move (logged).
	bool haveLastTarget;
	Vector3f lastTarget;
	bool airborne;
	int airTicks;
	float airStartZ, prevZ;
	int mirrorSlot;
	uint32_t mirrorClip;
	int lastLoggedState, lastRequested;
	DWORD lastTick;                    // When the puppet last ticked (GetTickCount).
	int ticks;
	EIEvilHarryP* watched;             // The puppet lastTick is about (see ReplaceStalledPuppets).

	// Where their name tag goes (screen pixels), noted when the puppet renders.
	float tagX, tagY, tagDepth;
	uint32_t tagFrame;                 // g_presentCount then.
};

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


// For the tests (tests/). Not inside PTLE_MP_EMBEDTESTS : this header doesn't include
// Multiplayer.h, where that is defined (Multiplayer.h includes this one).
extern int g_puppetsSpawned;
extern bool g_puppetSolid;   // Autotest flips it to compare.
