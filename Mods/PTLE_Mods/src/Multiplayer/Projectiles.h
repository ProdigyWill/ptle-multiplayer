#pragma once

#include <stdint.h>

class EIProjectile;
class EInstance;
class Vector3f;


// Other players' sling rocks and TNT : when a player fires one, everyone else in their
// level sees the same projectile leave their puppet. It's only for show : it hits
// nothing, breaks nothing and hurts nobody (each player's world stays their own). A shot
// goes out in PACKET_SHOT, and comes back out of the puppet as late as its moves do.

static const int SHOT_SENDS     = 2;    // A shot is sent this many times...
static const int SHOT_RESEND_MS = 50;   // ...this far apart (the same number again is the same shot).


// Definitions.

	/// Gizmod's ProjectileShoot : one of ours is sent, if it's from Harry and one we show.
void NoteShot( uint32_t type, EInstance* source, const Vector3f& position, const Vector3f& direction );
	/// Sends what's waiting to go (NetUpdate).
void SendShots( int me, uint32_t now );
	/// A player's shot arrived (packet : the whole packet, header included). False : a bad packet.
bool ReceiveShot( int player, uint32_t number, const uint8_t* packet, int length );
	/// Fires the shots that are due out of their puppets (Harry's tick : never while loading or paused).
void FireShots( uint32_t now );
	/// Forgets the shots still waiting (another level).
void ForgetShots();

	/// How many shots we've fired (tests).
uint32_t ShotsFired();
	/// Whether a projectile is one we fired for another player (it hits nothing).
bool IsShownShot( const EIProjectile* projectile );

	/// One of the game's projectiles, thrown at Harry by something in a custom level : it's real,
	/// and hits him or his shield. The thrower only says which level it's in.
void ThrowProjectile( uint32_t type, const Vector3f& position, const Vector3f& direction, EInstance* thrower );

	/// Keeps the shown shots from hitting, blasting or pushing anything, and lets them through
	/// Harry and the puppets (as their thrower's real one goes through puppets).
void InstallShotHooks();
