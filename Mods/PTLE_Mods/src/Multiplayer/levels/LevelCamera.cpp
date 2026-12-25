#include "LevelCamera.h"

#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelPieces.h"
#include "LevelPlace.h"
#include "Multiplayer.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EInstance.h"
#include "ptle/ERLevel.h"

#include <Windows.h>

#include <algorithm>
#include <memory>
#include <vector>

#include <math.h>
#include <string.h>


struct Wall { float corner[3], along[3], up[3], normal[3]; };       // A triangle, by one corner and the ways to the others.

struct Crossing
{
	float at;                // How far along the line, 0 to 1.
	bool  enters;            // Through its front. (Out of its back again : it was only something in between.)
	bool  operator<( const Crossing& other ) const { return at < other.at; }
};

// For the thread that draws.
static SRWLOCK           g_lock = SRWLOCK_INIT;
static std::vector<Wall> g_walls;
static std::vector<AABB> g_doors;
static Vector3f          g_head;
static bool              g_on = false;
static uint32_t          g_ticks = 0;    // A door may have moved since the one before.

static uint32_t g_wallsOf = 0;       // The level (its file's CRC) they're from. Only the game's thread's.


static void Cross( const float a[3], const float b[3], float out[3] )
{
	for ( int k = 0; k < 3; k++ ) out[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}

static float Dot( const float a[3], const float b[3] )
{
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

// All that's solid but what isn't seen : walls that only stop Harry, and what pickaxes hold.
static void TakeWalls( const LevelPlace& place, std::vector<Wall>& walls )
{
	static const uint32_t UNSEEN[] = { 0xCD80ADF8, 0x1F0F3D51, 0xB21EBD02, 0x7E7B8110 };

	for ( const PlaceMesh& solid : place.ground.solids ) {
		if ( std::find( std::begin( UNSEEN ), std::end( UNSEEN ), solid.shader ) != std::end( UNSEEN ) ) continue;
		for ( size_t t = 0; t + 2 < solid.triangles.size(); t += 3 ) {
			const float* a = &solid.positions[solid.triangles[t] * 3];
			const float* b = &solid.positions[solid.triangles[t + 1] * 3];
			const float* c = &solid.positions[solid.triangles[t + 2] * 3];
			Wall wall;
			for ( int k = 0; k < 3; k++ ) {
				wall.corner[k] = a[k];
				wall.along[k]  = b[k] - a[k];
				wall.up[k]     = c[k] - a[k];
			}
			Cross( wall.along, wall.up, wall.normal );
			walls.push_back( wall );
		}
	}
}

// Big flat pieces that shut a doorway, wherever they are now.
static void TakeDoors( const CustomLevel& level, std::vector<AABB>& doors )
{
	static const float THICKEST = 4.0F, SMALLEST = 12.0F;

	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !p.own || !p.Goes() || p.Harms() || !PieceIsThere( (int) i ) ) continue;
		EInstance* piece = FindObject( world, PieceID( (int) i ) );
		if ( !piece ) continue;
		const AABB& b = piece->m_bounds;
		const float wide = b.m_max.x - b.m_min.x, deep = b.m_max.y - b.m_min.y, high = b.m_max.z - b.m_min.z;
		if ( high >= SMALLEST && min( wide, deep ) <= THICKEST && max( wide, deep ) >= SMALLEST ) doors.push_back( b );
	}
}

void LevelCameraTick( const CustomLevel& level, EIHarry* harry )
{
	static const float HEAD = 4.5F;

	if ( !level.place ) return;
	if ( g_wallsOf != level.hash ) {
		std::vector<Wall> walls;
		TakeWalls( *level.place, walls );
		AcquireSRWLockExclusive( &g_lock );
		g_walls.swap( walls );
		ReleaseSRWLockExclusive( &g_lock );
		g_wallsOf = level.hash;
	}
	std::vector<AABB> doors;
	TakeDoors( level, doors );
	AcquireSRWLockExclusive( &g_lock );
	g_doors.swap( doors );
	g_head    = harry->m_position;
	g_head.z += HEAD;
	g_on      = true;
	g_ticks++;
	ReleaseSRWLockExclusive( &g_lock );
}

void ForgetCameraWalls()
{
	AcquireSRWLockExclusive( &g_lock );
	g_on = false;
	ReleaseSRWLockExclusive( &g_lock );
}

// Where the line from there goes through a triangle. False : it doesn't.
static bool Crosses( const Wall& wall, const float from[3], const float way[3], Crossing& out )
{
	const float through = Dot( way, wall.normal );
	if ( fabsf( through ) < 1.0e-6F ) return false;
	const float to[3] = { wall.corner[0] - from[0], wall.corner[1] - from[1], wall.corner[2] - from[2] };
	const float at = Dot( to, wall.normal ) / through;
	if ( at <= 0.0F || at >= 1.0F ) return false;
	float turned[3];
	Cross( to, way, turned );
	const float u = Dot( wall.up, turned ) / through, v = -Dot( wall.along, turned ) / through;
	if ( u < 0.0F || v < 0.0F || u + v > 1.0F ) return false;
	out.at     = at;
	out.enters = through < 0.0F;
	return true;
}

