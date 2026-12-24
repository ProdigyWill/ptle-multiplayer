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
	for ( uint16_t vertex : out.triangles )
		if ( vertex >= vertices ) return false;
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

	uint32_t vertices = 0, triangles = 0, solidTriangles = 0;
	if ( !r.read<uint16_t>( count ) || !count || count > MAX_PLACE_PARTS ) return false;
	out.parts.resize( count );
	for ( PlacePart& part : out.parts ) {
		uint8_t seeThrough = 0, meshes = 0;
		if ( !r.read<uint8_t>( seeThrough ) || !r.read<uint8_t>( meshes ) || !meshes ) return false;
		part.seeThrough = seeThrough != 0;
		part.meshes.resize( meshes );
		for ( PlaceMesh& mesh : part.meshes ) {
			if ( !ReadMesh( r, out, false, mesh ) ) return false;
			vertices  += (uint32_t) mesh.positions.size() / 3;
			triangles += (uint32_t) mesh.triangles.size() / 3;
			if ( vertices > MAX_PLACE_VERTICES || triangles > MAX_PLACE_TRIANGLES ) return false;
		}
	}
	if ( !r.read<uint16_t>( count ) || !count || count > MAX_PLACE_SOLIDS ) return false;
	out.solids.resize( count );
	for ( PlaceMesh& solid : out.solids ) {
		if ( !ReadMesh( r, out, true, solid ) ) return false;
		vertices       += (uint32_t) solid.positions.size() / 3;
		solidTriangles += (uint32_t) solid.triangles.size() / 3;
		if ( vertices > MAX_PLACE_VERTICES || solidTriangles > MAX_SOLID_TRIANGLES ) return false;
	}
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
