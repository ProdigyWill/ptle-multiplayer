#include "LevelFile.h"

#include "LevelPlace.h"

#include "gizmod/types/Projectile.h"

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
static const float MIN_FOG      = 20.0F;
static const float MOST_HASTE   = 10.0F;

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

struct ModelName { const char* name; uint32_t crc; int own; };

void PlaceModelName( uint32_t levelHash, int model, char* name, int size )
{
	if ( model ) sprintf_s( name, size, "PLACE_%.8X_%d", levelHash, model );
	else sprintf_s( name, size, "PLACE_%.8X", levelHash );
}

uint32_t PlaceModelCRC( uint32_t levelHash, int model )
{
	char name[32];
	PlaceModelName( levelHash, model, name, sizeof(name) );
	return NameCRC( name );
}

// A signal's number, by its name : a new one if it wasn't there. -1 : too many.
static int SignalNumber( const char* name, CustomLevel& level )
{
	if ( !name[0] ) return -1;
	for ( size_t i = 0; i < level.signals.size(); i++ )
		if ( _stricmp( level.signals[i].name.c_str(), name ) == 0 ) return (int) i;
	if ( level.signals.size() >= MAX_SIGNALS ) return -1;
	const LevelSignal signal = { name, 0.0F, false, -1 };
	level.signals.push_back( signal );
	return (int) level.signals.size() - 1;
}

// The rest of the line, to show.
static std::string TakeText( Words& words )
{
	std::string all;
	while ( !words.Done() ) all += std::string( all.empty() ? "" : " " ) + words.Take();
	char clean[MAX_SAID + 1];
	CleanLevelName( all.c_str(), (int) all.size(), clean, sizeof(clean) );
	return clean;
}

// A place's name, if it has one. It's the last thing on its line.
static bool ReadCalled( Words& words, std::string& called )
{
	if ( words.Done() ) return true;
	if ( !words.Is( "called" ) ) return false;
	words.Take();
	called = TakeText( words );
	return !called.empty();
}

static bool ReadBox( Words& words, LevelBox& box )
{
	if ( !words.Numbers( box.low, 3 ) || !words.Numbers( box.high, 3 ) ) return false;
	for ( int i = 0; i < 3; i++ )
		if ( box.low[i] >= box.high[i] ) return false;
	return true;
}

static bool ReadColor( Words& words, float color[3] )
{
	if ( !words.Numbers( color, 3 ) ) return false;
	for ( int i = 0; i < 3; i++ ) {
		if ( color[i] < 0.0F || color[i] > 255.0F ) return false;
		color[i] /= 255.0F;
	}
	return true;
}

static bool ReadFog( Words& words, LevelFog& fog )
{
	return ReadColor( words, fog.color ) && words.Number( fog.distance ) && fog.distance >= MIN_FOG;
}

static bool ReadFlag( Words& words, LevelFlag& flag )
{
	return words.Numbers( flag.position, 3 ) && words.Number( flag.turn );
}

// The signal a flag, a zone or a mood waits for, if there is one.
static bool ReadWaits( Words& words, CustomLevel& level, int& waits )
{
	if ( !words.Is( "when" ) ) return true;
	words.Take();
	waits = SignalNumber( words.Take(), level );
	return waits >= 0;
}

// One more of the signals something waits for.
static bool ReadWhen( Words& words, CustomLevel& level, int when[MAX_WHENS], int& whens )
{
	words.Take();
	const int signal = SignalNumber( words.Take(), level );
	if ( signal < 0 || whens >= MAX_WHENS ) return false;
	when[whens++] = signal;
	return true;
}

static HitBy ReadHitBy( const char* word )
{
	static const struct { const char* word; HitBy by; } ALL[] = { { "sling", HIT_SLING }, { "torch", HIT_TORCH }, { "tnt", HIT_TNT }, { "smash", HIT_SMASH }, { "strike", HIT_STRIKE } };
	for ( const auto& a : ALL )
		if ( _stricmp( a.word, word ) == 0 ) return a.by;
	return HIT_NOTHING;
}

