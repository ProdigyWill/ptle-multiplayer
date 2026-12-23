#include "LevelFile.h"

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const size_t MAX_FILE_SIZE = 1024 * 1024;
static const int    MAX_PIECES    = 1000;
static const float  MAX_DISTANCE  = 10000.0F;
static const float  MIN_SECONDS   = 0.5F;   // A move or a spin.

uint32_t NameCRC( const char* name, int length )
{
	if ( length < 0 ) length = (int) strlen( name );
	uint32_t crc = 0xFFFFFFFF;
	for ( int i = 0; i < length; i++ ) {
		crc ^= (uint8_t) name[i];
		for ( int bit = 0; bit < 8; bit++ )
			crc = (crc >> 1) ^ ((crc & 1) ? 0xEDB88320 : 0);
	}
	return ~crc;
}


// --------------------------------------------------------------------------------
// One line's words.
// --------------------------------------------------------------------------------

struct Words
{
	std::vector<char*> word;
	size_t next;

	bool Done() const { return next >= word.size(); }
	const char* Take() { return Done() ? "" : word[next++]; }

	bool Is( const char* what ) const { return !Done() && _stricmp( word[next], what ) == 0; }

	bool Number( float& out )
	{
		if ( Done() ) return false;
		char* end = 0;
		const float value = strtof( word[next], &end );
		if ( end == word[next] || *end || !_finite( value ) || fabsf( value ) > MAX_DISTANCE ) return false;
		out = value;
		next++;
		return true;
	}

	bool Numbers( float* out, int count )
	{
		for ( int i = 0; i < count; i++ )
			if ( !Number( out[i] ) ) return false;
		return true;
	}

	bool CRC( uint32_t& out )
	{
		if ( Done() ) return false;
		char* end = 0;
		out = strtoul( word[next], &end, 16 );
		if ( end == word[next] || *end ) return false;
		next++;
		return true;
	}
};

struct ModelName { const char* name; uint32_t crc; };

static bool ReadFlag( Words& words, LevelFlag& flag )
{
	return words.Numbers( flag.position, 3 ) && words.Number( flag.turn );
}

static bool ReadPiece( Words& words, const std::vector<ModelName>& models, LevelPiece& piece )
{
	const char* name = words.Take();
	piece.model = 0;
	for ( const ModelName& m : models )
		if ( _stricmp( m.name, name ) == 0 ) piece.model = m.crc;
	if ( !piece.model ) return false;

	piece.pitch = piece.roll = 0.0F;
	piece.move[0] = piece.move[1] = piece.move[2] = 0.0F;
	piece.moveSeconds = piece.spinSeconds = piece.phase = 0.0F;
	piece.deadly = piece.aside = false;
	if ( !words.Numbers( piece.position, 3 ) || !words.Number( piece.turn ) ) return false;

	while ( !words.Done() ) {
		if ( words.Is( "tilt" ) ) {
			words.Take();
			if ( !words.Number( piece.pitch ) || !words.Number( piece.roll ) ) return false;
		}
		else if ( words.Is( "move" ) ) {
			words.Take();
			if ( !words.Numbers( piece.move, 3 ) || !words.Number( piece.moveSeconds ) || piece.moveSeconds < MIN_SECONDS ) return false;
		}
		else if ( words.Is( "spin" ) ) {
			words.Take();
			if ( !words.Number( piece.spinSeconds ) || fabsf( piece.spinSeconds ) < MIN_SECONDS ) return false;
		}
		else if ( words.Is( "phase" ) ) {
			words.Take();
			if ( !words.Number( piece.phase ) || piece.phase < 0.0F || piece.phase > 1.0F ) return false;
		}
		else if ( words.Is( "deadly" ) ) {
			words.Take();
			piece.deadly = true;
		}
		else if ( words.Is( "aside" ) ) {
			words.Take();
			piece.aside = true;
		}
		else return false;
	}
	return true;
}


