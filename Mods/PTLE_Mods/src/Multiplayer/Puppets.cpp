#include "Puppets.h"

#include "PuppetAnims.h"
#include "PuppetItems.h"
#include "PuppetFixes.h"
#include "Multiplayer.h"
#include "Network.h"
#include "Render.h"
#include "Characters.h"
#include "Outfits.h"
#include "AnimViewer.h"
#include "tests.h"

#include "net/snapshot.h"

#include "gizmod/Gizmod.h"
#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/ERLevel.h"
#include "ptle/math/Vector3f.h"
#include "utils/func.h"

#include <Windows.h>

#include <string.h>
#include <math.h>


GET_METHOD( 0x626670, void, AddToWorld, ERLevel*, EInstance* );
GET_METHOD( 0x6268D0, void, ERLevel_SetupEntity, ERLevel*, EInstance*, EInstance* );
GET_METHOD( 0x412850, void, EIBeast_LoadBeastAsset, EIBeast* );
GET_FUNC(   0x6F8EC0, uint32_t, HashPath, const char* );
GET_METHOD( 0x414F80, void, EIBeast_Tick, EIBeast* );
GET_METHOD( 0x41C6A0, void, EIBeast_Render, EIBeast*, void*, void* );


// --------------------------------------------------------------------------------
// Spawning : an Evil Harry made for a player, and the ones we made in this world.
// --------------------------------------------------------------------------------

static char g_puppetName[] = "evil harry";
static char* const GAME_EMPTY_STRING = (char*) 0x9410B0;   // The game strings' "" (0x6F047A).


int g_puppetsSpawned = 0;          // For the autotest.

static void RememberSpawned( EIEvilHarryP* beast, ERLevel* world, int owner );

// One of the puppet's methods (no arguments, by its vtable slot), called so that the
// registers a caller expects kept (EBX, ESI, EDI, EBP) really are. Note : DeserializePart2()
// and Init() run other mods' hooks (PlayAsAnyone's character init, when a character is set
// in its config file), and one made with an older MAKE_THISCALL_WRAPPER changes EDI (see
// CallHarryTick in main.cpp). The optimized spawn below then read a return address from
// EDI and crashed as the puppet appeared.
static const uint32_t VTABLE_SLOT_DESERIALIZE2 = 0x194;   // EIBeast::DeserializePart2().

static __declspec(naked) void __stdcall CallPuppetMethod( EIEvilHarryP* p, uint32_t slot )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		mov  ecx, [esp + 20]
		mov  eax, [ecx]
		add  eax, [esp + 24]
		call dword ptr [eax]
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  8
	}
}


