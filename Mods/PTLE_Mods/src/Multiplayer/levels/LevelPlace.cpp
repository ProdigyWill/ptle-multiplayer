#include "LevelPlace.h"

#include "util/Inflate.h"
#include "util/MemoryReader.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>


static const float MAX_COORDINATE = 4000.0F;    // How far from the middle anything may be.
static const float POSITION_UNIT  = 1.0F / 64.0F;
static const float COORD_UNIT     = 1.0F / 512.0F;
static const float MAX_LIGHT      = 8.0F;       // Of a light's color.


// --------------------------------------------------------------------------------
// The text.
// --------------------------------------------------------------------------------

static int Base64Digit( char c )
{
	if ( c >= 'A' && c <= 'Z' ) return c - 'A';
	if ( c >= 'a' && c <= 'z' ) return c - 'a' + 26;
	if ( c >= '0' && c <= '9' ) return c - '0' + 52;
	return c == '+' ? 62 : c == '/' ? 63 : -1;
}

static bool FromBase64( const std::string& text, std::vector<uint8_t>& out )
{
	uint32_t held = 0;
	int bits = 0;
	size_t length = text.size();
	while ( length > 0 && text[length - 1] == '=' ) length--;
	if ( text.size() - length > 2 ) return false;
	out.reserve( length * 3 / 4 );
	for ( size_t i = 0; i < length; i++ ) {
		const int digit = Base64Digit( text[i] );
		if ( digit < 0 ) return false;
		held = held << 6 | digit;
		bits += 6;
		if ( bits < 8 ) continue;
		bits -= 8;
		out.push_back( (uint8_t) (held >> bits) );
	}
	return true;
}


// --------------------------------------------------------------------------------
// The data.
// --------------------------------------------------------------------------------

static bool ReadFloats( MemoryReader& r, float* out, int count, float most )
{
	if ( !r.read( out, count * sizeof(float) ) ) return false;
	for ( int i = 0; i < count; i++ )
		if ( !_finite( out[i] ) || fabsf( out[i] ) > most ) return false;
	return true;
}

// Lists of 16-bit numbers, one list after the other : first all the low bytes, then the
// high ones, of how much each differs from the one before.
static bool ReadLists( MemoryReader& r, int lists, size_t count, std::vector<uint16_t>& out )
{
	const size_t total = lists * count;
	std::vector<uint8_t> bytes( total * 2 );
	if ( total && !r.read( &bytes[0], bytes.size() ) ) return false;
	out.resize( total );
	for ( int list = 0; list < lists; list++ ) {
		uint16_t value = 0;
		for ( size_t i = 0; i < count; i++ ) {
			const size_t at = list * count + i;
			value = (uint16_t) (value + (bytes[at] | bytes[total + at] << 8));
			out[i * lists + list] = value;
		}
	}
	return true;
}

static bool ReadMesh( MemoryReader& r, const LevelPlace& place, bool solid, PlaceMesh& out )
{
	uint8_t material = 0;
	uint16_t vertices = 0, triangles = 0;
	float origin[3];
	if ( !r.read<uint8_t>( material ) || !r.read<uint16_t>( vertices ) || !r.read<uint16_t>( triangles ) || !ReadFloats( r, origin, 3, MAX_COORDINATE ) ) return false;
	if ( material >= place.shaders.size() || vertices < 3 || !triangles ) return false;
	out.shader = place.shaders[material];

	std::vector<uint16_t> numbers;
	if ( !ReadLists( r, 3, vertices, numbers ) ) return false;
	out.positions.resize( numbers.size() );
	for ( size_t i = 0; i < numbers.size(); i++ ) {
		out.positions[i] = origin[i % 3] + (int16_t) numbers[i] * POSITION_UNIT;
		if ( fabsf( out.positions[i] ) > MAX_COORDINATE ) return false;
	}
	if ( !solid ) {
		if ( !ReadLists( r, 2, vertices, numbers ) ) return false;
		out.coords.resize( numbers.size() );
		for ( size_t i = 0; i < numbers.size(); i++ ) out.coords[i] = (int16_t) numbers[i] * COORD_UNIT;
		std::vector<uint8_t> bytes( vertices * 4 );   // All the reds, then the greens...
		if ( !r.read( &bytes[0], bytes.size() ) ) return false;
		out.colors.resize( bytes.size() );
		for ( size_t i = 0; i < bytes.size(); i++ ) out.colors[(i % vertices) * 4 + i / vertices] = bytes[i];
	}
	if ( !ReadLists( r, 3, triangles, out.triangles ) ) return false;
	bool any = false;    // One that isn't just a line : the game never draws nothing.
	for ( size_t i = 0; i < out.triangles.size(); i += 3 ) {
		const uint16_t* t = &out.triangles[i];
		if ( t[0] >= vertices || t[1] >= vertices || t[2] >= vertices ) return false;
		any |= t[0] != t[1] && t[1] != t[2] && t[2] != t[0];
	}
	return any;
}

