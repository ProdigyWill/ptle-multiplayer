// The custom level test (PTLE_MP_LEVELTEST=1, PTLE_MP_LEVELFILE=<path>) : goes to the level, lists its objects, takes pictures.

#include "tests/autotest.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"
#include "levels/LevelSignals.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERLevel.h"
#include "ptle/ERModel.h"
#include "ptle/containers/HashMap/HashMap.h"
#include "ptle/types/types.h"

#include <stdio.h>

#include <vector>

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

// The physics test (PTLE_MP_LEVELTEST=2, on tests/levels/probe.level) : Harry is put
// somewhere, runs ahead and maybe jumps; where he goes is logged every tick, and he must end
// up in the right place. Its numbers are what scripts/levels/check.py goes by.
struct Probe
{
	const char* name;
	float at[4];                // Where, and which way.
	int   riding;               // Put on this piece instead (1 : the first), and still on it at the end. 0 : none.
	int   runFrom, runFor;      // ms.
	int   jumpAt, jumpFor;      // ms (at 0 : he doesn't; for 0 : a tap).
	int   length;
	float x[2], y[2], z[2];     // Where he must end up.
	float peak[2];              // How high he must have been.
};

static const float ANY = 1000.0F;

static const Probe PROBES[] = {
	{ "stand",  { 0, -90, 14, 0 },     0, 0,   0,    0,    0,   1200, { -1, 1 },     { -91, -89 },   { 9, 9.6F },       { 9, ANY } },
	{ "block",  { 0, -112, 0.1F, 0 },  0, 800, 2000, 0,    0,   2800, { -1, 1 },     { -98, -96 },   { 0, 0.5F },       { 0, 1 } },
	{ "run",    { 90, -100, 0.1F, 0 }, 0, 600, 2200, 0,    0,   2800, { 88, 92 },    { -65, -45 },   { 0, 1 },          { 0, 1.5F } },
	{ "tap",    { 90, -100, 0.1F, 0 }, 0, 600, 2200, 1600, 0,   2900, { 88, 92 },    { -65, -45 },   { 0, 1 },          { 4, 6 } },
	{ "held",   { 90, -100, 0.1F, 0 }, 0, 600, 2200, 1600, 900, 2900, { 88, 92 },    { -65, -45 },   { 0, 1 },          { 6, 8 } },
	// Against cubes of rising height (their tops : 3, 4.5, 6, 7.5, 9.3, 11, 12.5), jump held :
	// over the low ones, up onto the others. (Taking off half a unit later, he brushes the edge of
	// the 4.5 or 6 one and rises a little less : still over it.)
	{ "top3",   { -60, -60, 0.1F, 0 }, 0, 600, 2500, 1300, 700, 3600, { -62, -58 },  { -20, 20 },    { 0, 1 },          { 6, 8 } },
	{ "top4.5", { -40, -60, 0.1F, 0 }, 0, 600, 2500, 1300, 700, 3600, { -42, -38 },  { -20, 20 },    { 0, 1 },          { 5.5F, 8 } },
	{ "top6",   { -20, -60, 0.1F, 0 }, 0, 600, 2500, 1300, 700, 3600, { -22, -18 },  { -20, 20 },    { 0, 1 },          { 5.5F, 8 } },
	{ "top7.5", { 0, -60, 0.1F, 0 },   0, 600, 2500, 1300, 700, 3600, { -2, 2 },     { -20, 20 },    { 0, 1 },          { 7.4F, 8 } },
	{ "top9.3", { 20, -60, 0.1F, 0 },  0, 600, 2500, 1300, 700, 3600, { 15, 25 },    { -46, -35 },   { 9, 9.6F },       { 9, 10 } },
	{ "top11",  { 40, -60, 0.1F, 0 },  0, 600, 2500, 1300, 700, 3600, { 35, 45 },    { -46, -35 },   { 10.7F, 11.3F },  { 10.7F, 12 } },
	{ "top12.5",{ 60, -60, 0.1F, 0 },  0, 600, 2500, 1300, 700, 3600, { 55, 65 },    { -46, -35 },   { 12.2F, 12.8F },  { 12.2F, 13 } },
};

