// Prop hunt's hits, two games (PTLE_MP_HITTEST=1 : the prop, 2 : the hunter), both in
// Abandoned Cavern on the same spot. The prop disguises, locks itself in place, then turns
// and moves its crate a little (the hunter's game has it the same); the
// hunter climbs it by its edge, then attacks it : the prop dies, comes back a hunter,
// and the room hears it. Both wear a custom skin : a disguise hides it, and it's back once
// the prop is found.

#include "tests/autotest.h"

#include "Characters.h"

#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/Placement.h"
#include "gamemodes/PropHunt/Hits.h"
#include "gamemodes/PropHunt/Collision.h"
#include "ptle/EIStaticModel.h"
#include "gizmod/Gizmod.h"
#include "ptle/ERLevel.h"

#ifdef PTLE_MP_EMBEDTESTS


static void*    g_testCamera = 0;   // The last camera that asked whether a puppet is seen...
static uint32_t g_testCameraFlags = 0;   // ...and its flags.

void TestSawCamera( void* camera, uint32_t flags )
{
	g_testCamera      = camera;
	g_testCameraFlags = flags;
}

// Abandoned Cavern has no plants. Use the same crate at two scales and with
// the plant movement setting, so the only difference is what we're testing.
static int CheckHitboxes( EIHarry* harry, int id )
{
	const Peer& peer = g_peers[id];
	EIEvilHarryP* p = peer.puppet.beast;
	PlayerInfo& info = g_players[id];
	const Disguise* crate = GetDisguise( info.level, info.disguise );
	if ( !crate ) return 1;

	GET_METHOD( *(void**) (EIEvilHarryP::VTABLE + 0x44), bool, Segment, EIEvilHarryP*, uint32_t*, Vector3f*, Vector3f*, void* );
	GET_METHOD( *(void**) (EIEvilHarryP::VTABLE + 0x48), bool, Sweep, EIEvilHarryP*, uint32_t*, Vector3f*, Vector3f*, float, void* );
	GET_METHOD( 0x6298C0, bool, WorldSweep, ERLevel*, uint32_t*, Vector3f*, Vector3f*, float, void* );
	GET_METHOD( 0x613B80, void, SetInstanceBounds, EInstance*, const AABB* );
	uint8_t result[128] = {};
	uint32_t attack[4];
	GET_METHOD( 0x4B98B0, void, AttackFilter, EIHarry*, uint32_t* );
	AttackFilter( harry, attack );
	const PlayerSnapshot* body = GetPuppetTarget( &peer );
	Disguise d = *crate;
	d.scale = 2.0F;
	EIStaticModel* model = PlaceDisguise( id, d, p->m_transformMatrix, body, info.placement );
	if ( !model ) return 1;

	const Vector3f& at = p->m_position;
	Vector3f start = { at.x - 20.0F, at.y, at.z + 8.0F };
	Vector3f end   = { at.x + 20.0F, at.y, start.z };
	int failures = 0;
	auto Check = [&]( const char* what, bool ok ) {
		mp_log( "[AT] Hits : %s : %s\n", what, ok ? "ok" : "WRONG" );
		if ( !ok ) failures++;
	};
	Check( "tall crate above Harry", Sweep( p, attack, &start, &end, 0.2F, result ) && *(void**) (result + 0x28) == p );
	SetInstanceBounds( p, &model->m_bounds );
	Check( "the level finds the tall crate above Harry", WorldSweep( p->m_world, attack, &start, &end, 0.2F, result ) && *(void**) (result + 0x28) == p );
	start.z = end.z = at.z + 3.0F;
	Check( "solid crate blocks movement", Sweep( p, &harry->m_collisionFilter, &start, &end, 0.2F, result ) );
	// Harry lands on the crate itself : on a character he'd be pushed off (0x4AFF5E).
	Vector3f above = { at.x + 1.5F, at.y, at.z + 40.0F };
	Vector3f below = { above.x, above.y, at.z - 5.0F };
	Check( "Harry lands on the crate, not on a character", Sweep( p, &harry->m_collisionFilter, &above, &below, 0.2F, result ) && *(void**) (result + 0x28) == model );
	d.scale = 0.25F;
	PlaceDisguise( id, d, p->m_transformMatrix, body, info.placement );
	Check( "above a small crate misses", !Segment( p, attack, &start, &end, result ) );

	d.scale = 1.0F;
	d.passable = true;
	PlaceDisguise( id, d, p->m_transformMatrix, body, info.placement );
	Check( "through foliage", !Sweep( p, &harry->m_collisionFilter, &start, &end, 0.2F, result ) );
	Check( "foliage takes a hit", Sweep( p, attack, &start, &end, 0.2F, result ) && *(void**) (result + 0x28) == p );
	Check( "foliage takes a segment hit", Segment( p, attack, &start, &end, result ) );
	Vector3f inside = { at.x, at.y, start.z };
	Check( "a swing starts inside foliage", Sweep( p, attack, &inside, &end, 0.2F, result ) );
	// A solid one without collision data of its own (the crate's put aside) : its box.
	d.passable = false;
	EIStaticModel* boxed = PlaceDisguise( id, d, p->m_transformMatrix, body, info.placement );
	void*& ownCollision = *(void**) ((uint8_t*) boxed + 0x15C);
	void* const crateCollision = ownCollision;
	ownCollision = 0;
	Check( "a swing starts inside a solid prop's box", Sweep( p, attack, &inside, &end, 0.2F, result ) && *(void**) (result + 0x28) == p );
	Check( "Harry can move back out of it", !Sweep( p, &harry->m_collisionFilter, &inside, &end, 0.2F, result ) );
	Check( "but not into it", Sweep( p, &harry->m_collisionFilter, &start, &end, 0.2F, result ) );
	ownCollision = crateCollision;
	const int saved = info.disguise;
	info.disguise = NO_DISGUISE;
	Check( "back to Harry", Sweep( p, &harry->m_collisionFilter, &start, &end, 0.2F, result ) );
	info.disguise = saved;
	// Its player in another level (no target) : nothing left to run into or hit, though
	// the puppet still has its collision on.
	Peer& theirs = g_peers[id];
	const PlayerSnapshot* target = theirs.target;
	theirs.target = 0;
	Check( "gone to another level : not solid", p->m_enableCollision && !PhPuppetSolid(id) );
	Check( "nothing blocks Harry there", !Sweep( p, &harry->m_collisionFilter, &start, &end, 0.2F, result ) );
	Check( "nothing takes a hit there", !Sweep( p, attack, &start, &end, 0.2F, result ) && !Segment( p, attack, &start, &end, result ) );
	theirs.target = target;
	// Seen by its own box : with Evil Harry's sphere (+0x11C) moved far below the level,
	// the crate in front of us is still drawn.
	GET_METHOD( *(void**) (EIEvilHarryP::VTABLE + 0x30), uint32_t, Visible, EIEvilHarryP*, void*, uint32_t );
	float* sphere = (float*) ((uint8_t*) p + 0x11C);
	const float sphereZ = sphere[2];
	sphere[2] -= 10000.0F;
	const uint32_t seen = g_testCamera ? Visible( p, g_testCamera, g_testCameraFlags ) : 0;
	sphere[2] = sphereZ;
	Check( "the crate is seen while Harry's sphere isn't", seen != 0 );
	PhPlaceHitbox( id, p, body );
	Check( "the world tests the placed crate's bounds", p->m_bounds.m_max.z == model->m_bounds.m_max.z );
	return failures;
}

