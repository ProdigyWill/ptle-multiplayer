#include "Collision.h"

#include "Disguises.h"
#include "Hits.h"
#include "Network.h"
#include "Puppets.h"

#include "gizmod/Gizmod.h"
#include "injector/injector.hpp"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EIHarry.h"
#include "ptle/EIStaticModel.h"
#include "utils/func.h"

#include <math.h>
#include <stddef.h>


GET_METHOD( 0x613B80, void, SetInstanceBounds, EInstance*, const AABB* );

// The world checks the puppet's bounds before asking it about an intersection.
// Place the copy in the tick too : an off-screen prop still needs to take hits.
void PhPlaceHitbox( int id, EIEvilHarryP* puppet, const PlayerSnapshot* body )
{
	const PlayerInfo& info = g_players[id];
	const Disguise* d = GetDisguise( info.level, info.disguise );
	if ( !d ) return;

	EIStaticModel* model = PlaceDisguise( id, *d, puppet->m_transformMatrix, body, info.placement );
	// Update the world's spatial index as well as the six coordinates.
	if ( model ) SetInstanceBounds( puppet, &model->m_bounds );
}


// The game's result (0x64BE70 and 0x64C320). A sweep reports both the sphere's
// center at impact and the point on its surface that touched the object.
struct Intersection
{
	float      fraction;
	Vector3f   center;
	Vector3f   contact;
	Vector3f   normal;
	EInstance* instance;
	void*      material;
	int        index;
	bool       flag;
};
static_assert( offsetof(Intersection, instance) == 0x28, "PC collision result" );

// Plants and objects without collision geometry use the drawn model's box.
// Clip the segment against each pair of faces, expanded by the sweep radius.
static bool HitBounds( const AABB& bounds, const Vector3f& start, const Vector3f& end, float radius, bool fromInside, Intersection& hit )
{
	float enter = 0.0F, leave = 1.0F;
	int face = -1;
	float sign = 0.0F;
	for ( int i = 0; i < 3; i++ ) {
		const float low  = bounds.m_min.data[i] - radius;
		const float high = bounds.m_max.data[i] + radius;
		const float from = start.data[i];
		const float step = end.data[i] - from;
		if ( fabsf( step ) < 1e-6F ) {
			if ( from < low || from > high ) return false;
			continue;
		}

		const float first = ((step > 0 ? low : high) - from) / step;
		const float last  = ((step > 0 ? high : low) - from) / step;
		if ( first >= enter ) {
			enter = first;
			face  = i;
			sign  = step > 0 ? -1.0F : 1.0F;
		}
		leave = fminf( leave, last );
		if ( enter > leave ) return false;
	}
	// A hunter can start a swing inside foliage, or right against a solid prop. Use
	// its nearest face for the normal at time zero.
	if ( face < 0 ) {
		if ( !fromInside ) return false;
		float nearest = 1e30F;
		for ( int i = 0; i < 3; i++ ) {
			const float low  = start.data[i] - bounds.m_min.data[i];
			const float high = bounds.m_max.data[i] - start.data[i];
			if ( fminf( low, high ) < nearest ) {
				nearest = fminf( low, high );
				face    = i;
				sign    = low < high ? -1.0F : 1.0F;
			}
		}
		if ( face < 0 ) return false;
	}

	hit.fraction = enter;
	for ( int i = 0; i < 3; i++ ) {
		hit.center.data[i] = start.data[i] + enter * (end.data[i] - start.data[i]);
		hit.normal.data[i] = i == face ? sign : 0.0F;
	}
	hit.contact = hit.center;
	hit.contact.data[face] -= radius * sign;
	hit.material = 0;
	hit.index    = -1;
	hit.flag     = false;
	return true;
}


// --------------------------------------------------------------------------------
// Evil Harry P's collision queries.
// --------------------------------------------------------------------------------

static void* g_segment;
static void* g_sweep;

