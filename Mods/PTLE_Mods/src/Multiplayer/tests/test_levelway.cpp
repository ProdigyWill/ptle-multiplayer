// A robot that plays a custom level by a list of places (PTLE_MP_LEVELTEST=17, PTLE_MP_WAYFILE) :
// for levels whose ground is a place of their own, where test_levelclimb.cpp has no pieces to go
// by. With nothing but his own keys and the camera. PTLE_MP_LEVELPART : only that section (from
// one flag to the next, from 1). 0 : all of it in one go. A line each :
//
//	section 3                 what follows goes from the second checkpoint to the third
//	give    sun               as if it had happened (for a section that's played on its own)
//	run     x y z
//	jump    x y z             runs that way and jumps, once, where the ground stops or a wall is
//	double  x y z             the same with a double jump
//	wait    1.5               seconds
//	take                      so many treasures must have been found by now (take 2)
//
// A moving piece is named by its place in the level file : he waits until it's near enough.
// He doesn't leave while something deadly would be in his way.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"
#include "levels/LevelPlace.h"
#include "levels/LevelSignals.h"

#include "ptle/ERLevel.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#ifdef PTLE_MP_EMBEDTESTS

static const float AIR_SPEED = 23.0F, START_SECONDS = 0.17F;
static const float SENT_BACK = 12.0F;       // Further than this in one tick : put back at a flag.
static const float JUMP_GAP = 9.0F, DOUBLE_GAP = 18.0F, MOVING_HALF = 4.6F;
static const int   MOST_MISSES = 8;
static const DWORD LEG_MS = 45000, SECTION_MS = 200000, WAY_MS = 390000;

static const WORD KEY_FORWARD = 'W', KEY_JUMP = VK_NUMPAD2;

enum LegKind { LEG_SECTION, LEG_GIVE, LEG_RUN, LEG_JUMP, LEG_DOUBLE, LEG_WAIT, LEG_TAKE };

struct Leg
{
	LegKind  kind;
	Vector3f to;
	int      number;                 // A section, how many treasures, a signal.
	float    seconds;
	std::vector<int> pieces;         // The moving ones that are there in the file.
};

static std::vector<Leg> g_legs;

static float Flat( const Vector3f& a, const Vector3f& b )
{
	return sqrtf( (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) );
}

static void ReadWay( const CustomLevel& level )
{
	static const char* const KINDS[] = { "section", "give", "run", "jump", "double", "wait", "take" };
	char path[MAX_PATH] = { 0, }, line[256];
	GetEnvironmentVariableA( "PTLE_MP_WAYFILE", path, sizeof(path) );
	FILE* f = 0;
	if ( fopen_s( &f, path, "r" ) != 0 || !f ) return;
	while ( fgets( line, sizeof(line), f ) ) {
		char word[16] = { 0, }, rest[64] = { 0, };
		Leg leg = {};
		if ( sscanf_s( line, "%15s %63s", word, (unsigned) sizeof(word), rest, (unsigned) sizeof(rest) ) < 1 || word[0] == '#' ) continue;
		int kind = 0;
		while ( kind < _countof(KINDS) && strcmp( word, KINDS[kind] ) ) kind++;
		if ( kind == _countof(KINDS) ) {
			mp_log( "[AT] WAY : what's \"%s\" ? WRONG\n", word );
			continue;
		}
		leg.kind    = (LegKind) kind;
		leg.number  = atoi( rest );
		leg.seconds = (float) atof( rest );
		if ( leg.kind == LEG_GIVE )
			for ( size_t i = 0; i < level.signals.size(); i++ ) if ( level.signals[i].name == rest ) leg.number = (int) i;
		if ( leg.kind == LEG_RUN || leg.kind == LEG_JUMP || leg.kind == LEG_DOUBLE ) {
			if ( sscanf_s( line, "%*s %f %f %f", &leg.to.x, &leg.to.y, &leg.to.z ) != 3 ) continue;
			for ( size_t i = 0; i < level.pieces.size(); i++ ) {
				const LevelPiece& p = level.pieces[i];
				const Vector3f place = { p.position[0], p.position[1], p.position[2] };
				if ( !p.deadly && p.Travels() && Flat( place, leg.to ) < 0.6F && fabsf( place.z - leg.to.z ) < 0.6F ) leg.pieces.push_back( (int) i );
			}
		}
		g_legs.push_back( leg );
	}
	fclose( f );
}

static void Face( EIHarry* harry, float dirX, float dirY )
{
	const LevelFlag behind = { { harry->m_position.x, harry->m_position.y, harry->m_position.z }, atan2f( -dirX, dirY ) * 180.0F / MP_PI };
	PlaceCamera( behind );
}

static void Press( WORD key, bool down )
{
	static bool forward = false, jump = false;
	bool& was = key == KEY_JUMP ? jump : forward;
	if ( was == down ) return;
	was = down;
	SendKey( key, down );
}