float RoomOver( const Vector3f& place, float most )
{
	static const float KNEES = 1.0F;       // (Not the ground he stands on.)

	const float from[3] = { place.x, place.y, place.z + KNEES }, way[3] = { 0.0F, 0.0F, most };
	float room = most;
	AcquireSRWLockShared( &g_lock );
	Crossing c;
	for ( const Wall& wall : g_walls )
		if ( g_on && Crosses( wall, from, way, c ) ) room = min( room, KNEES + c.at * most );
	ReleaseSRWLockShared( &g_lock );
	return room;
}

// How far along the line it goes into a box (1 : it doesn't).
static float IntoBox( const AABB& box, const float from[3], const float way[3] )
{
	const float* low = &box.m_min.x;
	const float* high = &box.m_max.x;
	float in = 0.0F, out = 1.0F;
	for ( int k = 0; k < 3; k++ ) {
		if ( fabsf( way[k] ) < 1.0e-6F ) {
			if ( from[k] < low[k] || from[k] > high[k] ) return 1.0F;
			continue;
		}
		const float a = (low[k] - from[k]) / way[k], b = (high[k] - from[k]) / way[k];
		in  = max( in, min( a, b ) );
		out = min( out, max( a, b ) );
	}
	return in < out && in > 0.0F ? in : 1.0F;
}

// The first wall it's behind : one it went into, and never came out of.
static float BehindWall( std::vector<Crossing>& crossings )
{
	static const float SAME = 1.0e-4F;     // (Two triangles meet there.)

	std::sort( crossings.begin(), crossings.end() );
	float first = 1.0F, last = 2.0F;
	int   comesOut = 0;
	bool  lastEnters = false;
	for ( size_t i = crossings.size(); i-- > 0; ) {
		const Crossing& c = crossings[i];
		if ( last - c.at < SAME && lastEnters == c.enters ) continue;
		last       = c.at;
		lastEnters = c.enters;
		if ( !c.enters )         comesOut++;
		else if ( comesOut > 0 ) comesOut--;
		else                     first = c.at;
	}
	return first;
}

bool KeepCameraIn( Vector3f* eye )
{
	static const float NEAREST = 1.0F, FARTHEST = 150.0F;     // (Farther : it's not looking at him.)
	static const float BEFORE  = 1.0F;                        // So far before the wall.
	static float lastWay[3], lastAt = 1.0F;                   // The game sets the same view several times a frame.
	static uint32_t lastTicks = 0;

	AcquireSRWLockExclusive( &g_lock );
	const float from[3]  = { g_head.x, g_head.y, g_head.z };
	const float way[3]   = { eye->x - from[0], eye->y - from[1], eye->z - from[2] };
	const float distance = sqrtf( Dot( way, way ) );
	float at = 1.0F;
	const bool same = lastTicks == g_ticks && memcmp( way, lastWay, sizeof(way) ) == 0;
	if ( g_on && same ) at = lastAt;
	else if ( g_on && distance > NEAREST && distance < FARTHEST ) {
		std::vector<Crossing> crossings;
		Crossing c;
		for ( const Wall& wall : g_walls )
			if ( Crosses( wall, from, way, c ) ) crossings.push_back( c );
		at = BehindWall( crossings );
		for ( const AABB& door : g_doors ) at = min( at, IntoBox( door, from, way ) );
	}
	if ( g_on ) {
		memcpy( lastWay, way, sizeof(way) );
		lastAt    = at;
		lastTicks = g_ticks;
	}
	ReleaseSRWLockExclusive( &g_lock );
	if ( at >= 1.0F ) return false;

#ifdef PTLE_MP_EMBEDTESTS
	static uint32_t said = 0;
	if ( GetTickCount() - said > 1000 ) {
		mp_log( "[AT] Camera behind a wall at (%.1f, %.1f, %.1f) : %.1f from him, brought in to %.1f.\n", eye->x, eye->y, eye->z, distance, distance * at );
		said = GetTickCount();
	}
	static const bool leaveIt = GetEnvironmentVariableA( "PTLE_MP_NOCAMERAWALLS", 0, 0 ) > 1;
	if ( leaveIt ) return false;
#endif
	at = max( 0.0F, at - BEFORE / distance );
	eye->x = from[0] + way[0] * at;
	eye->y = from[1] + way[1] * at;
	eye->z = from[2] + way[2] * at;
	return true;
}