static bool ReadPiece( Words& words, const std::vector<ModelName>& models, CustomLevel& level, LevelPiece& piece )
{
	const char* name = words.Take();
	piece = LevelPiece();
	piece.from = piece.until = piece.gives = -1;
	for ( const ModelName& m : models )
		if ( _stricmp( m.name, name ) == 0 ) { piece.model = m.crc; piece.own = m.own; }
	if ( !piece.model ) return false;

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
		else if ( words.Is( "loop" ) )    { words.Take(); piece.loops    = true; }
		else if ( words.Is( "deadly" ) )  { words.Take(); piece.deadly   = true; }
		else if ( words.Is( "hurts" ) )   { words.Take(); piece.hurts    = true; }
		else if ( words.Is( "freezes" ) ) { words.Take(); piece.freezes  = true; }
		else if ( words.Is( "crushes" ) ) { words.Take(); piece.crushes  = true; }
		else if ( words.Is( "shield" ) )  { words.Take(); piece.shielded = true; }
		else if ( words.Is( "by" ) ) {
			words.Take();
			if ( (piece.by = ReadHitBy( words.Take() )) == HIT_NOTHING ) return false;
		}
		else if ( words.Is( "aside" ) ) {
			words.Take();
			piece.aside = true;
		}
		else if ( words.Is( "swing" ) ) {
			words.Take();
			if ( !words.Number( piece.swingDegrees ) || !words.Number( piece.swingSeconds ) || piece.swingSeconds < MIN_SECONDS ) return false;
		}
		else if ( words.Is( "when" ) ) {
			if ( !ReadWhen( words, level, piece.when, piece.whens ) ) return false;
		}
		else if ( words.Is( "from" ) ) {
			words.Take();
			if ( (piece.from = SignalNumber( words.Take(), level )) < 0 ) return false;
		}
		else if ( words.Is( "until" ) ) {
			words.Take();
			if ( (piece.until = SignalNumber( words.Take(), level )) < 0 ) return false;
		}
		else if ( words.Is( "gives" ) ) {
			words.Take();
			if ( (piece.gives = SignalNumber( words.Take(), level )) < 0 ) return false;
		}
		else if ( words.Is( "after" ) ) {
			words.Take();
			if ( !words.Number( piece.afterSeconds ) || piece.afterSeconds < 0.0F ) return false;
		}
		else if ( words.Is( "steady" ) ) {
			words.Take();
			piece.steady = true;
		}
		else if ( words.Is( "gathers" ) ) {
			words.Take();
			if ( !words.Number( piece.gathersFrom ) || !words.Number( piece.gathersSeconds ) ) return false;
			if ( piece.gathersFrom < 0.0F || piece.gathersFrom > 1.0F || piece.gathersSeconds <= 0.0F ) return false;
		}
		else if ( words.Is( "chases" ) ) {
			words.Take();
			if ( !words.Number( piece.chasesFrom ) || !words.Number( piece.chasesTimes ) || !words.Number( piece.chasesPast ) ) return false;
			if ( piece.chasesFrom < 1.0F || piece.chasesTimes < 1.0F || piece.chasesTimes > MOST_HASTE ) return false;
		}
		else if ( words.Is( "spent" ) ) {
			words.Take();
			piece.spent = true;
		}
		else if ( words.Is( "rolls" ) ) {
			words.Take();
			if ( !words.Number( piece.rollRadius ) || piece.rollRadius < 0.5F ) return false;
		}
		else if ( words.Is( "flies" ) ) {
			words.Take();
			piece.flies = true;
			if ( !words.Numbers( piece.flight, 3 ) || !words.Number( piece.floor ) ) return false;
		}
		else if ( words.Is( "take" ) || words.Is( "treasure" ) ) {
			piece.taken     = true;
			piece.treasure |= words.Is( "treasure" );
			words.Take();
		}
		else if ( words.Is( "grab" ) ) {
			words.Take();
			piece.taken = piece.grabbed = true;
		}
		else if ( words.Is( "say" ) ) {
			words.Take();
			piece.says = TakeText( words );
		}
		else return false;
	}
	level.treasures += piece.treasure;
	if ( piece.freezes ) level.freezes = true;
	if ( piece.flies && (piece.from < 0 || piece.moveSeconds || piece.floor > piece.position[2]) ) return false;
	if ( piece.spent && !piece.Goes() ) return false;
	if ( piece.chasesTimes && (!piece.Goes() || !piece.steady) ) return false;
	if ( piece.gathersSeconds && (!piece.Goes() || !piece.steady || piece.gathersSeconds > piece.moveSeconds) ) return false;
	return !piece.loops || (piece.moveSeconds && !piece.whens);
}