void SpawnPuppet( Peer* peer )
{
	if ( peer->puppet.beast ) {
		mp_log( "[MP] Player %d's puppet already spawned in this level.\n", peer->id );
		return;
	}

	EIEvilHarryP* p = instantiate_object<EIEvilHarryP>();

	EIHarry* harry = Gizmod::getHarry();
	ERLevel* world = harry->m_world;

	p->EIBeast::m_position.x = harry->m_position.x;
	p->EIBeast::m_position.y = harry->m_position.y + 15.0F;
	p->EIBeast::m_position.z = harry->m_position.z;
	p->m_rotation.x = 0.0F;
	p->m_rotation.y = 0.0F;
	p->m_rotation.z = 0.0F;
	p->m_rotation.w = 1.0F;

	p->m_beastTypeCRC = HashPath( "BEvilHarryP" );
	p->m_beastTypeName = g_puppetName;
	EIBeast_LoadBeastAsset( p );
	CallPuppetMethod( p, VTABLE_SLOT_DESERIALIZE2 );

	if ( !p->m_beastType ) {
		mp_log( "[MP] WARNING : Evil Harry asset didn't load in this level, puppet may be invisible.\n" );
	}

	AddToWorld( world, p );
	ERLevel_SetupEntity( world, p, 0 );
	CallPuppetMethod( p, VTABLE_SLOT_INIT );
	p->m_beastTypeName = GAME_EMPTY_STRING;

	peer->puppet.beast = p;
	peer->puppet.shownOutfit = -1;
	peer->puppet.shownCharacter = 0;
	g_puppetsSpawned++;
	peer->puppet.lastLoggedState = peer->puppet.lastRequested = -2;
	RememberSpawned( p, world, peer->id );
	int count = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_peers[i].puppet.beast ) count++;
	mp_log( "[MP] Player %d's puppet spawned (%d puppet(s) in this level).\n", peer->id, count );

	// Its default state (21, "get ready for boss fight") draws it as a black
	// silhouette. Start calm and lit instead.
	peer->puppet.forcedState = FindStateIndex( p, "idle left" );
	mp_log( "[MP] Puppet starts in state %d (idle left).\n", peer->puppet.forcedState );
	InitLocomotion( p, harry, peer );

	if ( count > 1 ) return;
	// Raw dump of the transform-related area, before we touch anything.
	const uint32_t ranges[][2] = { { 0x120, 0x1B0 }, { 0x2F0, 0x350 } };
	for ( int r = 0; r < 2; r++ ) {
		for ( uint32_t o = ranges[r][0]; o < ranges[r][1]; o += 16 ) {
			float* f = (float*) ((uint8_t*) p + o);
			mp_log( "[MP]   +0x%03X : %10.3f %10.3f %10.3f %10.3f\n", o, f[0], f[1], f[2], f[3] );
		}
	}
}

// Called when Harry's world or the level changes.
void ForgetPuppets()
{
	int count = 0;
	const DWORD now = GetTickCount();

	for ( int i = 0; i < MAX_PEERS; i++ ) {
		Peer& p = g_peers[i];
		if ( !p.puppet.beast ) continue;

		p.puppet.limboSince = now;
		p.puppet.limboTicks = 0;
		count++;
	}

	if ( count ) mp_log( "[MP] New level, %d puppet(s) set aside (kept if they're still here).\n", count );
	ResetHistory();
}

// Every puppet spawned in Harry's current world, to catch one nobody drives any more
// (an orphan) : it would stand still, a frozen copy of its player.
struct SpawnedPuppet { EIEvilHarryP* beast; ERLevel* world; int owner; bool reported; };
static const int MAX_SPAWNED = 32;
static SpawnedPuppet g_spawned[MAX_SPAWNED];
static int g_spawnedCount = 0;

static void RememberSpawned( EIEvilHarryP* beast, ERLevel* world, int owner )
{
	int keep = 0;   // Other worlds' are kept too : the old level runs on a moment after a loadzone.
	for ( int i = 0; i < g_spawnedCount; i++ ) if ( g_spawned[i].beast != beast ) g_spawned[keep++] = g_spawned[i];
	g_spawnedCount = keep;
	if ( g_spawnedCount == MAX_SPAWNED ) { memmove( g_spawned, g_spawned + 1, (MAX_SPAWNED - 1) * sizeof(SpawnedPuppet) ); g_spawnedCount--; }
	SpawnedPuppet s = { beast, world, owner, false };
	g_spawned[g_spawnedCount++] = s;
}

bool IsAnyPuppet( EInstance* beast )
{
	if ( beast->GetType() != get_etypeinfo<EIEvilHarryP>() ) return false;
	if ( FindPeerFromBeast((EIEvilHarryP*) beast) ) return true;
	for ( int i = 0; i < g_spawnedCount; i++ ) if ( g_spawned[i].beast == beast ) return true;
	return false;
}


// --------------------------------------------------------------------------------
// Level changes : puppets set aside, kept, replaced or dropped.
// --------------------------------------------------------------------------------

// Between a load's announcement and the new level's arrival the old level still
// runs and is shown a couple of seconds, while the level's CRC is already the new
// one : a puppet of a player there was drawn at their place in the new level, in
// the old one's scenery (a Harry running into the loadzone just left; 2026-11-16,
// Turtle Monument <-> Twin Outposts). Puppets aren't shown in that time.
static void* g_levelLeavingWorld = 0;
static DWORD g_levelLeavingSince = 0;
static const DWORD LEVEL_LEAVING_MAX_MS = 8000;   // Should Harry's world not change (it does).

