#pragma once

#include "Multiplayer.h"

#include <stdint.h>

class EIHarry;


// Prop hunt's hits. A prop's puppet is solid on hunters' games, so their attacks
// reach it : Evil Harry P's OnHit (vtable +0xC8), which we take over for our puppets
// (they never react). The hunter's game tells the prop (PACKET_HIT, sent a few
// times); the prop's game decides, as a caught hider's does : not while it's safe
// after arriving, otherwise Harry dies and the room hears it (PACKET_CAUGHT).
// Collision.cpp supplies the shape. Plants ignore movement but take hits even
// when the swing starts inside them.
static const uint32_t HIT_TORCH_FIRE = 0x800;   // A lit torch burns a solid puppet about 60 times a second : not a hit.
static const uint32_t HIT_SLING_ROCK = 0x1;     // A sling rock (its source a type with no registered name).
static const int HIT_SENDS = 5;                 // The HIT packet, this many times...
static const uint32_t HIT_RESEND_MS = 200;      // ...this far apart.
static const uint32_t HIT_AGAIN_MS = 3000;      // The same prop hit again this soon : the same hit.

// Our hits being sent, one per prop.
struct PhHitOut { uint32_t number; int left; uint32_t lastSent; };
extern PhHitOut g_hitOut[MAX_PEERS];


// Definitions.

	/// Player id's puppet can be hit here : they're a prop and we're a hunter, in prop hunt.
bool PhPuppetSolid( int id );

	/// A HIT packet : hunter hit prop. seq : the hit's number (it's sent a few times;
	/// the same number again is ignored). Only the prop's game acts on it.
void PhReceiveHit( int hunter, int prop, int seq, int me );

	/// That player is gone (or we are, to another room) : what's still to be said about hitting
	/// them isn't, or whoever has their place next would be hit.
void PhForgetHits( int player );

	/// Evil Harry P's OnHit : our puppets' hits are ours.
void InstallPuppetHitHook();
