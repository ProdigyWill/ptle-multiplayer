#include "LevelPieces.h"

#include "LevelFile.h"
#include "LevelObjects.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include <Windows.h>

#include <math.h>
#include <string.h>


// An EIGamePlatform's own position and rotation (a quaternion). Its tick (0x48DFB0) builds
// its transform, box and collision from them, and carries whoever stands on it.
static const uint32_t PLATFORM_POSITION = 0x1EC;
static const uint32_t PLATFORM_ROTATION = 0x204;

static const float TOUCH_MARGIN = 0.4F;   // Standing on a piece or against it, the boxes don't quite meet.

static EInstance* FindPiece( ERLevel* level, uint32_t id )
{
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* instance = (EInstance*) e->m_ptr;
		if ( instance && instance->m_uniqueID == id ) return instance;
	}
	return 0;
}

// How far into something that takes this many seconds we are, 0 to 1. By the computer's
// clock (UTC), so the pieces are at the same place for everyone, whenever they came.
static float Progress( float seconds, float phase )
{
	FILETIME now;
	GetSystemTimeAsFileTime( &now );
	const uint64_t ms = (((uint64_t) now.dwHighDateTime << 32) | now.dwLowDateTime) / 10000;
	const uint64_t period = (uint64_t) (fabsf( seconds ) * 1000.0F);
	const float at = (float) (ms % period) / period + phase;
	return at - floorf( at );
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

		if ( p.moveSeconds ) {
			// Slower towards both ends.
			const float along = 0.5F - 0.5F * cosf( Progress( p.moveSeconds, p.phase ) * 2.0F * MP_PI );
			float* position = (float*) ((uint8_t*) piece + PLATFORM_POSITION);
			for ( int k = 0; k < 3; k++ ) position[k] = p.position[k] + p.move[k] * along;
		}
		if ( p.spinSeconds ) {
			const float turned = Progress( p.spinSeconds, p.phase ) * (p.spinSeconds > 0.0F ? 360.0F : -360.0F);
			Quaternion( p.turn + turned, p.pitch, p.roll, (float*) ((uint8_t*) piece + PLATFORM_ROTATION) );
		}
	}
}

bool TouchesDeadly( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return false;

	const AABB& h = harry->m_bounds;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		if ( !level.pieces[i].deadly ) continue;
		EInstance* piece = FindPiece( world, PieceID( (int) i ) );
		if ( !piece ) continue;

		const AABB& b = piece->m_bounds;
		if ( h.m_max.x + TOUCH_MARGIN < b.m_min.x || h.m_min.x - TOUCH_MARGIN > b.m_max.x ) continue;
		if ( h.m_max.y + TOUCH_MARGIN < b.m_min.y || h.m_min.y - TOUCH_MARGIN > b.m_max.y ) continue;
		if ( h.m_max.z + TOUCH_MARGIN < b.m_min.z || h.m_min.z - TOUCH_MARGIN > b.m_max.z ) continue;
		return true;
	}
	return false;
}
