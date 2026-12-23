// A run through a custom level (PTLE_MP_LEVELTEST=6) : its flags, falls, finish and dying in
// it, then leaving, and the game's own level as it was.

#include "tests/autotest.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"

#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );
static void* const WORLD_LOADER = (void*) 0x917028;

static const uint32_t OTHER_LEVEL = 0x93F89D45;   // Gates of El Dorado, next to the arena.
static const int      PILLARS     = 12;

static int g_wrong = 0;

static void Check( const char* what, bool ok )
{
	mp_log( "[AT] RUN : %s : %s\n", what, ok ? "ok" : "WRONG" );
	if ( !ok ) g_wrong++;
}

static bool At( EIHarry* harry, const LevelFlag& flag )
{
	const Vector3f p = harry->m_position;
	const float dx = p.x - flag.position[0], dy = p.y - flag.position[1], dz = p.z - flag.position[2];
	mp_log( "[AT] RUN : at (%.1f, %.1f, %.1f), the flag (%.1f, %.1f, %.1f).\n", p.x, p.y, p.z, flag.position[0], flag.position[1], flag.position[2] );
	return dx * dx + dy * dy < 4.0F && fabsf( dz ) < 3.0F;
}

static int CountPieces()
{
	int count = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID >= PieceID( 0 ) && i->m_uniqueID < PieceID( MAX_PIECES ) ) count++;
	}
	return count;
}

static int CountObjects( const char* className )
{
	int count = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		const ETypeInfo* type = i ? i->GetType() : 0;
		if ( type && type->m_typeName && strcmp( type->m_typeName, className ) == 0 ) count++;
	}
	return count;
}

// Over the floor, away from the pieces : he falls.
static void DropHarry( EIHarry* harry )
{
	const LevelFlag over = { { 0.0F, 0.0F, PlayingLevel()->fall + 6.0F }, 0.0F };
	PutHarry( harry, over );
}

static void Next( DWORD now )
{
	g_step++;
	g_phaseStart = now;
}

void StepLevelRun( EIHarry* harry, DWORD now )
{
	const DWORD elapsed = now - g_phaseStart;
	const CustomLevel* level = PlayingLevel();
	if ( g_step < 8 && (!level || level->checkpoints.size() < 2 || !level->hasFinish) ) {
		Check( "a level with two checkpoints and a finish", false );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}

	switch ( g_step )
	{
	case 0:
		Check( "he begins at the start", At( harry, level->start ) );
		Check( "every piece is there", CountPieces() == (int) level->pieces.size() );
		DropHarry( harry );
		Next( now );
		break;
	case 1:   // Fallen, before any flag.
		if ( elapsed < 2500 ) return;
		Check( "a fall takes him back to the start", At( harry, level->start ) );
		PutHarry( harry, level->checkpoints[0] );
		Next( now );
		break;
	case 2:
		if ( elapsed < 1000 ) return;
		RequestSnapshot( "level_1_grabbed" );
		DropHarry( harry );
		Next( now );
		break;
	case 3:
		if ( elapsed < 2500 ) return;
		Check( "a fall takes him back to checkpoint 1", At( harry, level->checkpoints[0] ) );
		PutHarry( harry, level->checkpoints[1] );
		Next( now );
		break;
	case 4:   // On to the second, then back past the first.
		if ( elapsed < 1000 ) return;
		PutHarry( harry, level->checkpoints[0] );
		Next( now );
		break;
	case 5:
		if ( elapsed < 1000 ) return;
		DropHarry( harry );
		Next( now );
		break;
	case 6:
		if ( elapsed < 2500 ) return;
		Check( "an earlier flag doesn't count again", At( harry, level->checkpoints[1] ) );
		mp_log( "[AT] RUN : Harry dies.\n" );
		harry->m_healthValue = 0;
		Next( now );
		break;
	case 7:   // The game brings him back.
		if ( elapsed < 12000 ) return;
		Check( "alive again", harry->m_healthValue > 0 );
		Check( "dying takes him back to his flag", At( harry, level->checkpoints[1] ) );
		Check( "the pieces are still there", CountPieces() == (int) level->pieces.size() );
		Check( "and no pillars", CountObjects( "EIPuscaRigidBody" ) == 0 );
		RequestSnapshot( "level_2_after_death" );
		PutHarry( harry, level->finish );
		Next( now );
		break;
	case 8:
		if ( elapsed < 1500 ) return;
		Check( "the finish is seen", LevelFinished() );
		RequestSnapshot( "level_3_finish" );
		ScheduleWorldLoad( WORLD_LOADER, OTHER_LEVEL, false );
		Next( now );
		break;
	case 9:
		if ( elapsed < 9000 || Gizmod::getCurrentLevelCRC() != OTHER_LEVEL ) {
			if ( elapsed < 45000 ) return;
			Check( "in the next level", false );
		}
		Check( "leaving ends the custom level", !level );
		Check( "no pieces in another level", CountPieces() == 0 );
		ScheduleWorldLoad( WORLD_LOADER, 0xCFD2FE10, false );
		Next( now );
		break;
	case 10:
		if ( elapsed < 9000 || Gizmod::getCurrentLevelCRC() != 0xCFD2FE10 ) {
			if ( elapsed < 45000 ) return;
			Check( "back in the arena", false );
		}
		Check( "the game's own arena has its pillars", CountObjects( "EIPuscaRigidBody" ) == PILLARS );
		Check( "and Pusca", CountObjects( "EIPusca" ) == 1 );
		Check( "and no pieces", CountPieces() == 0 );
		RequestSnapshot( "level_4_own_arena" );
		Next( now );
		break;
	default:
		if ( elapsed < 1500 ) return;
		mp_log( "[AT] RUN : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
	}
}

#endif // PTLE_MP_EMBEDTESTS
