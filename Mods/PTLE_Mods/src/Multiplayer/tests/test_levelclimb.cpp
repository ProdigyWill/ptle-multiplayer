// A robot that plays a custom level (PTLE_MP_LEVELTEST=16) : one section (PTLE_MP_LEVELPART,
// from 1), from its flag to the next one, piece after piece in the file's order, with nothing
// but his own keys and the camera. Double jumps, moving, vanishing and crumbling pieces,
// hazards. A jump he misses MOST_MISSES times is called WRONG, and he's put on its other side.
// (test_level.cpp's route test does single jumps, one by one.)

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"

#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include <math.h>

#include <set>
#include <utility>
#include <vector>

#ifdef PTLE_MP_EMBEDTESTS

// What he can do (measured : test_levelmoves.cpp).
static const float AIR_SPEED     = 23.3F;
static const float START_SECONDS = 0.17F;   // Lost getting up to speed.
static const float JUMP_RISE = 6.3F, SECOND_RISE = 4.0F, GRAB_REACH = 6.9F;

static const float SENT_BACK   = 12.0F;     // Further than this in one tick : put back at a flag.
static const int   MOST_MISSES = 12;
static const DWORD LONGEST_WAIT_MS = 40000, SECTION_MS = 330000;

static const WORD KEY_FORWARD = 'W', KEY_JUMP = VK_NUMPAD2;

struct Seconds { float t, z; };

// How high he is above where he took off, and above where he pressed jump again.
static const Seconds FIRST_JUMP[] = {
	{ 0.0F, 0.0F }, { 0.031F, 1.75F }, { 0.093F, 4.05F }, { 0.14F, 5.05F }, { 0.234F, 5.93F }, { 0.328F, 6.3F }, { 0.421F, 5.95F },
	{ 0.468F, 5.46F }, { 0.515F, 4.49F }, { 0.562F, 2.78F }, { 0.609F, 0.07F }, { 0.687F, -2.94F }, { 0.781F, -8.22F }, { 0.875F, -14.9F }, { 1.015F, -27.4F }, { 1.125F, -39.0F } };
static const Seconds SECOND_JUMP[] = {
	{ 0.0F, 0.0F }, { 0.047F, 1.64F }, { 0.109F, 2.84F }, { 0.156F, 3.57F }, { 0.218F, 3.97F }, { 0.281F, 3.93F }, { 0.328F, 3.49F }, { 0.39F, 2.61F },
	{ 0.437F, 1.43F }, { 0.484F, 0.05F }, { 0.546F, -1.8F }, { 0.593F, -3.8F }, { 0.64F, -6.1F }, { 0.687F, -8.7F }, { 0.734F, -10.6F }, { 0.9F, -22.0F }, { 1.1F, -38.0F } };

// When he's back down at that height, after its top. (Never higher than the top : its time then.)
template<size_t N> static float FallsTo( const Seconds (&curve)[N], float z )
{
	size_t top = 0;
	for ( size_t i = 1; i < N; i++ ) if ( curve[i].z > curve[top].z ) top = i;
	for ( size_t i = top + 1; i < N; i++ )
		if ( curve[i].z <= z ) {
			const Seconds& a = curve[i - 1], & b = curve[i];
			return z >= a.z ? a.t : a.t + (b.t - a.t) * (a.z - z) / (a.z - b.z);
		}
	return curve[N - 1].t;
}

// How far he can jump, to something that much higher : the edges' distance. (Measured on the
// flat : late off the edge, late jumping again, and grabbing the edge at the end.)
static float Reach( float rise )
{
	static const struct { float rise, across; } BEST[] = { { -10.0F, 35.0F }, { 0.0F, 31.0F }, { 4.0F, 29.0F }, { 6.0F, 28.0F }, { 8.0F, 27.0F }, { 10.0F, 25.5F }, { 12.0F, 23.5F }, { 14.0F, 22.0F }, { 16.4F, 14.0F } };
	if ( rise <= BEST[0].rise ) return BEST[0].across;
	for ( int i = 1; i < _countof(BEST); i++ )
		if ( rise <= BEST[i].rise ) return BEST[i - 1].across + (BEST[i].across - BEST[i - 1].across) * (rise - BEST[i - 1].rise) / (BEST[i].rise - BEST[i - 1].rise);
	return 0.0F;
}

