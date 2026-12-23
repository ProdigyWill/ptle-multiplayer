// The custom level test (PTLE_MP_LEVELTEST=1, PTLE_MP_LEVELFILE=<path>) : goes to the level, lists its objects, takes pictures.

#include "tests/autotest.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERLevel.h"
#include "ptle/ERModel.h"
#include "ptle/containers/HashMap/HashMap.h"
#include "ptle/types/types.h"

#ifdef PTLE_MP_EMBEDTESTS

int g_levelTest = 0;

static bool g_cameraOn = false;
static Vector3f g_eye, g_target;

bool TestCamera( Vector3f* eye, Vector3f* target )
{
	if ( !g_cameraOn ) return false;
	*eye = g_eye;
	*target = g_target;
	return true;
}

static void Look( float ex, float ey, float ez, float tx, float ty, float tz )
{
	g_eye.x = ex; g_eye.y = ey; g_eye.z = ez;
	g_target.x = tx; g_target.y = ty; g_target.z = tz;
	g_cameraOn = true;
}

static void LogObjects()
{
	ERLevel* level = Gizmod::getLevel();
	int count = 0;
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( !i ) continue;
		count++;
		const ETypeInfo* type = i->GetType();
		EIStaticModel* m = type_cast<EIStaticModel>( i );
		const AABB& b = i->m_bounds;
		mp_log( "[AT] OBJECT %-22s id %.8X flags %.8X model %.8X %s box (%.1f %.1f %.1f) (%.1f %.1f %.1f)\n",
			type && type->m_typeName ? type->m_typeName : "?", i->m_uniqueID, i->m_flags, m ? m->m_modelCRC : 0,
			m ? (m->m_modelResource ? "loaded" : "NOT LOADED") : "",
			b.m_min.x, b.m_min.y, b.m_min.z, b.m_max.x, b.m_max.y, b.m_max.z );
	}
	mp_log( "[AT] %d objects.\n", count );
}

// The physics test (PTLE_MP_LEVELTEST=2, on probe.level) : Harry is put somewhere, runs
// ahead and maybe jumps; where he goes is logged every tick.
struct Probe
{
	const char* name;
	float at[4];                // Where, and which way.
	int   runFrom, runFor;      // ms.
	int   jumpAt;               // ms, 0 : he doesn't.
	int   length;
};

static const Probe PROBES[] = {
	{ "stand",  { 0, -90, 14, 0 },     0,    0,    0,    1500 },
	{ "block",  { 0, -112, 0.5F, 0 },  1000, 2500, 0,    4000 },
	{ "climb",  { 0, -112, 0.5F, 0 },  1000, 4000, 1300, 6000 },
	{ "turned", { 20, -85, 14, 0 },    0,    0,    0,    1500 },
	{ "tilted", { 40, -90, 20, 0 },    0,    0,    0,    1500 },
	{ "run",    { -60, -100, 0.5F, 0 },  1000, 2500, 0,    4000 },
	{ "jump",   { -60, -100, 0.5F, 0 },  1000, 3000, 2000, 5000 },
	{ "up",     { -60, -100, 0.5F, 0 },  0,    0,    1000, 3000 },
};

static void StepProbes( EIHarry* harry, DWORD now )
{
	static const int NUM_PROBES = sizeof(PROBES) / sizeof(PROBES[0]);
	static int done = 0;

	const int elapsed = (int) (now - g_phaseStart);
	if ( g_step >= NUM_PROBES ) {
		if ( elapsed > 1000 ) InterlockedExchange( &g_autotestDone, 1 );
		return;
	}
	const Probe& p = PROBES[g_step];
	if ( done == 0 ) {
		const float angle = p.at[3] * MP_PI / 180.0F;
		Matrix4f m = { {
			{  cosf( angle ), sinf( angle ), 0.0F, 0.0F },
			{ -sinf( angle ), cosf( angle ), 0.0F, 0.0F },
			{ 0.0F, 0.0F, 1.0F, 0.0F },
			{ p.at[0], p.at[1], p.at[2], 1.0F } } };
		harry->Teleport( &m, true, 1.0F );
		done = 1;
	}
	if ( done == 1 && p.runFor && elapsed >= p.runFrom ) { InterlockedExchange( &g_holdMs, p.runFor ); InterlockedExchange( &g_holdKey, 'W' ); done = 2; }
	if ( done <= 2 && p.jumpAt && elapsed >= p.jumpAt ) { InterlockedExchange( &g_tapKey, VK_NUMPAD2 ); done = 3; }
	mp_log( "[AT] PROBE %s %d %.2f %.2f %.2f ground %d state %d\n", p.name, elapsed, harry->m_position.x, harry->m_position.y, harry->m_position.z,
		harry->m_onGround, *(short*) ((uint8_t*) harry + HARRY_STATE) );
	if ( elapsed < p.length ) return;

	char name[64];
	sprintf_s( name, "level_%d_%s", g_step, p.name );
	RequestSnapshot( name );
	done = 0;
	g_step++;
	g_phaseStart = now;
}

void StepLevel( EIHarry* harry, DWORD now )
{
	if ( g_levelTest == 2 ) {
		StepProbes( harry, now );
		return;
	}

	static const struct { const char* name; float eye[3], target[3]; } VIEWS[] = {
		{ "top",    { 0, -1, 420 },    { 0, 0, 0 } },
		{ "south",  { 0, -170, 120 },  { 0, 40, 10 } },
		{ "north",  { 0, 190, 120 },   { 0, -40, 10 } },
		{ "east",   { 120, 0, 90 },    { -30, 0, 10 } },
		{ "west",   { -120, 0, 90 },   { 30, 0, 10 } },
	};
	const int NUM_VIEWS = sizeof(VIEWS) / sizeof(VIEWS[0]);

	const DWORD elapsed = now - g_phaseStart;
	if ( g_step == 0 ) {
		LogObjects();
		mp_log( "[AT] Harry at (%.1f, %.1f, %.1f), on the ground : %d.\n", harry->m_position.x, harry->m_position.y, harry->m_position.z, harry->m_onGround );
		RequestSnapshot( "level_0_harry" );
	}
	else if ( g_step <= NUM_VIEWS ) {
		if ( elapsed < 700 ) return;
		static int looking = 0;
		const auto& v = VIEWS[g_step - 1];
		if ( looking != g_step ) {   // First the camera, then its picture.
			looking = g_step;
			Look( v.eye[0], v.eye[1], v.eye[2], v.target[0], v.target[1], v.target[2] );
			g_phaseStart = now;
			return;
		}
		char name[64];
		sprintf_s( name, "level_%d_%s", g_step, v.name );
		RequestSnapshot( name );
	}
	else {
		if ( elapsed < 1500 ) return;
		InterlockedExchange( &g_autotestDone, 1 );
		return;
	}
	g_phaseStart = now;
	g_step++;
}

#endif // PTLE_MP_EMBEDTESTS
