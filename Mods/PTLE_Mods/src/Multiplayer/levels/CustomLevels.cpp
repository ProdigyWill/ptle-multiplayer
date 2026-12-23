#include "CustomLevels.h"

#include "FlagDraw.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelPieces.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"

#include "utils/func.h"

#include <Windows.h>

#include <math.h>


GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );   // As Gizmod's "Go to" menu.
static void* const WORLD_LOADER = (void*) 0x917028;

GET_METHOD( 0x4B55F0, void, EIHarry_Teleport, EIHarry*, Matrix4f*, bool, float );   // As CheatLab's save slots.

static const float FLAG_REACH = 5.0F, FLAG_HEIGHT = 9.0F;   // This close, Harry grabs it.

static CustomLevel g_level;
static bool g_playing = false;

static bool g_placed   = false;    // Harry was put at the start.
static bool g_finished = false;
static int  g_checkpoint = -1;     // The last one grabbed (-1 : the start).
static std::vector<uint32_t> g_grabbedAt;   // Each flag, the finish last : when (GetTickCount, 0 : not yet).


const CustomLevel* PlayingLevel()
{
	return g_playing ? &g_level : 0;
}

bool StartCustomLevel( const char* path )
{
	CustomLevel level;
	char error[256];
	if ( !ReadLevelFile( path, level, error, sizeof(error) ) ) {
		mp_log( "[LV] %s : %s.\n", path, error );
		return false;
	}

	g_level   = level;
	g_playing = true;
	g_placed  = false;
	SetLevelObjects( &g_level );
	mp_log( "[LV] Going to \"%s\" (in level 0x%.8X, %u pieces, file 0x%.8X).\n", g_level.name, g_level.base, (unsigned) g_level.pieces.size(), g_level.hash );
	ScheduleWorldLoad( WORLD_LOADER, g_level.base, false );
	return true;
}

void CustomLevelLoading( uint32_t level )
{
	if ( !g_playing ) return;

	if ( level == g_level.base ) {
		g_placed = false;
		return;
	}

	mp_log( "[LV] Left \"%s\".\n", g_level.name );
	g_playing = false;
	SetLevelObjects( 0 );
}


// --------------------------------------------------------------------------------
// The run.
// --------------------------------------------------------------------------------

static void PutHarry( EIHarry* harry, const LevelFlag& at )
{
	const float angle = at.turn * MP_PI / 180.0F;
	Matrix4f m = { {
		{  cosf( angle ), sinf( angle ), 0.0F, 0.0F },
		{ -sinf( angle ), cosf( angle ), 0.0F, 0.0F },
		{ 0.0F, 0.0F, 1.0F, 0.0F },
		{ at.position[0], at.position[1], at.position[2], 1.0F } } };
	EIHarry_Teleport( harry, &m, true, 1.0F );
}

static bool Reached( const Vector3f& harry, const LevelFlag& flag )
{
	const float dx = harry.x - flag.position[0], dy = harry.y - flag.position[1], dz = harry.z - flag.position[2];
	return dx * dx + dy * dy < FLAG_REACH * FLAG_REACH && fabsf( dz ) < FLAG_HEIGHT;
}

void CustomLevelTick( EIHarry* harry )
{
	if ( !g_playing || Gizmod::getCurrentLevelCRC() != g_level.base ) return;

	if ( !g_placed ) {
		g_placed     = true;
		g_finished   = false;
		g_checkpoint = -1;
		g_grabbedAt.assign( g_level.checkpoints.size() + 1, 0 );
		PutHarry( harry, g_level.start );
		return;
	}

	MovePieces( g_level );

	const Vector3f at = harry->m_position;
	const bool hit = TouchesDeadly( g_level, harry );
	if ( hit || at.z < g_level.fall ) {
		mp_log( "[LV] %s at (%.1f, %.1f, %.1f) : back to checkpoint %d.\n", hit ? "Hit" : "Fell", at.x, at.y, at.z, g_checkpoint + 1 );
		PutHarry( harry, g_checkpoint < 0 ? g_level.start : g_level.checkpoints[g_checkpoint] );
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
	if ( !g_playing || !g_placed || Gizmod::getCurrentLevelCRC() != g_level.base ) return;
	if ( !StartFlags( dev ) ) return;

	const size_t count = g_level.checkpoints.size();
	for ( size_t i = 0; i < count; i++ )
		AddFlag( g_level.checkpoints[i], false, g_grabbedAt[i] );
	if ( g_level.hasFinish ) AddFlag( g_level.finish, true, g_grabbedAt[count] );
	FinishFlags( dev );
}