struct Spot { float x, y, z; };   // The middle of a piece's top.

static EInstance* Find( int index )
{
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID == PieceID( index ) ) return i;
	}
	return 0;
}

static Spot TopIn( const CustomLevel& level, int index, int ms )
{
	const AABB& b = Find( index )->m_bounds;
	float now[3], then[3];
	PiecePosition( level.pieces[index], 0, now );
	PiecePosition( level.pieces[index], ms, then );
	const Spot top = { (b.m_min.x + b.m_max.x) / 2.0F + then[0] - now[0], (b.m_min.y + b.m_max.y) / 2.0F + then[1] - now[1], b.m_max.z + then[2] - now[2] };
	return top;
}

// From its middle to its edge that way, in so many ms (it may spin). Its shape, not its box.
static float Half( const CustomLevel& level, int index, EIHarry* harry, float dirX, float dirY, int ms )
{
	static const float STEP = 0.25F, FURTHEST = 20.0F;
	const Spot top    = TopIn( level, index, 0 );
	const float spin  = level.pieces[index].spinSeconds;
	const float turn  = spin ? -ms / 1000.0F / spin * 2.0F * MP_PI : 0.0F;
	const float x = dirX * cosf( turn ) - dirY * sinf( turn ), y = dirX * sinf( turn ) + dirY * cosf( turn );
	float edge = 0.0F;
	for ( float out = STEP; out < FURTHEST; out += STEP ) {
		bool solid = false;
		for ( float down = 0.0F; down < 3.5F && !solid; down += 1.6F ) {
			const float at[3] = { top.x + x * out, top.y + y * out, top.z - down };
			solid = PieceUnder( index, harry, at );
		}
		if ( solid ) edge = out;
	}
	if ( edge > 0.0F ) return edge;
	const AABB& b = Find( index )->m_bounds;   // It isn't there now : its box.
	const float hx = (b.m_max.x - b.m_min.x) / 2.0F, hy = (b.m_max.y - b.m_min.y) / 2.0F;
	return hx < hy ? hx : hy;
}

static bool Over( int index, const Vector3f& at, float inside )
{
	const AABB& b = Find( index )->m_bounds;
	return at.x > b.m_min.x + inside && at.x < b.m_max.x - inside && at.y > b.m_min.y + inside && at.y < b.m_max.y - inside;
}

static bool StandsOnPiece( int index, EIHarry* harry )
{
	if ( !harry->m_onGround ) return false;
	if ( PieceUnder( index, harry, &harry->m_position.x ) ) return true;
	// The gold pedestal has a hollow in the middle, which the line misses.
	return PieceIsThere( index ) && Over( index, harry->m_position, 0.0F ) && fabsf( harry->m_position.z - Find( index )->m_bounds.m_max.z ) < 2.0F;
}

// The route's piece under a flag.
static int RoutePieceUnder( const CustomLevel& level, const std::vector<int>& route, const LevelFlag& flag )
{
	const Vector3f at = { flag.position[0], flag.position[1], flag.position[2] };
	for ( size_t i = 0; i < route.size(); i++ )
		if ( Over( route[i], at, 0.0F ) && fabsf( TopIn( level, route[i], 0 ).z - at.z ) < 3.0F ) return (int) i;
	return -1;
}