// --------------------------------------------------------------------------------
// Ledges : the hunter jumps where he stands, in front of the prop's crate at 1.5 times
// its size (too tall to land on, its edge in reach). He should grab its edge, then climb
// up (the game does that by itself).
// --------------------------------------------------------------------------------

extern float g_testDisguiseScale;
GET_METHOD( 0x4B55F0, void, HarryTeleport, EIHarry*, Matrix4f*, bool, float );

static const short STATE_HANGING = 21, STATE_CLIMBING = 13;

// How far from its centre towards Harry the level finds the crate's top (the model
// is smaller than its box), or -1.
static float TopEdge( EIHarry* harry, const AABB& box )
{
	GET_METHOD( 0x6291A0, bool, WorldSegment, ERLevel*, uint32_t*, Vector3f*, Vector3f*, void* );
	const float cx = (box.m_min.x + box.m_max.x) * 0.5F, cy = (box.m_min.y + box.m_max.y) * 0.5F;
	float dx = harry->m_position.x - cx, dy = harry->m_position.y - cy;
	const float len = sqrtf( dx * dx + dy * dy );
	if ( len < 0.01F ) return -1.0F;
	dx /= len; dy /= len;

	float edge = -1.0F;
	for ( float r = 0.0F; r < len; r += 0.25F ) {
		Vector3f above = { cx + dx * r, cy + dy * r, box.m_max.z + 3.0F };
		Vector3f below = { above.x, above.y, box.m_max.z - 3.0F };
		uint8_t result[128] = {};
		if ( !WorldSegment( harry->m_world, &harry->m_collisionFilter, &above, &below, result ) ) break;
		edge = r;
	}
	mp_log( "[AT] Hits : the crate is %.1f high (top %.2f), Harry %.2f from its edge.\n", box.m_max.z - box.m_min.z, box.m_max.z, len - edge );
	return edge;
}

