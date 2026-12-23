#include "CustomLevels.h"

#include "FlagDraw.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelPieces.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EICameraFollow.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#include <Windows.h>

#include <math.h>


GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );   // As Gizmod's "Go to" menu.
static void* const WORLD_LOADER = (void*) 0x917028;

GET_METHOD( 0x4B55F0, void, EIHarry_Teleport, EIHarry*, Matrix4f*, bool, float );   // As CheatLab's save slots.

static const uint32_t GATES_OF_EL_DORADO  = 0x93F89D45;
static const uint32_t FOLLOW_CAMERA_VTABLE = 0x8715F0;

static const float FLAG_REACH = 5.0F, FLAG_HEIGHT = 9.0F;   // This close, Harry grabs it.

static CustomLevel g_level;
static bool g_playing = false;
static uint32_t g_cameFrom = 0;    // The level he was in before.

static bool g_asked    = false;    // StartCustomLevel asked the game for the level; it hasn't loaded it yet.
static bool g_loaded   = false;    // The level shown is ours.
static bool g_placed   = false;    // Harry was put at the start (or, after dying, at his last flag).
static bool g_finished = false;
static int  g_checkpoint = -1;     // The last one grabbed (-1 : the start).
static std::vector<uint32_t> g_grabbedAt;   // Each flag, the finish last : when (GetTickCount, 0 : not yet).


const CustomLevel* PlayingLevel()
{
	return g_playing ? &g_level : 0;
}

bool LevelFinished()
{
	return g_playing && g_finished;
}

bool StartCustomLevel( const char* path )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || harry->m_healthValue <= 0 ) return false;   // At the title, or dying.

	CustomLevel level;
	char error[256];
	if ( !ReadLevelFile( path, level, error, sizeof(error) ) ) {
		mp_log( "[LV] %s : %s.\n", path, error );
		return false;
	}

	if ( !g_playing ) g_cameFrom = Gizmod::getCurrentLevelCRC();
	g_level      = level;
	g_playing    = true;
	g_asked      = true;
	g_loaded     = false;
	g_placed     = false;
	g_finished   = false;
	g_checkpoint = -1;
	g_grabbedAt.assign( g_level.checkpoints.size() + 1, 0 );
	mp_log( "[LV] Going to \"%s\" (in level 0x%.8X, %u pieces, file 0x%.8X).\n", g_level.name, g_level.base, (unsigned) g_level.pieces.size(), g_level.hash );
	ScheduleWorldLoad( WORLD_LOADER, g_level.base, false );
	return true;
}

void RestartCustomLevel()
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !g_loaded || !harry || harry->m_healthValue <= 0 ) return;

	g_finished   = false;
	g_checkpoint = -1;
	g_grabbedAt.assign( g_level.checkpoints.size() + 1, 0 );
	PutHarry( harry, g_level.start );
}

void LeaveCustomLevel()
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !g_loaded || !harry || harry->m_healthValue <= 0 ) return;

	// From the level's own arena, not back into the fight.
	const bool same = !g_cameFrom || g_cameFrom == g_level.base;
	ScheduleWorldLoad( WORLD_LOADER, same ? GATES_OF_EL_DORADO : g_cameFrom, false );
}

const CustomLevel* CustomLevelLoading( bool again )
{
	if ( !g_playing ) return 0;

	// Again : Harry comes back to life. A first load that we didn't ask for is a door, or the
	// game's own arena.
	const bool ours = Gizmod::getCurrentLevelCRC() == g_level.base && (again || g_asked);
	g_asked  = false;
	g_loaded = ours;
	g_placed = false;
	if ( ours ) return &g_level;

	mp_log( "[LV] Left \"%s\".\n", g_level.name );
	g_playing = false;
	return 0;
}


// --------------------------------------------------------------------------------
// The run.
// --------------------------------------------------------------------------------

static EICameraFollow* FollowCamera()
{
	ERLevel* level = Gizmod::getLevel();
	if ( !level ) return 0;
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* instance = (EInstance*) e->m_ptr;
		if ( instance && *(uint32_t*) instance == FOLLOW_CAMERA_VTABLE ) return (EICameraFollow*) instance;
	}
	return 0;
}

void PutHarry( EIHarry* harry, const LevelFlag& at )
{
	const float angle = at.turn * MP_PI / 180.0F;
	Matrix4f m = { {
		{  cosf( angle ), sinf( angle ), 0.0F, 0.0F },
		{ -sinf( angle ), cosf( angle ), 0.0F, 0.0F },
		{ 0.0F, 0.0F, 1.0F, 0.0F },
		{ at.position[0], at.position[1], at.position[2], 1.0F } } };
	EIHarry_Teleport( harry, &m, true, 1.0F );

	// The camera keeps looking the old way otherwise. (Its yaw is 0 when it looks along -Y,
	// and turns the other way.)
	if ( EICameraFollow* camera = FollowCamera() )
		camera->m_yaw = camera->m_targetYaw = remainderf( MP_PI - angle, 2.0F * MP_PI );
}

static const LevelFlag& LastFlag()
{
	return g_checkpoint < 0 ? g_level.start : g_level.checkpoints[g_checkpoint];
}

static bool Reached( const Vector3f& harry, const LevelFlag& flag )
{
	const float dx = harry.x - flag.position[0], dy = harry.y - flag.position[1], dz = harry.z - flag.position[2];
	return dx * dx + dy * dy < FLAG_REACH * FLAG_REACH && fabsf( dz ) < FLAG_HEIGHT;
}

void CustomLevelTick( EIHarry* harry )
{
	if ( !g_loaded ) return;

	if ( !g_placed ) {
		g_placed = true;
		PutHarry( harry, LastFlag() );
		return;
	}

	MovePieces( g_level );

	const Vector3f at = harry->m_position;
	const bool hit = TouchesDeadly( g_level, harry );
	if ( hit || at.z < g_level.fall ) {
		mp_log( "[LV] %s at (%.1f, %.1f, %.1f) : back to checkpoint %d.\n", hit ? "Hit" : "Fell", at.x, at.y, at.z, g_checkpoint + 1 );
		PutHarry( harry, LastFlag() );
		return;
	}
	// Only onwards : an earlier flag doesn't take him back.
	for ( int i = g_checkpoint + 1; i < (int) g_level.checkpoints.size(); i++ ) {
		if ( !Reached( at, g_level.checkpoints[i] ) ) continue;
		g_checkpoint   = i;
		g_grabbedAt[i] = GetTickCount() | 1;
		mp_log( "[LV] Checkpoint %d of %u.\n", i + 1, (unsigned) g_level.checkpoints.size() );
		Toast( "Checkpoint!" );
	}
	if ( g_level.hasFinish && !g_finished && Reached( at, g_level.finish ) ) {
		g_finished = true;
		g_grabbedAt.back() = GetTickCount() | 1;
		mp_log( "[LV] Finished \"%s\".\n", g_level.name );
		Toast( "Finish!" );
	}
}

void DrawLevelFlags( IDirect3DDevice9* dev )
{
	if ( !g_loaded || !g_placed ) return;
	if ( !StartFlags( dev ) ) return;

	const size_t count = g_level.checkpoints.size();
	for ( size_t i = 0; i < count; i++ )
		AddFlag( g_level.checkpoints[i], false, g_grabbedAt[i] );
	if ( g_level.hasFinish ) AddFlag( g_level.finish, true, g_grabbedAt[count] );
	FinishFlags( dev );
}
