#pragma once

#include "GameStream.h"
#include "LevelPlace.h"

#include <stdint.h>


// A place as the game's own files would have it (Multiplayer findings.md, "The level's own
// files") : a level's model, everything drawn and solid in it, and the first half of the
// level itself, which says where the parts are, what they're lit by, and in what order to look
// through them.

	/// Can all its solid shapes be made ? (WritePlaceModel says no to one that's too much, but by then
	/// the game is loading.) Asked before going there, and before keeping one from another player.
bool PlaceCanBeMade( const LevelPlace& place );

	/// A model (an ERModel) : the ground, or one of its own. (Only the sky goes by its scale.) False :
	/// it's too much for the game.
bool WritePlaceModel( const PlaceShape& shape, float scale, MemoryStream& out );

	/// The level's first half (an ERLevel, up to its physics). Its model has to be under the CRC of
	/// this name.
void WritePlaceLevel( const LevelPlace& place, const char* name, MemoryStream& out );