// --------------------------------------------------------------------------------
// The file.
// --------------------------------------------------------------------------------

static bool ReadWhole( const char* path, std::vector<char>& text )
{
	FILE* f = 0;
	if ( fopen_s( &f, path, "rb" ) != 0 || !f ) return false;

	fseek( f, 0, SEEK_END );
	const long size = ftell( f );
	fseek( f, 0, SEEK_SET );
	bool ok = size > 0 && (size_t) size <= MAX_FILE_SIZE;
	if ( ok ) {
		text.resize( size + 1 );
		ok = fread( &text[0], 1, size, f ) == (size_t) size;
		text[size] = 0;
	}
	fclose( f );
	return ok;
}

bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize )
{
	std::vector<char> text;
	if ( !ReadWhole( path, text ) ) {
		sprintf_s( error, errorSize, "can't read %s", path );
		return false;
	}

	out = CustomLevel();
	out.fall = -MAX_DISTANCE;
	// Line endings don't count : git may change them.
	{
		std::vector<char> same;
		for ( char c : text ) if ( c && c != '\r' ) same.push_back( c );
		out.hash = NameCRC( same.empty() ? "" : &same[0], (int) same.size() );
	}

	bool hasStart = false;
	std::vector<ModelName> models;
	int number = 0;
	for ( char* line = &text[0]; line; ) {
		number++;
		char* next = strchr( line, '\n' );
		if ( next ) *next++ = 0;
		if ( char* comment = strchr( line, '#' ) ) *comment = 0;

		// The name keeps its spaces.
		char* first = line + strspn( line, " \t\r" );
		if ( _strnicmp( first, "name", 4 ) == 0 && (first[4] == ' ' || first[4] == '\t') ) {
			char* name = first + 4 + strspn( first + 4, " \t" );
			char* end = name + strlen( name );
			while ( end > name && strchr( " \t\r", end[-1] ) ) *--end = 0;
			strncpy_s( out.name, name, _TRUNCATE );
			line = next;
			continue;
		}

		Words words;
		words.next = 0;
		char* context = 0;
		for ( char* w = strtok_s( line, " \t\r", &context ); w; w = strtok_s( 0, " \t\r", &context ) )
			words.word.push_back( w );
		line = next;
		if ( words.Done() ) continue;

		const char* what = words.Take();
		bool ok = false;
		if ( _stricmp( what, "base" ) == 0 ) ok = words.CRC( out.base );
		else if ( _stricmp( what, "remove" ) == 0 ) {
			ok = !words.Done();
			while ( !words.Done() ) out.removed.push_back( NameCRC( words.Take() ) );
		}
		else if ( _stricmp( what, "start" ) == 0 ) ok = hasStart = ReadFlag( words, out.start );
		else if ( _stricmp( what, "fall" ) == 0 ) ok = words.Number( out.fall );
		else if ( _stricmp( what, "model" ) == 0 ) {
			ModelName m;
			m.name = words.Take();
			ok = words.CRC( m.crc ) && m.crc;
			if ( ok ) models.push_back( m );
		}
		else if ( _stricmp( what, "piece" ) == 0 ) {
			LevelPiece piece;
			ok = ReadPiece( words, models, piece ) && out.pieces.size() < MAX_PIECES;
			if ( ok ) out.pieces.push_back( piece );
		}
		else if ( _stricmp( what, "checkpoint" ) == 0 ) {
			LevelFlag flag;
			ok = ReadFlag( words, flag );
			if ( ok ) out.checkpoints.push_back( flag );
		}
		else if ( _stricmp( what, "finish" ) == 0 ) ok = out.hasFinish = ReadFlag( words, out.finish );

		if ( !ok || !words.Done() ) {
			sprintf_s( error, errorSize, "line %d (%s) isn't right", number, what );
			return false;
		}
	}

	if ( !out.base || !hasStart ) {
		sprintf_s( error, errorSize, "it needs a %s line", out.base ? "start" : "base" );
		return false;
	}
	return true;
}
