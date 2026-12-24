#include "LevelPieces.h"

#include "LevelClock.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelSignals.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "injector/injector.hpp"

#include <Windows.h>

#include <math.h>
#include <stdio.h>
#include <string.h>


// An EIGamePlatform's own position and rotation (a quaternion). Its tick (0x48DFB0) builds
// its transform, box and collision from them, and carries whoever stands on it.
static const uint32_t PLATFORM_POSITION = 0x1EC;
static const uint32_t PLATFORM_ROTATION = 0x204;

static const float HARRY_HEIGHT = 5.5F;
static const float REACH        = 2.5F;   // From Harry's middle : the game stops him 2 units from a wall.
static const float TOUCH_MARGIN = 0.4F;
static const float SMALL_PIECE  = 8.0F;

static const uint32_t VISIBLE     = 1;       // In m_flags.
static const uint32_t WARNING_MS  = 600;     // It flickers this long before it goes (or for a third of its time, if that's less).
static const uint32_t FLICKER_MS  = 60;

static bool g_gone[MAX_PIECES];              // Blinked away or crumbled.
static uint32_t g_steppedOn[MAX_PIECES];     // The crumbling ones : when (GetTickCount, 0 : not yet).

static float g_went[MAX_PIECES];             // Those that go once : seconds into their move.
static bool  g_taken[MAX_PIECES];
static uint32_t g_lastTick = 0;
static int  g_treasures = 0;                 // Found.

static EInstance* FindPiece( ERLevel* level, uint32_t id )
{
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* instance = (EInstance*) e->m_ptr;
		if ( instance && instance->m_uniqueID == id ) return instance;
	}
	return 0;
}

// How far into something that takes this many seconds we are, 0 to 1. By the level's clock,
// so the pieces are at the same place for everyone, whenever they came.
static float Progress( float seconds, float phase, int aheadMs )
{
	const uint64_t ms = LevelClockMs() + aheadMs;
	const uint64_t period = (uint64_t) (fabsf( seconds ) * 1000.0F);
	const float at = (float) (ms % period) / period + phase;
	return at - floorf( at );
}

void PiecePosition( const LevelPiece& piece, int aheadMs, float position[3] )
{
	// Slower towards both ends.
	const bool comesBack = piece.moveSeconds && !piece.Goes();
	const float along = comesBack ? 0.5F - 0.5F * cosf( Progress( piece.moveSeconds, piece.phase, aheadMs ) * 2.0F * MP_PI ) : 0.0F;
	for ( int k = 0; k < 3; k++ ) position[k] = piece.position[k] + piece.move[k] * along;
	if ( !piece.circleSeconds ) return;

	const float round = Progress( piece.circleSeconds, piece.phase, aheadMs ) * (piece.circleSeconds > 0.0F ? 2.0F : -2.0F) * MP_PI;
	const float out = piece.circleRadius * cosf( round ), aside = piece.circleRadius * sinf( round );
	if ( piece.upright ) {
		const float turn = piece.turn * MP_PI / 180.0F;
		position[0] += cosf( turn ) * out;
		position[1] += sinf( turn ) * out;
		position[2] += aside;
	}
	else {
		position[0] += out;
		position[1] += aside;
	}
}

// How far it has spun and swung then, in degrees.
static float Turned( const LevelPiece& p, int aheadMs )
{
	return p.spinSeconds ? Progress( p.spinSeconds, p.phase, aheadMs ) * (p.spinSeconds > 0.0F ? 360.0F : -360.0F) : 0.0F;
}

static float Swung( const LevelPiece& p, int aheadMs )
{
	return p.swingSeconds ? p.swingDegrees * sinf( Progress( p.swingSeconds, p.phase, aheadMs ) * 2.0F * MP_PI ) : 0.0F;
}


// --------------------------------------------------------------------------------
// Pieces that vanish : not drawn, and not there for the game's lines and sweeps (Harry's
// ground, walls and ledges). They stay where they are : a platform sent away would carry
// whoever stands on it along.
// --------------------------------------------------------------------------------