void NoteLevelLeaving( uint32_t newLevel )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || !g_tickLevel || newLevel == g_tickLevel ) return;   // Coming back to life here, or already there.
	g_levelLeaving = true;
	g_levelLeavingWorld = harry->m_world;
	g_levelLeavingSince = GetTickCount();
	mp_log( "[MP] Leaving the level : puppets hidden until the next one is up.\n" );
}

static void* g_prevWorld = 0;   // Harry's world before this one.

void CheckLevelLeaving( ERLevel* myWorld )          // Each Harry tick.
{
	static ERLevel* world = 0;
	if ( myWorld != world ) { g_prevWorld = world; world = myWorld; }
	if ( !g_levelLeaving || myWorld != g_levelLeavingWorld ) g_tickLevel = Gizmod::getCurrentLevelCRC();
	if ( !g_levelLeaving ) return;
	bool arrived = myWorld != g_levelLeavingWorld;
	if ( !arrived && GetTickCount() - g_levelLeavingSince < LEVEL_LEAVING_MAX_MS ) return;
	g_levelLeaving = false;
	mp_log( "[MP] %s : puppets shown again.\n", arrived ? "In the new level" : "Still no new level after 8 s" );
}

static Peer* ReclaimPuppet( EIEvilHarryP* beast )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		Peer& p = g_peers[i];
		if ( p.puppet.beast != beast || !PeerInLimbo(&p) ) continue;
		p.puppet.limboTicks = -1;
		p.puppet.lastLoggedState = p.puppet.lastRequested = -2;

		mp_log( "[MP] Player %d's puppet is still there : kept.\n", i );
		return &p;
	}
	return 0;
}

// A puppet the game stopped ticking while its player is here : a pitfall caught it
// as they were eaten on their screen (it stops a character it catches; ours stayed
// in the pit, not drawn, and its player was never shown again until a reload). Far
// away or not, a puppet ticks every frame, so two seconds without one means it's
// gone : it's set aside (kept if it ticks again) and its player gets a new one.
static const DWORD PUPPET_STALL_MS = 2000;

void ReplaceStalledPuppets()
{
	const DWORD now = GetTickCount();
	static DWORD lastCall = 0;
	bool paused = now - lastCall > 500;   // Harry didn't tick either (a pause, a load) : nothing stalled.
	lastCall = now;
	if ( g_levelLeaving ) return;

	for ( int i = 0; i < MAX_PEERS; i++ ) {
		Peer& p = g_peers[i];
		if ( p.puppet.beast != p.puppet.watched || paused ) {
			p.puppet.watched = p.puppet.beast;
			p.puppet.lastTick = now;
		}
		if ( !p.puppet.beast || now - p.puppet.lastTick <= PUPPET_STALL_MS ) continue;

		mp_log( "[MP] Player %d's puppet 0x%.8X hasn't ticked for %u ms (a pitfall caught it?) : replaced.\n", i, p.puppet.beast, now - p.puppet.lastTick );
		p.puppet.watched = 0;
		p.puppet.limboSince = now;
		p.puppet.limboTicks = 0;
	}
}

// Scan puppets that have been in limbo for too long.
// In this case, we can assume they've been destroyed by a level switch.
void DropLostPuppets()
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		Peer& p = g_peers[i];
		if ( !PeerInLimbo(&p) ) continue; 

		if ( ++p.puppet.limboTicks <= 30 || GetTickCount() - p.puppet.limboSince <= 1000 ) continue;
		if ( p.puppet.shownCharacter ) DressCharacter( p.puppet.beast, 0 );   // (Only forgotten : it's gone.)
		p.puppet.beast = 0;
		p.puppet.shownCharacter = 0;
		p.puppet.limboTicks = -1;
		mp_log( "[MP] Player %d's puppet went with the old level.\n", i );
	}
}


