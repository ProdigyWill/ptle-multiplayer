// What signals do when Harry is brought back to a flag (PTLE_MP_LEVELTEST=18, on
// tests/levels/signals.level), and the look of a level out of its moods.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"
#include "levels/LevelSignals.h"

#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#ifdef PTLE_MP_EMBEDTESTS

enum { TRAP, KEY, DOOR, NEVER };   // The pieces, in the file's order.

static float PieceHeight( int index )
{
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID == PieceID( index ) ) return i->m_bounds.m_min.z;
	}
	return 0.0F;
}

static bool IsOn( const CustomLevel& level, const char* name )
{
	for ( size_t i = 0; i < level.signals.size(); i++ )
		if ( level.signals[i].name == name ) return SignalIsOn( (int) i );
	return false;
}

static float FarPlane()
{
	return *(float*) (*(uint8_t**) 0x90F0AC + 0x5D64);
}

void StepLevelSignals( EIHarry* harry, DWORD now )
{
	static const LevelFlag BY_KEY = { { -40.0F, -90.0F, 0.1F }, 0.0F }, IN_MOOD = { { 45.0F, -90.0F, 0.1F }, 0.0F };
	static float low = 0.0F, farPlane = 0.0F;

	const DWORD elapsed = now - g_phaseStart;
	const CustomLevel* level = PlayingLevel();
	if ( !level || level->pieces.size() != 4 ) {
		Check( "the signals level", false );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}

	switch ( g_step )
	{
	case 0:
		farPlane = FarPlane();
		PutHarry( harry, level->start );
		break;
	case 1:
		if ( elapsed < 100 ) return;
		low = PieceHeight( TRAP );
		return (void) g_step++;
	case 2:
		if ( elapsed < 1600 ) return;
		mp_log( "[AT] RUN : the trap went from %.1f to %.1f.\n", low, PieceHeight( TRAP ) );
		Check( "the trap goes", PieceHeight( TRAP ) > low + 10.0F );
		PutHarry( harry, level->start );
		break;
	case 3:
		if ( elapsed < 100 ) return;
		mp_log( "[AT] RUN : the trap is at %.1f.\n", PieceHeight( TRAP ) );
		Check( "and begins again when he's back, in its own zone", PieceHeight( TRAP ) < low + 5.0F );
		Check( "the key is there, and the door is shut", PieceIsThere( KEY ) && PieceIsThere( DOOR ) && !IsOn( *level, "door" ) );
		PutHarry( harry, BY_KEY );
		break;
	case 4:
		if ( elapsed < 300 ) return;
		Check( "he takes the key, and the door is gone", !PieceIsThere( KEY ) && !PieceIsThere( DOOR ) && IsOn( *level, "door" ) );
		PutHarry( harry, level->start );
		break;
	case 5:
		if ( elapsed < 300 ) return;
		Check( "back at the start, both are there again", PieceIsThere( KEY ) && PieceIsThere( DOOR ) && !IsOn( *level, "door" ) );
		Check( "what isn't there can't be taken", !PieceIsThere( NEVER ) && !IsOn( *level, "early" ) );
		PutHarry( harry, IN_MOOD );
		break;
	case 6:
		if ( elapsed < 1000 ) return;
		mp_log( "[AT] RUN : he sees %.0f far, %.0f before.\n", FarPlane(), farPlane );
		Check( "fog in its box", FarPlane() < farPlane );
		PutHarry( harry, level->start );
		break;
	case 7:
		if ( elapsed < 500 ) return;
		Check( "and none out of it", FarPlane() == farPlane );
		mp_log( "[AT] RUN : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		break;
	default:
		return;
	}
	g_phaseStart = now;
	g_step++;
}

#endif // PTLE_MP_EMBEDTESTS