static const uint32_t PLATFORM_VTABLE  = 0x8779C0;
static const uint32_t PLATFORM_SEGMENT = 0x48E420, PLATFORM_SWEEP = 0x48E450;   // Its +0x44 and +0x48.

static bool IsGone( const EInstance* platform )
{
	const uint32_t index = platform->m_uniqueID - PieceID( 0 );
	return index < (uint32_t) MAX_PIECES && g_gone[index];
}

static bool __fastcall PlatformSegment( EInstance* self, void*, void* filter, void* from, void* to, void* hit )
{
	typedef bool (__thiscall *Func)( EInstance*, void*, void*, void*, void* );
	return !IsGone( self ) && ((Func) PLATFORM_SEGMENT)( self, filter, from, to, hit );
}

static bool __fastcall PlatformSweep( EInstance* self, void*, void* filter, void* from, void* to, void* shape, void* hit )
{
	typedef bool (__thiscall *Func)( EInstance*, void*, void*, void*, void*, void* );
	return !IsGone( self ) && ((Func) PLATFORM_SWEEP)( self, filter, from, to, shape, hit );
}

void InstallPieceHooks()
{
	uint32_t* const segment = (uint32_t*) (PLATFORM_VTABLE + 0x44);
	uint32_t* const sweep   = (uint32_t*) (PLATFORM_VTABLE + 0x48);
	if ( *segment != PLATFORM_SEGMENT || *sweep != PLATFORM_SWEEP ) {
		mp_log( "[LV] The platforms' collision isn't what we expect : pieces that vanish stay solid.\n" );
		return;
	}
	injector::WriteMemory( segment, (uint32_t) &PlatformSegment, true );
	injector::WriteMemory( sweep, (uint32_t) &PlatformSweep, true );
}

bool PieceIsThere( int index )
{
	return !g_gone[index];
}

// How far into its blinking it is, in seconds : there first, then gone.
static float IntoBlink( const LevelPiece& p, int aheadMs )
{
	const float period = p.thereSeconds + p.goneSeconds;
	return Progress( period, p.phase, aheadMs ) * period;
}

bool PieceThereIn( const LevelPiece& piece, int aheadMs )
{
	return !piece.goneSeconds || IntoBlink( piece, aheadMs ) < piece.thereSeconds;
}

void MendPieces( const CustomLevel& level )
{
	memset( g_gone, 0, sizeof(g_gone) );
	memset( g_steppedOn, 0, sizeof(g_steppedOn) );
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( p.Goes() && !SignalsLetGo( p ) ) g_went[i] = 0.0F;
		// What gave a signal that's forgotten now has to be there to give it again.
		if ( p.gives >= 0 && level.signals[p.gives].again && !p.treasure ) g_taken[i] = false;
	}
}

void ForgetPieces()
{
	memset( g_taken, 0, sizeof(g_taken) );
	memset( g_went, 0, sizeof(g_went) );
	g_treasures = 0;
}

int TreasuresFound()
{
	return g_treasures;
}

static bool LineHits( EInstance* piece, uint32_t* filter, Vector3f from, Vector3f to );

static bool IsUnder( EInstance* piece, EIHarry* harry, const float position[3] )
{
	static const float ABOVE = 1.0F, BELOW = 0.7F;

	const Vector3f at = { position[0], position[1], position[2] };
	const AABB& b = piece->m_bounds;
	if ( at.x < b.m_min.x || at.x > b.m_max.x || at.y < b.m_min.y || at.y > b.m_max.y ) return false;
	if ( at.z < b.m_min.z || at.z > b.m_max.z + BELOW ) return false;
	const Vector3f from = { at.x, at.y, at.z + ABOVE }, to = { at.x, at.y, at.z - BELOW };
	return LineHits( piece, &harry->m_collisionFilter, from, to );
}

bool PieceUnder( int index, EIHarry* harry, const float position[3] )
{
	ERLevel* world = Gizmod::getLevel();
	EInstance* piece = world ? FindPiece( world, PieceID( index ) ) : 0;
	return piece && !g_gone[index] && IsUnder( piece, harry, position );
}

