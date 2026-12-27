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
//	mash    1                 from here on he runs with the Heroic Dash (0 : no more)
//
// What his hands and items are for, each until the piece there has gone (at once if it has already) :
//
//	grab    x y z             goes right up to it and holds his arm up
//	sling   x y z             from where he stands
//	tnt     x y z             the same : so 13 to 18 away
//	torch   x y z             walks into it
//	smash   x y z             the Smash Strike, on what he stands on
//	climb   x y z             up the crystal with the pickaxes : where he is at its top
//	raft    x y z             over the water
//	shield  x y z             there with the shield over him, whatever comes down
//	lever   x y z             goes up to the lever there and flips it over
//
// PTLE_MP_NOFLAGS=1 : no flag counts when it's touched, only the box round it does (room).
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

#include "gizmod/item/InventoryItem.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#ifdef PTLE_MP_EMBEDTESTS

static const float AIR_SPEED = 23.0F, START_SECONDS = 0.17F;
static const float SENT_BACK = 12.0F;       // Further than this in one tick : put back at a flag.
static const float JUMP_GAP = 9.0F, DOUBLE_GAP = 18.0F, MOVING_HALF = 4.6F;
static const int   MOST_MISSES = 8;
static const DWORD LEG_MS = 45000, SECTION_MS = 200000, WAY_MS = 840000;

static const WORD KEY_FORWARD = 'W', KEY_JUMP = VK_NUMPAD2, KEY_RUN = VK_NUMPAD6, KEY_ATTACK = VK_NUMPAD4, KEY_ITEM = VK_NUMPAD5, KEY_ARM = VK_UP, KEY_BACK = 'S', KEY_ARM_DOWN = VK_DOWN, KEY_ARM_LEFT = VK_LEFT, KEY_ARM_RIGHT = VK_RIGHT;
static const WORD KEYS[] = { KEY_FORWARD, KEY_JUMP, KEY_RUN, KEY_ATTACK, KEY_ITEM, KEY_ARM, KEY_BACK, KEY_ARM_DOWN, KEY_ARM_LEFT, KEY_ARM_RIGHT };

enum LegKind { LEG_SECTION, LEG_GIVE, LEG_RUN, LEG_JUMP, LEG_DOUBLE, LEG_WAIT, LEG_TAKE, LEG_MASH, LEG_GRAB, LEG_SLING, LEG_TNT, LEG_TORCH, LEG_SMASH, LEG_CLIMB, LEG_RAFT, LEG_SHIELD, LEG_LEVER };

struct Leg
{
	LegKind  kind;
	Vector3f to;
	int      number;                 // A section, how many treasures, a signal.
	float    seconds;
	std::vector<int> pieces;         // The moving ones that are there in the file.
	int      thing;                  // What his hands are for : a piece, or a lever. -1 : none.

	bool Goes() const  { return kind == LEG_RUN || kind == LEG_JUMP || kind == LEG_DOUBLE; }
	bool Deed() const  { return kind >= LEG_GRAB; }
	bool Jumps() const { return kind == LEG_JUMP || kind == LEG_DOUBLE; }
};

static std::vector<Leg> g_legs;

static float Flat( const Vector3f& a, const Vector3f& b )
{
	return sqrtf( (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) );
}

// The piece a deed is for : the nearest that can be taken, or hit by that.
static int ThingAt( const CustomLevel& level, const Leg& leg )
{
	const HitBy by = leg.kind == LEG_SLING ? HIT_SLING : leg.kind == LEG_TNT ? HIT_TNT : leg.kind == LEG_TORCH ? HIT_TORCH : leg.kind == LEG_SMASH ? HIT_SMASH : HIT_NOTHING;
	int   best    = -1;
	float nearest = 12.0F;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( leg.kind == LEG_GRAB ? !p.grabbed : by == HIT_NOTHING || p.by != by ) continue;
		const Vector3f place = { p.position[0], p.position[1], p.position[2] };
		const float away = Flat( place, leg.to ) + fabsf( place.z - leg.to.z );
		if ( away < nearest ) { nearest = away; best = (int) i; }
	}
	return best;
}