// Steps 20 .. 28, then back where Harry was. true when done.
static bool StepLedges( EIHarry* harry, int other, DWORD now, int& step, DWORD& phaseStart, int& failures )
{
	// Where Harry was, as his moves see it (+0x840 : the teleport sets this one; his
	// drawn transform faces the other way).
	static Matrix4f saved;
	static DWORD hungAt = 0;
	const DWORD t = now - phaseStart;
	const short state = *(short*) ((uint8_t*) harry + 0x3DC);
	auto Check = [&]( const char* what, bool ok ) {
		mp_log( "[AT] Hits : %s : %s\n", what, ok ? "ok" : "WRONG" );
		if ( !ok ) failures++;
	};

	if ( step == 20 ) {   // The prop's crate bigger from its next placement.
		saved = *(Matrix4f*) ((uint8_t*) harry + 0x840);
		g_testDisguiseScale = 1.5F;
		step = 21; phaseStart = now;
	}
	else if ( step == 21 && t >= 300 ) {
		const Disguise* crate = GetDisguise( g_players[other].level, g_players[other].disguise );
		bool passable = false;
		EIStaticModel* box = crate ? PlacedDisguise( other, *crate, passable ) : 0;
		if ( !box ) { Check( "the prop's crate is placed", false ); step = 26; phaseStart = now; return false; }
		if ( TopEdge( harry, box->m_bounds ) < 0.0F ) { Check( "the level finds the prop's crate", false ); step = 26; phaseStart = now; return false; }
		step = 22; phaseStart = now;
	}
	else if ( step == 22 ) {   // In front of it, facing it (the prop walked ahead of us).
		SendKey( VK_NUMPAD2, true );   // Jump (the game's default key).
		hungAt = 0;
		step = 23; phaseStart = now;
	}
	else if ( step == 23 ) {
		if ( t >= 150 ) SendKey( VK_NUMPAD2, false );
		static short last = -1;
		if ( state != last ) { last = state; mp_log( "[AT] Hits : state %d at %u ms, at (%.1f %.1f %.1f).\n", state, t, harry->m_position.x, harry->m_position.y, harry->m_position.z ); }
		if ( (state == STATE_HANGING || state == STATE_CLIMBING) && !hungAt ) {
			hungAt = now;
			mp_log( "[AT] Hits : grabbed the edge %u ms after the jump (state %d), z %.2f.\n", t, state, harry->m_position.z );
			RequestSnapshot( "hit_0_ledge" );
		}
		if ( !hungAt && t >= 2500 ) {
			Check( "a hunter grabs the edge of a prop", false );
			step = 26; phaseStart = now;
		}
		else if ( hungAt && now - hungAt >= 2500 ) {   // He climbs up by himself.
			Check( "a hunter grabs the edge of a prop", true );
			const Disguise* crate = GetDisguise( g_players[other].level, g_players[other].disguise );
			bool passable = false;
			EIStaticModel* box = crate ? PlacedDisguise( other, *crate, passable ) : 0;
			mp_log( "[AT] Hits : after climbing : state %d, z %.2f, top %.2f.\n", state, harry->m_position.z, box ? box->m_bounds.m_max.z : 0.0F );
			Check( "and climbs up onto it", box && harry->m_position.z >= box->m_bounds.m_max.z - 1.0F );
			step = 26; phaseStart = now;
		}
	}
	else if ( step == 26 ) {   // The crate its own size, then Harry back to the start.
		g_testDisguiseScale = 0.0F;
		step = 27; phaseStart = now;
	}
	else if ( step == 27 && t >= 300 ) {
		HarryTeleport( harry, &saved, false, 1.0F );
		step = 28; phaseStart = now;
	}
	else if ( step == 28 && t >= 1500 ) {
		const float* m = (const float*) ((uint8_t*) harry + 0x840);
		mp_log( "[AT] Hits : back at (%.1f %.1f %.1f), facing (%.2f %.2f).\n", harry->m_position.x, harry->m_position.y, harry->m_position.z, m[4], m[5] );
		return true;
	}
	return false;
}