static bool ReadWater( Words& words, LevelWater& water )
{
	static const float SMALLEST = 4.0F;
	static const int ORDINARY = 0, ELECTRIC = 3;     // (3 is what gives him a shock : the game sees to that itself.)
	static const float KINDS = 10.0F;

	if ( !words.Numbers( water.position, 3 ) || !words.Numbers( water.size, 2 ) ) return false;
	water.deadly = words.Is( "deadly" );
	if ( water.deadly ) words.Take();
	water.kind = water.deadly ? ELECTRIC : ORDINARY;
	if ( words.Is( "kind" ) ) {
		float kind = 0.0F;
		words.Take();
		if ( !words.Number( kind ) || kind < 0.0F || kind >= KINDS ) return false;
		water.kind = (int) kind;
	}
	water.litAs[0] = water.litAs[1] = 0;
	if ( words.Is( "lit" ) ) {
		words.Take();
		if ( !words.CRC( water.litAs[0] ) || !words.CRC( water.litAs[1] ) ) return false;
	}
	return water.size[0] >= SMALLEST && water.size[1] >= SMALLEST;
}

static bool ReadVine( Words& words, LevelVine& vine )
{
	vine = LevelVine();
	if ( !words.Numbers( vine.position, 3 ) ) return false;
	if ( words.Is( "look" ) ) {
		float look = 0.0F;
		words.Take();
		if ( !words.Number( look ) || look < 0.0F || look >= (float) VINE_LOOKS ) return false;
		vine.look = (int) look;
	}
	return true;
}

static bool ReadLever( Words& words, CustomLevel& level, LevelLever& lever )
{
	lever = LevelLever();
	lever.gives = lever.until = -1;
	if ( !words.Numbers( lever.position, 3 ) || !words.Number( lever.turn ) ) return false;
	while ( !words.Done() ) {
		const std::string word = words.Take();
		if ( word == "gives" )      { if ( (lever.gives = SignalNumber( words.Take(), level )) < 0 ) return false; }
		else if ( word == "until" ) { if ( (lever.until = SignalNumber( words.Take(), level )) < 0 ) return false; }
		else if ( word == "metal" ) lever.metal = true;
		else return false;
	}
	return lever.gives >= 0;
}

static bool ReadEffect( Words& words, CustomLevel& level, LevelEffect& effect )
{
	effect = LevelEffect();
	effect.when = effect.until = -1;
	if ( !words.CRC( effect.type ) || !effect.type || !words.Numbers( effect.position, 3 ) ) return false;
	while ( !words.Done() ) {
		const std::string word = words.Take();
		if ( word == "turn" ) {
			if ( !words.Number( effect.turn ) || !words.Number( effect.pitch ) || !words.Number( effect.roll ) ) return false;
		}
		else if ( word == "when" )  { if ( (effect.when  = SignalNumber( words.Take(), level )) < 0 ) return false; }
		else if ( word == "until" ) { if ( (effect.until = SignalNumber( words.Take(), level )) < 0 ) return false; }
		else if ( word == "after" ) { if ( !words.Number( effect.afterSeconds ) || effect.afterSeconds < 0.0F ) return false; }
		else if ( word == "for" )   { if ( !words.Number( effect.forSeconds ) || effect.forSeconds < MIN_BLINK ) return false; }
		else return false;
	}
	return effect.when >= 0 || (effect.afterSeconds == 0.0F && effect.forSeconds == 0.0F);
}

static bool ReadShot( Words& words, CustomLevel& level, LevelShot& shot )
{
	static const float SHORTEST = 0.5F, LONGEST = 10.0F;

	shot = LevelShot();
	shot.then = -1;
	std::string all = words.Take();
	for ( int& signal : shot.signal ) {
		signal = -1;
		if ( all.empty() ) continue;
		const size_t plus = all.find( '+' );
		if ( (signal = SignalNumber( all.substr( 0, plus ).c_str(), level )) < 0 ) return false;
		all = plus == std::string::npos ? "" : all.substr( plus + 1 );
	}
	if ( shot.signal[0] < 0 || !all.empty() || !words.Numbers( shot.eye, 3 ) || !words.Numbers( shot.target, 3 ) || !words.Number( shot.seconds ) ) return false;
	if ( shot.seconds < SHORTEST || shot.seconds > LONGEST ) return false;
	memcpy( shot.to, shot.eye, sizeof(shot.to) );
	if ( words.Is( "after" ) ) {
		words.Take();
		if ( !words.Number( shot.afterSeconds ) || shot.afterSeconds < 0.0F ) return false;
	}
	if ( words.Is( "to" ) ) {
		words.Take();
		if ( !words.Numbers( shot.to, 3 ) ) return false;
	}
	if ( words.Is( "then" ) ) {
		words.Take();
		if ( (shot.then = SignalNumber( words.Take(), level )) < 0 ) return false;
	}
	return true;
}

