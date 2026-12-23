#pragma once

#include <stdint.h>

#include <vector>


// A custom level : one of the game's levels with objects taken out and pieces of our own
// put in. It's a text file, one thing per line, # for comments :
//
//	name        Pusca's climb
//	base        CFD2FE10                    the game's level (its CRC)
//	remove      EIPusca EIPuscaMinion       these classes' objects aren't made
//	start       x y z turn                  where Harry starts (turn : degrees, 0 faces +Y)
//	fall        z                           below this height, back to the last checkpoint
//	model       slab 75B6B306               a short name for one of the game's models
//	piece       slab x y z turn             a solid piece, then maybe :
//	            tilt pitch roll             (degrees)
//	flag        A101D16E                    the model of the checkpoints and the finish
//	checkpoint  x y z turn                  a flag : falling brings Harry back to the last one
//	finish      x y z turn                  the last flag
//
// Distances are the game's units (Harry is about 5.5 tall), Z is up. Pieces keep their
// model's own size : no platform in the game is scaled, and one that is gets a broken box.

struct LevelPiece
{
	uint32_t model;
	float    position[3];
	float    turn, pitch, roll;   // Degrees.
	int      line;                // In the file, for messages.
};

struct LevelFlag
{
	float position[3];
	float turn;
};

struct CustomLevel
{
	char     name[64];
	uint32_t base;
	uint32_t hash;       // Of the file : the same level for everyone in the room.
	std::vector<uint32_t> removed;   // Class name CRCs.
	LevelFlag start;
	float    fall;
	std::vector<LevelPiece> pieces;
	uint32_t flagModel;   // 0 : none drawn.
	std::vector<LevelFlag>  checkpoints;
	bool      hasFinish;
	LevelFlag finish;
};

	/// Reads a level file. False : error says what's wrong and on which line.
bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize );

	/// The CRC the game gives a name (its classes, for instance).
uint32_t NameCRC( const char* name, int length = -1 );