void StepHits( EIHarry* harry, DWORD now )
{
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int failures = 0, startHealth = 0;
	static DWORD foundAt = 0, attackAt = 0;
	static bool disguisedChecked = false;
	static int placing = 0;
	struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Hits : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
	// The last step : finished a little after it's reached (the other game may still be checking).
	struct Finish { static void After( DWORD now ) {
		static DWORD at = 0;
		if ( !at ) at = now;
		else if ( now - at >= 3000 ) InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
	} };
	g_puppetOffset.x = 0.0F;   // Puppets where the players are, as in play.
	g_gameMode = MODE_PROP_HUNT;
	const int me = g_transport ? g_transport->PlayerId() : -1;
	int other = -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( i != me && g_players[i].present ) other = i;

	// Both have both files (PTLE_MP_CHARACTERDIR; without it, no skins and none of their checks).
	static const char* SKINS[] = { "Orbit", "Scout" };
	static const int TRIANGLES[] = { 6640, 3880 };
	static bool dressed = false, skins = false;
	if ( !dressed ) {
		dressed = true;
		ChooseCharacter( SKINS[g_hitTest - 1] );
		skins = CharacterId() != 0;
		mp_log( "[AT] Hits : %s.\n", skins ? "wearing a custom skin" : "no custom skins to wear" );
	}
	auto SkinShown = [&]( int slot, int player ) { return TestRemoteTriangles( slot ) == TRIANGLES[player - 1]; };

	if ( g_hitTest == 1 ) {   // The prop.
		// (Once the hunter is playing : their game may have loaded much later.)
		const bool both = other >= 0 && g_players[other].mode == MODE_PROP_HUNT;
		if ( step == 0 && t >= 6000 && (both || t >= 45000) ) {   // A few steps ahead : in front of the hunter, who starts on the same spot.
			InterlockedExchange( &g_holdMs, 350 ); InterlockedExchange( &g_holdKey, 'W' );
			step = 10; phaseStart = now;
		}
		else if ( step == 10 && t >= 2000 ) {
			startHealth = harry->m_healthValue;
			if ( skins ) Local::Check( "our skin is drawn before we disguise", SkinShown(MAX_PEERS, 1) );
			HsSetRole( ROLE_HIDER );
			PhCycleDisguise( 1, "test" );
			PhToggleLock( "test" );
			Local::Check( "a prop, disguised and locked", g_phDisguise == 0 && g_phLocked );
			step = 1; phaseStart = now;
			SendKey( VK_RIGHT, true );
		}
		else if ( step == 1 && placing == 0 && t >= 900 )  { placing = 1; SendKey( VK_RIGHT, false ); SendKey( VK_LSHIFT, true ); SendKey( 'D', true ); }
		else if ( step == 1 && placing == 1 && t >= 1500 ) { placing = 2; SendKey( 'D', false ); SendKey( VK_LSHIFT, false ); }
		else if ( step == 1 && placing == 2 && t >= 1800 ) { placing = 3; SendKey( VK_DOWN, true ); }
		else if ( step == 1 && placing == 3 && t >= 2100 ) { placing = 4; SendKey( VK_DOWN, false ); }
		else if ( step == 1 && t >= 4000 && !disguisedChecked ) {
			disguisedChecked = true;
			const PropPlacement& p = PhMyPlacement();
			mp_log( "[AT] Hits : our crate faces %.3f, moved %.3f %.3f %.3f.\n", WrapAngle( p.yaw ), p.x, p.y, p.z );
			Local::Check( "our crate is turned and moved", p.turned && fabsf( p.x ) + fabsf( p.y ) > 0.2F && p.z < -0.1F );
			if ( skins ) Local::Check( "our disguise hides our skin", TestRemoteTriangles(MAX_PEERS) == 0 );
			if ( other >= 0 ) {   // A hit from another level (a build that still sends one).
				const uint32_t level = g_peers[other].lastLevel;
				g_peers[other].lastLevel = level + 1;
				PhReceiveHit( other, me, 1, me );
				g_peers[other].lastLevel = level;
				Local::Check( "a hit from another level does nothing", g_hsMyRole == ROLE_HIDER && harry->m_healthValue > 0 );
				// Two before the first tick somewhere else would begin the safe time (the hunter's own comes well after it).
				ERLevel* const world = harry->m_world;
				Local::Check( "(we arrived a while ago)", !HsArrivalSafe( harry ) );
				harry->m_world = 0;
				PhReceiveHit( other, me, 2, me );
				harry->m_world = world;
				Local::Check( "nor one as we arrive in another world", g_hsMyRole == ROLE_HIDER && harry->m_healthValue > 0 );
				HsLevelLoaded();
				PhReceiveHit( other, me, 3, me );
				Local::Check( "nor one just after a level has loaded", g_hsMyRole == ROLE_HIDER && harry->m_healthValue > 0 );
			}
			if ( skins ) Local::Check( "we know the hunter's skin", other >= 0 && g_players[other].characterPath );
			RequestSnapshot( "hit_0_prop_view" );
		}
		else if ( step == 1 && g_hsMyRole == ROLE_SEEKER ) {
			foundAt = now;
			mp_log( "[AT] Hits : found %u ms after hiding.\n", t );
			Local::Check( "hit : Harry dies", harry->m_healthValue <= 0 );
			step = 2;
		}
		else if ( step == 1 && t >= 60000 ) { Local::Check( "the hunter's attack finds us", false ); step = 3; }
		else if ( step == 2 && now - foundAt >= 10000 ) {   // (Back in about 4 s.)
			Local::Check( "back as a hunter, no disguise or lock", harry->m_healthValue >= startHealth && g_hsMyRole == ROLE_SEEKER && g_phDisguise == NO_DISGUISE && !g_phLocked );
			if ( skins ) Local::Check( "our skin is back", SkinShown(MAX_PEERS, 1) );
			RequestSnapshot( "hit_3_prop_back" );
			step = 3;
		}
		else if ( step == 3 ) Finish::After( now );
		return;
	}

	// The hunter.
	if ( step == 0 && t >= 8000 ) {
		Local::Check( "a hunter", g_hsMyRole == ROLE_SEEKER );
		step = 1; phaseStart = now;
	}
	else if ( step == 1 ) {   // The prop ready : disguised, its puppet solid here.
		const Peer* p = other >= 0 ? &g_peers[other] : 0;
		const bool ready = p && g_players[other].role == ROLE_HIDER && g_players[other].disguise != NO_DISGUISE && p->puppet.beast;
		// Its crate turned and moved, and still since a second.
		static PropPlacement seen = {};
		static DWORD stillSince = 0;
		if ( other >= 0 ) {
			const PropPlacement& theirs = g_players[other].placement;
			if ( theirs.yaw != seen.yaw || theirs.x != seen.x || theirs.y != seen.y || theirs.z != seen.z || !stillSince ) { seen = theirs; stillSince = now; }
		}
		const bool placed = ready && seen.turned && (seen.x != 0.0F || seen.y != 0.0F) && seen.z != 0.0F && now - stillSince >= 1500;
		if ( placed && t >= 2000 ) {
			bool passable = false;
			const Disguise* crate = GetDisguise( g_players[other].level, g_players[other].disguise );
			const EIStaticModel* model = crate ? PlacedDisguise( other, *crate, passable ) : 0;
			const Matrix4f& body = p->puppet.beast->m_transformMatrix;
			mp_log( "[AT] Hits : the prop's crate faces %.3f, moved %.3f %.3f %.3f.\n", WrapAngle( seen.yaw ), seen.x, seen.y, seen.z );
			Local::Check( "the prop's crate is turned here", fabsf( WrapAngle( seen.yaw - FacingOf( body ) ) ) > 0.1F );
			Local::Check( "and moved here", model && fabsf( model->m_worldTransform.data[3][0] - body.data[3][0] - seen.x ) < 0.02F
				&& fabsf( model->m_worldTransform.data[3][1] - body.data[3][1] - seen.y ) < 0.02F );
			const Vector3f& at = p->puppet.beast->EIBeast::m_position;
			const float dx = at.x - harry->m_position.x, dy = at.y - harry->m_position.y;
			mp_log( "[AT] Hits : the prop's puppet is %.2f away.\n", sqrtf( dx * dx + dy * dy ) );
			Local::Check( "the prop's puppet is solid here", p->puppet.beast->m_enableCollision && PhPuppetSolid( other ) );
			if ( skins ) {
				Local::Check( "we have the prop's skin, and its disguise hides it", g_players[other].characterPath && TestRemoteTriangles(other) == 0 );
				Local::Check( "our own skin is drawn beside it", SkinShown(MAX_PEERS, 2) );
			}
			failures += CheckHitboxes( harry, other );
			PhPlaceHitbox( other, p->puppet.beast, GetPuppetTarget( p ) );
			step = 20; phaseStart = now;
		}
		else if ( t >= 45000 ) { Local::Check( "the prop got ready", false ); step = 4; }
	}
	else if ( step >= 20 && step < 40 ) {
		if ( StepLedges( harry, other, now, step, phaseStart, failures ) ) step = 40;
	}
	else if ( step == 40 ) {
		RequestSnapshot( "hit_1_hunter_view" );
		SendKey( VK_NUMPAD4, true );   // Attack (the game's default key).
		attackAt = now;
		step = 2; phaseStart = now;
	}
	else if ( step == 2 && t >= 300 ) {
		mp_log( "[AT] Hits : Harry's state while attacking : %d.\n", *(short*) ((uint8_t*) harry + 0x3DC) );
		SendKey( VK_NUMPAD4, false );
		step = 3; phaseStart = now;
	}
	else if ( step == 3 && (g_testCaughtBy >= 0 || t >= 15000) ) {
		mp_log( "[AT] Hits : found heard %u ms after the attack.\n", now - attackAt );
		Local::Check( "our attack hit the prop's object", other >= 0 && g_hitOut[other].number != 0 );
		Local::Check( "we hear that we found them", g_testCaughtBy == me && g_testCaughtHider == other );
		Local::Check( "the found one is a hunter now", other >= 0 && g_players[other].role == ROLE_SEEKER );
		RequestSnapshot( "hit_2_found" );
		step = skins ? 50 : 4;
		phaseStart = now;
	}
	else if ( step == 50 && (SkinShown(other, 1) || t >= 9000) ) {   // (They're back in about 4 s.)
		Local::Check( "found : the prop's skin shows again", SkinShown(other, 1) );
		RequestSnapshot( "hit_4_skin_back" );
		step = 4;
	}
	else if ( step == 4 ) Finish::After( now );
}

#endif // PTLE_MP_EMBEDTESTS
