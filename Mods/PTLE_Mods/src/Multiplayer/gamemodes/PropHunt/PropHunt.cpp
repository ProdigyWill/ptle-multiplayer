#include "PropHunt.h"

#include "Disguises.h"
#include "DisguiseBrowser.h"

#include "Multiplayer.h"
#include "Network.h"
#include "tests.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"

#include "gizmod/Gizmod.h"

#include "ptle/EIHarry.h"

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

void PhToggleRole( const char* how )
{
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
	SendInfoSoon();
}

static void SetLocked( bool locked, const char* why )
{
	if ( locked == g_phLocked ) return;

	g_phLocked = locked;
	mp_log( "[PH] %s (%s).\n", locked ? "Locked in place" : "Free to move", why );
	SendInfoSoon();
}

void PhCycleDisguise( int step, const char* how )
{
	if ( !PhIsProp() ) return;

	const int count = NumDisguises( Gizmod::getCurrentLevelCRC() );
	if ( count == 0 ) return;   // (The F1 page says this level has none.)

	// Harry, then each disguise : count + 1 places in the loop, Harry at the end.
	int at = g_phDisguise == NO_DISGUISE ? count : g_phDisguise;
	at = (at + step + count + 1) % (count + 1);
	SetDisguise( at == count ? NO_DISGUISE : at, how );
}

void PhToggleLock( const char* how )
{
	if ( !PhIsProp() ) return;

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

bool PhDrawPuppetDisguise( int id, const Matrix4f& at, const PlayerSnapshot* body, void* context, void* arg )
{
	const PlayerInfo& info = g_players[id];
	if ( info.mode != MODE_PROP_HUNT || info.role != ROLE_HIDER || info.disguise == NO_DISGUISE ) return false;

	const Disguise* d = GetDisguise( info.level, info.disguise );
	if ( !d || !DrawDisguise( id, *d, at, body, context, arg ) ) return false;

	TestDrewDisguise( id );
	return true;
}

void PhUpdate( EIHarry* )
{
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

// A render function called so that the registers a caller expects kept (EBX, ESI, EDI,
// EBP) really are : another mod's hook made with an older MAKE_THISCALL_WRAPPER changes
// EDI (see CallHarryTick in main.cpp).
static __declspec(naked) void __stdcall CallRender( void* render, EIHarry* self, void* context, void* arg )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 32]   // arg
		push dword ptr [esp + 32]   // context
		mov  ecx, [esp + 32]        // self
		call dword ptr [esp + 28]   // render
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
	if ( d && DrawDisguise( MAX_PEERS, *d, self->m_transformMatrix, g_haveLocal ? &g_local : 0, context, arg ) ) {
		TestDrewDisguise( MAX_PEERS );
		return;   // The disguise instead of Harry.
	}
	CallRender( g_harryRender, self, context, arg );
}
MAKE_THISCALL_WRAPPER( EIHarry_Render_Hook, _EIHarry_Render_Hook );

void InstallHarryRenderHook()
{
	const uint32_t slot = EIHarry::VTABLE + VTABLE_SLOT_RENDER;
	g_harryRender = injector::ReadMemory<void*>( slot );
	injector::WriteMemory( slot, &EIHarry_Render_Hook );
}