static bool GroundAt( const CustomLevel& level, EIHarry* harry, float x, float y, float z )
{
	const float above[3] = { x, y, z + 1.5F };
	if ( level.place && PlaceGroundBelow( *level.place, above, 4.0F ) ) return true;
	for ( float up = 0.8F; up > -1.7F; up -= 0.8F ) {
		const float at[3] = { x, y, z + up };
		for ( size_t i = 0; i < level.pieces.size(); i++ )
			if ( !level.pieces[i].deadly && !level.pieces[i].taken && PieceUnder( (int) i, harry, at ) ) return true;
	}
	return false;
}

// How far the ground goes on that way, level or along a slope.
static float Edge( const CustomLevel& level, EIHarry* harry, const Vector3f& at, float dirX, float dirY, float slope, float furthest )
{
	static const float STEP = 0.5F;
	for ( float out = STEP; out < furthest; out += STEP )
		if ( !GroundAt( level, harry, at.x + dirX * out, at.y + dirY * out, at.z ) && !GroundAt( level, harry, at.x + dirX * out, at.y + dirY * out, at.z + slope * out ) ) return out - STEP;
	return furthest;
}

// Something deadly will be in his way, if he leaves now.
static bool Danger( const CustomLevel& level, EIHarry* harry, const Vector3f& to )
{
	static const int STEP_MS = 40, AFTER_MS = 250;
	const Vector3f from = harry->m_position;
	const float flat = Flat( from, to );
	const int arrives = (int) ((flat / AIR_SPEED + START_SECONDS) * 1000.0F);
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !p.deadly || !p.Moves() || p.Goes() ) continue;
		const Vector3f place = { p.position[0], p.position[1], p.position[2] };
		if ( Flat( place, from ) > flat + 40.0F ) continue;
		for ( int ms = 0; ms < arrives + AFTER_MS; ms += STEP_MS ) {
			float along = (ms / 1000.0F - START_SECONDS * 0.6F) * AIR_SPEED / (flat + 0.01F);
			along = along < 0.0F ? 0.0F : along > 1.0F ? 1.0F : along;
			const Vector3f at = { from.x + (to.x - from.x) * along, from.y + (to.y - from.y) * along, from.z + (to.z - from.z) * along };
			for ( int late = -120; late <= 120; late += 120 )   // (He may be early or late.)
				if ( PieceWouldTouch( p, (int) i, harry, at, ms + late ) ) return true;
		}
	}
	return false;
}

static Vector3f PlaceIn( const CustomLevel& level, const Leg& leg, int piece, int ms )
{
	if ( piece < 0 ) return leg.to;
	float at[3];
	PiecePosition( level.pieces[piece], ms, at );
	const Vector3f out = { at[0], at[1], at[2] };
	return out;
}

// Where it'll be when he gets there.
static Vector3f Meets( const CustomLevel& level, const Leg& leg, int piece, const Vector3f& at, float start )
{
	float seconds = 0.8F;
	Vector3f to = leg.to;
	for ( int i = 0; i < 4; i++ ) {
		to      = PlaceIn( level, leg, piece, (int) (seconds * 1000.0F) );
		seconds = Flat( to, at ) / AIR_SPEED + start;
	}
	return to;
}

// The leg he starts again from : the section of the flag he's nearest to.
static int SectionLeg( const CustomLevel& level, const Vector3f& at )
{
	int best = 1;
	float nearest = 1.0e9F;
	for ( size_t i = 0; i <= level.checkpoints.size(); i++ ) {
		const LevelFlag& flag = i ? level.checkpoints[i - 1] : level.start;
		const Vector3f place = { flag.position[0], flag.position[1], flag.position[2] };
		const float away = Flat( place, at ) + fabsf( place.z - at.z );
		if ( away < nearest ) { nearest = away; best = (int) i + 1; }
	}
	for ( size_t i = 0; i < g_legs.size(); i++ )
		if ( g_legs[i].kind == LEG_SECTION && g_legs[i].number == best ) return (int) i;
	return 0;
}

enum Doing { STANDING, RUNNING, IN_THE_AIR };

static void EndWay( bool ok )
{
	Press( KEY_FORWARD, false );
	Press( KEY_JUMP, false );
	InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
}

