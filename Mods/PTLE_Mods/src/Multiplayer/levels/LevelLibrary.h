#pragma once

#include "LevelFile.h"
#include "Multiplayer.h"

#include <stdint.h>

#include <string>
#include <vector>


// The level files on this computer : the player's own (config\Multiplayer\Levels), and in its
// Downloaded folder the ones we got from other players.

struct FoundLevel
{
	std::string path;
	std::string name;      // The level's own, or the file's when it can't be read.
	std::string author;
	std::string error;     // What's wrong with it (empty : nothing).
	uint32_t    hash;
	int         pieces, checkpoints;
	bool        downloaded;
};

	/// Called once, at the start. instance : another copy of the game on this computer has
	/// a library of its own (0 : the first copy), as for custom skins.
void SetLevelsFolder( const char* config, bool autotest, const char* instance );

	/// All of them, read afresh, by name.
void ReadLibrary( std::vector<FoundLevel>& out );

	/// The file with exactly this level. False : we don't have it.
bool FindLevel( uint32_t hash, std::string& path );

	/// Does the game have all its models ? It crashes on one it doesn't, as it loads the level.
bool GameHasModels( const CustomLevel& level );

	/// Checks a level another player sent, and saves it. It's their file, so apart from being
	/// a level it has to be the one asked for, on a level we know works, taking out and
	/// putting in only what's known to be safe. The file's name is ours (its CRC), in the
	/// Downloaded folder, and never takes the place of one that's there. False : error says why.
bool SaveReceivedLevel( const std::string& text, uint32_t hash, std::string& path, char* error, int errorSize );


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).
void TestLevelsFolder( const char* folder );
#endif
