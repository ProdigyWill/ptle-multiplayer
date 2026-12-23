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
//	model       crate 042B3759              a short name for one of the game's models
//	piece       crate x y z turn            a solid piece, then maybe :
//	            tilt pitch roll             (degrees)
//	            move dx dy dz seconds       goes that far and back, over and over
//	            spin seconds                a full turn in that long (negative : clockwise)
//	            phase 0..1                  how far into its move or spin it is at first
//	            deadly                      touching it is like falling
//	            aside                       not part of the route (which is the pieces in their order)
//	checkpoint  x y z turn                  a flag : falling brings Harry back to the last one
//	finish      x y z turn                  the last flag
//
// Distances are the game's units (Harry is about 5.5 tall), Z is up. Pieces keep their
// model's own size : no platform in the game is scaled, and one that is gets a broken box.

static const int MAX_PIECES = 1000;

struct LevelPiece
{
	uint32_t model;
	float    position[3];
	float    turn, pitch, roll;   // Degrees.
	float    move[3], moveSeconds;   // 0 seconds : it stays put.
	float    spinSeconds;            // 0 : it doesn't.
	float    phase;
	bool     deadly;
	bool     aside;                  // Not on the way from one flag to the next (for the tools and tests).

	bool Moves() const { return moveSeconds != 0.0F || spinSeconds != 0.0F; }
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
	std::vector<LevelFlag>  checkpoints;
	bool      hasFinish;
	LevelFlag finish;
};

	/// Reads a level file. False : error says what's wrong and on which line.
bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize );

	/// The CRC the game gives a name (its classes, for instance).
uint32_t NameCRC( const char* name, int length = -1 );