void StepLevelWay( EIHarry* harry, DWORD now )
{
	static int leg = -1, part = 0, last = 0, falls = 0, piece = -1;
	static std::vector<int> missed;
	static Doing doing = STANDING;
	static bool again = false;
	static DWORD started = 0, legAt = 0, since = 0, putAt = 0, traced = 0, slowSince = 0, sectionAt = 0;
	static float topZ = 0.0F, nearest = 0.0F;
	static DWORD standsUntil = 0;
	static Vector3f before;

	const CustomLevel* level = PlayingLevel();
	if ( !level || harry->m_healthValue <= 0 ) return;
	const Vector3f at = harry->m_position;

	if ( leg < 0 ) {
		char word[16] = "0";
		GetEnvironmentVariableA( "PTLE_MP_LEVELPART", word, sizeof(word) );
		part = atoi( word );
		ReadWay( *level );
		last = (int) g_legs.size();
		missed.assign( g_legs.size() + 1, 0 );
		for ( size_t i = 0; i < g_legs.size(); i++ ) {
			if ( g_legs[i].kind != LEG_SECTION ) continue;
			if ( g_legs[i].number == (part ? part : 1) ) leg = (int) i;
			if ( part && g_legs[i].number == part + 1 ) last = (int) i;
		}
		if ( leg < 0 ) { mp_log( "[AT] WAY : no section %d : WRONG\n", part ); EndWay( false ); return; }
		PutHarry( harry, part > 1 ? level->checkpoints[part - 2] : level->start );
		before  = harry->m_position;
		started = sectionAt = legAt = since = putAt = now;
		mp_log( "[AT] WAY part %d : legs %d to %d.\n", part, leg + 1, last );
		return;
	}

	const float moved = Flat( at, before ), rising = at.z - before.z;
	before = at;
	if ( now - putAt > 300 && (moved > SENT_BACK || fabsf( rising ) > SENT_BACK) ) {
		falls++;
		const int misses = ++missed[leg];
		mp_log( "[AT] WAY leg %d : MISSED (%d), back at (%.1f, %.1f, %.1f).\n", leg + 1, misses, at.x, at.y, at.z );
		if ( misses >= MOST_MISSES ) { mp_log( "[AT] WAY leg %d : not once in %d tries : WRONG\n", leg + 1, misses ); EndWay( false ); return; }
		leg   = SectionLeg( *level, at );
		doing = STANDING;
		piece = -1;
		legAt = since = putAt = now;
		Press( KEY_FORWARD, false );
		Press( KEY_JUMP, false );
		return;
	}
	if ( now - putAt < 500 || now < standsUntil ) return;
	if ( now - traced >= 100 ) {
		traced = now;
		mp_log( "[AT] WAYAT %u leg %d doing %d%s at (%.1f, %.1f, %.1f) ground %d\n", now - started, leg + 1, doing, again ? "+" : "", at.x, at.y, at.z, harry->m_onGround );
	}
	if ( leg >= last ) {
		if ( !part && !LevelFinished() && now - legAt < 3000 ) return;
		const bool ok = part || LevelFinished();
		mp_log( "[AT] WAY part %d done in %.1f s, %d falls, %d of %d treasures, finished %d : %s\n", part, (now - started) / 1000.0F, falls, TreasuresFound(), level->treasures, LevelFinished(), ok ? "ok" : "WRONG" );
		RequestSnapshot( "way_done" );
		EndWay( ok );
		return;
	}

	const Leg& l = g_legs[leg];
	const DWORD waits = now - legAt;
	const auto next = [&]() {
		leg++;
		legAt = since = now;
		doing = STANDING;      // (He runs on in the same tick if nothing's in his way.)
		piece = -1;
		again = false;
	};
	if ( l.kind == LEG_SECTION ) {
		if ( l.number > 1 ) mp_log( "[AT] WAY section %d begins at %.1f s (the last took %.1f).\n", l.number, (now - started) / 1000.0F, (now - sectionAt) / 1000.0F );
		sectionAt = now;
		next();
		return;
	}
	if ( l.kind == LEG_GIVE )  { if ( part ) GiveSignal( l.number ); next(); return; }
	if ( l.kind == LEG_TAKE )  {
		if ( !part ) Check( "the treasures so far", TreasuresFound() >= l.number );
		next();
		return;
	}
	if ( l.kind == LEG_WAIT )  {
		Press( KEY_FORWARD, false );
		doing = STANDING;
		if ( waits >= (DWORD) (l.seconds * 1000.0F) ) next();
		return;
	}
	if ( waits > LEG_MS || now - started > (part ? SECTION_MS : WAY_MS) ) {
		mp_log( "[AT] WAY leg %d : stuck at (%.1f, %.1f, %.1f), on the way to (%.1f, %.1f, %.1f) : WRONG\n", leg + 1, at.x, at.y, at.z, l.to.x, l.to.y, l.to.z );
		RequestSnapshot( "way_stuck" );
		EndWay( false );
		return;
	}

	// There ?
	const Vector3f goal = PlaceIn( *level, l, piece, 0 );
	const bool jumps = l.kind != LEG_RUN;
	const bool there = harry->m_onGround && fabsf( at.z - goal.z ) < (jumps ? 2.0F : 5.0F) && Flat( at, goal ) < (l.pieces.empty() ? jumps ? 3.0F : 2.2F : 5.0F) && (l.pieces.empty() || piece >= 0 && doing != STANDING);
	if ( there ) {
		char name[24];
		sprintf_s( name, "way_%03d", leg + 1 );
		RequestSnapshot( name );
		mp_log( "[AT] WAY leg %d : there in %u ms.\n", leg + 1, waits );
		Press( KEY_JUMP, false );
		next();
		return;
	}

	if ( doing == STANDING || piece < 0 && !l.pieces.empty() ) {
		// Is it time to go ?
		bool ready = false;
		Vector3f to = l.to;
		static float gap = 0.0F;
		if ( l.pieces.empty() ) {
			// (What he stands on may be moving.)
			const float flat = Flat( to, at ), dirX = (to.x - at.x) / (flat + 0.001F), dirY = (to.y - at.y) / (flat + 0.001F);
			gap   = jumps ? flat - Edge( *level, harry, at, dirX, dirY, (to.z - at.z) / (flat + 0.001F), flat ) - Edge( *level, harry, to, -dirX, -dirY, (at.z - to.z) / (flat + 0.001F), flat ) : 0.0F;
			ready = harry->m_onGround && gap <= (l.kind == LEG_DOUBLE ? DOUBLE_GAP : JUMP_GAP) + 2.0F && !Danger( *level, harry, to );
			if ( jumps && to.z - at.z > (l.kind == LEG_DOUBLE ? 12.0F : 7.0F) ) ready = false;
		}
		for ( int candidate : l.pieces ) {
			to = Meets( *level, l, candidate, at, START_SECONDS );
			const float flat = Flat( to, at ), dirX = (to.x - at.x) / (flat + 0.001F), dirY = (to.y - at.y) / (flat + 0.001F);
			gap = flat - Edge( *level, harry, at, dirX, dirY, 0.0F, flat ) - MOVING_HALF;
			if ( gap > (l.kind == LEG_DOUBLE ? DOUBLE_GAP : JUMP_GAP) || to.z - at.z > (l.kind == LEG_DOUBLE ? 9.0F : 5.0F) ) continue;
			if ( Danger( *level, harry, to ) ) continue;
			ready = true;
			piece = candidate;
			break;
		}
		const float flat = Flat( to, at );
		Face( harry, (to.x - at.x) / (flat + 0.001F), (to.y - at.y) / (flat + 0.001F) );
		if ( !ready ) {
			Press( KEY_FORWARD, false );
			doing = STANDING;
			return;
		}
		if ( jumps ) mp_log( "[AT] WAY leg %d : goes after %u ms, gap %.1f, rise %.1f.\n", leg + 1, waits, gap, to.z - at.z );
		doing = RUNNING;
		since = slowSince = now;
		nearest = 1.0e9F;
	}

	const Vector3f to = Meets( *level, l, piece, at, 0.0F );
	const float flat = Flat( to, at ), dirX = (to.x - at.x) / (flat + 0.001F), dirY = (to.y - at.y) / (flat + 0.001F);
	Face( harry, dirX, dirY );
	if ( doing == RUNNING ) {
		// Running, he turns wide, and could go round it for ever : he stops, and starts again straight at it.
		if ( flat < nearest ) nearest = flat;
		if ( !jumps && flat > nearest + 2.0F ) {
			Press( KEY_FORWARD, false );
			doing = STANDING;
			standsUntil = now + 400;
			return;
		}
		Press( KEY_FORWARD, true );
		if ( moved > 0.12F || !harry->m_onGround ) slowSince = now;
		const bool blocked = now - slowSince > 200 && now - since > 350;
		const bool offEdge = !GroundAt( *level, harry, at.x + dirX * 1.3F, at.y + dirY * 1.3F, at.z );
		if ( jumps && (blocked || offEdge) && flat > 2.0F ) {
			doing = IN_THE_AIR;
			since = now;
			again = false;
			topZ  = at.z;
			Press( KEY_JUMP, true );
		}
		return;
	}

	// In the air : towards it, and jump again as late as will do.
	Press( KEY_FORWARD, flat > 1.0F );
	const DWORD air = now - since;
	if ( air > 250 && !again ) Press( KEY_JUMP, false );
	const bool high = to.z - topZ > 5.0F;
	if ( l.kind == LEG_DOUBLE && !again && !harry->m_onGround && rising < 0.0F && air > 280 && flat > 2.5F && (high || at.z <= to.z + 0.7F) ) {
		again = true;
		Press( KEY_JUMP, true );
	}
	if ( harry->m_onGround && air > 250 && rising < 0.05F ) {   // Down, but not there yet : on from here.
		Press( KEY_JUMP, false );
		doing = RUNNING;
		since = slowSince = now;
	}
}

#endif // PTLE_MP_EMBEDTESTS
