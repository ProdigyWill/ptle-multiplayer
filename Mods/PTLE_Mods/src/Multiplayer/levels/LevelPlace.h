#pragma once

#include <stdint.h>

#include <string>
#include <vector>


// A custom level's own place : ground, walls and all, instead of those of the level it's
// built on. It's made by a program (scripts/levels/place.py), and goes in the level file as
// text (its place lines : base 64, of deflate data).
//
// Unpacked, low bytes first :
//
//	char  "PLC1"
//	u16   materials, then for each : u32, the CRC of one of the game's shaders
//	f32x3 the ambient light (Harry's, and everything's that isn't the place itself)
//	u16   lights, then for each : f32x3 position, f32x3 color, f32 full within, f32 none beyond
//	u16   parts, seen or left out as one, then for each :
//	      u8 1 if it's seen through, u8 meshes, then for each :
//	          u8 material, u16 vertices, u16 triangles, f32x3 origin
//	          positions, i16x3, from the origin, in 1/64
//	          texture coordinates, i16x2, in 1/512
//	          colors, u8x4 (128 : as the texture is), the light that falls there
//	          triangles, u16x3, counterclockwise from the front
//	u16   solids, what stops Harry and the camera, then for each :
//	      u8 material, u16 vertices, u16 triangles, f32x3 origin, positions and triangles as above
//	u16   models of its own, for its pieces and its sky, then for each : parts and solids as
//	      above, round its own middle (no solids : nothing bumps into it)
//
// The i16 and u16 lists are kept as differences, one coordinate after the other : they pack better.

static const uint32_t MAX_PLACE_SIZE      = 12 * 1024 * 1024;   // Unpacked.
static const int      MAX_PLACE_MATERIALS = 200;
static const int      MAX_PLACE_LIGHTS    = 200;
static const int      MAX_PLACE_PARTS     = 2000;
static const int      MAX_PLACE_SOLIDS    = 500;
static const int      MAX_PLACE_MODELS    = 100;
static const uint32_t MAX_PLACE_VERTICES  = 250000;             // In all, the solids' too.
static const uint32_t MAX_PLACE_TRIANGLES = 300000;             // Drawn : in all, and by all its pieces of its own models.
static const uint32_t MAX_PLACE_MESHES    = 5000;               // The same.
static const uint32_t MAX_SKY_TRIANGLES   = 60000;              // Drawn by all that's its sky, beside those.
static const uint32_t MAX_SOLID_TRIANGLES = 60000;

struct PlaceMesh
{
	uint32_t shader;
	std::vector<float>    positions;   // x y z, each.
	std::vector<float>    coords;      // u v, each. (None, nor colors : a solid.)
	std::vector<uint8_t>  colors;      // r g b a, each.
	std::vector<uint16_t> triangles;
};

struct PlacePart
{
	bool seeThrough;
	std::vector<PlaceMesh> meshes;
};

struct PlaceLight
{
	float position[3], color[3];
	float full, none;
};

struct PlaceShape
{
	std::vector<PlacePart> parts;
	std::vector<PlaceMesh> solids;
};

struct Drawn { uint32_t meshes, triangles; };   // How much there is to draw.

struct LevelPlace
{
	std::vector<uint32_t>   shaders;
	float ambient[3];
	std::vector<PlaceLight> lights;
	PlaceShape              ground;
	std::vector<PlaceShape> models;
};

	/// Reads a level's place lines (all their base 64 put together). It may come from another
	/// player : nothing in it is believed. False : error says what's wrong.
bool ReadPlace( const std::string& text, LevelPlace& out, char* error, int errorSize );

	/// How much a model of its own has the game draw.
Drawn DrawnIn( const PlaceShape& shape );

	/// Is there ground to stand on right under this place (this far down at most) ?
bool PlaceGroundBelow( const LevelPlace& place, const float position[3], float down );

	/// How far along this line its walls are, 0 to 1 (1 : none in the way).
float PlaceWallAlong( const LevelPlace& place, const float from[3], const float to[3] );
