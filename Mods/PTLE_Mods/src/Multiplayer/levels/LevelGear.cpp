#include "LevelGear.h"

#include "LevelObjects.h"
#include "Multiplayer.h"

#include "injector/injector.hpp"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"

#include "utils/func.h"

#include <string.h>


// The game's list of items (0x1C bytes each), as CheatLab's "Give Stuff" has it.
static uint8_t* const ITEMS = (uint8_t*) 0x8EEB90;
static const int ITEMS_COUNT = 8, ITEM_SIZE = 0x1C, ITEM_OBJECT = 0x4, ITEM_UNLOCKED = 0x14;
static const int SLING = 0, TORCH = 1, PICKAXES = 2, TNT = 3, SHIELD = 4, RAFT = 5;   // Places in it.
static bool* const NO_ITEM_SWAP = (bool*) 0x9106A2;   // The quick items can't be changed.

static const int FULL_HEALTH = 10;   // Hearts.

struct Gear
{
	EItemBase* quick[4];
	int  healthMax, health;
	bool risingStrike, heroicDash, smashStrike, breakdance;
	int  unlocked[ITEMS_COUNT];
	bool noItemSwap;
};

static Gear g_own;             // What he had.
static bool g_given = false;   // He has the level's : g_own is to be given back.

static int& Unlocked( int item )
{
	return *(int*) (ITEMS + item * ITEM_SIZE + ITEM_UNLOCKED);
}

static EItemBase* ItemObject( int item )
{
	return *(EItemBase**) (ITEMS + item * ITEM_SIZE + ITEM_OBJECT);
}

static void ReadGear( EIHarry* harry, Gear& gear )
{
	memcpy( gear.quick, harry->m_inventory->m_hotbar, sizeof(gear.quick) );
	gear.healthMax    = harry->m_healthMax;
	gear.health       = harry->m_healthValue;
	gear.risingStrike = harry->m_risingStrike != 0;
	gear.heroicDash   = harry->m_heroicDash != 0;
	gear.smashStrike  = harry->m_smashStrike != 0;
	gear.breakdance   = harry->m_breakdance != 0;
	for ( int i = 0; i < ITEMS_COUNT; i++ ) gear.unlocked[i] = Unlocked( i );
	gear.noItemSwap = *NO_ITEM_SWAP;
}

static void WriteGear( EIHarry* harry, const Gear& gear )
{
	for ( int i = 0; i < ITEMS_COUNT; i++ ) Unlocked( i ) = gear.unlocked[i];
	*NO_ITEM_SWAP = gear.noItemSwap;
	if ( !harry ) return;
	memcpy( harry->m_inventory->m_hotbar, gear.quick, sizeof(gear.quick) );
	harry->m_healthMax    = gear.healthMax;
	harry->m_healthValue  = gear.health;
	harry->m_risingStrike = gear.risingStrike;
	harry->m_heroicDash   = gear.heroicDash;
	harry->m_smashStrike  = gear.smashStrike;
	harry->m_breakdance   = gear.breakdance;
}

// The hearts on screen are laid out again (as CheatLab does it).
static void RefreshHearts()
{
	static const uint32_t METER = 0xF8, METER_VTABLE = 0x8A04D8, HEARTS_SHOWN = 0x124, CHANGED = 0x198;

	uint8_t* const hud   = (uint8_t*) Gizmod::getHUD();
	uint8_t* const meter = hud ? *(uint8_t**) (hud + METER) : 0;
	if ( !meter || *(uint32_t*) meter != METER_VTABLE ) return;
	*(int*) (meter + HEARTS_SHOWN) = 0;
	*(meter + CHANGED) = 1;
}

void GiveGear( EIHarry* harry )
{
	if ( !harry->m_inventory ) return;
	if ( !g_given ) ReadGear( harry, g_own );
	g_given = true;

	// The sling, the torch, the shield and TNT : the others are in his backpack.
	Gear gear;
	const int quick[4] = { SLING, SHIELD, TORCH, TNT };
	for ( int i = 0; i < 4; i++ ) gear.quick[i] = ItemObject( quick[i] );
	gear.healthMax    = gear.health = FULL_HEALTH;
	gear.risingStrike = gear.heroicDash = gear.smashStrike = gear.breakdance = true;
	for ( int& unlocked : gear.unlocked ) unlocked = 1;
	gear.noItemSwap = false;
	WriteGear( harry, gear );
	RefreshHearts();
	mp_log( "[LV] He has the level's items, hearts and skills now.\n" );
}

void Heal( EIHarry* harry )
{
	if ( g_given && harry->m_healthValue > 0 && harry->m_healthValue < harry->m_healthMax ) harry->m_healthValue = harry->m_healthMax;
}

void TakeGearBack()
{
	if ( !g_given ) return;
	WriteGear( 0, g_own );
	g_given = false;
	mp_log( "[LV] The level's items are gone again.\n" );
}

bool HasGear()
{
	return g_given;
}