struct Counted { uint32_t vertices, meshes, triangles, solidTriangles; };   // In all of it so far.

static bool ReadShape( MemoryReader& r, const LevelPlace& place, bool ground, Counted& counted, PlaceShape& out )
{
	uint16_t count = 0;
	if ( !r.read<uint16_t>( count ) || !count || count > MAX_PLACE_PARTS ) return false;
	out.parts.resize( count );
	for ( PlacePart& part : out.parts ) {
		uint8_t seeThrough = 0, meshes = 0;
		if ( !r.read<uint8_t>( seeThrough ) || !r.read<uint8_t>( meshes ) || !meshes ) return false;
		part.seeThrough = seeThrough != 0;
		part.meshes.resize( meshes );
		for ( PlaceMesh& mesh : part.meshes ) {
			if ( !ReadMesh( r, place, false, mesh ) ) return false;
			counted.vertices  += (uint32_t) mesh.positions.size() / 3;
			counted.triangles += (uint32_t) mesh.triangles.size() / 3;
			counted.meshes++;
			if ( counted.vertices > MAX_PLACE_VERTICES || counted.meshes > MAX_PLACE_MESHES || counted.triangles > MAX_PLACE_TRIANGLES ) return false;
		}
	}
	if ( !r.read<uint16_t>( count ) || (ground && !count) || count > MAX_PLACE_SOLIDS ) return false;
	out.solids.resize( count );
	for ( PlaceMesh& solid : out.solids ) {
		if ( !ReadMesh( r, place, true, solid ) ) return false;
		counted.vertices       += (uint32_t) solid.positions.size() / 3;
		counted.solidTriangles += (uint32_t) solid.triangles.size() / 3;
		if ( counted.vertices > MAX_PLACE_VERTICES || counted.solidTriangles > MAX_SOLID_TRIANGLES ) return false;
	}
	return true;
}

static bool ReadData( MemoryReader& r, LevelPlace& out )
{
	char magic[4];
	uint16_t count = 0;
	if ( !r.read( magic, 4 ) || memcmp( magic, "PLC1", 4 ) != 0 ) return false;

	if ( !r.read<uint16_t>( count ) || !count || count > MAX_PLACE_MATERIALS ) return false;
	out.shaders.resize( count );
	if ( !r.read( &out.shaders[0], count * 4 ) ) return false;

	if ( !ReadFloats( r, out.ambient, 3, MAX_LIGHT ) ) return false;
	if ( !r.read<uint16_t>( count ) || count > MAX_PLACE_LIGHTS ) return false;
	out.lights.resize( count );
	for ( PlaceLight& light : out.lights ) {
		if ( !ReadFloats( r, light.position, 3, MAX_COORDINATE ) || !ReadFloats( r, light.color, 3, MAX_LIGHT ) || !ReadFloats( r, &light.full, 2, MAX_COORDINATE ) ) return false;
		if ( light.full < 0.0F || light.none <= light.full ) return false;
	}

	Counted counted = { 0, 0, 0, 0 };
	if ( !ReadShape( r, out, true, counted, out.ground ) ) return false;
	if ( !r.read<uint16_t>( count ) || count > MAX_PLACE_MODELS ) return false;
	out.models.resize( count );
	for ( PlaceShape& model : out.models )
		if ( !ReadShape( r, out, false, counted, model ) ) return false;
	return true;
}

