#include "LevelPieces.h"

#include "LevelClock.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include <math.h>
#include <string.h>


// An EIGamePlatform's own position and rotation (a quaternion). Its tick (0x48DFB0) builds
// its transform, box and collision from them, and carries whoever stands on it.
static const uint32_t PLATFORM_POSITION = 0x1EC;
static const uint32_t PLATFORM_ROTATION = 0x204;

static const float HARRY_HEIGHT = 5.5F;
static const float REACH        = 2.5F;   // From Harry's middle : the game stops him 2 units from a wall.
static const float TOUCH_MARGIN = 0.4F;
static const float SMALL_PIECE  = 8.0F;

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
	const float along = piece.moveSeconds ? 0.5F - 0.5F * cosf( Progress( piece.moveSeconds, piece.phase, aheadMs ) * 2.0F * MP_PI ) : 0.0F;
	for ( int k = 0; k < 3; k++ ) position[k] = piece.position[k] + piece.move[k] * along;
}

void MovePieces( const CustomLevel& level )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;

	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !p.Moves() ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;

		if ( p.moveSeconds ) PiecePosition( p, 0, (float*) ((uint8_t*) piece + PLATFORM_POSITION) );
		if ( p.spinSeconds ) {
			const float turned = Progress( p.spinSeconds, p.phase, 0 ) * (p.spinSeconds > 0.0F ? 360.0F : -360.0F);
			Quaternion( p.turn + turned, p.pitch, p.roll, (float*) ((uint8_t*) piece + PLATFORM_ROTATION) );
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
static bool ShapeTouches( EInstance* piece, EIHarry* self )
{
	static const float HEIGHTS[] = { 0.8F, 2.8F, 4.8F };
	static const int   DIRECTIONS = 12;

	uint32_t* filter = &self->m_collisionFilter;   // What stops his body.
	const Vector3f harry = self->m_position;
	for ( float height : HEIGHTS ) {
		const Vector3f from = { harry.x, harry.y, harry.z + height };
		for ( int i = 0; i < DIRECTIONS; i++ ) {
			const float angle = i * 2.0F * MP_PI / DIRECTIONS;
			const Vector3f to = { from.x + cosf( angle ) * REACH, from.y + sinf( angle ) * REACH, from.z };
			if ( LineHits( piece, filter, from, to ) ) return true;
		}
	}
	const Vector3f middle = { harry.x, harry.y, harry.z + 2.8F }, below = { harry.x, harry.y, harry.z - TOUCH_MARGIN };
	return LineHits( piece, filter, middle, below );
}

bool TouchesDeadly( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return false;

	const Vector3f at = harry->m_position;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		if ( !level.pieces[i].deadly ) continue;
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
		if ( level.pieces[i].deadly || level.pieces[i].Moves() ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;
		const AABB& b = piece->m_bounds;
		if ( from.x < b.m_min.x || from.x > b.m_max.x || from.y < b.m_min.y || from.y > b.m_max.y ) continue;
		if ( LineHits( piece, &harry->m_collisionFilter, from, to ) ) return true;
	}
	return false;
}
