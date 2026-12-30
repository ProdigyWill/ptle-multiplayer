#pragma once

#include "Multiplayer.h"

#include <stdint.h>

class EIHarry;
class Vector3f;
struct Disguise;


// Prop hunt's disguise browser (F9, Debug builds only : PTLE_MP_DEVTOOLS), for making
// the disguise lists (gamemodes/PropHunt/disguises.txt) : Harry wears each model this
// level draws in turn, the nearest first ([ and ] : the one before, the next), and a
// box shows its CRC, how many the level has, its size and whether it's in the list.
// The disguise survey (tests/test_disguise.cpp) lists the models the same way.

#ifdef PTLE_MP_DEVTOOLS

// One of the level's models.
struct LevelModel
{
	uint32_t    crc;
	int         count;      // How many objects have it.
	float       size;       // The diagonal of its bounds, as placed (Harry : about 7 tall).
	float       height;
	float       nearest;    // How far its nearest object is.
	const char* type;
	bool        drawable;   // The level draws it (its render items are made) : it can be a disguise.
};

	/// The level's models, each once, the nearest to at first (up to max). How many.
int ListLevelModels( LevelModel* out, int max, const Vector3f& at );

	/// Each of Harry's ticks : F9 opens or closes it, [ and ] go through the models.
void HandleDisguiseBrowser( EIHarry* harry );
	/// What Harry wears while it's open, or 0.
const Disguise* BrowsedDisguise();
	/// Its box's two lines; false : it's closed.
bool DisguiseBrowserText( char* line0, char* line1, size_t size );

#else

static inline void HandleDisguiseBrowser( EIHarry* ) { }
static inline const Disguise* BrowsedDisguise() { return 0; }
static inline bool DisguiseBrowserText( char*, char*, size_t ) { return false; }

#endif