// --------------------------------------------------------------------------------
// Placing : where the puppet stands and which way it faces.
// --------------------------------------------------------------------------------

GET_METHOD( 0x60FEA0, void, EICharacter_SetPos, EICharacter*, const Vector3f*, bool );
GET_METHOD( 0x60FFA0, void, EICharacter_SetRot, EICharacter*, const Vector3f* );

bool GetPuppetTargetPosition( Vector3f* out, Peer* peer )
{
	const PlayerSnapshot* t = GetPuppetTarget( peer );
	if ( !t ) return false;
	if ( IsParkedPeer(peer) ) { *out = g_parkedPin; return true; }
	if ( IsViewerPeer(peer) ) { *out = g_viewerPin; return true; }
	out->x = t->position.x;
	out->y = t->position.y;
	out->z = t->position.z;
	TestMovePuppetTarget( out );
	return true;
}





// Writes the beast's world transform : facing g_cur->heading, at the target position.
// Rolling as a ball : Harry's display matrix (m_transformMatrix) is raised 1.2
// above his position and spins about his side axis, while his position and
// rigid-body matrix stay upright. Detected by that raise.
static const float BALL_RAISE_MIN = 0.5F;

static inline bool IsBallMode( const PlayerSnapshot* t )
{
	return t && t->transform.data[3][2] - t->position.z > BALL_RAISE_MIN;
}

static void SetBeastWorldMatrix( Peer* peer, EIEvilHarryP* p, const Vector3f& pos, const PlayerSnapshot* t )
{
	Matrix4f& world = p->m_worldMatrix;
	if ( IsBallMode(t) ) {
		// Take Harry's spinning, raised matrix as is (same skeleton, same forward axis).
		world = t->transform;
		world.data[3][0] = pos.x + (t->transform.data[3][0] - t->position.x);
		world.data[3][1] = pos.y + (t->transform.data[3][1] - t->position.y);
		world.data[3][2] = pos.z + (t->transform.data[3][2] - t->position.z);
		return;
	}
	float a = peer->puppet.heading - g_forwardLocalAngle;
	float c = cosf( a ), s = sinf( a );
	world.data[0][0] =  c;   world.data[0][1] = s;     world.data[0][2] = 0.0F;  world.data[0][3] = 0.0F;
	world.data[1][0] = -s;   world.data[1][1] = c;     world.data[1][2] = 0.0F;  world.data[1][3] = 0.0F;
	world.data[2][0] = 0.0F; world.data[2][1] = 0.0F;  world.data[2][2] = 1.0F;  world.data[2][3] = 0.0F;
	world.data[3][0] = pos.x;
	world.data[3][1] = pos.y;
	world.data[3][2] = pos.z;
	world.data[3][3] = 1.0F;
}

// Before the beast's own tick : make it think it already is at the target.
static void PrePositionPuppet( EIEvilHarryP* p, Peer* peer )
{
	Vector3f pos;
	if ( GetPuppetTargetPosition(&pos, peer) ) {
		p->m_position = pos;
		SetBeastWorldMatrix( peer, p, pos, GetPuppetTarget(peer) );
		p->m_previousPosition = pos;
	}
}

// Body collision. The beast's "collision off" routine (0x418840, used when it dies
// or goes limp) clears the byte at +0x4C4 and its "on" routine (0x418910) sets it
// back; with it at 0 Harry walks straight through. (The collision layer masks at
// +0x230/+0x564/+0x574/+0x584 made no difference, cleared or not.)
// The puppet is only a visual, so it is never solid.
bool g_puppetSolid = false;                        // Autotest flips it to compare.

static inline void ApplyPuppetCollision( EIEvilHarryP* p )
{
	p->m_enableCollision = g_puppetSolid;
}