static int LeverAt( const CustomLevel& level, const Leg& leg )
{
	for ( size_t i = 0; i < level.levers.size(); i++ ) {
		const float* const p = level.levers[i].position;
		const Vector3f place = { p[0], p[1], p[2] };
		if ( Flat( place, leg.to ) + fabsf( place.z - leg.to.z ) < 2.0F ) return (int) i;
	}
	return -1;
}

static void ReadWay( const CustomLevel& level )
{
	static const char* const KINDS[] = { "section", "give", "run", "jump", "double", "wait", "take", "mash", "grab", "sling", "tnt", "torch", "smash", "climb", "raft", "shield", "lever" };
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
		leg.thing = -1;
		if ( leg.Goes() || leg.Deed() ) {
			if ( sscanf_s( line, "%*s %f %f %f", &leg.to.x, &leg.to.y, &leg.to.z ) != 3 ) continue;
			if ( leg.Deed() ) leg.thing = leg.kind == LEG_LEVER ? LeverAt( level, leg ) : ThingAt( level, leg );
			for ( size_t i = 0; leg.Goes() && i < level.pieces.size(); i++ ) {
				const LevelPiece& p = level.pieces[i];
				const Vector3f place = { p.position[0], p.position[1], p.position[2] };
				if ( !p.Harms() && p.Travels() && Flat( place, leg.to ) < 0.6F && fabsf( place.z - leg.to.z ) < 0.6F ) leg.pieces.push_back( (int) i );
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
	static bool held[_countof(KEYS)] = { false, };
	for ( int i = 0; i < _countof(KEYS); i++ ) {
		if ( KEYS[i] != key || held[i] == down ) continue;
		held[i] = down;
		SendKey( key, down );
	}
}

static void ReleaseAll()
{
	for ( WORD key : KEYS ) Press( key, false );
}

// An item in his hand (InventoryItem's number; -1 : none).
static void Hold( EIHarry* harry, int item )
{
	if ( item >= 0 ) InventoryItem::setItemInHand( (InventoryItem::Item) item );
	else harry->m_inventory->m_itemInHandNext = 0;
}

static bool GroundAt( const CustomLevel& level, EIHarry* harry, float x, float y, float z )
{
	const float above[3] = { x, y, z + 1.5F };
	if ( level.place && PlaceGroundBelow( *level.place, above, 4.0F ) ) return true;
	for ( float up = 0.8F; up > -1.7F; up -= 0.8F ) {
		const float at[3] = { x, y, z + up };
		for ( size_t i = 0; i < level.pieces.size(); i++ )
			if ( !level.pieces[i].Harms() && !level.pieces[i].taken && PieceUnder( (int) i, harry, at ) ) return true;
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
		if ( !(p.Harms() || p.crushes) || !p.Moves() || p.Goes() || !PieceIsThere( (int) i ) ) continue;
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

// On the raft each stick is an oar : both, and it goes straight. One turns it, faster if the other goes back.
static void Paddle( EIHarry* harry, float dirX, float dirY, DWORD ms )
{
	static const float STRAIGHT = 0.22F, SHARP = 1.0F;
	const float yaw = atan2f( -harry->m_transformMatrix.data[1][1], -harry->m_transformMatrix.data[1][0] );
	float left      = atan2f( dirY, dirX ) - yaw;      // How far to the left it is.
	while ( left > MP_PI )  left -= 2.0F * MP_PI;
	while ( left < -MP_PI ) left += 2.0F * MP_PI;
	const bool pulls = ms % 900 < 450;
	Press( KEY_FORWARD,  pulls && left < STRAIGHT );
	Press( KEY_ARM,      pulls && left > -STRAIGHT );
	Press( KEY_BACK,     pulls && left > SHARP );
	Press( KEY_ARM_DOWN, pulls && left < -SHARP );
}

// What he does with his hands. True : it's done. since : when he began, outAlready : he did the same just before.
static bool Deed( const Leg& l, EIHarry* harry, DWORD now, DWORD since, bool outAlready )
{
	static const int ITEMS[] = { -1, 0, 3, 1, -1, 2, 5, 4, -1 };   // From LEG_GRAB on.
	static const DWORD OUT_MS = 1100, WET_MS = 2200, BEAT_MS = 450, TURN_MS = 900;
	const Vector3f at = harry->m_position;
	const float flat  = Flat( l.to, at ), dirX = (l.to.x - at.x) / (flat + 0.001F), dirY = (l.to.y - at.y) / (flat + 0.001F);
	const DWORD ms    = now - since;
	if ( l.kind == LEG_LEVER && l.thing >= 0 ) {
		if ( harry->m_stateID == 0 && SignalIsOn( PlayingLevel()->levers[l.thing].gives ) ) return true;
	}
	else if ( l.thing >= 0 ) {
		// (One that stays there, to be hit again : done as long as what it gives is on.)
		const LevelPiece& p = PlayingLevel()->pieces[l.thing];
		if ( !PieceIsThere( l.thing ) || (p.gives >= 0 && p.until < 0 && SignalIsOn( p.gives )) ) return true;
	}
	if ( l.thing < 0 && (l.kind < LEG_CLIMB || l.kind == LEG_LEVER) ) {
		mp_log( "[AT] WAY : nothing at (%.1f, %.1f, %.1f) for that : WRONG\n", l.to.x, l.to.y, l.to.z );
		return true;
	}
	const bool aims = l.kind == LEG_SLING || l.kind == LEG_TNT;
	const DWORD AIMS_AGAIN_MS = l.kind == LEG_SLING ? 5500 : 9500, round = ms % (AIMS_AGAIN_MS + TURN_MS);
	const DWORD turn = round > TURN_MS ? round - TURN_MS : 0;
	if ( flat > 1.0F && l.kind != LEG_RAFT && (!aims || turn < 400) ) Face( harry, dirX, dirY );
	if ( aims ) {   // (He shoots where he faces as he takes it out : so with nothing in his hand he turns to it first.)
		const float* back = harry->m_transformMatrix.data[1];
		const bool turned = -back[0] * dirX - back[1] * dirY > 0.9985F;
		if ( round < 100 ) Hold( harry, -1 );
		Press( KEY_FORWARD, !turned && round > 150 && round < TURN_MS );
		if ( round >= TURN_MS && turn < 200 ) Hold( harry, ITEMS[l.kind - LEG_GRAB] );
		if ( turn / 100 == 5 ) mp_log( "[AT] WAYAIM (%.2f, %.2f) of (%.2f, %.2f), state %d, item %d\n", -back[0], -back[1], dirX, dirY, harry->m_stateID, (int) harry->m_inventory->m_itemInHand );
	}
	else if ( ms < 200 ) Hold( harry, ITEMS[l.kind - LEG_GRAB] );
	if ( l.kind == LEG_GRAB ) {
		static const DWORD REACH_MS = 1700;
		const bool closer = flat > 2.0F && ms % (REACH_MS * 2) < REACH_MS;
		Press( KEY_FORWARD, closer && (flat > 5.0F || ms / 60 % 4 == 0) );   // (Small steps, or he runs past it.)
		Press( KEY_ARM, !closer );
		return false;
	}
	if ( l.kind == LEG_LEVER ) {
		// (Which way it goes over depends on where the camera is : one, then the other.)
		static const DWORD WALK_MS = 1200, PULL_MS = 2200;
		const DWORD t = ms % (WALK_MS + 2 * PULL_MS);
		Press( KEY_FORWARD, t < WALK_MS && flat > 2.5F && (flat > 5.0F || ms / 60 % 4 == 0) );
		Press( KEY_ARM_RIGHT, t >= WALK_MS && t < WALK_MS + PULL_MS );
		Press( KEY_ARM_LEFT, t >= WALK_MS + PULL_MS );
		return false;
	}
	if ( l.kind == LEG_SLING ) {
		Press( KEY_ARM, turn > 2100 && turn < 2400 );
		return false;
	}
	if ( l.kind == LEG_TNT ) {
		Press( KEY_ARM, (turn > 1500 && turn < 1800) || (turn > 2900 && turn < 3200) );
		Press( KEY_ITEM, turn > 4200 && turn < 4300 );
		return false;
	}
	if ( l.kind == LEG_SMASH ) {
		static const DWORD ROUND_MS = 4000;
		const DWORD t = ms % ROUND_MS;
		Press( KEY_JUMP, (t > 600 && t < 850) || (t > 1000 && t < 1250) );
		Press( KEY_ATTACK, t > 1300 && t < 1450 );
		return false;
	}
	if ( l.kind == LEG_TORCH ) {
		Press( KEY_FORWARD, ms > OUT_MS );
		return false;
	}
	if ( l.kind == LEG_SHIELD ) {
		Press( KEY_ARM, outAlready || ms > OUT_MS - 200 );
		Press( KEY_FORWARD, outAlready || ms > OUT_MS + 200 );
		return flat < 2.5F;
	}
	if ( l.kind == LEG_RAFT ) {
		// (He ran aground close to it : he walks from there.)
		static const uint16_t RAFT_FIRST = 107, RAFT_LAST = 110;
		static const float CLOSE = 12.0F;
		const bool ashore = ms > WET_MS + 1500 && (harry->m_stateID < RAFT_FIRST || harry->m_stateID > RAFT_LAST);
		if ( outAlready || ms > WET_MS ) Paddle( harry, dirX, dirY, ms );
		return flat < 3.5F || (ashore && flat < CLOSE);
	}
	// Up the crystal : by turns the stick and the arm.
	Press( KEY_FORWARD, ms > OUT_MS && (ms / BEAT_MS % 2 == 0 || ms < OUT_MS + 700) );
	Press( KEY_ARM, ms > OUT_MS && ms / BEAT_MS % 2 == 1 );
	return harry->m_onGround && at.z > l.to.z - 1.5F;
}

static void EndWay( bool ok )
{
	ReleaseAll();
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
	static bool mashes = false;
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
		// (What has happened by then : or the flag wouldn't be there.)
		for ( int i = leg + 1; part && i < last; i++ ) {
			if ( g_legs[i].kind != LEG_GIVE ) break;
			GiveSignal( g_legs[i].number );
		}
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
		mashes = false;
		legAt = since = putAt = now;
		ReleaseAll();
		Hold( harry, -1 );
		return;
	}
	if ( now - putAt < 500 || now < standsUntil ) return;
	Press( KEY_RUN, mashes && doing == RUNNING && now / 80 % 2 == 0 );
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
	if ( l.kind == LEG_MASH )  { mashes = l.number != 0; next(); return; }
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

	if ( l.Deed() ) {
		if ( !Deed( l, harry, now, legAt, leg > 0 && g_legs[leg - 1].kind == l.kind ) ) return;
		mp_log( "[AT] WAY leg %d : done in %u ms.\n", leg + 1, waits );
		char name[24];
		sprintf_s( name, "way_%03d", leg + 1 );
		RequestSnapshot( name );
		ReleaseAll();
		// (The raft and the shield stay out if they're needed again at once.)
		const bool more = leg + 1 < last && g_legs[leg + 1].kind == l.kind;
		if ( !more && l.kind != LEG_GRAB && l.kind != LEG_SMASH && l.kind != LEG_LEVER ) { Hold( harry, -1 ); standsUntil = now + 700; }
		next();
		return;
	}

	// There ?
	const Vector3f goal = PlaceIn( *level, l, piece, 0 );
	const bool jumps = l.kind != LEG_RUN;
	const bool there = harry->m_onGround && fabsf( at.z - goal.z ) < (jumps ? 2.0F : 5.0F) && Flat( at, goal ) < (l.pieces.empty() ? jumps ? 3.0F : mashes ? 5.0F : 2.2F : 5.0F) && (l.pieces.empty() || piece >= 0 && doing != STANDING);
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
			if ( jumps && to.z - at.z > (l.kind == LEG_DOUBLE ? 15.0F : 7.0F) ) ready = false;
			// (A step may be coming still, or gone for now.)
			if ( jumps && !GroundAt( *level, harry, to.x, to.y, to.z ) ) ready = false;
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
		const bool under   = to.z - at.z > 3.0F && flat < 11.0F;      // (Or he'd run on below it.)
		if ( jumps && (blocked || offEdge || under) && flat > 2.0F ) {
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
