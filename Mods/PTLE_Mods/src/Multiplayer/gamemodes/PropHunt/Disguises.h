#pragma once

#include "ptle/math/Matrix4f.h"

#include <stdint.h>

struct PlayerSnapshot;
struct PropPlacement;
class EIStaticModel;


// Prop hunt's disguises : a hand-made list of each level's own objects (disguises.txt,
// made into disguises_data.h by scripts/make-disguises.py). A disguise is drawn in a
// player's place by a copy of one of the level's objects with its model, so every
// player in that level has the model loaded.
struct Disguise
{
	uint32_t    level;   // The level's CRC.
	uint32_t    model;   // The model's CRC (EIStaticModel::m_modelCRC).
	float       scale;   // Times the level object's own size.
	float       lift;    // Up (or down) from its lowest point at Harry's feet.
	bool        passable;   // Hunters walk through it, but can still hit it.
	const char* name;
};

static const int NO_DISGUISE = 0xFF;   // Sent in PACKET_INFO : not disguised.


// Definitions.

	/// How many disguises the level has (0 : prop hunt has no list for it).
int NumDisguises( uint32_t level );
	/// The level's disguise number index, or 0 if there's no such disguise.
const Disguise* GetDisguise( uint32_t level, int index );

	/// Place the same model for collision and drawing, even when it's off screen.
	/// placement : how the player turned or moved it (Placement.h), eased into.
EIStaticModel* PlaceDisguise( int slot, const Disguise& disguise, const Matrix4f& base, const PlayerSnapshot* body, const PropPlacement& placement );
	/// The last placement, only while it belongs to this level and model.
EIStaticModel* PlacedDisguise( int slot, const Disguise& disguise, bool& passable );

	/// Draws disguise in place of whoever stands at base (Harry's or a puppet's
	/// transform), from their render. slot : whose copy it is (a peer's id; ours is
	/// MAX_PEERS). body : their pose, followed where it leaves the transform (vines,
	/// ropes, ledges), or 0. False : not drawn (no object with its model in this level).
bool DrawDisguise( int slot, const Disguise& disguise, const Matrix4f& base, const PlayerSnapshot* body, const PropPlacement& placement, void* context, void* arg );

	/// The camera (where it is) is inside what's placed in slot : it would only show the
	/// inside of the object.
bool InsideDisguise( int slot, const float camera[3] );

	/// A level is loading or loaded : the copies' level objects are gone.
void ForgetDisguiseCopies();