// Would he meet a hazard on that jump, leaving now ?
static bool Hazard( const CustomLevel& level, const Vector3f& from, const Spot& to, float seconds, float takeoff )
{
	static const float HALF_WIDTH = 1.6F, TALL = 5.5F;
	const float rise = to.z - from.z;
	const float press = rise + 0.5F > JUMP_RISE - 0.4F ? FIRST_JUMP[5].t : FallsTo( FIRST_JUMP, rise + 0.5F );
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !p.deadly ) continue;
		const Vector3f& half = Find( (int) i )->m_bounds.m_max;
		const Vector3f& low  = Find( (int) i )->m_bounds.m_min;
		const float hx = (half.x - low.x) / 2.0F + HALF_WIDTH, hy = (half.y - low.y) / 2.0F + HALF_WIDTH, hz = (half.z - low.z) / 2.0F;
		for ( float t = 0.0F; t < seconds + 0.25F; t += 0.04F ) {
			if ( !PieceThereIn( p, (int) (t * 1000.0F) ) ) continue;
			const Spot top = TopIn( level, (int) i, (int) (t * 1000.0F) );
			const float along = t < seconds ? t / seconds : 1.0F;
			float z = from.z;
			if ( t > takeoff ) {   // His height, from the two curves.
				const float air = t - takeoff;
				const Seconds* curve = air < press ? FIRST_JUMP : SECOND_JUMP;
				const float into = air < press ? air : air - press;
				for ( int k = 1; k < 16; k++ )
					if ( curve[k].t >= into ) { z = from.z + (air < press ? 0.0F : rise + 0.5F < JUMP_RISE ? rise + 0.5F : JUMP_RISE) + curve[k].z; break; }
				if ( z < to.z && t >= seconds * 0.8F ) z = to.z;
			}
			const float x = from.x + (to.x - from.x) * along, y = from.y + (to.y - from.y) * along;
			if ( fabsf( x - top.x ) < hx && fabsf( y - top.y ) < hy && z < top.z + 1.0F && z + TALL > top.z - 2.0F * hz - 1.0F ) return true;
		}
	}
	return false;
}

// Can he go on from the route's piece number k, landing there in so many ms ? Pieces that
// vanish leave him no time to wait, so that's asked before he jumps onto the first of them.
// (Asked and answered : the times already found hopeless, per piece.)
static bool GoesOn( const CustomLevel& level, const std::vector<int>& route, int k, int goal, int landMs, std::set<std::pair<int, int> >& hopeless )
{
	static const int STEP_MS = 60, RUN_MS = 330, CLIMB_MS = 900, LANDING_MS = 70, FURTHEST_MS = 25000;
	const LevelPiece& p = level.pieces[route[k]];
	if ( !PieceThereIn( p, landMs - 90 ) || !PieceThereIn( p, landMs + 60 ) ) return false;
	if ( !p.Vanishes() || k >= goal || landMs > FURTHEST_MS ) return PieceThereIn( p, landMs + 350 );
	const std::pair<int, int> asked( k, landMs / 40 );
	if ( hopeless.count( asked ) ) return false;
	const LevelPiece& next = level.pieces[route[k + 1]];
	const int longest = p.holdsSeconds ? (int) (p.holdsSeconds * 1000.0F) : (int) (p.thereSeconds * 1000.0F);
	for ( int stays = RUN_MS; stays <= longest; stays += STEP_MS ) {
		if ( !PieceThereIn( p, landMs + stays ) ) break;
		float from[3], to[3];
		PiecePosition( p, landMs + stays, from );
		PiecePosition( next, landMs + stays + 900, to );
		const float flat = sqrtf( (to[0] - from[0]) * (to[0] - from[0]) + (to[1] - from[1]) * (to[1] - from[1]) );
		const int air = (int) (flat / AIR_SPEED * 1000.0F) + LANDING_MS - RUN_MS + (to[2] - from[2] > 9.5F ? CLIMB_MS : 0);
		if ( GoesOn( level, route, k + 1, goal, landMs + stays + air, hopeless ) ) return true;
	}
	hopeless.insert( asked );
	return false;
}

// Does something deadly come by there ? Then he stays in the middle.
static bool HazardNear( const CustomLevel& level, const Spot& here )
{
	for ( const LevelPiece& p : level.pieces )
		if ( p.deadly && fabsf( p.position[2] - here.z ) < 12.0F && fabsf( p.position[0] - here.x ) + fabsf( p.position[1] - here.y ) < 5.0F ) return true;
	return false;
}

static void Face( EIHarry* harry, float dirX, float dirY )
{
	LevelFlag behind = { { harry->m_position.x, harry->m_position.y, harry->m_position.z }, atan2f( -dirX, dirY ) * 180.0F / MP_PI };
	PlaceCamera( behind );
}

static void Press( WORD key, bool down )
{
	static bool forward = false, jump = false;
	bool& was = key == KEY_JUMP ? jump : forward;
	if ( was == down ) return;
	was = down;
	SendKey( key, down );
}

