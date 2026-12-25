#include "LevelHits.h"

#include "Multiplayer.h"

#include "injector/injector.hpp"

#include "ptle/EIHarry.h"

#include <math.h>
#include <stdint.h>


static const uint32_t THROWN = 0x2000, FROZEN = 0x400000, SHOCKED = 0x20000000;     // The kinds of hit : states 138 to 140 (hitknockback), and 125 to 128 for the other two.
static const uint16_t THROWN_FIRST = 138, THROWN_LAST = 140;  // hitknockback, until he's up.
static const uint16_t FROZEN_FIRST = 125, FROZEN_LAST = 128;  // frozenintro, then two in the ice, then frozenexit.
static const uint16_t DROPS = 126;                            // frozendroped : he comes down from DROP_HEIGHT above his safe place.

// So that the registers a caller expects kept really are (see CallHarryTick in main.cpp).
static __declspec(naked) void __stdcall CallOnHit( void* function, EIHarry* harry, float damage, void* source, uint32_t flags, const Vector3f* direction, float force, void* params )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		push dword ptr [ebp + 36]
		push dword ptr [ebp + 32]
		push dword ptr [ebp + 28]
		push dword ptr [ebp + 24]
		push dword ptr [ebp + 20]
		push dword ptr [ebp + 16]
		mov  ecx, [ebp + 12]
		call dword ptr [ebp + 8]
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  32
	}
}

static bool Hit( EIHarry* harry, uint32_t kind, const Vector3f& away )
{
	static const int   VTABLE_ON_HIT = 0xC8 / 4;
	static const float DAMAGE = 1.0F, FORCE = 6.0F;

	if ( harry->m_healthValue <= 1 ) return false;
	uint8_t params[0x40] = { 0, };                      // Where he was hit, at +4.
	*(Vector3f*) (params + 4) = harry->m_position;
	CallOnHit( (*(void***) harry)[VTABLE_ON_HIT], harry, DAMAGE, 0, kind, &away, FORCE, params );
	return true;
}

bool ThrowBack( EIHarry* harry, Vector3f away )
{
	const float length = sqrtf( away.x * away.x + away.y * away.y );
	if ( length > 0.01F ) { away.x /= length; away.y /= length; }
	else { away.x = 1.0F; away.y = 0.0F; }
	const Vector3f at = harry->m_position;
	mp_log( "[LV] Thrown back at (%.1f, %.1f, %.1f), %d hearts left.\n", at.x, at.y, at.z, harry->m_healthValue - 1 );
	return Hit( harry, THROWN, away );
}

bool IsThrownBack( const EIHarry* harry )
{
	return harry->m_stateID >= THROWN_FIRST && harry->m_stateID <= THROWN_LAST;
}

void LetHimBeHit( EIHarry* harry )
{
	// (As his OnHit does itself, at 0x4BA9AE, for hits that always count.)
	static const uint32_t CANT_BE_HIT = 0x65C, CANT_BE_HIT_TOO = 0x18DA;

	*((uint8_t*) harry + CANT_BE_HIT)     = 0;
	*((uint8_t*) harry + CANT_BE_HIT_TOO) = 0;
}

static float g_dropsFrom = DROP_HEIGHT;      // What the state adds to the height of his safe place, as it begins.

void SetSafePlace( EIHarry* harry, const Vector3f& place, float from )
{
	static const uint32_t SAFE_PLACE = 0x6D0;    // In Harry : the game keeps it itself, where he stood last.

	*(Vector3f*) ((uint8_t*) harry + SAFE_PLACE) = place;
	g_dropsFrom = from;
}

void DropTick( EIHarry* harry )
{
	// (Nothing stops him while he falls : it's only that he'd be there just as the state is over. From less
	// high he went through the ground.)
	static const uint32_t HEIGHTS[] = { 0x328, 0x878 };     // In Harry's two matrices.
	static bool  falling = false;
	static float height  = 0.0F;

	if ( harry->m_stateID != DROPS ) {
		falling = false;
		return;
	}
	Vector3f at = harry->m_position;
	if ( falling && at.z < height ) {
		at.z = height + (at.z - height) * g_dropsFrom / DROP_HEIGHT;
		for ( uint32_t place : HEIGHTS ) *(float*) ((uint8_t*) harry + place) = at.z;
	}
	height  = at.z;
	falling = true;
}

void ForgetSafePlace()
{
	g_dropsFrom = DROP_HEIGHT;
}

void InstallHitHooks()
{
	// Twice "fadd [100.0]" in frozendroped (0x4E6D20) : it takes our number instead.
	static const uint32_t ADDS[] = { 0x4E6E0D, 0x4E6E64 };
	static const uint16_t FADD   = 0x05D8;
	static const uint32_t GAMES_OWN = 0x86B728;

	for ( uint32_t add : ADDS )
		if ( *(const uint16_t*) add != FADD || *(const uint32_t*) (add + 2) != GAMES_OWN ) return;
	for ( uint32_t add : ADDS ) injector::WriteMemory( add + 2, (uint32_t) &g_dropsFrom, true );
}

bool Freeze( EIHarry* harry, const Vector3f& place )
{
	const Vector3f at = harry->m_position, away = { 1.0F, 0.0F, 0.0F };
	mp_log( "[LV] Frozen at (%.1f, %.1f, %.1f), %d hearts left.\n", at.x, at.y, at.z, harry->m_healthValue - 1 );
	SetSafePlace( harry, place );
	return Hit( harry, FROZEN, away );
}

bool IsFrozen( const EIHarry* harry )
{
	return harry->m_stateID >= FROZEN_FIRST && harry->m_stateID <= FROZEN_LAST;
}

bool Shock( EIHarry* harry )
{
	const Vector3f away = { 0.0F, 0.0F, 0.0F };
	return Hit( harry, SHOCKED, away );
}

bool IsDroppedByShock( const EIHarry* harry )
{
	static const uint32_t LAST_HIT = 0x18F0;     // In Harry : its kind.

	return harry->m_stateID == DROPS && (*(const uint32_t*) ((const uint8_t*) harry + LAST_HIT) & SHOCKED);
}