// The same on moving pieces (PTLE_MP_LEVELTEST=3, on tests/levels/moving.level).
static const Probe MOVING_PROBES[] = {
	{ "sideways", { 0, 0, 0, 0 },         1, 0,   0,    0, 0, 7000, { -42, -38 }, { -95, -55 },   { 9, 10 },  { 9, 11 } },
	{ "lift",     { 0, 0, 0, 0 },         2, 0,   0,    0, 0, 7000, { -12, -8 },  { -92, -88 },   { 9, 22 },  { 20, 23 } },
	{ "spin",     { 0, 0, 0, 0 },         3, 0,   0,    0, 0, 7000, { 15, 25 },   { -95, -85 },   { 9, 10 },  { 9, 11 } },
	{ "deadly",   { 50, -110, 0.1F, 0 },  0, 600, 2000, 0, 0, 3500, { -3, 3 },    { -115, -75 },  { 0, 1 },   { 0, 2 } },   // Sent back to the start.
	{ "spikes",   { 50, -65, 0.1F, 0 },   0, 600, 2500, 0, 0, 3500, { -3, 3 },    { -115, -60 },  { 0, 1 },   { 0, 2 } },   // The spiked roller : sent back...
	{ "corner",   { 38, -26, 0.1F, 0 },   0, 0,   0,    0, 0, 1000, { 37, 39 },   { -27, -25 },   { 0, 1 },   { 0, 2 } },   // ...but not beside it, in its box's corner.
	{ "east",     { 0, -70, 0.1F, -90 },  0, 900, 1500, 0, 0, 2600, { 20, 45 },   { -73, -67 },   { 0, 1 },   { 0, 2 } },   // Forward is where he was put facing.
	{ "south",    { 0, 60, 0.1F, 180 },   0, 900, 1500, 0, 0, 2600, { -3, 3 },    { 15, 40 },     { 0, 1 },   { 0, 2 } },
	{ "orbit",    { 0, 0, 0, 0 },         6, 0,   0,    0, 0, 7000, { -75, -45 }, { -33, -3 },    { 9, 10 },  { 9, 11 } },
	{ "wheel",    { 0, 0, 0, 0 },         7, 0,   0,    0, 0, 7000, { -75, -45 }, { 38, 42 },     { 10, 32 }, { 30, 33 } },
	{ "blink",    { 60, 10, 25.1F, 0 },   0, 0,   0,    0, 0, 3600, { 58, 62 },   { 8, 12 },      { 0, 1 },   { 24, 26 } },  // Gone at least once by then.
	{ "crumble",  { 60, 50, 25.1F, 0 },   0, 0,   0,    0, 0, 2900, { 58, 62 },   { 48, 52 },     { 0, 1 },   { 24, 26 } },  // It gives way...
	{ "mended",   { 60, 50, 25.1F, 0 },   0, 0,   0,    0, 0, 1000, { 58, 62 },   { 48, 52 },     { 24, 25 }, { 24, 26 } },  // ...and is back as he comes back.
	{ "drop",     { -70, -40, 45, 0 },    0, 0,   0,    0, 0, 4000, { -72, -68 }, { -42, -38 },   { 0, 1 },   { 40, 46 } },   // A long fall : onto the floor, alive.
};

static bool Between( float value, const float range[2] )
{
	return value >= range[0] && value <= range[1];
}

static EIStaticModel* PieceNumber( int index );

// A piece that circles is its radius away from its place in the file, not at it.
static bool OnItsCircle( const EIStaticModel* piece, int index )
{
	const LevelPiece& p = PlayingLevel()->pieces[index];
	if ( !p.circleSeconds ) return true;
	const AABB& b = piece->m_bounds;
	const float x = (b.m_min.x + b.m_max.x) / 2.0F - p.position[0], y = (b.m_min.y + b.m_max.y) / 2.0F - p.position[1], z = (b.m_min.z + b.m_max.z) / 2.0F - p.position[2];
	return fabsf( sqrtf( x * x + y * y + z * z ) - p.circleRadius ) < 1.0F;
}