// A segment (filter, start, end, hit) or sweep (filter, start, end, radius, hit)
// query, thiscall on self. As in CallOnHit, another mod may have hooked it with an
// older wrapper that uses EDI. Keep the caller's registers when handing it over.
static __declspec(naked) bool __stdcall CallQuery( void* function, void* self, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit, bool sweep )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		mov  ecx, [ebp + 12]
		push dword ptr [ebp + 32]
		cmp  byte ptr [ebp + 36], 0
		je   segmentQuery
		push dword ptr [ebp + 28]
	segmentQuery:
		push dword ptr [ebp + 24]
		push dword ptr [ebp + 20]
		push dword ptr [ebp + 16]
		call dword ptr [ebp + 8]
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  32
	}
}

static bool CallOriginal( EIEvilHarryP* self, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit, bool sweep )
{
	return CallQuery( sweep ? g_sweep : g_segment, self, filter, start, end, radius, hit, sweep );
}

GET_METHOD( 0x620240, bool, ModelSegment, EIStaticModel*, uint32_t*, Vector3f*, Vector3f*, Intersection* );
GET_METHOD( 0x620330, bool, ModelSweep, EIStaticModel*, uint32_t*, Vector3f*, Vector3f*, float, Intersection* );

static EIStaticModel* HitModel( EIEvilHarryP* self, bool& passable )
{
	if ( !self->m_enableCollision || g_levelLeaving ) return 0;
	Peer* peer = FindPeerFromBeast( self );
	if ( !peer || !PhPuppetSolid(peer->id) ) return 0;
	const PlayerInfo& info = g_players[peer->id];
	const Disguise* d = GetDisguise( info.level, info.disguise );
	return d ? PlacedDisguise( peer->id, *d, passable ) : 0;
}

static bool Intersect( EIEvilHarryP* self, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit, bool sweep )
{
	// A puppet that isn't solid any more keeps the game's collision until its next tick
	// (DrivePuppet), and one the game stopped ticking keeps it for good.
	const Peer* peer = FindPeerFromBeast( self );
	if ( peer && !g_puppetSolid && !PhPuppetSolid(peer->id) ) return false;

	bool passable = false;
	EIStaticModel* model = HitModel( self, passable );
	if ( !model ) return CallOriginal( self, filter, start, end, radius, hit, sweep );

	// Harry's attacks use a separate filter, even during a moving strike.
	EIHarry* harry = Gizmod::getHarry();
	const bool movement = harry && filter == &harry->m_collisionFilter;
	if ( passable && movement ) return false;

	const uint32_t COLLISION_RESOURCE = 0x15C;
	bool found;
	if ( passable || !*(void**) ((uint8_t*) model + COLLISION_RESOURCE) )
		found = HitBounds( model->m_bounds, *start, *end, radius, !movement, *hit );   // (Harry himself can move back out.)
	else if ( sweep )
		found = ModelSweep( model, filter, start, end, radius, hit );
	else
		found = ModelSegment( model, filter, start, end, hit );

	// OnHit belongs to the puppet. The copy isn't a level object. But Harry standing
	// on a character is pushed off it (0x4AFF5E), so his own movement gets the copy,
	// which is never freed.
	if ( found ) hit->instance = movement ? (EInstance*) model : self;
	return found;
}

static bool __stdcall PropSegment( EIEvilHarryP* self, uint32_t* filter, Vector3f* start, Vector3f* end, Intersection* hit )
{
	return Intersect( self, filter, start, end, 0.0F, hit, false );
}
MAKE_THISCALL_WRAPPER( PropSegmentHook, PropSegment );

static bool __stdcall PropSweep( EIEvilHarryP* self, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit )
{
	return Intersect( self, filter, start, end, radius, hit, true );
}
MAKE_THISCALL_WRAPPER( PropSweepHook, PropSweep );

// --------------------------------------------------------------------------------
// Ledges.
// --------------------------------------------------------------------------------