// Only what the game has thrown at him here in tests.
static uint32_t ReadThrown( const char* word )
{
	static const struct { const char* word; uint32_t type; } ALL[] = { { "melon", ProjectileType::HOWLER_MANGO }, { "coconut", ProjectileType::COCONUT_NOBOUNCE } };
	for ( const auto& a : ALL )
		if ( _stricmp( a.word, word ) == 0 ) return a.type;
	return 0;
}

static bool ReadThrower( Words& words, CustomLevel& level, LevelThrower& thrower )
{
	static const float SHORTEST = 0.5F;

	thrower = LevelThrower();
	thrower.type = ReadThrown( words.Take() );
	if ( !thrower.type || !words.Numbers( thrower.position, 3 ) || !words.Numbers( thrower.way, 3 ) || !words.Number( thrower.seconds ) ) return false;
	const float* const way = thrower.way;
	if ( thrower.seconds < SHORTEST || way[0] * way[0] + way[1] * way[1] + way[2] * way[2] < 0.01F ) return false;
	while ( !words.Done() ) {
		if ( words.Is( "when" ) ) {
			if ( !ReadWhen( words, level, thrower.when, thrower.whens ) ) return false;
			continue;
		}
		const std::string word = words.Take();
		if ( word == "phase" )       { if ( !words.Number( thrower.phase ) || thrower.phase < 0.0F || thrower.phase > 1.0F ) return false; }
		else if ( word == "uneven" ) { if ( !words.Number( thrower.uneven ) || thrower.uneven < 0.0F || thrower.uneven > 1.0F ) return false; }
		else if ( word == "seeks" )  { if ( !words.Number( thrower.seeksFrom ) || thrower.seeksFrom <= 0.0F ) return false; }
		else if ( word == "after" )  { if ( !words.Number( thrower.afterSeconds ) || thrower.afterSeconds < 0.0F ) return false; }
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

// The fall height a flag brings with it, if it does.
static bool ReadFall( Words& words, float& fall )
{
	if ( !words.Is( "fall" ) ) return true;
	words.Take();
	return words.Number( fall );
}

// Falling takes Harry back to a flag : one under the fall height would have him fall for ever.
static bool FlagsAboveFall( const CustomLevel& level )
{
	if ( level.start.position[2] <= level.fall ) return false;
	for ( size_t i = 0; i < level.checkpoints.size(); i++ )
		if ( level.checkpoints[i].position[2] <= level.falls[i] ) return false;
	return !level.hasFinish || level.finish.position[2] > level.finishFall;
}

static bool ReadSky( Words& words, const std::vector<ModelName>& models, CustomLevel& level )
{
	static const float MOST_SWAY = 180.0F, MIN_SWAY_SECONDS = 10.0F, MIN_FALL_SECONDS = 5.0F;

	LevelSky sky = { };
	const char* name = words.Take();
	for ( const ModelName& m : models )
		if ( _stricmp( m.name, name ) == 0 ) sky.model = m.own;
	if ( sky.model <= 0 ) return false;
	if ( words.Is( "sways" ) ) {
		words.Take();
		if ( !words.Number( sky.swaysBy ) || !words.Number( sky.swaySeconds ) || fabsf( sky.swaysBy ) > MOST_SWAY || sky.swaySeconds < MIN_SWAY_SECONDS ) return false;
	}
	else if ( words.Is( "twinkles" ) ) {
		words.Take();
		sky.twinkles = true;
	}
	else if ( words.Is( "falls" ) ) {
		words.Take();
		if ( !words.Number( sky.fallsEvery ) || !words.Number( sky.from ) || !words.Number( sky.to ) || sky.fallsEvery < MIN_FALL_SECONDS ) return false;
	}
	level.skies.push_back( sky );
	return true;
}

static bool ReadLine( Words& words, const char* what, CustomLevel& out, std::vector<ModelName>& models, bool& hasStart, std::string& place )
{
	if ( _stricmp( what, "place" ) == 0 ) {
		if ( words.Done() ) return false;
		place += words.Take();
		return true;
	}
	if ( _stricmp( what, "own" ) == 0 ) {
		ModelName m;
		m.name = words.Take();
		if ( words.Done() || models.size() >= MAX_MODELS ) return false;
		m.own = atoi( words.Take() );
		if ( m.own < 1 || m.own > MAX_PLACE_MODELS ) return false;
		m.crc = PlaceModelCRC( out.hash, m.own );
		models.push_back( m );
		return true;
	}
	if ( _stricmp( what, "dome" ) == 0 ) return out.skies.size() < MAX_SKIES && ReadSky( words, models, out );
	if ( _stricmp( what, "zone" ) == 0 ) {
		LevelZone zone;
		zone.signal = SignalNumber( words.Take(), out );
		zone.waits  = -1;
		if ( zone.signal < 0 || !ReadBox( words, zone.box ) || !ReadWaits( words, out, zone.waits ) || out.zones.size() >= MAX_ZONES ) return false;
		if ( words.Is( "say" ) ) {
			words.Take();
			zone.says = TakeText( words );
		}
		out.zones.push_back( zone );
		return true;
	}
	if ( _stricmp( what, "signal" ) == 0 ) {
		const int number = SignalNumber( words.Take(), out );
		if ( number < 0 ) return false;
		while ( !words.Done() ) {
			if ( words.Is( "again" ) ) {
				words.Take();
				out.signals[number].again = true;
				if ( words.Is( "until" ) ) {
					words.Take();
					const int until = SignalNumber( words.Take(), out );
					if ( until < 0 ) return false;
					out.signals[number].againUntil = until;
				}
				continue;
			}
			if ( words.Is( "when" ) ) {
				int when[MAX_WHENS], whens = out.signals[number].whens;
				memcpy( when, out.signals[number].when, sizeof(when) );
				if ( !ReadWhen( words, out, when, whens ) ) return false;
				memcpy( out.signals[number].when, when, sizeof(when) );    // (The list may have grown, and moved, meanwhile.)
				out.signals[number].whens = whens;
				continue;
			}
			if ( !words.Is( "lasts" ) ) return false;
			words.Take();
			if ( !words.Number( out.signals[number].lasts ) || out.signals[number].lasts < MIN_BLINK ) return false;
		}
		return true;
	}
	if ( _stricmp( what, "mood" ) == 0 ) {
		LevelMood mood;
		mood.music = 0;
		mood.waits = -1;
		if ( !ReadBox( words, mood.box ) || !ReadFog( words, mood.fog ) || out.moods.size() >= MAX_MOODS ) return false;
		if ( !words.Done() && !words.Is( "when" ) && !words.Is( "called" ) && !words.CRC( mood.music ) ) return false;
		if ( !ReadWaits( words, out, mood.waits ) || !ReadCalled( words, mood.called ) ) return false;
		out.moods.push_back( mood );
		return true;
	}
	if ( _stricmp( what, "water" ) == 0 ) {
		LevelWater water;
		if ( !ReadWater( words, water ) || out.waters.size() >= MAX_WATERS ) return false;
		out.waters.push_back( water );
		return true;
	}
	if ( _stricmp( what, "vine" ) == 0 ) {
		LevelVine vine;
		if ( !ReadVine( words, vine ) || out.vines.size() >= MAX_VINES ) return false;
		out.vines.push_back( vine );
		return true;
	}
	if ( _stricmp( what, "lever" ) == 0 ) {
		LevelLever lever;
		if ( !ReadLever( words, out, lever ) || out.levers.size() >= MAX_LEVERS ) return false;
		out.levers.push_back( lever );
		return true;
	}
	if ( _stricmp( what, "effect" ) == 0 ) {
		LevelEffect effect;
		if ( !ReadEffect( words, out, effect ) || out.effects.size() >= MAX_EFFECTS ) return false;
		out.effects.push_back( effect );
		return true;
	}
	if ( _stricmp( what, "shot" ) == 0 ) {
		LevelShot shot;
		if ( !ReadShot( words, out, shot ) || out.shots.size() >= MAX_SHOTS ) return false;
		out.shots.push_back( shot );
		return true;
	}
	if ( _stricmp( what, "thrower" ) == 0 ) {
		LevelThrower thrower;
		if ( !ReadThrower( words, out, thrower ) || out.throwers.size() >= MAX_THROWERS ) return false;
		out.throwers.push_back( thrower );
		return true;
	}
	if ( _stricmp( what, "closeup" ) == 0 ) {
		static const float CLOSEST = 6.0F;
		LevelCloseup closeup;
		if ( !ReadBox( words, closeup.box ) || !words.Number( closeup.distance ) || closeup.distance < CLOSEST || out.closeups.size() >= MAX_CLOSEUPS ) return false;
		out.closeups.push_back( closeup );
		return true;
	}
	if ( _stricmp( what, "fog" ) == 0 )   return ReadFog( words, out.fog );
	if ( _stricmp( what, "music" ) == 0 ) return words.CRC( out.music ) && ReadCalled( words, out.musicCalled );
	if ( _stricmp( what, "sky" ) == 0 )   return out.hasSky = ReadColor( words, out.sky );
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
		m.own  = 0;
		if ( !words.CRC( m.crc ) || !m.crc || models.size() >= MAX_MODELS ) return false;
		models.push_back( m );
		return true;
	}
	if ( _stricmp( what, "piece" ) == 0 ) {
		LevelPiece piece;
		if ( !ReadPiece( words, models, out, piece ) || out.pieces.size() >= MAX_PIECES ) return false;
		out.pieces.push_back( piece );
		return true;
	}
	if ( _stricmp( what, "checkpoint" ) == 0 ) {
		LevelFlag flag;
		float fall = UNSET;   // The level's, which may be further down in the file.
		int waits  = -1;
		if ( !ReadFlag( words, flag ) || out.checkpoints.size() >= MAX_CHECKPOINTS ) return false;
		if ( !ReadFall( words, fall ) || !ReadWaits( words, out, waits ) ) return false;
		const bool quiet = words.Is( "quiet" );
		if ( quiet ) words.Take();
		LevelBox room = { { 1.0F, 1.0F, 1.0F }, { 0.0F, 0.0F, 0.0F } };
		if ( words.Is( "room" ) ) {
			words.Take();
			if ( !ReadBox( words, room ) ) return false;
		}
		out.quiet.push_back( quiet );
		out.rooms.push_back( room );
		out.checkpoints.push_back( flag );
		out.falls.push_back( fall );
		out.waits.push_back( waits );
		return true;
	}
	if ( _stricmp( what, "finish" ) == 0 ) {
		if ( !ReadFlag( words, out.finish ) || !ReadFall( words, out.finishFall ) || !ReadWaits( words, out, out.finishWaits ) ) return false;
		if ( words.Is( "gives" ) ) {
			words.Take();
			if ( (out.finishGives = SignalNumber( words.Take(), out )) < 0 ) return false;
		}
		return out.hasFinish = true;
	}
	return false;
}

static bool HasItsModels( const CustomLevel& level )
{
	const int models = level.place ? (int) level.place->models.size() : 0;
	for ( const LevelSky& sky : level.skies )
		if ( sky.model > models ) return false;
	for ( const LevelPiece& piece : level.pieces )
		if ( piece.own > models ) return false;
	return true;
}

// Its place, and all its pieces of the place's own models, as if he saw them all at once.
static bool CanBeDrawn( const CustomLevel& level )
{
	std::vector<Drawn> models;
	for ( const PlaceShape& model : level.place->models ) models.push_back( DrawnIn( model ) );
	Drawn all = DrawnIn( level.place->ground );
	for ( const LevelPiece& piece : level.pieces ) {
		if ( !piece.own ) continue;
		all.meshes    += models[piece.own - 1].meshes;
		all.triangles += models[piece.own - 1].triangles;
	}
	uint32_t skyTriangles = 0;
	for ( const LevelSky& sky : level.skies ) skyTriangles += models[sky.model - 1].triangles;
	return all.meshes <= MAX_PLACE_MESHES && all.triangles <= MAX_PLACE_TRIANGLES && skyTriangles <= MAX_SKY_TRIANGLES;
}

bool ReadLevelText( const std::string& text, CustomLevel& out, char* error, int errorSize )
{
	out = CustomLevel();
	out.fall = -MAX_DISTANCE;
	out.finishWaits = out.finishGives = -1;
	out.finishFall  = UNSET;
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
	if ( out.finishFall == UNSET ) out.finishFall = out.falls.empty() ? out.fall : out.falls.back();   // Still the last checkpoint's.
	if ( !FlagsAboveFall( out ) ) {
		sprintf_s( error, errorSize, "its start or a flag is under its fall height" );
		return false;
	}
	if ( !place.empty() ) {
		const std::shared_ptr<LevelPlace> read = std::make_shared<LevelPlace>();
		if ( !ReadPlace( place, *read, error, errorSize ) ) return false;
		out.place = read;
	}
	if ( !HasItsModels( out ) ) {
		sprintf_s( error, errorSize, "its place doesn't have a model it uses" );
		return false;
	}
	if ( out.place && !CanBeDrawn( out ) ) {
		sprintf_s( error, errorSize, "there's too much to draw in it" );
		return false;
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