bool ReadPlace( const std::string& text, LevelPlace& out, char* error, int errorSize )
{
	out = LevelPlace();
	std::vector<uint8_t> packed, data;
	if ( !FromBase64( text, packed ) || packed.empty() || !Inflate( &packed[0], packed.size(), MAX_PLACE_SIZE, data ) || data.empty() ) {
		sprintf_s( error, errorSize, "its place is damaged" );
		return false;
	}
	MemoryReader r( &data[0], (uint32_t) data.size() );
	if ( !ReadData( r, out ) || r.getPtr() != data.size() ) {
		sprintf_s( error, errorSize, "its place isn't right (byte %u of %u)", r.getPtr(), (uint32_t) data.size() );
		return false;
	}
	return true;
}

Drawn DrawnIn( const PlaceShape& shape )
{
	Drawn drawn = { 0, 0 };
	for ( const PlacePart& part : shape.parts ) {
		drawn.meshes += (uint32_t) part.meshes.size();
		for ( const PlaceMesh& mesh : part.meshes ) drawn.triangles += (uint32_t) mesh.triangles.size() / 3;
	}
	return drawn;
}

// (Slow : it looks at every triangle.)
bool PlaceGroundBelow( const LevelPlace& place, const float position[3], float down )
{
	const float x = position[0], y = position[1];
	for ( const PlaceMesh& solid : place.ground.solids ) {
		for ( size_t t = 0; t < solid.triangles.size(); t += 3 ) {
			const float* a = &solid.positions[solid.triangles[t] * 3];
			const float* b = &solid.positions[solid.triangles[t + 1] * 3];
			const float* c = &solid.positions[solid.triangles[t + 2] * 3];
			// (Seen from above, counterclockwise : its top.)
			const float all = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
			if ( all <= 0.0F ) continue;
			const float ofC = ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0])) / all;
			const float ofB = ((x - a[0]) * (c[1] - a[1]) - (y - a[1]) * (c[0] - a[0])) / all;
			if ( ofB < 0.0F || ofC < 0.0F || ofB + ofC > 1.0F ) continue;
			const float z = a[2] + (b[2] - a[2]) * ofB + (c[2] - a[2]) * ofC;
			if ( z <= position[2] && z >= position[2] - down ) return true;
		}
	}
	return false;
}

static float Dot( const float a[3], const float b[3] )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void Cross( const float a[3], const float b[3], float out[3] )
{
	for ( int i = 0; i < 3; i++ ) out[i] = a[(i + 1) % 3] * b[(i + 2) % 3] - a[(i + 2) % 3] * b[(i + 1) % 3];
}

// (As slow.)
float PlaceWallAlong( const LevelPlace& place, const float from[3], const float to[3] )
{
	static const float FLAT = 1.0e-6F;

	const float way[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] };
	float nearest = 1.0F;
	for ( const PlaceMesh& solid : place.ground.solids ) {
		for ( size_t t = 0; t < solid.triangles.size(); t += 3 ) {
			const float* a = &solid.positions[solid.triangles[t] * 3];
			const float* b = &solid.positions[solid.triangles[t + 1] * 3];
			const float* c = &solid.positions[solid.triangles[t + 2] * 3];
			const float ab[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, ac[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
			const float start[3] = { from[0] - a[0], from[1] - a[1], from[2] - a[2] };
			float p[3], q[3];
			Cross( way, ac, p );
			const float size = Dot( ab, p );
			if ( fabsf( size ) < FLAT ) continue;
			const float u = Dot( start, p ) / size;
			if ( u < 0.0F || u > 1.0F ) continue;
			Cross( start, ab, q );
			const float v = Dot( way, q ) / size;
			if ( v < 0.0F || u + v > 1.0F ) continue;
			const float along = Dot( ac, q ) / size;
			if ( along >= 0.0F && along < nearest ) nearest = along;
		}
	}
	return nearest;
}