// How long it's still there (0 : gone), in ms.
static uint32_t ThereFor( const LevelPiece& p, int index, EInstance* piece, EIHarry* harry )
{
	uint32_t left = 0xFFFFFFFF;
	if ( g_taken[index] || (p.until >= 0 && SignalIsOn( p.until )) ) return 0;
	if ( p.Waits() && !p.Goes() && !SignalsLetGo( p ) ) return 0;
	if ( p.goneSeconds ) {
		const float at = IntoBlink( p, 0 );
		if ( at >= p.thereSeconds ) return 0;
		left = 1 + (uint32_t) ((p.thereSeconds - at) * 1000.0F);
	}
	if ( p.holdsSeconds ) {
		const uint32_t now = GetTickCount(), holds = (uint32_t) (p.holdsSeconds * 1000.0F);
		if ( g_steppedOn[index] && now - g_steppedOn[index] >= holds + (uint32_t) (p.backSeconds * 1000.0F) ) g_steppedOn[index] = 0;
		if ( !g_steppedOn[index] && harry->m_onGround && IsUnder( piece, harry, &harry->m_position.x ) ) g_steppedOn[index] = now ? now : 0xFFFFFFFF;
		if ( g_steppedOn[index] ) {
			const uint32_t since = now - g_steppedOn[index];
			if ( since >= holds ) return 0;
			if ( holds - since < left ) left = holds - since;
		}
	}
	return left;
}

static void ShowPiece( const LevelPiece& p, EInstance* piece, int index, uint32_t left )
{
	const float lasts = p.holdsSeconds ? p.holdsSeconds : p.thereSeconds;
	const uint32_t third = (uint32_t) (lasts * 1000.0F / 3.0F), warning = third < WARNING_MS ? third : WARNING_MS;
	g_gone[index] = left == 0;
	const bool shown = left > warning || (left / FLICKER_MS) % 2;
	if ( shown ) piece->m_flags |= VISIBLE;
	else piece->m_flags &= ~VISIBLE;
}


// He steps on it, or takes it.
static void TouchPiece( const CustomLevel& level, const LevelPiece& p, int index, EInstance* piece, EIHarry* harry )
{
	static const float TAKE_REACH = 3.0F, TAKE_HEIGHT = 7.0F;

	if ( g_gone[index] || g_taken[index] || harry->m_healthValue <= 0 ) return;
	const Vector3f at = harry->m_position;
	if ( p.taken ) {
		const AABB& b = piece->m_bounds;
		if ( at.x + TAKE_REACH < b.m_min.x || at.x - TAKE_REACH > b.m_max.x || at.y + TAKE_REACH < b.m_min.y || at.y - TAKE_REACH > b.m_max.y ) return;
		if ( at.z + TAKE_HEIGHT < b.m_min.z || at.z - 1.0F > b.m_max.z ) return;
		g_taken[index] = true;
	}
	else if ( !harry->m_onGround || !IsUnder( piece, harry, &harry->m_position.x ) ) return;

	const bool isNew = p.gives < 0 || GiveSignal( p.gives );
	if ( p.treasure ) {
		char text[64];
		sprintf_s( text, "Treasure %d of %d!", ++g_treasures, level.treasures );
		Toast( text );
	}
	if ( !isNew || (p.gives < 0 && !p.taken) ) return;
	mp_log( "[LV] Piece %d %s (signal %d).\n", index + 1, p.taken ? "taken" : "stepped on", p.gives );
	if ( !p.says.empty() ) Toast( "%s", p.says.c_str() );
}

// Where a piece is that goes once, when its signals say so.
static void WentPosition( const LevelPiece& p, int index, float passed, float position[3] )
{
	const bool on = SignalsLetGo( p );
	float& went = g_went[index];
	went += on ? passed : -passed;
	if ( went < 0.0F ) went = 0.0F;
	if ( went > p.moveSeconds ) went = p.moveSeconds;
	const float share = went / p.moveSeconds;
	const float along = p.steady ? share : 0.5F - 0.5F * cosf( share * MP_PI );
	for ( int k = 0; k < 3; k++ ) position[k] = p.position[k] + p.move[k] * along;
}

