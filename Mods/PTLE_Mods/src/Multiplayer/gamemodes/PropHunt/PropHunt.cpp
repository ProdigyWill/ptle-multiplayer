#include "PropHunt.h"

#include "Disguises.h"
#include "DisguiseBrowser.h"
#include "Placement.h"

#include "AnimViewer.h"
#include "Input.h"
#include "MenuPages.h"
#include "Multiplayer.h"
#include "Network.h"
#include "Render.h"   // The camera.
#include "tests.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "levels/CustomLevels.h"

#include "gizmod/Gizmod.h"

#include "ptle/EIEvilHarryP.h"
#include "ptle/EIHarry.h"
#include "ptle/EIStaticModel.h"

#include "utils/func.h"
#include "injector/injector.hpp"


int  g_phDisguise = NO_DISGUISE;
bool g_phLocked = false;


bool PlayingPropHunt()
{
	return g_gameMode == MODE_PROP_HUNT;
}

bool PhIsProp()
{
	return PlayingPropHunt() && g_hsMyRole == ROLE_HIDER;
}

static int g_usedController = -1;   // What the last of a prop's controls came from (-1 : none yet).

static void NoteControl( const char* how )
{
	if ( strcmp( how, "controller" ) == 0 ) g_usedController = 1;
	if ( strcmp( how, "keyboard" ) == 0 )   g_usedController = 0;
}

bool PhUsesController()
{
	return g_usedController < 0 ? g_padSeenAny : g_usedController == 1;
}

void PhToggleRole( const char* how )
{
	NoteControl( how );
	HsSetRole( g_hsMyRole == ROLE_HIDER ? ROLE_SEEKER : ROLE_HIDER );
	mp_log( "[PH] Role swapped (%s) : now a %s.\n", how, g_hsMyRole == ROLE_HIDER ? "prop" : "hunter" );
	Toast( g_hsMyRole == ROLE_HIDER ? "You are now a prop" : "You are now a hunter" );
}


// --------------------------------------------------------------------------------
// Disguise and lock.
// --------------------------------------------------------------------------------

static void SetDisguise( int index, const char* why )
{
	if ( index == g_phDisguise ) return;

	g_phDisguise = index;
	const Disguise* d = GetDisguise( Gizmod::getCurrentLevelCRC(), index );
	mp_log( "[PH] Disguise : %s (%s).\n", d ? d->name : "none", why );
	PhReleasePlacement();
	SendInfoSoon();
}

static void SetLocked( bool locked, const char* why )
{
	if ( locked == g_phLocked ) return;

	g_phLocked = locked;
	if ( !locked ) PhReleasePlacement();
	mp_log( "[PH] %s (%s).\n", locked ? "Locked in place" : "Free to move", why );
	SendInfoSoon();
}

void PhCycleDisguise( int step, const char* how )
{
	if ( !PhIsProp() ) return;

	NoteControl( how );
	const int count = NumDisguises( Gizmod::getCurrentLevelCRC() );
	if ( count == 0 ) {
		Toast( "No disguises in this level" );
		return;
	}

	// Harry, then each disguise : count + 1 places in the loop, Harry at the end.
	int at = g_phDisguise == NO_DISGUISE ? count : g_phDisguise;
	at = (at + step + count + 1) % (count + 1);
	SetDisguise( at == count ? NO_DISGUISE : at, how );
}

void PhToggleLock( const char* how )
{
	if ( !PhIsProp() ) return;

	NoteControl( how );
	SetLocked( !g_phLocked, how );
}

const Disguise* PhMyDisguise()
{
	if ( const Disguise* test = TestDisguise() ) return test;
	if ( const Disguise* browsed = BrowsedDisguise() ) return browsed;

	if ( g_phDisguise == NO_DISGUISE ) return 0;
	return GetDisguise( Gizmod::getCurrentLevelCRC(), g_phDisguise );
}

bool PhHoldsHarry()
{
	return g_phLocked && PhIsProp();
}

// A player's disguise, if they're a prop wearing one.
static const Disguise* PlayerDisguise( int id )
{
	const PlayerInfo& info = g_players[id];
	if ( info.mode != MODE_PROP_HUNT || info.role != ROLE_HIDER || info.disguise == NO_DISGUISE ) return 0;
	return GetDisguise( info.level, info.disguise );
}

bool PhDrawPuppetDisguise( int id, const Matrix4f& at, const PlayerSnapshot* body, void* context, void* arg )
{
	const Disguise* d = PlayerDisguise( id );
	if ( !d || !DrawDisguise( id, *d, at, body, g_players[id].placement, context, arg ) ) return false;

	TestDrewDisguise( id );
	return true;
}

void PhUpdate( EIHarry* harry )
{
	// Not in custom levels : they have no disguises, and move him themselves (their flags,
	// hazards, races). The F1 page doesn't offer it there either.
	if ( PlayingPropHunt() && PlayingLevel() ) {
		SetGameMode( MODE_OFF );
		Toast( "Prop hunt is off : not in custom levels" );
	}
	// He dies in the part of his tick that the lock leaves out.
	if ( harry->m_healthValue <= 0 ) SetLocked( false, "dead" );
	PhUpdatePlacement( harry );
	if ( PhIsProp() ) return;

	SetDisguise( NO_DISGUISE, "not a prop" );
	SetLocked( false, "not a prop" );
}

void PhLevelLoaded()
{
	ForgetDisguiseCopies();
	SetDisguise( NO_DISGUISE, "another level" );
	SetLocked( false, "another level" );
}

void PhExit()
{
	HsSetRole( ROLE_SEEKER );   // Back as a hunter, next time.
	SetDisguise( NO_DISGUISE, "prop hunt off" );
	SetLocked( false, "prop hunt off" );
}


