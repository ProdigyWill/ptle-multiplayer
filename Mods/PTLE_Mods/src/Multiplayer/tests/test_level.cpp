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
	int   jumpAt, jumpFor;      // ms (at 0 : he doesn't; for 0 : a tap).
	int   length;
};

static const Probe PROBES[] = {
	{ "stand",  { 0, -90, 14, 0 },       0,    0,    0,    0,   1200 },
	{ "block",  { 0, -112, 0.1F, 0 },    800,  2000, 0,    0,   2800 },
	{ "run",    { 90, -100, 0.1F, 0 },   600,  2200, 0,    0,   2800 },
	{ "tap",    { 90, -100, 0.1F, 0 },   600,  2200, 1600, 0,   2900 },
	{ "held",   { 90, -100, 0.1F, 0 },   600,  2200, 1600, 900, 2900 },
	// Against cubes of rising height (their tops : 3, 4.5, 6, 7.5, 9.3, 11, 12.5), jump held.
	{ "top3",   { -60, -60, 0.1F, 0 },   600,  2500, 1300, 700, 3600 },
	{ "top4.5", { -40, -60, 0.1F, 0 },   600,  2500, 1300, 700, 3600 },
	{ "top6",   { -20, -60, 0.1F, 0 },   600,  2500, 1300, 700, 3600 },
	{ "top7.5", { 0, -60, 0.1F, 0 },     600,  2500, 1300, 700, 3600 },
	{ "top9.3", { 20, -60, 0.1F, 0 },    600,  2500, 1300, 700, 3600 },
	{ "top11",  { 40, -60, 0.1F, 0 },    600,  2500, 1300, 700, 3600 },
	{ "top12.5",{ 60, -60, 0.1F, 0 },    600,  2500, 1300, 700, 3600 },
};

// The same on moving pieces (PTLE_MP_LEVELTEST=3, on moving.level).
static const Probe MOVING_PROBES[] = {
	{ "sideways", { -40, -90, 10, 0 },   0,   0,    0,   0, 7000 },
	{ "lift",     { -10, -90, 24, 0 },   0,   0,    0,   0, 7000 },
	{ "spin",     { 23, -90, 10, 0 },    0,   0,    0,   0, 7000 },
	{ "deadly",   { 50, -110, 0.1F, 0 }, 600, 2000, 0,   0, 3500 },   // Sent back to the start.
	{ "spikes",   { 50, -65, 0.1F, 0 },  600, 2500, 0,   0, 3500 },   // The spiked roller : sent back...
	{ "corner",   { 38, -26, 0.1F, 0 },  0,   0,    0,   0, 1000 },   // ...but not beside it, in its box's corner.
	{ "east",     { 0, -70, 0.1F, -90 }, 900, 1500, 0,   0, 2600 },   // Forward is where he was put facing.
	{ "south",    { 0, 60, 0.1F, 180 },  900, 1500, 0,   0, 2600 },
	{ "drop",     { -70, -40, 45, 0 },   0,   0,    0,   0, 4000 },   // A long fall : onto the floor, alive ?
};

static void StepProbes( EIHarry* harry, DWORD now )
{
	const Probe* probes = g_levelTest == 3 ? MOVING_PROBES : PROBES;
	const int NUM_PROBES = g_levelTest == 3 ? _countof(MOVING_PROBES) : _countof(PROBES);
	static int done = 0;

	const int elapsed = (int) (now - g_phaseStart);
	if ( g_step >= NUM_PROBES ) {
		if ( elapsed > 1000 ) InterlockedExchange( &g_autotestDone, 1 );
		return;
	}
	const Probe& p = probes[g_step];
	if ( done == 0 ) {
		const LevelFlag at = { { p.at[0], p.at[1], p.at[2] }, p.at[3] };
		PutHarry( harry, at );
		done = 1;
	}
	if ( done == 1 && p.runFor && elapsed >= p.runFrom ) { InterlockedExchange( &g_holdMs, p.runFor ); InterlockedExchange( &g_holdKey, 'W' ); done = 2; }
	if ( done <= 2 && p.jumpAt && elapsed >= p.jumpAt ) {
		if ( p.jumpFor ) { InterlockedExchange( &g_holdMs2, p.jumpFor ); InterlockedExchange( &g_holdKey2, VK_NUMPAD2 ); }
		else InterlockedExchange( &g_tapKey, VK_NUMPAD2 );
		done = 3;
	}
	const short state = *(short*) ((uint8_t*) harry + HARRY_STATE);
	mp_log( "[AT] PROBE %s %d %.2f %.2f %.2f ground %d state %d %s\n", p.name, elapsed, harry->m_position.x, harry->m_position.y, harry->m_position.z,
		harry->m_onGround, state, *(const char**) (0x8EAB38 + state * 0x30 + 4) );
	if ( elapsed < p.length ) return;

	char name[64];
	sprintf_s( name, "level_%d_%s", g_step, p.name );
	RequestSnapshot( name );
	done = 0;
	g_step++;
	g_phaseStart = now;
}

