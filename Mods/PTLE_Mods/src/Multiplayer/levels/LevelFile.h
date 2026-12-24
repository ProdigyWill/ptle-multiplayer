#pragma once

#include <stdint.h>

#include <memory>
#include <string>
#include <vector>


struct LevelPlace;


// A custom level : one of the game's levels with objects taken out and pieces of our own
// put in. It's a text file, one thing per line, # for comments :
//
//	name        Pusca's climb
//	author      ProdigyWill                 who made it (may be left out)
//	base        CFD2FE10                    the game's level (its CRC)
//	remove      EIPusca EIPuscaMinion       these classes' objects aren't made
//	start       x y z turn                  where Harry starts (turn : degrees, 0 faces +Y)
//	fall        z                           below this height, back to the last checkpoint
//	model       crate 042B3759              a short name for one of the game's models
//	piece       crate x y z turn            a solid piece, then maybe :
//	            tilt pitch roll             (degrees)
//	            move dx dy dz seconds       goes that far and back, over and over
//	            spin seconds                a full turn in that long (negative : clockwise)
//	            orbit radius seconds        circles round its place, flat (negative seconds : clockwise)
//	            wheel radius seconds        the same upright, along its turn, like a Ferris wheel's seat
//	            blink there gone            there for so many seconds, gone for so many, over and over
//	            crumble holds gone          gives way that long after Harry steps on it, and comes back
//	            phase 0..1                  how far into all that it is at first (not crumble)
//	            deadly                      touching it is like falling
//	            aside                       not part of the route (which is the pieces in their order)
//	checkpoint  x y z turn                  a flag : falling brings Harry back to the last one, then maybe :
//	            fall z                      the fall height from this flag on (a tower : falling
//	                                        onto the floors below counts too)
//	finish      x y z turn                  the last flag
//	sky         r g b                       the color behind everything (0 to 255 each)
//	far         distance                    how far one sees
//	place       <base 64>                   the level's own ground and walls, instead of the base's :
//	                                        LevelPlace.h, in as many lines as it takes, in order
//
// Distances are the game's units (Harry is about 5.5 tall), Z is up. Pieces keep their
// model's own size : no platform in the game is scaled, and one that is gets a broken box.

static const int MAX_PIECES      = 1000;
static const int MAX_MODELS      = 500;
static const int MAX_CHECKPOINTS = 100;
static const int MAX_REMOVED     = 200;
static const int MAX_LEVEL_NAME  = 63, MAX_LEVEL_AUTHOR = 31;   // Characters; longer is cut short.
static const uint32_t MAX_LEVEL_SIZE = 3 * 1024 * 1024;          // Bytes, of the whole file.

struct LevelPiece
{
	uint32_t model;
	float    position[3];
	float    turn, pitch, roll;   // Degrees.
	float    move[3], moveSeconds;   // 0 seconds : it stays put.
	float    spinSeconds;            // 0 : it doesn't.
	float    circleRadius, circleSeconds;   // Its orbit or wheel. 0 seconds : none.
	bool     upright;                // A wheel.
	float    thereSeconds, goneSeconds;     // Its blink. 0 : always there.
	float    holdsSeconds, backSeconds;     // Crumbles. 0 : it holds.
	float    phase;
	bool     deadly;
	bool     aside;                  // Not on the way from one flag to the next (for the tools and tests).

	bool Travels() const { return moveSeconds != 0.0F || circleSeconds != 0.0F; }
	bool Moves() const   { return Travels() || spinSeconds != 0.0F; }
	bool Vanishes() const { return goneSeconds != 0.0F || holdsSeconds != 0.0F; }
};

struct LevelFlag
{
	float position[3];
	float turn;
};

struct CustomLevel
{
	char     name[MAX_LEVEL_NAME + 1];
	char     author[MAX_LEVEL_AUTHOR + 1];   // Empty : it doesn't say.
	uint32_t base;
	std::string text;    // The whole file, as it's read : no '\r' (git may add them).
	uint32_t hash;       // The text's CRC : the same level for everyone in the room.
	std::vector<uint32_t> removed;   // Class name CRCs.
	LevelFlag start;
	float    fall;
	std::vector<LevelPiece> pieces;
	std::vector<LevelFlag>  checkpoints;
	std::vector<float>      falls;   // Each checkpoint's fall height, once it's the last one grabbed.
	bool      hasFinish;
	LevelFlag finish;
	std::shared_ptr<const LevelPlace> place;   // None : the base's own.
	bool      hasSky;
	float     sky[3];                          // 0 to 1.
	float     farPlane;                        // 0 : the game's.
};

	/// Reads a level file. False : error says what's wrong and on which line.
bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize );

	/// The same for a file's text. It may come from another player : nothing in it is
	/// believed (LevelLibrary.h has the checks a file we were sent has to pass as well).
bool ReadLevelText( const std::string& text, CustomLevel& out, char* error, int errorSize );

	/// A name to show : what our fonts have (printable ASCII), at most size - 1 of it.
void CleanLevelName( const char* in, int length, char* out, int size );

	/// The CRC the game gives a name (its classes, for instance).
uint32_t NameCRC( const char* name, int length = -1 );