// --------------------------------------------------------------------------------
// Harry's render.
// --------------------------------------------------------------------------------

static void* g_harryRender = 0;   // What was in Harry's render slot (the game's, or another mod's hook).

// A slot that takes two arguments (render, visible), called so that the registers a
// caller expects kept (EBX, ESI, EDI, EBP) really are : another mod's hook made with an
// older MAKE_THISCALL_WRAPPER changes EDI (see CallHarryTick in main.cpp).
static __declspec(naked) uint32_t __stdcall CallSlot( void* slot, void* self, void* a, void* b )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 32]   // b
		push dword ptr [esp + 32]   // a
		mov  ecx, [esp + 32]        // self
		call dword ptr [esp + 28]   // slot
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  16
	}
}

static void __stdcall _EIHarry_Render_Hook( EIHarry* self, void* context, void* arg )
{
	const Disguise* d = self == Gizmod::getHarry() ? PhMyDisguise() : 0;
	// A big prop can reach around our camera : then we see Harry, not the inside of a
	// wall. (The others still see the prop.)
	if ( d && PlaceDisguise( MAX_PEERS, *d, self->m_transformMatrix, g_haveLocal ? &g_local : 0, PhMyPlacement() )
	     && g_haveCamera && InsideDisguise( MAX_PEERS, g_cameraWorld.data[3] ) ) d = 0;
	if ( d && DrawDisguise( MAX_PEERS, *d, self->m_transformMatrix, g_haveLocal ? &g_local : 0, PhMyPlacement(), context, arg ) ) {
		TestDrewDisguise( MAX_PEERS );
		return;   // The disguise instead of Harry.
	}
	CallSlot( g_harryRender, self, context, arg );
}
MAKE_THISCALL_WRAPPER( EIHarry_Render_Hook, _EIHarry_Render_Hook );

void InstallHarryRenderHook()
{
	const uint32_t slot = EIHarry::VTABLE + VTABLE_SLOT_RENDER;
	g_harryRender = injector::ReadMemory<void*>( slot );
	injector::WriteMemory( slot, &EIHarry_Render_Hook );
}


// --------------------------------------------------------------------------------
// Visibility.
// --------------------------------------------------------------------------------

// Before it draws an instance, the level asks its visibility slot whether the camera
// sees it (the loop at 0x6284BD) and draws it only if so. Harry's and Evil Harry's
// test a Harry-sized sphere (+0x11C, 0x60FA10), so a big disguise vanished at the edge
// of the screen while most of it was still in view. A disguise is tested by its own
// box instead, as the level's objects are (0x620050).
static const uint32_t VTABLE_SLOT_VISIBLE = 0x30;      // EInstance::IsVisible( camera, flags ).
static const uint32_t PUPPET_VISIBILITY   = 0x2F8;     // Where Evil Harry's keeps its answer.
GET_METHOD( 0x6378A0, uint32_t, CameraSeesBox, void*, const AABB*, uint32_t );

static void* g_harryVisible  = 0;   // What was in each slot (the game's, or another mod's hook).
static void* g_puppetVisible = 0;

static uint32_t __stdcall _EIHarry_Visible_Hook( EIHarry* self, void* camera, uint32_t flags )
{
	const Disguise* d = self == Gizmod::getHarry() ? PhMyDisguise() : 0;
	EIStaticModel* model = d ? PlaceDisguise( MAX_PEERS, *d, self->m_transformMatrix, g_haveLocal ? &g_local : 0, PhMyPlacement() ) : 0;
	if ( model ) return CameraSeesBox( camera, &model->m_bounds, flags );
	return CallSlot( g_harryVisible, self, camera, (void*) flags );
}
MAKE_THISCALL_WRAPPER( EIHarry_Visible_Hook, _EIHarry_Visible_Hook );

// The puppet's render draws the disguise in the same cases (Puppets.cpp).
static EIStaticModel* PlacePuppetDisguise( EIEvilHarryP* self )
{
	const Peer* peer = FindPeerFromBeast( self );
	if ( !peer || g_levelLeaving || IsViewerPeer(peer) || IsParkedPeer(peer) ) return 0;
	const PlayerSnapshot* body = GetPuppetTarget( peer );
	const Disguise* d = body ? PlayerDisguise( peer->id ) : 0;
	return d ? PlaceDisguise( peer->id, *d, self->m_transformMatrix, body, g_players[peer->id].placement ) : 0;
}

static uint32_t __stdcall _EIEvilHarryP_Visible_Hook( EIEvilHarryP* self, void* camera, uint32_t flags )
{
	TestSawCamera( camera, flags );
	EIStaticModel* model = PlacePuppetDisguise( self );
	if ( !model ) return CallSlot( g_puppetVisible, self, camera, (void*) flags );

	const uint32_t seen = CameraSeesBox( camera, &model->m_bounds, flags );
	*(uint32_t*) ((uint8_t*) self + PUPPET_VISIBILITY) = seen;
	return seen;
}
MAKE_THISCALL_WRAPPER( EIEvilHarryP_Visible_Hook, _EIEvilHarryP_Visible_Hook );

void InstallDisguiseVisibilityHooks()
{
	const uint32_t harry  = EIHarry::VTABLE + VTABLE_SLOT_VISIBLE;
	const uint32_t puppet = EIEvilHarryP::VTABLE + VTABLE_SLOT_VISIBLE;
	g_harryVisible  = injector::ReadMemory<void*>( harry );
	g_puppetVisible = injector::ReadMemory<void*>( puppet );
	injector::WriteMemory( harry, &EIHarry_Visible_Hook );
	injector::WriteMemory( puppet, &EIEvilHarryP_Visible_Hook );
}
