#include "LevelFile.h"

#include "LevelPlace.h"

#include <float.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const float MAX_DISTANCE = 10000.0F;
static const float UNSET        = 2.0F * MAX_DISTANCE;   // No number in a file is.
static const float MIN_SECONDS  = 0.5F;   // A move, a spin or a circle.
static const float MIN_BLINK    = 0.1F;
static const float MIN_FAR_PLANE = 50.0F;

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
	piece.circleRadius = piece.circleSeconds = 0.0F;
	piece.thereSeconds = piece.goneSeconds = piece.holdsSeconds = piece.backSeconds = 0.0F;
	piece.upright = piece.deadly = piece.aside = false;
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
		else if ( words.Is( "orbit" ) || words.Is( "wheel" ) ) {
			piece.upright = words.Is( "wheel" );
			words.Take();
			if ( !words.Number( piece.circleRadius ) || !words.Number( piece.circleSeconds ) || fabsf( piece.circleSeconds ) < MIN_SECONDS ) return false;
		}
		else if ( words.Is( "blink" ) ) {
			words.Take();
			if ( !words.Number( piece.thereSeconds ) || !words.Number( piece.goneSeconds ) || piece.thereSeconds < MIN_BLINK || piece.goneSeconds < MIN_BLINK ) return false;
		}
		else if ( words.Is( "crumble" ) ) {
			words.Take();
			if ( !words.Number( piece.holdsSeconds ) || !words.Number( piece.backSeconds ) || piece.holdsSeconds < MIN_BLINK || piece.backSeconds < MIN_BLINK ) return false;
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

void CleanLevelName( const char* in, int length, char* out, int size )
{
	int n = 0;
	for ( int i = 0; i < length && n < size - 1; i++ )
		if ( in[i] >= 32 && in[i] <= 126 && (n > 0 || in[i] != ' ') ) out[n++] = in[i];
	while ( n > 0 && out[n - 1] == ' ' ) n--;
	out[n] = 0;
}

// The rest of a line that starts with this word, spaces and all (a name). 0 : it doesn't.
static const char* RestOfLine( const char* line, const char* word )
{
	const size_t length = strlen( word );
	line += strspn( line, " \t" );
	if ( _strnicmp( line, word, length ) != 0 || (line[length] != ' ' && line[length] != '\t') ) return 0;
	return line + length;
}

// Falling takes Harry back to a flag : one under the fall height would have him fall for ever.
static bool FlagsAboveFall( const CustomLevel& level )
{
	if ( level.start.position[2] <= level.fall ) return false;
	for ( size_t i = 0; i < level.checkpoints.size(); i++ )
		if ( level.checkpoints[i].position[2] <= level.falls[i] ) return false;
	return true;
}

static bool ReadLine( Words& words, const char* what, CustomLevel& out, std::vector<ModelName>& models, bool& hasStart, std::string& place )
{
	if ( _stricmp( what, "place" ) == 0 ) {
		if ( words.Done() ) return false;
		place += words.Take();
		return true;
	}
	if ( _stricmp( what, "sky" ) == 0 ) {
		if ( !words.Numbers( out.sky, 3 ) ) return false;
		for ( float& part : out.sky ) {
			if ( part < 0.0F || part > 255.0F ) return false;
			part /= 255.0F;
		}
		return out.hasSky = true;
	}
	if ( _stricmp( what, "far" ) == 0 ) return words.Number( out.farPlane ) && out.farPlane >= MIN_FAR_PLANE;
	if ( _stricmp( what, "base" ) == 0 ) return words.CRC( out.base );
	if ( _stricmp( what, "remove" ) == 0 ) {
		if ( words.Done() ) return false;
		while ( !words.Done() ) out.removed.push_back( NameCRC( words.Take() ) );
		return out.removed.size() <= MAX_REMOVED;
	}
	if ( _stricmp( what, "start" ) == 0 ) return hasStart = ReadFlag( words, out.start );
	if ( _stricmp( what, "fall" ) == 0 ) return words.Number( out.fall );
	if ( _stricmp( what, "model" ) == 0 ) {
		ModelName m;
		m.name = words.Take();
		if ( !words.CRC( m.crc ) || !m.crc || models.size() >= MAX_MODELS ) return false;
		models.push_back( m );
		return true;
	}
	if ( _stricmp( what, "piece" ) == 0 ) {
		LevelPiece piece;
		if ( !ReadPiece( words, models, piece ) || out.pieces.size() >= MAX_PIECES ) return false;
		out.pieces.push_back( piece );
		return true;
	}
	if ( _stricmp( what, "checkpoint" ) == 0 ) {
		LevelFlag flag;
		float fall = UNSET;   // The level's, which may be further down in the file.
		if ( !ReadFlag( words, flag ) || out.checkpoints.size() >= MAX_CHECKPOINTS ) return false;
		if ( words.Is( "fall" ) ) {
			words.Take();
			if ( !words.Number( fall ) ) return false;
		}
		out.checkpoints.push_back( flag );
		out.falls.push_back( fall );
		return true;
	}
	if ( _stricmp( what, "finish" ) == 0 ) return out.hasFinish = ReadFlag( words, out.finish );
	return false;
}

bool ReadLevelText( const std::string& text, CustomLevel& out, char* error, int errorSize )
{
	out = CustomLevel();
	out.fall = -MAX_DISTANCE;
	if ( text.empty() || text.size() > MAX_LEVEL_SIZE ) {
		sprintf_s( error, errorSize, text.empty() ? "it's empty" : "it's too big (over %u KB)", MAX_LEVEL_SIZE / 1024 );
		return false;
	}
	// What's read here is all that's in it : a zero would hide the rest.
	for ( char c : text ) {
		if ( (unsigned char) c >= 32 || c == '\n' || c == '\t' ) continue;
		sprintf_s( error, errorSize, "it isn't a text file" );
		return false;
	}
	out.text = text;
	out.hash = NameCRC( text.c_str(), (int) text.size() );

	std::vector<char> lines( text.c_str(), text.c_str() + text.size() + 1 );   // Cut up as it's read.
	bool hasStart = false;
	std::vector<ModelName> models;
	std::string place;   // Its text.
	int number = 0;
	for ( char* line = &lines[0]; line; ) {
		number++;
		char* next = strchr( line, '\n' );
		if ( next ) *next++ = 0;
		if ( char* comment = strchr( line, '#' ) ) *comment = 0;

		const char* name   = RestOfLine( line, "name" );
		const char* author = RestOfLine( line, "author" );
		if ( name )   CleanLevelName( name, (int) strlen( name ), out.name, sizeof(out.name) );
		if ( author ) CleanLevelName( author, (int) strlen( author ), out.author, sizeof(out.author) );
		if ( name || author ) {
			line = next;
			continue;
		}

		Words words;
		words.next = 0;
		char* context = 0;
		for ( char* w = strtok_s( line, " \t", &context ); w; w = strtok_s( 0, " \t", &context ) )
			words.word.push_back( w );
		line = next;
		if ( words.Done() ) continue;

		const char* what = words.Take();
		if ( !ReadLine( words, what, out, models, hasStart, place ) || !words.Done() ) {
			sprintf_s( error, errorSize, "line %d (%.40s) isn't right", number, what );
			return false;
		}
	}

	if ( !out.base || !hasStart ) {
		sprintf_s( error, errorSize, "it needs a %s line", out.base ? "start" : "base" );
		return false;
	}
	for ( float& fall : out.falls )
		if ( fall == UNSET ) fall = out.fall;
	if ( !FlagsAboveFall( out ) ) {
		sprintf_s( error, errorSize, "its start or a checkpoint is under its fall height" );
		return false;
	}
	if ( !place.empty() ) {
		const std::shared_ptr<LevelPlace> read = std::make_shared<LevelPlace>();
		if ( !ReadPlace( place, *read, error, errorSize ) ) return false;
		out.place = read;
	}
	if ( !out.name[0] ) strcpy_s( out.name, "No name" );
	return true;
}

bool ReadLevelFile( const char* path, CustomLevel& out, char* error, int errorSize )
{
	FILE* f = 0;
	if ( fopen_s( &f, path, "rb" ) != 0 || !f ) {
		sprintf_s( error, errorSize, "can't open the file" );
		return false;
	}
	// Room for more than a level may have : enough to see it's too big.
	std::vector<char> data( 2 * MAX_LEVEL_SIZE );
	data.resize( fread( &data[0], 1, data.size(), f ) );
	fclose( f );

	std::string text;
	for ( char c : data ) if ( c != '\r' ) text += c;
	return ReadLevelText( text, out, error, errorSize );
}