static void DrivePuppet( EIEvilHarryP* p, Peer* peer )
{
	ApplyPuppetCollision( p );

	Vector3f pos;
	if ( !GetPuppetTargetPosition(&pos, peer) ) {
		ApplyPuppetItem( p );
		return;
	}

	const PlayerSnapshot* t = GetPuppetTarget( peer );
	ApplyPuppetItem( p );
	const Vector3f* rot = &t->rotationEuler;

	p->m_position = pos;
	EICharacter_SetPos( p, &pos, true );
	EICharacter_SetRot( p, rot );

	SetBeastWorldMatrix( peer, p, pos, t );

	// Same orientation and position in the header transform.
	const Matrix4f& world = p->m_worldMatrix;
	for ( int r = 0; r < 3; r++ )
		for ( int c = 0; c < 3; c++ )
			p->m_transformMatrix.data[r][c] = world.data[r][c];
	p->m_transformMatrix.data[3][0] = world.data[3][0];
	p->m_transformMatrix.data[3][1] = world.data[3][1];
	p->m_transformMatrix.data[3][2] = world.data[3][2];
	p->m_previousPosition = pos;
}



// --------------------------------------------------------------------------------
// The tick and render hooks.
// --------------------------------------------------------------------------------

// A puppet we spawned in this world that no player has any more. Given back to its
// player if they have none (false : it ticks on as theirs); otherwise sent far below
// the level and not ticked, out of sight (true).
static bool HandleOrphan( EIEvilHarryP* self )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry ) return false;

	for ( int i = 0; i < g_spawnedCount; i++ ) {
		SpawnedPuppet& s = g_spawned[i];
		if ( s.beast != self || s.world != harry->m_world ) continue;

		Peer& owner = g_peers[s.owner];
		if ( !owner.puppet.beast ) {
			owner.puppet.beast = self;
			owner.puppet.lastLoggedState = owner.puppet.lastRequested = -2;
			owner.puppet.shownOutfit = -1;
			mp_log( "[MP] Player %d's old puppet 0x%.8X ticked with nobody driving it : given back to them.\n", s.owner, self );
			return false;
		}
		if ( !s.reported ) {
			s.reported = true;
			mp_log( "[MP] Player %d's old puppet 0x%.8X ticked with nobody driving it, and they have another : hidden.\n", s.owner, self );
		}
		Vector3f away = { self->EIBeast::m_position.x, self->EIBeast::m_position.y, -5000.0F };
		EICharacter_SetPos( self, &away, true );
		return true;
	}
	return false;
}

static void __stdcall _EIEvilHarryP_Tick_Hook( EIEvilHarryP* self )
{
	if ( TestStallsPuppet(self) ) return;

	HookThrownFromWater( self );
	Peer* peer = FindPeerFromBeast( self );
	if ( !peer ) peer = ReclaimPuppet( self );
	if ( !peer && HandleOrphan( self ) ) return;
	if ( !peer ) peer = FindPeerFromBeast( self );   // Given back to its player.
	if ( !peer ) {   // The game's own Evil Harry.
		EIBeast_Tick( self );
		return;
	}
	peer->puppet.lastTick = GetTickCount();
	peer->puppet.ticks++;

	if ( TestSkipsPuppetAI() ) {
		DrivePuppet( self, peer );
		return;
	}

	// When Harry dies and comes back the game removes the level's loose models, the
	// puppet's pickaxes among them, and Evil Harry's tick crashes without them
	// (0x47B04F). Init() makes new ones (it only makes those that are missing).
	if ( !self->m_pickaxeModel0 || !self->m_pickaxeModel1 ) {
		mp_log( "[MP] Player %d's puppet lost its pickaxe models (Harry died ?) : making new ones.\n", peer->id );
		CallPuppetMethod( self, VTABLE_SLOT_INIT );
		peer->puppet.lastRequested = -2;
		peer->puppet.shownOutfit = -1;   // Init gave it our Harry's outfit.
		if ( !self->m_pickaxeModel0 || !self->m_pickaxeModel1 ) return;   // Still none : its tick would crash.
	}
	ApplyPuppetOutfit( self, peer );

	UpdateLocomotion( self, peer );
	if ( ForcedClip(peer) && g_haveCamera ) {   // Animation survey, viewer : face the camera.
		const Matrix4f& cam = g_cameraWorld;
		peer->puppet.heading = atan2f( cam.data[3][1] - self->EIBeast::m_position.y, cam.data[3][0] - self->EIBeast::m_position.x );
	}

	if ( peer->puppet.forcedState >= 0 && self->m_stateIndexCurrent != peer->puppet.forcedState ) {
		if ( peer->puppet.lastRequested != peer->puppet.forcedState ) {
			mp_log( "[MP] Requesting state %d (current %d)...\n", peer->puppet.forcedState, self->m_stateIndexCurrent );
			peer->puppet.lastRequested = peer->puppet.forcedState;
		}
		self->m_forceNextState = true;
		self->m_nextState = peer->puppet.forcedState;
	}

	PrePositionPuppet( self, peer );

	EIBeast_Tick( self );

	if ( g_autoLocomotion ) ApplyLocomotionAnim( self, peer );

	if ( self->m_stateIndexCurrent != peer->puppet.lastLoggedState ) {
		mp_log( "[MP] Player %d's puppet is now in state %d.\n", peer->id, self->m_stateIndexCurrent );
		peer->puppet.lastLoggedState = self->m_stateIndexCurrent;
	}

	DrivePuppet( self, peer );           // Then override where it is.
}
MAKE_THISCALL_WRAPPER( EIEvilHarryP_Tick_Hook, _EIEvilHarryP_Tick_Hook );

