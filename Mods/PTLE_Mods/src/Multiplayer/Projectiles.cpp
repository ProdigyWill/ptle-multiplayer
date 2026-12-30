#include "Projectiles.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Puppets.h"
#include "net/protocol.h"
#include "net/transport.h"
#include "tests.h"

#include "gizmod/Gizmod.h"
#include "gizmod/types/Projectile.h"
#include "injector/injector.hpp"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EIHarry.h"
#include "ptle/EIProjectile.h"
#include "utils/func.h"

#include <float.h>
#include <math.h>
#include <string.h>


// --------------------------------------------------------------------------------
// Which shots.
// --------------------------------------------------------------------------------

// Harry's own : a sling rock, a super sling rock, a thrown TNT. Nothing else is sent,
// and nothing else is fired for a player whatever their packet says.
static bool IsHarryShot( uint32_t type )
{
	return type == ProjectileType::SLING_ROCK || type == ProjectileType::SUPER_SLING_ROCK || type == ProjectileType::TNT_HARRY;
}

static const float MAX_SHOT_SPEED = 1000.0F;   // Far more than a super sling rock (a bad packet's isn't fired).

static bool Sane( const Vector3f& v, float most )
{
	return _finite( v.x ) && _finite( v.y ) && _finite( v.z ) && fabsf( v.x ) < most && fabsf( v.y ) < most && fabsf( v.z ) < most;
}


// --------------------------------------------------------------------------------
// Our shots, out.
// --------------------------------------------------------------------------------

static const int SHOT_PAYLOAD = 4 + 6 * 4;   // Type, where, direction.

struct ShotOut
{
	uint32_t number;
	uint32_t type;
	Vector3f position;
	Vector3f direction;
	int      left;       // Sends to go.
	uint32_t lastSent;
};
static const int MAX_SHOTS_OUT = 8;
static ShotOut  g_shotsOut[MAX_SHOTS_OUT];
static uint32_t g_shotNumber = 0;

void NoteShot( uint32_t type, EInstance* source, const Vector3f& position, const Vector3f& direction )
{
	if ( !IsHarryShot(type) || !source || source != (EInstance*) Gizmod::getHarry() ) return;

	// A free slot, or the oldest one (a shot still being resent is dropped).
	ShotOut* slot = &g_shotsOut[0];
	for ( int i = 0; i < MAX_SHOTS_OUT; i++ ) {
		if ( g_shotsOut[i].left <= 0 ) { slot = &g_shotsOut[i]; break; }
		if ( g_shotsOut[i].number < slot->number ) slot = &g_shotsOut[i];
	}
	slot->number    = ++g_shotNumber;
	slot->type      = type;
	slot->position  = position;
	slot->direction = direction;
	slot->left      = SHOT_SENDS;
	slot->lastSent  = 0;
	mp_log( "[NET] Shot %u (0x%.8X) fired, sending.\n", slot->number, type );
}

uint32_t ShotsFired()
{
	return g_shotNumber;
}

void SendShots( int me, uint32_t now )
{
	if ( me < 0 || !g_transport ) return;
	for ( int i = 0; i < MAX_SHOTS_OUT; i++ ) {
		ShotOut& s = g_shotsOut[i];
		if ( s.left <= 0 || (s.lastSent && now - s.lastSent < SHOT_RESEND_MS) ) continue;
		s.left--;
		s.lastSent = now ? now : 1;

		uint8_t packet[PACKET_HEADER_SIZE + SHOT_PAYLOAD];
		EncodeHeader( PACKET_SHOT, (uint8_t) me, s.number, packet );
		uint8_t* p = packet + PACKET_HEADER_SIZE;
		memcpy( p, &s.type, 4 );
		memcpy( p + 4, &s.position, 12 );
		memcpy( p + 16, &s.direction, 12 );
		g_transport->Send( packet, sizeof(packet) );
	}
}


// --------------------------------------------------------------------------------
// Other players' shots, in.
// --------------------------------------------------------------------------------

