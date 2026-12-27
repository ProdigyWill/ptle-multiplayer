// Another mod has changed a call that custom levels need (PTLE_MP_LEVELTEST=21, PTLE_MP_BLOCKEDCALL : the call's
// address, PTLE_MP_COURSE : a good level) : there are none then, and Harry and his save keep what's his.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelGear.h"
#include "levels/LevelLibrary.h"
#include "levels/LevelObjects.h"
#include "levels/PlaceBuild.h"

#include "injector/injector.hpp"

#include "ptle/EIHarry.h"

#include <stdlib.h>

#include <Windows.h>

#ifdef PTLE_MP_EMBEDTESTS

// The call goes to the same function as before, but by way of a jump : as with another mod's hook.
void TestBlocksCall()
{
	char env[16];
	if ( !GetEnvironmentVariableA( "PTLE_MP_BLOCKEDCALL", env, sizeof(env) ) ) return;
	const uint32_t at = strtoul( env, 0, 16 );
	uint8_t* const jump = (uint8_t*) VirtualAlloc( 0, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE );
	if ( !jump || *(const uint8_t*) at != 0xE8 ) return;
	jump[0] = 0xE9;
	*(int32_t*) (jump + 1) = at + 5 + *(const int32_t*) (at + 1) - (uint32_t) (jump + 5);
	injector::MakeCALL( at, jump );
	mp_log( "[AT] The call at 0x%.8X is another mod's now.\n", at );
}

// Nothing but the other mod may be the reason it isn't started : a file that's missing or bad is refused too.
static bool GoodLevel( const char* path )
{
	CustomLevel level;
	char error[256];
	if ( !ReadLevelFile( path, level, error, sizeof(error) ) ) {
		mp_log( "[AT] BLOCKED : the test's level (%s) can't be read : %s.\n", path, error );
		return false;
	}
	return GameHasModels( level ) && (!level.place || PlaceCanBeMade( *level.place ));
}

void StepLevelBlocked( EIHarry* harry, DWORD now )
{
	static const DWORD LOADS_MS = 25000;
	static int hearts, most;
	static bool dash;

	const DWORD elapsed = now - g_phaseStart;
	if ( g_step == 0 ) {
		char course[MAX_PATH] = "";
		GetEnvironmentVariableA( "PTLE_MP_COURSE", course, sizeof(course) );
		Check( "(the level is a good one)", GoodLevel( course ) );
		Check( "(another mod is in the way)", !CustomLevelsWork() );
		if ( g_wrong ) {
			mp_log( "[AT] BLOCKED : the test isn't set up right.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return;
		}
		hearts = harry->m_healthValue;
		most   = harry->m_healthMax;
		dash   = harry->m_heroicDash != 0;
		Check( "a level isn't started", !StartCustomLevel( course ) );
		Check( "he isn't on his way to one", !PlayingLevel() );
		g_phaseStart = now;
		g_step = 1;
		return;
	}
	// (If he is, all the same : until he has its things.)
	if ( PlayingLevel() ? !HasGear() && elapsed < LOADS_MS : elapsed < 2000 ) return;
	mp_log( "[AT] BLOCKED : he had %d of %d hearts, dash %d; now %d of %d, dash %d.\n", hearts, most, dash, harry->m_healthValue, harry->m_healthMax, harry->m_heroicDash );
	Check( "he has none of a level's things", !HasGear() && harry->m_healthValue == hearts && harry->m_healthMax == most && (harry->m_heroicDash != 0) == dash );
	if ( HasGear() ) {
		WriteHisThings( harry, true );
		Check( "and neither has his save", GearIsHisOwn( harry, true ) );
	}
	mp_log( "[AT] BLOCKED : %d wrong.\n", g_wrong );
	InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
}

#endif // PTLE_MP_EMBEDTESTS