static void StepProbes( EIHarry* harry, DWORD now )
{
	const Probe* probes = g_levelTest == 3 ? MOVING_PROBES : PROBES;
	const int NUM_PROBES = g_levelTest == 3 ? _countof(MOVING_PROBES) : _countof(PROBES);
	static int done = 0, wrong = 0;
	static float peak = 0.0F;

	const int elapsed = (int) (now - g_phaseStart);
	if ( g_step >= NUM_PROBES ) {
		if ( elapsed > 1000 ) InterlockedExchange( &g_autotestDone, wrong ? 2 : 1 );
		return;
	}
	const Probe& p = probes[g_step];
	const EIStaticModel* piece = p.riding ? PieceNumber( p.riding - 1 ) : 0;
	if ( done == 0 ) {
		LevelFlag at = { { p.at[0], p.at[1], p.at[2] }, p.at[3] };
		if ( piece ) {
			at.position[0] = (piece->m_bounds.m_min.x + piece->m_bounds.m_max.x) / 2.0F;
			at.position[1] = (piece->m_bounds.m_min.y + piece->m_bounds.m_max.y) / 2.0F;
			at.position[2] = piece->m_bounds.m_max.z + 0.3F;
		}
		PutHarry( harry, at );
		peak = at.position[2];
		done = 1;
	}
	if ( done == 1 && p.runFor && elapsed >= p.runFrom ) { InterlockedExchange( &g_holdMs, p.runFor ); InterlockedExchange( &g_holdKey, 'W' ); done = 2; }
	if ( done <= 2 && p.jumpAt && elapsed >= p.jumpAt ) {
		if ( p.jumpFor ) { InterlockedExchange( &g_holdMs2, p.jumpFor ); InterlockedExchange( &g_holdKey2, VK_NUMPAD2 ); }
		else InterlockedExchange( &g_tapKey, VK_NUMPAD2 );
		done = 3;
	}
	if ( elapsed > 100 && harry->m_position.z > peak )   // (At first he's still where the last one ended.)
		peak = harry->m_position.z;
	const short state = *(short*) ((uint8_t*) harry + HARRY_STATE);
	mp_log( "[AT] PROBE %s %d %.2f %.2f %.2f ground %d state %d %s\n", p.name, elapsed, harry->m_position.x, harry->m_position.y, harry->m_position.z,
		harry->m_onGround, state, *(const char**) (0x8EAB38 + state * 0x30 + 4) );
	if ( elapsed < p.length ) return;

	const Vector3f end = harry->m_position;
	const bool on = !piece || (fabsf( end.z - piece->m_bounds.m_max.z ) < 1.0F && OnItsCircle( piece, p.riding - 1 ));
	const bool ok = Between( end.x, p.x ) && Between( end.y, p.y ) && Between( end.z, p.z ) && Between( peak, p.peak ) && on && harry->m_healthValue > 0;
	mp_log( "[AT] PROBED %s : ended at (%.1f, %.1f, %.1f), %.1f at the highest : %s\n", p.name, end.x, end.y, end.z, peak, ok ? "ok" : "WRONG" );
	if ( !ok ) wrong++;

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

// Would the moving hazards miss him, if he landed there now, ran and jumped that way ? As a
// player sees it coming.
static bool WayIsClear( const CustomLevel& level, const LevelFlag& start, float dirX, float dirY, float length, DWORD landMs )
{
	static const float RUN_SPEED = 21.0F, CLEARANCE = 7.0F, TALL = 8.0F;   // The hazard's half, Harry's reach and a bit.

	const int lastMs = (int) (landMs + length / RUN_SPEED * 1000.0F) + 200;
	for ( const LevelPiece& piece : level.pieces ) {
		if ( !piece.deadly || !piece.moveSeconds ) continue;
		for ( int ms = 0; ms <= lastMs; ms += 50 ) {
			const float run = ms > (int) landMs ? (ms - landMs) / 1000.0F * RUN_SPEED : 0.0F;
			float at[3];
			PiecePosition( piece, ms, at );
			const float dx = start.position[0] + dirX * run - at[0], dy = start.position[1] + dirY * run - at[1], dz = start.position[2] + 2.0F - at[2];
			if ( dx * dx + dy * dy < CLEARANCE * CLEARANCE && fabsf( dz ) < TALL ) return false;
		}
	}
	return true;
}

static void StepRoute( EIHarry* harry, DWORD now )
{
	static const int   TRIES     = 10;
	static const DWORD LAND_MS   = 450, GIVE_UP_MS = 5000, LONGEST_WAIT_MS = 12000;
	static const float SENT_BACK = 60.0F;   // This far from both pieces : a hazard or a fall took him back to a flag.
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
	if ( done == 0 ) {   // Onto the piece, back from the edge he'll jump from; each try at another moment.
		if ( elapsed < 200u + tries * 370u ) return;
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
		if ( !WayIsClear( *level, start, dirX, dirY, length, LAND_MS ) ) {
			if ( elapsed < LONGEST_WAIT_MS ) return;
			mp_log( "[AT] ROUTE %d to %d : the hazards never leave the way clear.\n", from + 1, to + 1 );
		}
		PutHarry( harry, start );
		g_phaseStart = now;
		highest = a.m_max.z;
		done = 1;
		return;
	}
	if ( done == 1 && elapsed > LAND_MS ) {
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
	if ( done >= 1 ) {   // His way, for a jump that fails.
		static DWORD lastTrace = 0;
		if ( now - lastTrace >= 100 ) {
			float hazard[3] = { 0, };
			for ( const LevelPiece& piece : level->pieces )
				if ( piece.deadly && fabsf( piece.position[0] - at.x ) < 40.0F && fabsf( piece.position[1] - at.y ) < 40.0F ) PiecePosition( piece, 0, hazard );
			lastTrace = now;
			mp_log( "[AT] WAY %u : step %d, at (%.1f, %.1f, %.1f), ground %d, hazard (%.1f, %.1f).\n", elapsed, done, at.x, at.y, at.z, harry->m_onGround, hazard[0], hazard[1] );
		}
	}
	const bool there = done >= 2 && harry->m_onGround && OnPiece( at, b, -1.5F ) && at.z > b.m_max.z - 6.0F && !OnPiece( at, a, -1.0F );
	const bool sentBack = elapsed > 200 && !OnPiece( at, a, -SENT_BACK ) && !OnPiece( at, b, -SENT_BACK );
	if ( !there && !sentBack && elapsed < GIVE_UP_MS && at.z > level->fall + 0.5F ) return;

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
	if ( g_levelTest == 19 ) {
		StepLevelBack( harry, now );
		return;
	}
	if ( g_levelTest == 21 ) {
		StepLevelBlocked( harry, now );
		return;
	}
	if ( g_levelTest == 20 ) {
		StepLevelMusic( harry, now );
		return;
	}
	if ( g_levelTest == 18 ) {
		StepLevelSignals( harry, now );
		return;
	}
	if ( g_levelTest == 17 ) {
		StepLevelWay( harry, now );
		return;
	}
	if ( g_levelTest == 16 ) {
		StepLevelClimb( harry, now );
		return;
	}
	if ( g_levelTest == 15 ) {
		StepLevelMoves( harry, now );
		return;
	}
	if ( g_levelTest > 10 ) {
		StepLevelRoom( harry, now );
		return;
	}
	if ( g_levelTest == 10 ) {
		StepLevelFlags( harry, now );
		return;
	}
	if ( g_levelTest >= 8 ) {
		StepLevelDuo( harry, now );
		return;
	}
	if ( g_levelTest == 7 ) {
		StepLevelMenu( harry, now );
		return;
	}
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

	struct View { char name[24]; float eye[3], target[3]; };
	static const View ARENA[] = {
		{ "top",    { 0, -1, 420 },    { 0, 0, 0 } },
		{ "south",  { 0, -170, 120 },  { 0, 40, 10 } },
		{ "north",  { 0, 190, 120 },   { 0, -40, 10 } },
		{ "east",   { 120, 0, 90 },    { -30, 0, 10 } },
		{ "west",   { -120, 0, 90 },   { 30, 0, 10 } },
	};
	// PTLE_MP_VIEWSFILE : other places to look from, a line each (name, eye, target). "give=<signal>"
	// for a name makes that happen first, "soon..." is taken a moment after the one before (what runs, and which way ?). With "+own" in it
	// it's the level's own camera (a shot of the level's). "put..." puts Harry there (then his turn, and two more numbers).
	static std::vector<View> VIEWS;
	if ( VIEWS.empty() ) {
		char path[MAX_PATH];
		FILE* f = 0;
		if ( GetEnvironmentVariableA( "PTLE_MP_VIEWSFILE", path, sizeof(path) ) && fopen_s( &f, path, "r" ) == 0 && f ) {
			View v;
			while ( fscanf_s( f, "%23s %f %f %f %f %f %f", v.name, (unsigned) sizeof(v.name), &v.eye[0], &v.eye[1], &v.eye[2], &v.target[0], &v.target[1], &v.target[2] ) == 7 ) VIEWS.push_back( v );
			fclose( f );
		}
		if ( VIEWS.empty() ) VIEWS.assign( ARENA, ARENA + _countof(ARENA) );
	}
	const int NUM_VIEWS = (int) VIEWS.size();

	const DWORD elapsed = now - g_phaseStart;
	if ( g_step == 0 ) {
		LogObjects();
		mp_log( "[AT] Harry at (%.1f, %.1f, %.1f), on the ground : %d.\n", harry->m_position.x, harry->m_position.y, harry->m_position.z, harry->m_onGround );
		RequestSnapshot( "level_0_harry" );
	}
	else if ( g_step <= NUM_VIEWS ) {
		static int looking = 0;
		const View& v = VIEWS[g_step - 1];
		if ( elapsed < (strncmp( v.name, "soon", 4 ) == 0 ? 100U : 700U) ) return;
		if ( looking != g_step ) {   // First the camera, then its picture.
			looking = g_step;
			const CustomLevel* level = PlayingLevel();
			for ( size_t i = 0; level && strncmp( v.name, "give=", 5 ) == 0 && i < level->signals.size(); i++ )
				if ( level->signals[i].name == std::string( v.name + 5 ).substr( 0, strcspn( v.name + 5, "+" ) ) ) GiveSignal( (int) i );
			Look( v.eye[0], v.eye[1], v.eye[2], v.target[0], v.target[1], v.target[2] );
			if ( strstr( v.name, "+own" ) ) g_cameraOn = false;
			if ( strncmp( v.name, "put", 3 ) == 0 ) {
				const LevelFlag there = { { v.eye[0], v.eye[1], v.eye[2] }, v.target[0] };
				PutHarry( harry, there );
				g_cameraOn = false;
			}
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