struct ShotIn
{
	bool     waiting;
	int      player;
	uint32_t type;
	Vector3f position;
	Vector3f direction;
	uint32_t fireAt;     // NetNowMs : when their puppet is shown firing it.
};
static const int MAX_SHOTS_IN = 32;
static ShotIn   g_shotsIn[MAX_SHOTS_IN];
static uint32_t g_lastShotIn[MAX_PEERS];   // Each player's last shot number (its second send is ignored).

bool ReceiveShot( int player, uint32_t number, const uint8_t* packet, int length )
{
	if ( player < 0 || player >= MAX_PEERS || length < PACKET_HEADER_SIZE + SHOT_PAYLOAD ) return false;
	if ( number == g_lastShotIn[player] ) return true;
	g_lastShotIn[player] = number;

	ShotIn s;
	const uint8_t* p = packet + PACKET_HEADER_SIZE;
	memcpy( &s.type, p, 4 );
	memcpy( &s.position, p + 4, 12 );
	memcpy( &s.direction, p + 16, 12 );
	if ( !IsHarryShot(s.type) || !Sane(s.position, 1e6F) || !Sane(s.direction, MAX_SHOT_SPEED) ) return false;

	s.waiting = true;
	s.player  = player;
	s.fireAt  = NetNowMs() + g_peers[player].delayMs;
	for ( int i = 0; i < MAX_SHOTS_IN; i++ ) {
		if ( !g_shotsIn[i].waiting ) { g_shotsIn[i] = s; return true; }
	}
	mp_log( "[NET] Too many shots waiting : one from player %d dropped.\n", player );
	return true;
}

void ForgetShots()
{
	for ( int i = 0; i < MAX_SHOTS_IN; i++ ) g_shotsIn[i].waiting = false;
}


// --------------------------------------------------------------------------------
// Firing them.
// --------------------------------------------------------------------------------

// The game's projectile factory (cdecl) and Shoot (thiscall), called so that the
// registers a caller expects kept really are (see CallHarryTick in main.cpp) : Shoot
// adds the projectile to the thrower's level, which other mods may hook.
static __declspec(naked) EIProjectile* __stdcall CreateProjectile( uint32_t type )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 20]   // type
		mov  eax, 0x557840
		call eax
		add  esp, 4
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  4
	}
}

static __declspec(naked) void __stdcall ShootProjectile( EIProjectile* self, const Vector3f* position, const Vector3f* direction, EInstance* thrower, float accuracy )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 36]   // accuracy
		push dword ptr [esp + 36]   // thrower
		push dword ptr [esp + 36]   // direction
		push dword ptr [esp + 36]   // position
		mov  ecx, [esp + 36]        // self
		mov  eax, 0x559640
		call eax
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  20
	}
}

static void NoteShown( const EIProjectile* projectile, EInstance* thrower );

static const uint32_t PROJECTILE_HITS_THROWER = 0x1F1;   // Set by the factory; the game's throwers clear it.

// Out of their puppet, if it's here : in our level, shown.
static void Fire( const ShotIn& s )
{
	EIHarry* harry = Gizmod::getHarry();
	const Peer& peer = g_peers[s.player];
	EIEvilHarryP* puppet = peer.puppet.beast;
	if ( !harry || !puppet || PeerInLimbo( &peer ) || !peer.target || puppet->m_world != harry->m_world ) return;

	Vector3f position = s.position;
	TestMovePuppetTarget( &position );   // Beside us, as the tests show their puppet.

	EIProjectile* shot = CreateProjectile( s.type );
	if ( !shot ) return;
	*((uint8_t*) shot + PROJECTILE_HITS_THROWER) = 0;
	NoteShown( shot, (EInstance*) puppet );   // Before Shoot : it may hit something at once.
	ShootProjectile( shot, &position, &s.direction, (EInstance*) puppet, 1.0F );   // 1 : no random spread (it was spread when fired).
	TestFiredShot( s.player, shot );
}

void ThrowProjectile( uint32_t type, const Vector3f& position, const Vector3f& direction, EInstance* thrower )
{
	EIProjectile* shot = CreateProjectile( type );
	if ( !shot ) return;
	*((uint8_t*) shot + PROJECTILE_HITS_THROWER) = 0;
	ShootProjectile( shot, &position, &direction, thrower, 1.0F );
}