// Turned over as far as it has gone from its place.
static void RolledRotation( const LevelPiece& p, const float position[3], float out[4] )
{
	const float dx = position[0] - p.position[0], dy = position[1] - p.position[1], dz = position[2] - p.position[2];
	const float flat = sqrtf( p.move[0] * p.move[0] + p.move[1] * p.move[1] ) + 0.0001F;
	const float half = sqrtf( dx * dx + dy * dy + dz * dz ) / p.rollRadius / 2.0F;
	out[0] = -p.move[1] / flat * sinf( half );
	out[1] =  p.move[0] / flat * sinf( half );
	out[2] = 0.0F;
	out[3] = cosf( half );
}

void MovePieces( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;

	static const uint32_t LONGEST_TICK = 100;
	const uint32_t now = GetTickCount(), since = now - g_lastTick;
	const float passed = (since < LONGEST_TICK ? since : LONGEST_TICK) / 1000.0F;
	g_lastTick = now;

	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		const bool vanishes = p.Vanishes() || p.Appears();
		if ( !p.Moves() && !vanishes && p.gives < 0 ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;

		if ( vanishes ) ShowPiece( p, piece, (int) i, ThereFor( p, (int) i, piece, harry ) );
		if ( p.gives >= 0 || p.taken ) TouchPiece( level, p, (int) i, piece, harry );
		if ( g_taken[i] ) ShowPiece( p, piece, (int) i, 0 );
		float* const position = (float*) ((uint8_t*) piece + PLATFORM_POSITION);
		float* const rotation = (float*) ((uint8_t*) piece + PLATFORM_ROTATION);
		if ( p.Goes() ) WentPosition( p, (int) i, passed, position );
		else if ( p.Travels() ) PiecePosition( p, 0, position );
		if ( p.rollRadius ) RolledRotation( p, position, rotation );
		else if ( p.spinSeconds || p.swingSeconds ) {
			Quaternion( p.turn + Turned( p, 0 ), p.pitch, p.roll + Swung( p, 0 ), rotation );
		}
	}
}

// The game's own test of a line against a piece's shape (vtable +0x44).
struct Intersection
{
	float      fraction;
	Vector3f   center, contact, normal;
	EInstance* instance;
	uint32_t   unknown[8];
};

static bool LineHits( EInstance* piece, uint32_t* filter, Vector3f from, Vector3f to )
{
	typedef bool (__thiscall *SegmentFunc)( EInstance*, uint32_t*, Vector3f*, Vector3f*, Intersection* );
	static const int VTABLE_SEGMENT = 0x44 / 4;

	Intersection hit;
	memset( &hit, 0, sizeof(hit) );
	hit.fraction = 1.0F;
	return ((SegmentFunc) (*(void***) piece)[VTABLE_SEGMENT])( piece, filter, &from, &to, &hit );
}

// Lines out of Harry's middle : all round at three heights, and down. (Boxes alone would
// catch him beside a spike, not on it.)
static const int DIRECTIONS = 12, BODY_LINES = 3 * DIRECTIONS + 1;

static void BodyLine( int line, const Vector3f& harry, Vector3f& from, Vector3f& to )
{
	static const float HEIGHTS[] = { 0.8F, 2.8F, 4.8F };

	from = to = harry;
	if ( line == BODY_LINES - 1 ) {
		from.z += 2.8F;
		to.z   -= TOUCH_MARGIN;
		return;
	}
	const float angle = (line % DIRECTIONS) * 2.0F * MP_PI / DIRECTIONS;
	from.z += HEIGHTS[line / DIRECTIONS];
	to.x   += cosf( angle ) * REACH;
	to.y   += sinf( angle ) * REACH;
	to.z    = from.z;
}

static bool ShapeTouches( EInstance* piece, EIHarry* self )
{
	for ( int i = 0; i < BODY_LINES; i++ ) {
		Vector3f from, to;
		BodyLine( i, self->m_position, from, to );
		if ( LineHits( piece, &self->m_collisionFilter, from, to ) ) return true;   // (The filter : what stops his body.)
	}
	return false;
}