// Harry's ledge check (0x4B7D10, from jumping, falling and the double jump) finds a
// top and a wall with his movement filter, which reaches the props. Its later queries
// use a filter of its own (Harry +0x1940) whose mask leaves characters out, so the
// level never asks a prop's puppet and he can't grab a prop's edge. Those queries also
// ask the disguised props here, as Harry's movement does : he walks through plants
// and holds on to the copy, which can be held (a character can't : vtable +0xE0).
static void* const WORLD_SEGMENT = (void*) 0x6291A0;
static void* const WORLD_SWEEP   = (void*) 0x6298C0;
static const uint32_t LEDGE_SEGMENTS[] = { 0x4B85DF, 0x4B8C06, 0x4B8C98 };   // A wall to hold, then nothing in the way.
static const uint32_t LEDGE_SWEEPS[]   = { 0x4B8A7C, 0x4B8BA8 };             // Room for Harry.

// The nearer of the level's answer and the props'.
static bool LedgeQuery( ERLevel* world, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit, bool sweep )
{
	bool found = CallQuery( sweep ? WORLD_SWEEP : WORLD_SEGMENT, world, filter, start, end, radius, hit, sweep );
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry ) return found;

	for ( int id = 0; id < MAX_PEERS; id++ ) {
		EIEvilHarryP* puppet = g_peers[id].puppet.beast;
		bool passable = false;
		if ( !puppet || PeerInLimbo( &g_peers[id] ) || !HitModel( puppet, passable ) ) continue;   // (In limbo : the last level's, maybe freed.)

		Intersection prop = {};
		prop.fraction = 1.0F;
		prop.index    = -1;
		if ( !Intersect( puppet, &harry->m_collisionFilter, start, end, radius, &prop, sweep ) ) continue;
		if ( !found || prop.fraction < hit->fraction ) {
			*hit  = prop;
			found = true;
		}
	}
	return found;
}

static bool __stdcall LedgeSegment( ERLevel* world, uint32_t* filter, Vector3f* start, Vector3f* end, Intersection* hit )
{
	return LedgeQuery( world, filter, start, end, 0.0F, hit, false );
}
MAKE_THISCALL_WRAPPER( LedgeSegmentHook, LedgeSegment );

static bool __stdcall LedgeSweep( ERLevel* world, uint32_t* filter, Vector3f* start, Vector3f* end, float radius, Intersection* hit )
{
	return LedgeQuery( world, filter, start, end, radius, hit, true );
}
MAKE_THISCALL_WRAPPER( LedgeSweepHook, LedgeSweep );

// Only a call to the expected function is replaced.
static bool HookCall( uint32_t at, void* expected, void* hook )
{
	const uint8_t* code = (const uint8_t*) at;
	if ( code[0] != 0xE8 || at + 5 + *(const int32_t*) (code + 1) != (uint32_t) expected ) return false;
	injector::MakeCALL( at, hook );
	return true;
}

static void InstallLedgeHooks()
{
	int missing = 0;
	for ( uint32_t at : LEDGE_SEGMENTS ) if ( !HookCall( at, WORLD_SEGMENT, &LedgeSegmentHook ) ) missing++;
	for ( uint32_t at : LEDGE_SWEEPS )   if ( !HookCall( at, WORLD_SWEEP, &LedgeSweepHook ) ) missing++;
	if ( missing ) mp_log( "[PH] %d of Harry's ledge queries aren't where we expect : hunters may not grab props' edges.\n", missing );
}


void InstallPropCollisionHooks()
{
	const uint32_t segment = EIEvilHarryP::VTABLE + 0x44;
	const uint32_t sweep   = EIEvilHarryP::VTABLE + 0x48;
	g_segment = injector::ReadMemory<void*>( segment );
	g_sweep   = injector::ReadMemory<void*>( sweep );
	injector::WriteMemory<void*>( segment, &PropSegmentHook );
	injector::WriteMemory<void*>( sweep, &PropSweepHook );
	InstallLedgeHooks();
}