void InstallPuppetTickHook()
{
	const uint32_t evilSlot = EIEvilHarryP::VTABLE + VTABLE_SLOT_TICK;
	injector::WriteMemory( evilSlot, &EIEvilHarryP_Tick_Hook );
}



static void __stdcall _EIEvilHarryP_Render_Hook( EIEvilHarryP* self, void* context, void* arg )
{
	Peer* peer = FindPeerFromBeast( self );
	if ( !peer ) {
		// One of our puppets nobody drives now (set aside, or left over) : the game
		// drew it as its own Evil Harry, a frozen copy of its player. Not drawn.
		// (Only this world's and the last one's : the game's own Evil Harry may reuse
		// an old puppet's address in a level long gone.)
		int spawned = -1;
		EIHarry* harry = Gizmod::getHarry();
		for ( int i = 0; i < g_spawnedCount; i++ )
			if ( g_spawned[i].beast == self && (g_spawned[i].world == harry->m_world || g_spawned[i].world == g_prevWorld) )
				spawned = i;

		if ( spawned >= 0 ) {
			return;
		}

		EIBeast_Render( self, context, arg );
		return;
	}

	if ( IsParkedPeer(peer) ) return;   // The emote preview's, between previews.

	const PlayerSnapshot* t = GetPuppetTarget( peer );
	// Online with nobody to show here (they left, or are in another level) : not drawn.
	if ( g_networked && !t ) return;
	if ( g_levelLeaving ) return;   // The old level, still shown (NoteLevelLeaving).
	bool viewer = IsViewerPeer( peer );   // No pose copy, name tag or items : just the clip.
	if ( t && !ForcedClip(peer) ) ApplyPuppetPose( self, t, peer->puppet.shownCharacter );

	if ( peer->puppet.shownCharacter ) BeginCharacterRender( self );
	EIBeast_Render( self, context, arg );
	if ( peer->puppet.shownCharacter ) EndCharacterRender( self );

	if ( t && !viewer ) NoteNameTag( peer, self );
	if ( t && !viewer && t->drawnSlot >= 0 ) DrawPuppetItem( peer, t->drawnSlot, context, arg );
}
MAKE_THISCALL_WRAPPER( EIEvilHarryP_Render_Hook, _EIEvilHarryP_Render_Hook );


void InstallPuppetRenderHook()
{
	const uint32_t render = EIEvilHarryP::VTABLE + VTABLE_SLOT_RENDER;
	injector::WriteMemory( render, &EIEvilHarryP_Render_Hook );
}