bool TouchesDeadly( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return false;

	const Vector3f at = harry->m_position;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		if ( !level.pieces[i].deadly || g_gone[i] ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;

		const AABB& b = piece->m_bounds;
		if ( at.x + REACH < b.m_min.x || at.x - REACH > b.m_max.x ) continue;
		if ( at.y + REACH < b.m_min.y || at.y - REACH > b.m_max.y ) continue;
		if ( at.z + HARRY_HEIGHT + TOUCH_MARGIN < b.m_min.z || at.z - TOUCH_MARGIN > b.m_max.z ) continue;

		// The small ones (a mine, a ball of fire) have no shape to hit, or slip between the lines.
		const float width = b.m_max.x - b.m_min.x, depth = b.m_max.y - b.m_min.y, height = b.m_max.z - b.m_min.z;
		const bool tiny  = width < SMALL_PIECE && depth < SMALL_PIECE && height < SMALL_PIECE;
		if ( tiny || ShapeTouches( piece, harry ) ) return true;
	}
	return false;
}

bool GroundBelow( const CustomLevel& level, EIHarry* harry, const float position[3] )
{
	static const float ABOVE = 2.0F, BELOW = 8.0F;

	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return false;
	const Vector3f from = { position[0], position[1], position[2] + ABOVE }, to = { position[0], position[1], position[2] - BELOW };
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		if ( level.pieces[i].deadly || level.pieces[i].Moves() || level.pieces[i].Vanishes() || level.pieces[i].Appears() ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;
		const AABB& b = piece->m_bounds;
		if ( from.x < b.m_min.x || from.x > b.m_max.x || from.y < b.m_min.y || from.y > b.m_max.y ) continue;
		if ( LineHits( piece, &harry->m_collisionFilter, from, to ) ) return true;
	}
	return false;
}

#ifdef PTLE_MP_EMBEDTESTS

static Vector3f Rotated( const Vector3f& v, float turn, float roll )
{
	const float c = cosf( turn * MP_PI / 180.0F ), s = sinf( turn * MP_PI / 180.0F ), cr = cosf( roll * MP_PI / 180.0F ), sr = sinf( roll * MP_PI / 180.0F );
	const float x = v.x * cr + v.z * sr;
	const Vector3f out = { x * c - v.y * s, x * s + v.y * c, v.z * cr - v.x * sr };
	return out;
}

static Vector3f RotatedBack( const Vector3f& v, float turn, float roll )
{
	const float c = cosf( turn * MP_PI / 180.0F ), s = sinf( turn * MP_PI / 180.0F ), cr = cosf( roll * MP_PI / 180.0F ), sr = sinf( roll * MP_PI / 180.0F );
	const float x = v.x * c + v.y * s;
	const Vector3f out = { x * cr - v.z * sr, v.y * c - v.x * s, v.z * cr + x * sr };
	return out;
}

bool PieceWouldTouch( const LevelPiece& p, int index, EIHarry* harry, const Vector3f& at, int aheadMs )
{
	// The piece can't be put where it will be : so his lines are, as they are from there.
	ERLevel* world = Gizmod::getLevel();
	EInstance* piece = world ? FindPiece( world, PieceID( index ) ) : 0;
	if ( !piece || !PieceThereIn( p, aheadMs ) ) return false;
	float now[3], then[3];
	PiecePosition( p, 0, now );
	PiecePosition( p, aheadMs, then );
	for ( int i = 0; i < BODY_LINES; i++ ) {
		Vector3f ends[2];
		BodyLine( i, at, ends[0], ends[1] );
		for ( Vector3f& e : ends ) {
			const Vector3f from = { e.x - then[0], e.y - then[1], e.z - then[2] };
			const Vector3f seen = Rotated( RotatedBack( from, p.turn + Turned( p, aheadMs ), p.roll + Swung( p, aheadMs ) ), p.turn + Turned( p, 0 ), p.roll + Swung( p, 0 ) );
			e.x = now[0] + seen.x;
			e.y = now[1] + seen.y;
			e.z = now[2] + seen.z;
		}
		if ( LineHits( piece, &harry->m_collisionFilter, ends[0], ends[1] ) ) return true;
	}
	return false;
}

#endif // PTLE_MP_EMBEDTESTS