// The catalogue (PTLE_MP_LEVELTEST=4) : each piece's box, from its own position, and a picture.
static void StepCatalogue( DWORD now )
{
	const CustomLevel* level = PlayingLevel();
	static int looking = -1;
	if ( now - g_phaseStart < 500 ) return;
	g_phaseStart = now;
	if ( !level || g_step >= (int) level->pieces.size() ) {
		InterlockedExchange( &g_autotestDone, level ? 1 : 2 );
		return;
	}

	const LevelPiece& p = level->pieces[g_step];
	const uint32_t id = PieceID( g_step );
	EIStaticModel* piece = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID == id ) piece = type_cast<EIStaticModel>( i );
	}
	if ( !piece || !piece->m_modelResource ) {
		mp_log( "[AT] MODEL %.8X not loaded\n", p.model );
		g_step++;
		return;
	}
	const AABB& b = piece->m_bounds;
	if ( looking != g_step ) {   // First the camera, then its picture.
		looking = g_step;
		mp_log( "[AT] MODEL %.8X box %.2f %.2f %.2f %.2f %.2f %.2f\n", p.model,
			b.m_min.x - p.position[0], b.m_min.y - p.position[1], b.m_min.z - p.position[2],
			b.m_max.x - p.position[0], b.m_max.y - p.position[1], b.m_max.z - p.position[2] );
		const float x = (b.m_min.x + b.m_max.x) / 2.0F, y = (b.m_min.y + b.m_max.y) / 2.0F, z = (b.m_min.z + b.m_max.z) / 2.0F;
		const float dx = b.m_max.x - b.m_min.x, dy = b.m_max.y - b.m_min.y, dz = b.m_max.z - b.m_min.z;
		const float away = sqrtf( dx * dx + dy * dy + dz * dz ) * 0.85F + 2.0F;
		Look( x + away * 0.45F, y - away * 0.75F, z + away * 0.55F, x, y, z );
		return;
	}
	char name[64];
	sprintf_s( name, "model_%.8X", p.model );
	RequestSnapshot( name );
	g_step++;
}

// The route (PTLE_MP_LEVELTEST=5) : from each piece to the next one in the file, a run and a
// held jump as he leaves the edge. The moving ones get a few tries, at other moments.
static EIStaticModel* PieceNumber( int index )
{
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID == PieceID( index ) ) return type_cast<EIStaticModel>( i );
	}
	return 0;
}

// PTLE_MP_LEVELPART=1 to 4 : only every fourth jump, from that one (four games share a route).
static int RoutePart()
{
	static int part = -1;
	if ( part < 0 ) {
		char env[8];
		part = GetEnvironmentVariableA( "PTLE_MP_LEVELPART", env, sizeof(env) ) ? atoi( env ) : 0;
	}
	return part;
}

static int NextOnRoute( const CustomLevel& level, int index )
{
	for ( index++; index < (int) level.pieces.size(); index++ )
		if ( !level.pieces[index].deadly && !level.pieces[index].aside ) return index;
	return -1;
}

static bool OnPiece( const Vector3f& at, const AABB& b, float inside )
{
	return at.x > b.m_min.x + inside && at.x < b.m_max.x - inside && at.y > b.m_min.y + inside && at.y < b.m_max.y - inside;
}