enum Doing { STANDING, RUNNING, IN_THE_AIR };

void StepLevelClimb( EIHarry* harry, DWORD now )
{
	static std::vector<int> route, missed;
	static int first = -1, goal = -1, on = -1, wrong = 0, falls = 0, section = 1;
	static Doing doing = STANDING;
	static bool again = false;             // He pressed jump again.
	static bool goingBack = false;         // To the piece he missed from.
	static DWORD since = 0, started = 0, traced = 0, offSince = 0, jumpedAt = 0, stillSince = 0, putAt = 0;
	static float landMs = 0.0F, tookOff = 0.0F, gap = 0.0F, share = 0.0F;   // share : of the furthest he can jump.
	static Vector3f last;

	const CustomLevel* level = PlayingLevel();
	if ( !level || harry->m_healthValue <= 0 ) return;
	const Vector3f at = harry->m_position;

	if ( route.empty() ) {
		char part[16] = "1";
		GetEnvironmentVariableA( "PTLE_MP_LEVELPART", part, sizeof(part) );
		section = atoi( part );
		for ( size_t i = 0; i < level->pieces.size(); i++ )
			if ( !level->pieces[i].deadly && !level->pieces[i].aside ) route.push_back( (int) i );
		missed.assign( route.size(), 0 );
		const int flags = (int) level->checkpoints.size();
		if ( section < 1 || section > flags + 1 ) { InterlockedExchange( &g_autotestDone, 2 ); return; }
		const LevelFlag& from = section == 1 ? level->start : level->checkpoints[section - 2];
		const LevelFlag& to   = section == flags + 1 ? level->finish : level->checkpoints[section - 1];
		first = RoutePieceUnder( *level, route, from );
		goal  = RoutePieceUnder( *level, route, to );
		mp_log( "[AT] CLIMB section %d : from piece %d to piece %d.\n", section, first < 0 ? 0 : route[first] + 1, goal < 0 ? 0 : route[goal] + 1 );
		if ( first < 0 || goal <= first ) { InterlockedExchange( &g_autotestDone, 2 ); return; }
		PutHarry( harry, from );
		on = first;
		started = since = putAt = now;
		last = harry->m_position;
		return;
	}

	const float jumped = sqrtf( (at.x - last.x) * (at.x - last.x) + (at.y - last.y) * (at.y - last.y) );
	// (Not our own putting him back, which takes a tick or two.)
	const bool sentBack = now - putAt > 200 && (jumped > SENT_BACK || fabsf( at.z - last.z ) > SENT_BACK);
	const float rising = at.z - last.z;
	last = at;

	if ( now - started > SECTION_MS ) {
		mp_log( "[AT] CLIMB : out of time on the way to piece %d : WRONG\n", route[on + 1] + 1 );
		RequestSnapshot( "climb_late" );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}
	// Or stuck : on something else, or hanging somewhere.
	if ( doing != IN_THE_AIR || fabsf( rising ) > 0.02F || jumped > 0.05F ) stillSince = now;
	const bool stuck = now - stillSince > 2500 || (doing == IN_THE_AIR && now - since > 9000);
	if ( stuck ) mp_log( "[AT] CLIMB %d to %d : stuck at (%.1f, %.1f, %.1f).\n", route[on] + 1, route[on + 1] + 1, at.x, at.y, at.z );
	if ( (sentBack || stuck) && !goingBack ) {
		stillSince = now;
		falls++;
		const int misses = ++missed[on];
		mp_log( "[AT] CLIMB %d to %d : MISSED (%d), back at (%.1f, %.1f, %.1f).\n", route[on] + 1, route[on + 1] + 1, misses, at.x, at.y, at.z );
		Press( KEY_FORWARD, false );
		Press( KEY_JUMP, false );
		doing = STANDING;
		since = now;
		if ( misses >= MOST_MISSES ) {
			mp_log( "[AT] CLIMB %d to %d : not once in %d tries : WRONG\n", route[on] + 1, route[on + 1] + 1, misses );
			wrong++;
			on++;
			while ( on < goal && level->pieces[route[on]].Vanishes() ) on++;
		}
		// Straight back onto the piece he missed the jump from, or the last one before it that
		// stays : the ones that vanish want him to arrive running.
		while ( on > first && on < goal && level->pieces[route[on]].Vanishes() ) on--;
		goingBack = true;
	}
	if ( goingBack && on < goal ) {
		if ( !PieceThereIn( level->pieces[route[on]], 0 ) || !PieceThereIn( level->pieces[route[on]], 600 ) ) return;
		const Spot top = TopIn( *level, route[on], 0 );
		const LevelFlag there = { { top.x, top.y, top.z + 0.5F }, 0.0F };
		PutHarry( harry, there );
		last  = harry->m_position;
		since = putAt = now;
		goingBack = false;
		return;
	}
	if ( on >= goal ) {
		mp_log( "[AT] CLIMBED section %d in %.1f s, %d falls, %d jumps never made : %s\n", section, (now - started) / 1000.0F, falls, wrong, wrong ? "WRONG" : "ok" );
		RequestSnapshot( "climb_done" );
		Press( KEY_FORWARD, false );
		Press( KEY_JUMP, false );
		InterlockedExchange( &g_autotestDone, wrong ? 2 : 1 );
		return;
	}

	const int a = route[on], b = route[on + 1];
	if ( now - traced >= 100 ) {
		traced = now;
		mp_log( "[AT] CLIMBWAY %d to %d : doing %d%s, at (%.1f, %.1f, %.1f), ground %d, gap %.1f.\n", a + 1, b + 1, doing, again ? "+" : "", at.x, at.y, at.z, harry->m_onGround, gap );
	}

	if ( StandsOnPiece( b, harry ) && now - since > 100 ) {
		mp_log( "[AT] CLIMB %d to %d : there at (%.1f, %.1f, %.1f), try %d.\n", a + 1, b + 1, at.x, at.y, at.z, missed[on] + 1 );
		char name[32];
		sprintf_s( name, "climb_%03d", b + 1 );
		RequestSnapshot( name );
		on++;
		doing  = STANDING;
		since  = now;
		Press( KEY_FORWARD, false );
		Press( KEY_JUMP, false );
		return;
	}

	// Where it'll be when he gets there.
	float seconds = doing == STANDING ? 0.8F : (landMs - (float) (now - since)) / 1000.0F;
	Spot to = TopIn( *level, b, 0 );
	float flat = 0.0F;
	for ( int i = 0; i < 4; i++ ) {
		to   = TopIn( *level, b, (int) (seconds * 1000.0F) );
		flat = sqrtf( (to.x - at.x) * (to.x - at.x) + (to.y - at.y) * (to.y - at.y) );
		seconds = flat / AIR_SPEED + (doing != STANDING ? 0.0F : level->pieces[a].Vanishes() ? 0.06F : START_SECONDS);   // (He's still running on those.)
	}
	const float dirX = (to.x - at.x) / (flat + 0.001F), dirY = (to.y - at.y) / (flat + 0.001F);

	if ( doing == STANDING ) {
		const Spot here = TopIn( *level, a, 0 );
		const int arrives = (int) (seconds * 1000.0F);
		const float guess = Half( *level, a, harry, dirX, dirY, 300 );
		const float half   = Half( *level, a, harry, dirX, dirY, (int) ((guess / AIR_SPEED + START_SECONDS) * 1000.0F) );
		const float edge = half - ((at.x - here.x) * dirX + (at.y - here.y) * dirY);
		// (What he stands on moves too, until he leaves it.)
		const int leaves  = (int) ((edge / AIR_SPEED + START_SECONDS) * 1000.0F);
		const Spot there  = TopIn( *level, a, leaves );
		const float away  = (there.x - here.x) * dirX + (there.y - here.y) * dirY, up = there.z - here.z;
		gap = flat - edge - away - Half( *level, b, harry, -dirX, -dirY, arrives );
		std::set<std::pair<int, int> > hopeless;
		const bool stays  = GoesOn( *level, route, on + 1, goal, arrives, hopeless ) && PieceThereIn( level->pieces[a], (int) (edge / AIR_SPEED * 1000.0F) + 200 );
		// (Something in hand when one of them moves, most when it goes round : there's a better
		// moment coming. Unless that has kept him waiting.)
		const LevelPiece& under = level->pieces[a];
		const LevelPiece& next = level->pieces[b];
		const bool rounds = next.circleSeconds || next.spinSeconds || under.circleSeconds || under.spinSeconds;
		const float reach = Reach( to.z - at.z - up );
		share = gap / (reach + 0.001F);
		const bool ready  = gap < reach - (now - since > 25000 ? 0.5F : rounds ? 5.0F : next.Moves() || under.Moves() ? 1.5F : -0.5F) && stays && !Hazard( *level, at, to, seconds, edge / AIR_SPEED + START_SECONDS );
		const DWORD waits = now - since;
		const bool hurry  = under.Vanishes();
		const bool going  = hurry && (under.holdsSeconds ? waits > (DWORD) (under.holdsSeconds * 1000.0F) - 200 : !PieceThereIn( under, 300 ));
		Face( harry, dirX, dirY );

		// Back a little first, for the run-up.
		const float behind = Half( *level, a, harry, -dirX, -dirY, 0 ) - 1.8F;
		const float back   = -((at.x - here.x) * dirX + (at.y - here.y) * dirY);
		const bool roomy  = !hurry && !under.spinSeconds && behind > 3.0F && !HazardNear( *level, here );
		if ( roomy && waits < 700 && back < behind - 1.5F && back < 5.0F ) {
			Face( harry, -dirX, -dirY );
			Press( KEY_FORWARD, true );
			return;
		}
		Press( KEY_FORWARD, false );
		if ( roomy && waits < 900 ) return;
		if ( !ready && !going && waits < LONGEST_WAIT_MS ) return;
		if ( !ready ) mp_log( "[AT] CLIMB %d to %d : it never looks right (gap %.1f, rise %.1f, there %d).\n", a + 1, b + 1, gap, to.z - at.z, stays );
		doing  = RUNNING;
		again  = false;
		since  = now;
		offSince = 0;
		landMs = seconds * 1000.0F;
		Press( KEY_FORWARD, true );
		return;
	}

	Face( harry, dirX, dirY );
	if ( doing == RUNNING ) {
		// At the edge, or for a long one a little after it : he can still jump then.
		const Spot here = TopIn( *level, a, 0 );
		const float along  = (at.x - here.x) * dirX + (at.y - here.y) * dirY;
		const bool offEdge = !harry->m_onGround || along > Half( *level, a, harry, dirX, dirY, 0 ) - 1.0F;
		if ( offEdge && !offSince ) offSince = now;
		static const float LONG_GAP = 22.0F;
		const DWORD later = gap > LONG_GAP ? 130 : 0;
		if ( (offSince && now - offSince >= later) || now - since > 3000 ) {
			tookOff = at.z;
			jumpedAt = now;
			doing   = IN_THE_AIR;
			Press( KEY_JUMP, true );
		}
		return;
	}

	// In the air : towards it, and jump again as late as will do.
	Press( KEY_FORWARD, flat > 1.2F );
	// (He dips a little just after he takes off : that isn't the top yet.)
	const bool pastTop = rising < 0.0F && now - jumpedAt > 280;
	if ( now - jumpedAt > 250 && !again ) Press( KEY_JUMP, false );
	const bool overIt = Over( b, at, 0.3F );
	const bool high   = to.z - tookOff > JUMP_RISE - 1.3F;
	const float drop  = share > 0.92F ? 3.0F : share > 0.86F ? 2.0F : share > 0.8F ? 0.8F : -0.7F;   // The later, the further.
	if ( !again && pastTop && !overIt && (high && share < 0.8F || at.z <= to.z - (high ? 5.0F : drop)) ) {
		again = true;
		Press( KEY_JUMP, true );
	}
	// Still on the piece he meant to leave (he didn't get away) : once more.
	if ( StandsOnPiece( a, harry ) && now - since > 1500 ) {
		doing = STANDING;
		since = now;
		Press( KEY_FORWARD, false );
		Press( KEY_JUMP, false );
	}
}

#endif // PTLE_MP_EMBEDTESTS