GET_FUNC( 0x5E36C0, uint32_t, SavedName, int );
GET_METHOD( 0x65FC40, int, SavedValue, void*, uint32_t, const int* );

bool GearIsHisOwn( EIHarry* harry, bool inSave )
{
	static void** const SAVED = (void**) 0x920058;   // By a hash, and three of Harry's by a number.
	static const int HEALTH_MAX = 1, HEALTH = 2;
	static const uint32_t DASH = 0x987E5498;

	if ( inSave ) {
		const int none = 0;
		const int healthMax = SavedValue( *SAVED, SavedName( HEALTH_MAX ), &none ), health = SavedValue( *SAVED, SavedName( HEALTH ), &none );
		const int dash = SavedValue( *SAVED, DASH, &none );
		mp_log( "[LV] Saved : %d of %d hearts, dash %d; his own : %d of %d, %d.\n", health, healthMax, dash, g_own.health, g_own.healthMax, g_own.heroicDash );
		return healthMax == g_own.healthMax && health <= g_own.healthMax && (dash != 0) == g_own.heroicDash;
	}
	Gear now;
	memset( &now, 0, sizeof(now) );
	ReadGear( harry, now );
	mp_log( "[LV] Now : %d of %d hearts, skills %d %d %d %d; his own : %d of %d, skills %d %d %d %d.\n", now.health, now.healthMax, now.risingStrike, now.heroicDash, now.smashStrike, now.breakdance,
		g_own.health, g_own.healthMax, g_own.risingStrike, g_own.heroicDash, g_own.smashStrike, g_own.breakdance );
	return !g_given && now.healthMax == g_own.healthMax && now.risingStrike == g_own.risingStrike && now.heroicDash == g_own.heroicDash
		&& now.smashStrike == g_own.smashStrike && now.breakdance == g_own.breakdance && now.noItemSwap == g_own.noItemSwap
		&& memcmp( now.unlocked, g_own.unlocked, sizeof(now.unlocked) ) == 0 && memcmp( now.quick, g_own.quick, sizeof(now.quick) ) == 0;
}


// --------------------------------------------------------------------------------
// The save. The game writes Harry's things into its list of saved values in one place (0x4BFBF0) :
// when he's destroyed, so that the next one has them (0x4AD3A0), and when the game is saved
// (0x5E3A40). His own are put back for as long as that takes. The item swap is written with the
// options (0x59A5B0, called twice by 0x59A510).
// --------------------------------------------------------------------------------

static void* const WRITE_HARRY = (void*) 0x4BFBF0;
static void* const WRITE_OPTIONS = (void*) 0x59A5B0;
static const uint32_t WRITE_HARRY_CALLS[] = { 0x4AD3CF, 0x5E3A80 }, WRITE_OPTIONS_CALLS[] = { 0x59A51A, 0x59A562 };

static __declspec(naked) void __stdcall CallKeepingRegisters( void* function, void* self )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		mov  ecx, [esp + 24]        // self
		call dword ptr [esp + 20]   // function
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  8
	}
}

static void __stdcall WriteHarry( EIHarry* harry )
{
	const bool given = g_given && harry->m_inventory;
	Gear levels;
	if ( given ) {
		ReadGear( harry, levels );
		WriteGear( harry, g_own );
	}
	CallKeepingRegisters( WRITE_HARRY, harry );
	if ( given ) {
		WriteGear( harry, levels );
		mp_log( "[LV] The game saved Harry's own things (%d of %d hearts), not the level's.\n", g_own.health, g_own.healthMax );
	}
}
MAKE_THISCALL_WRAPPER( WriteHarryHook, WriteHarry );

static void __stdcall WriteOptions( void* self )
{
	const bool noItemSwap = *NO_ITEM_SWAP;
	if ( g_given ) *NO_ITEM_SWAP = g_own.noItemSwap;
	CallKeepingRegisters( WRITE_OPTIONS, self );
	*NO_ITEM_SWAP = noItemSwap;
}
MAKE_THISCALL_WRAPPER( WriteOptionsHook, WriteOptions );

void WriteHisThings( EIHarry* harry, bool asTheGame )
{
	static const uint32_t SAVES_GAME = 0x5E3A80;
	CallKeepingRegisters( asTheGame ? (void*) injector::GetBranchDestination( SAVES_GAME ).as_int() : WRITE_HARRY, harry );
}

bool InstallGearHooks()
{
	for ( uint32_t at : WRITE_HARRY_CALLS )
		if ( !IsCallTo( at, WRITE_HARRY ) ) return false;
	for ( uint32_t at : WRITE_OPTIONS_CALLS )
		if ( !IsCallTo( at, WRITE_OPTIONS ) ) return false;
	for ( uint32_t at : WRITE_HARRY_CALLS )   injector::MakeCALL( at, &WriteHarryHook );
	for ( uint32_t at : WRITE_OPTIONS_CALLS ) injector::MakeCALL( at, &WriteOptionsHook );
	return true;
}