static void StepRoute( EIHarry* harry, DWORD now )
{
	static const int TRIES = 6;
	static int from = -1, to = -1, tries = 0, done = 0, failed = 0, link = 0;
	static float dirX, dirY, highest;

	const CustomLevel* level = PlayingLevel();
	if ( !level ) { InterlockedExchange( &g_autotestDone, 2 ); return; }
	if ( from < 0 ) {
		from = NextOnRoute( *level, -1 );
		to   = NextOnRoute( *level, from );
	}
	if ( to >= 0 && done == 0 && tries == 0 && RoutePart() && link % 4 != RoutePart() - 1 ) {
		link++;
		from = to;
		to = NextOnRoute( *level, from );
		return;
	}
	if ( to < 0 ) {
		mp_log( "[AT] ROUTE : %d links failed : %s\n", failed, failed ? "WRONG" : "ok" );
		InterlockedExchange( &g_autotestDone, failed ? 2 : 1 );
		return;
	}

	const AABB& a = PieceNumber( from )->m_bounds;
	const AABB& b = PieceNumber( to )->m_bounds;
	const Vector3f at = harry->m_position;
	const DWORD elapsed = now - g_phaseStart;
	if ( done == 0 ) {   // Onto the piece, back from the edge he'll jump from.
		const float ax = (a.m_min.x + a.m_max.x) / 2.0F, ay = (a.m_min.y + a.m_max.y) / 2.0F;
		const float bx = (b.m_min.x + b.m_max.x) / 2.0F, by = (b.m_min.y + b.m_max.y) / 2.0F;
		const float length = sqrtf( (bx - ax) * (bx - ax) + (by - ay) * (by - ay) ) + 0.01F;
		dirX = (bx - ax) / length;
		dirY = (by - ay) / length;
		LevelFlag start = { { ax, ay, a.m_max.z + 1.0F }, atan2f( -dirX, dirY ) * 180.0F / MP_PI };
		for ( float back = 1.0F; back < 12.0F; back += 0.5F ) {
			const Vector3f p = { ax - dirX * back, ay - dirY * back, 0.0F };
			if ( !OnPiece( p, a, 2.0F ) ) break;
			start.position[0] = p.x;
			start.position[1] = p.y;
		}
		PutHarry( harry, start );
		highest = a.m_max.z;
		done = 1;
		return;
	}
	if ( done == 1 && elapsed > 900u + tries * 350u ) {
		InterlockedExchange( &g_holdMs, 2200 );
		InterlockedExchange( &g_holdKey, 'W' );
		done = 2;
	}
	const Vector3f ahead = { at.x + dirX * 1.6F, at.y + dirY * 1.6F, 0.0F };
	if ( done == 2 && !OnPiece( ahead, a, 0.0F ) ) {
		InterlockedExchange( &g_holdMs2, 700 );
		InterlockedExchange( &g_holdKey2, VK_NUMPAD2 );
		done = 3;
	}
	if ( at.z > highest ) highest = at.z;
	const bool there = done >= 2 && harry->m_onGround && OnPiece( at, b, -1.5F ) && at.z > b.m_max.z - 6.0F && !OnPiece( at, a, -1.0F );
	if ( !there && elapsed < 900u + tries * 350u + 4500u && at.z > level->fall + 0.5F ) return;

	mp_log( "[AT] ROUTE %d to %d, try %d : %s at (%.1f, %.1f, %.1f), top %.1f to %.1f.\n", from + 1, to + 1, tries + 1, there ? "there" : "MISSED",
		at.x, at.y, at.z, a.m_max.z, b.m_max.z );
	InterlockedExchange( &g_holdMs, 1 );
	done = 0;
	g_phaseStart = now;
	if ( !there && ++tries < TRIES ) return;
	if ( !there ) failed++;
	char name[64];
	sprintf_s( name, "level_%02d", to + 1 );
	RequestSnapshot( name );
	tries = 0;
	link++;
	from = to;
	to = NextOnRoute( *level, from );
}

void StepLevel( EIHarry* harry, DWORD now )
{
	if ( g_levelTest == 6 ) {
		StepLevelRun( harry, now );
		return;
	}
	if ( g_levelTest == 5 ) {
		StepRoute( harry, now );
		return;
	}
	if ( g_levelTest == 4 ) {
		StepCatalogue( now );
		return;
	}
	if ( g_levelTest >= 2 ) {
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