void FireShots( uint32_t now )
{
	if ( g_levelLeaving ) { ForgetShots(); return; }
	for ( int i = 0; i < MAX_SHOTS_IN; i++ ) {
		ShotIn& s = g_shotsIn[i];
		if ( !s.waiting || (int32_t) (now - s.fireAt) < 0 ) continue;
		s.waiting = false;
		Fire( s );
	}
}


// --------------------------------------------------------------------------------
// Only for show.
// --------------------------------------------------------------------------------

static const uint32_t PROJECTILE_THROWER = 0x250;   // EIProjectile::m_source.

// The shots we fired, with their thrower. Only the projectile is read (the game hands it
// over) : the puppet may be gone by the time it lands. A freed projectile's memory made
// into another one is thrown by someone else, so it isn't taken for ours.
struct ShownShot
{
	const EIProjectile* projectile;
	EInstance*          thrower;
};
static const int MAX_SHOWN = 64;
static ShownShot g_shown[MAX_SHOWN];
static int       g_shownNext = 0;

static void NoteShown( const EIProjectile* projectile, EInstance* thrower )
{
	g_shown[g_shownNext].projectile = projectile;
	g_shown[g_shownNext].thrower    = thrower;
	g_shownNext = (g_shownNext + 1) % MAX_SHOWN;
}

bool IsShownShot( const EIProjectile* projectile )
{
	if ( !projectile ) return false;
	EInstance* thrower = *(EInstance**) ((const uint8_t*) projectile + PROJECTILE_THROWER);
	for ( int i = 0; i < MAX_SHOWN; i++ )
		if ( g_shown[i].projectile == projectile && g_shown[i].thrower == thrower ) return true;
	return false;
}

// The functions these sites called before (the game's, or another mod's hook). Called
// so that the registers a caller expects kept really are, as above : an older
// MAKE_THISCALL_WRAPPER changes EDI.
static __declspec(naked) void __stdcall CallThis1( void* function, void* self, uint32_t a )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 28]   // a
		mov  ecx, [esp + 28]        // self
		call dword ptr [esp + 24]   // function
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  12
	}
}

static __declspec(naked) void __stdcall CallThis4( void* function, void* self, uint32_t a, uint32_t b, uint32_t c, uint32_t d )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 40]   // d
		push dword ptr [esp + 40]   // c
		push dword ptr [esp + 40]   // b
		push dword ptr [esp + 40]   // a
		mov  ecx, [esp + 40]        // self
		call dword ptr [esp + 36]   // function
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  24
	}
}

static __declspec(naked) uint32_t __stdcall CallThis2( void* function, void* self, uint32_t a, uint32_t b )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 32]   // b
		push dword ptr [esp + 32]   // a
		mov  ecx, [esp + 32]        // self
		call dword ptr [esp + 28]   // function
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  16
	}
}

// In flight, a projectile sweeps its path for the first thing in the way (vtable +0x144,
// 0x55AD30 in the three projectile vtables), which it then bounces off or hits. The game
// drops its thrower afterwards; a shown shot drops Harry and the puppets the same way, as
// its thrower's real one passes through them on their screen (puppets aren't solid there).
static const uint32_t SWEEP_SLOTS[] = { 0x893210 + 0x144, 0x897028 + 0x144, 0x86A850 + 0x144 };
static const uint32_t SWEEP_HIT_INSTANCE = 0x28;   // In the hit the sweep fills.
static void* g_sweep[_countof(SWEEP_SLOTS)];

static bool Sweep( int slot, EIProjectile* self, uint8_t* hit, uint32_t b )
{
	const bool found = (CallThis2( g_sweep[slot], self, (uint32_t) hit, b ) & 0xFF) != 0;
	if ( !found || !IsShownShot(self) ) return found;
	EInstance* what = *(EInstance**) (hit + SWEEP_HIT_INSTANCE);
	if ( !what || (what != (EInstance*) Gizmod::getHarry() && !IsAnyPuppet(what)) ) return true;
	TestBlockedShot( "touch of a character", self );
	return false;
}
static uint32_t __stdcall _Sweep0( EIProjectile* self, uint8_t* hit, uint32_t b ) { return Sweep( 0, self, hit, b ); }
static uint32_t __stdcall _Sweep1( EIProjectile* self, uint8_t* hit, uint32_t b ) { return Sweep( 1, self, hit, b ); }
static uint32_t __stdcall _Sweep2( EIProjectile* self, uint8_t* hit, uint32_t b ) { return Sweep( 2, self, hit, b ); }
MAKE_THISCALL_WRAPPER( Sweep0, _Sweep0 );
MAKE_THISCALL_WRAPPER( Sweep1, _Sweep1 );
MAKE_THISCALL_WRAPPER( Sweep2, _Sweep2 );

