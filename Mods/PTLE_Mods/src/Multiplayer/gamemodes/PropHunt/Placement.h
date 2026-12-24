#pragma once

#include <stdint.h>

class EIHarry;
class Matrix4f;


// Prop hunt : a prop's fine control over where its disguise is. Locked in place, left
// and right (the d-pad or the arrows) turn it, up and down raise and lower it, and the
// swap button or key held with the left stick or the movement keys moves it a little.
// Harry himself stays where he is : only the object drawn (and hit) for him turns and
// moves, on every player's screen. Unlocked, it's back on Harry.
//
// Nothing stops it : a prop can be sunk into the ground or put through a wall. That's on
// purpose, players agree between them on what's fair.


// Where a disguise is, from the player wearing it. Sent in PACKET_INFO when it isn't
// simply on them.
struct PropPlacement
{
	bool  turned;   // It faces yaw, whichever way the player does.
	float yaw;      // Radians (FacingOf), in the level's axes.
	float x, y, z;  // Moved this far from the player, in the level's axes.
};

static const float NUDGE_MAX = 8.0F;   // As far as a prop moves from Harry along the ground (he's about 6 tall)...
static const float RISE_MAX  = 8.0F;   // ...and up or down.


// Definitions.

	/// Which way a transform faces, about the vertical (radians).
float FacingOf( const Matrix4f& transform );
	/// a in -pi .. pi.
float WrapAngle( float a );

	/// Our disguise's placement now.
const PropPlacement& PhMyPlacement();

	/// The keys (or the controller) held now : turn -1 (left) .. 1 (right), x and y the way
	/// to move, right and up on the screen, z to raise or lower it. Called at each poll, taken by PhUpdatePlacement.
void PhPlacementInput( bool controller, float turn, float x, float y, float z );

	/// Each of Harry's ticks : what's held turns and moves a locked prop.
void PhUpdatePlacement( EIHarry* harry );
	/// Back on Harry : unlocked, or another disguise.
void PhReleasePlacement();
