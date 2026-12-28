#include "Hits.h"

#include "PropHunt.h"
#include "Collision.h"

#include "Network.h"
#include "tests.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "net/transport.h"

#include "gizmod/Gizmod.h"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EIProjectile.h"
#include "ptle/types/types.h"

#include "utils/func.h"
#include "injector/injector.hpp"

#include <Windows.h>


PhHitOut g_hitOut[MAX_PEERS];

static uint32_t g_hitNumber = 0;             // Ours (a random start : another session's don't look the same).
static uint32_t g_lastHitAt[MAX_PEERS];      // When we last hit each prop (GetTickCount).
static uint32_t g_lastHitHeard[MAX_PEERS];   // Each hunter's last hit number heard.


// Note : only while its player is shown here. Their puppet stays where they last stood
// once they're in another level or silent, and a solid one was an invisible wall there,
// whose hits found the prop wherever they were by then.
bool PhPuppetSolid( int id )
{
	const int me = g_transport ? g_transport->PlayerId() : -1;
	const PlayerInfo& info = g_players[id];
	return PlayingPropHunt() && g_hsMyRole == ROLE_SEEKER && id != me
		&& info.present && info.mode == MODE_PROP_HUNT && info.role == ROLE_HIDER
		&& GetPuppetTarget( &g_peers[id] );
}

// Harry's own attack, or one of his projectiles (a thrown TNT : EIProjectile, its
// thrower at +0x250; a sling rock : its own flag).
static bool FromHarry( EInstance* source, uint32_t flags )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !source || !harry ) return false;
	if ( source == (EInstance*) harry ) return true;
	if ( type_cast<EIProjectile>( source ) ) return *(EInstance**) ((uint8_t*) source + 0x250) == (EInstance*) harry;
	return (flags & HIT_SLING_ROCK) != 0;
}

// One of our puppets hit : if it's a prop's and we're a hunter, the prop hears it.
static void PuppetHit( int id, EInstance* source, uint32_t flags )
{
	// Logged (a move hits every tick or two) : a puppet is only hit when it's solid, a prop's.
	static uint32_t lastLog = 0;
	if ( GetTickCount() - lastLog > 500 ) {
		lastLog = GetTickCount();
		mp_log( "[PH] Player %d's puppet hit : flags 0x%.8X, from 0x%.8X.\n", id, flags, (uint32_t) source );
	}
	if ( !PhPuppetSolid( id ) ) return;
	if ( (flags & ~HIT_TORCH_FIRE) == 0 ) return;   // Torch fire, or nothing.
	if ( !FromHarry( source, flags ) ) return;

	const uint32_t now = GetTickCount();
	if ( g_lastHitAt[id] && now - g_lastHitAt[id] < HIT_AGAIN_MS ) return;   // (A move hits every tick or two.)
	g_lastHitAt[id] = now;

	if ( !g_hitNumber )
		g_hitNumber = now | 1;
	PhHitOut& out = g_hitOut[id];
	out.number   = ++g_hitNumber;
	out.left     = HIT_SENDS;
	out.lastSent = 0;
	mp_log( "[PH] We hit player %d (\"%s\"), flags 0x%.8X : telling them.\n", id, PlayerName( id ), flags );
}

void PhForgetHits( int player )
{
	g_hitOut[player]       = PhHitOut();
	g_lastHitAt[player]    = 0;
	g_lastHitHeard[player] = 0;
}

void PhReceiveHit( int hunter, int prop, int seq, int me )
{
	if ( prop != me ) return;   // (The room hears from the prop, if it's found.)
	if ( g_lastHitHeard[hunter] == (uint32_t) seq ) return;   // A resend.
	g_lastHitHeard[hunter] = seq;

	// Where the hunter's last snapshot was from (0 : not known, or between two levels).
	const uint32_t hunterLevel = g_peers[hunter].lastLevel;

	EIHarry* harry = Gizmod::getHarry();
	const char* why = 0;
	if ( !PlayingPropHunt() || g_hsMyRole != ROLE_HIDER ) why = "we're not a prop";
	else if ( !harry || harry->m_healthValue <= 0 ) why = "Harry is dead";
	else if ( hunterLevel && hunterLevel != ShownLevel() ) why = "they're in another level";
	else if ( HsArrivalSafe( harry ) ) why = "we just arrived";
	if ( why ) {
		mp_log( "[PH] Hit by player %d (\"%s\"), but %s : nothing happens.\n", hunter, PlayerName( hunter ), why );
		return;
	}
	mp_log( "[PH] Hit by player %d (\"%s\") : found, Harry dies.\n", hunter, PlayerName( hunter ) );
	HsCaughtBy( harry, hunter );
}


// --------------------------------------------------------------------------------
// Evil Harry P's OnHit.
// --------------------------------------------------------------------------------

static void* g_puppetOnHit = 0;   // What was in the slot (the game's, or another mod's hook).
static const uint32_t VTABLE_SLOT_ONHIT = 0xC8;

// OnHit called so that the registers a caller expects kept really are (see CallHarryTick
// in main.cpp : another mod's hook may change EDI).
static __declspec(naked) void __stdcall CallOnHit( void* onHit, EIEvilHarryP* self, float damage, EInstance* source, uint32_t flags, Vector3f* direction, float force, void* params )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 48]   // params
		push dword ptr [esp + 48]   // force
		push dword ptr [esp + 48]   // direction
		push dword ptr [esp + 48]   // flags
		push dword ptr [esp + 48]   // source
		push dword ptr [esp + 48]   // damage
		mov  ecx, [esp + 48]        // self
		call dword ptr [esp + 44]   // onHit (ret 0x18)
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  32
	}
}

static void __stdcall _EIEvilHarryP_OnHit_Hook( EIEvilHarryP* self, float damage, EInstance* source, uint32_t flags, Vector3f* direction, float force, void* params )
{
	Peer* peer = FindPeerFromBeast( self );
	if ( !peer ) {   // The game's own Evil Harry.
		CallOnHit( g_puppetOnHit, self, damage, source, flags, direction, force, params );
		return;
	}
	PuppetHit( peer->id, source, flags );   // A puppet never reacts.
}
MAKE_THISCALL_WRAPPER( EIEvilHarryP_OnHit_Hook, _EIEvilHarryP_OnHit_Hook );

void InstallPuppetHitHook()
{
	InstallPropCollisionHooks();
	const uint32_t slot = EIEvilHarryP::VTABLE + VTABLE_SLOT_ONHIT;
	g_puppetOnHit = injector::ReadMemory<void*>( slot );
	injector::WriteMemory( slot, &EIEvilHarryP_OnHit_Hook );
}