// In flight, what a projectile touches gets its hit (Hit 0x559200, from the update
// 0x55B0D0 and 0x55A420). Note : CheatLab's Ender Pearl puts its own call at these
// two sites while it's on, and the game's back when it's turned off : a shot shown then
// hits for real until the game restarts.
static const uint32_t HIT_SITES[] = { 0x55B23C, 0x55A523 };
static void* g_hit[_countof(HIT_SITES)];

static void Hit( int site, EIProjectile* self, void* target )
{
	if ( IsShownShot(self) ) TestBlockedShot( "hit", self );
	else CallThis1( g_hit[site], self, (uint32_t) target );
}
static void __stdcall _Hit0( EIProjectile* self, void* target ) { Hit( 0, self, target ); }
static void __stdcall _Hit1( EIProjectile* self, void* target ) { Hit( 1, self, target ); }
MAKE_THISCALL_WRAPPER( Hit0, _Hit0 );
MAKE_THISCALL_WRAPPER( Hit1, _Hit1 );

// A TNT's explosion (vtable +0x128, 0x55BA10) : its sound and fire stay; the blast
// (0x425060, it hits everything in range), the noise animals hear (0x61EBB0, event
// 0x382D61C6) and the push on physics objects (0x55BEE0) don't.
static const uint32_t BLAST_SITE = 0x55BD89, NOISE_SITE = 0x55BE5A, PUSH_SITE = 0x55BECD;
static void* g_blast;
static void* g_noise;
static void* g_push;

static void __stdcall _Blast( void* explosion, EIProjectile* tnt )
{
	if ( IsShownShot(tnt) ) TestBlockedShot( "blast", tnt );
	else CallThis1( g_blast, explosion, (uint32_t) tnt );
}
MAKE_THISCALL_WRAPPER( Blast, _Blast );

static void __stdcall _Noise( void* events, uint32_t id, EIProjectile* tnt, uint32_t zero, void* data )
{
	if ( IsShownShot(tnt) ) TestBlockedShot( "noise", tnt );
	else CallThis4( g_noise, events, id, (uint32_t) tnt, zero, (uint32_t) data );
}
MAKE_THISCALL_WRAPPER( Noise, _Noise );

static void __stdcall _Push( EIProjectile* tnt, uint32_t strength )   // (A float.)
{
	if ( IsShownShot(tnt) ) TestBlockedShot( "push", tnt );
	else CallThis1( g_push, tnt, strength );
}
MAKE_THISCALL_WRAPPER( Push, _Push );

// What the call at site goes to now, and our function in its place.
static void* HookCall( uint32_t site, void (*hook)() )
{
	const int32_t offset = injector::ReadMemory<int32_t>( site + 1, true );
	void* before = (void*) (site + 5 + offset);
	injector::MakeCALL( site, hook );
	return before;
}

void InstallShotHooks()
{
	void (*sweeps[])() = { Sweep0, Sweep1, Sweep2 };
	for ( int i = 0; i < _countof(SWEEP_SLOTS); i++ ) {
		g_sweep[i] = injector::ReadMemory<void*>( SWEEP_SLOTS[i], true );
		injector::WriteMemory<void*>( SWEEP_SLOTS[i], (void*) sweeps[i], true );
	}
	g_hit[0] = HookCall( HIT_SITES[0], Hit0 );
	g_hit[1] = HookCall( HIT_SITES[1], Hit1 );
	g_blast  = HookCall( BLAST_SITE, Blast );
	g_noise  = HookCall( NOISE_SITE, Noise );
	g_push   = HookCall( PUSH_SITE, Push );
}
