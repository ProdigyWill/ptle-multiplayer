#include "PuppetFixes.h"

#include "Puppets.h"
#include "Multiplayer.h"
#include "Network.h"

#include "injector/injector.hpp"

#include "ptle/EIEvilHarryP.h"
#include "ptle/EBeastStateMachine.h"
#include "ptle/EIPitMonster.h"
#include "utils/func.h"

#include <Windows.h>


bool g_allowPuppetFreeze = false;
volatile LONG g_puppetFreezesStopped = 0;            // Puppets kept out of the ice cube (ThrownFromWater_Hook).

// --------------------------------------------------------------------------------
// Pitfalls (EIPitMonster) eat any beast that touches their mouth : the beast is put to sleep and the pit
// stays shut on it. A puppet caught there kept the pit shut on the other players' screens.
// The pit's two contact handlers now let puppets through.
// --------------------------------------------------------------------------------

static const uint32_t PIT_CONTACT_SLOTS[2] = { 0x890444, 0x890448 };

GET_METHOD( 0x542DD0, bool, EIPitMonster_Contact4, EIPitMonster*, OverlapStruct* c, int a, int b, int d );
GET_METHOD( 0x542FD0, bool, EIPitMonster_Contact5, EIPitMonster*, OverlapStruct* c, int a, int b, int d, int e );

static bool PitSkips( OverlapStruct* c )
{
	if ( !c || !IsAnyPuppet(c->m_other) ) return false;
	return true;
}

static bool __stdcall _PitContact4_Hook( EIPitMonster* self, OverlapStruct* c, int a, int b, int d )
{
	if ( PitSkips(c) ) return false;
	return EIPitMonster_Contact4( self, c, a, b, d );
}
MAKE_THISCALL_WRAPPER( PitContact4_Hook, _PitContact4_Hook );

static bool __stdcall _PitContact5_Hook( EIPitMonster* self, OverlapStruct* c, int a, int b, int d, int e )
{
	if ( PitSkips(c) ) return false;
	return EIPitMonster_Contact5( self, c, a, b, d, e );
}
MAKE_THISCALL_WRAPPER( PitContact5_Hook, _PitContact5_Hook );

void InstallPitHooks()
{
	injector::WriteMemory( PIT_CONTACT_SLOTS[0], PitContact4_Hook );
	injector::WriteMemory( PIT_CONTACT_SLOTS[1], PitContact5_Hook );
}


// Creatures fade out with their distance to the camera (vtable +0x108, 0x41ED70,
// shared by every kind : sets the fade at +0x24 from 1 to 0, about 150 away, and
// the alpha at +0x1C, and returns true once gone : the render then skips it).
// The other players, and the enemies too, now stay in full view however far (up
// to the game's own cut-off, a few hundred away); the name tags still fade
// (TAG_FADE_STARTS).
static const uint32_t VTABLE_SLOT_DISTANCE_FADE = 0x108;
static const uint32_t DISTANCE_FADE_VTABLES[] = {   // Every vtable with it in that slot.
	0x869440, 0x869AD0, 0x86B3C8, 0x86C3D0, 0x86D1D8, 0x86D7A0, 0x86FD18, 0x873B68,
	0x874688, 0x875240, 0x875B30, 0x876400, 0x876800, 0x876D28, 0x877E78, 0x878310,
	0x878810, 0x878C00, 0x8792D0, 0x879770, 0x879B90, 0x881BE8, 0x8822D0, 0x889700,
	0x88A2C0, 0x88A668, 0x88AFE8, 0x88B4F0, 0x88B868, 0x88BE78, 0x88E8C8, 0x88F078,
	0x890400, 0x890A40, 0x8925A8, 0x893EA8, 0x894398, 0x896438, 0x896C10, 0x8974E0,
	0x897ED0, 0x898660, 0x898C20, 0x899130, 0x8999C8, 0x899DE0, 0x89A6D8, 0x8A18A0,
	0x8A1CF0, 0x8A2C70,
};

volatile LONG g_fadesStopped = 0;
float g_lastPuppetFade = 1.0F;          // What the game wanted for a puppet (tests).
volatile LONG g_puppetFadeCalls = 0;
bool g_allowPuppetFade = false;

GET_METHOD( 0x41ED70, bool, EIBeast_DistanceFade, EIBeast*, float );
static bool __stdcall _DistanceFade_Hook( EIBeast* self, float distance )
{
	const bool gone = EIBeast_DistanceFade( self, distance );
	float fade = self->m_opacity3;
	bool puppet = IsAnyPuppet( self );
	if ( puppet ) {
		InterlockedIncrement( &g_puppetFadeCalls );
		g_lastPuppetFade = fade;
	}
	if ( g_allowPuppetFade ) return gone;

	if ( puppet && fade < 1.0F && InterlockedIncrement(&g_fadesStopped) == 1 ) mp_log( "[MP] A puppet was fading out with distance (%.2f) : kept in full view.\n", fade );
	self->m_opacity3 = 1.0F;
	self->m_opacityFinal = self->m_opacity2 * self->m_alphaUser;
	return false;
}
MAKE_THISCALL_WRAPPER( DistanceFade_Hook, _DistanceFade_Hook );

void InstallFadeHooks()
{
	int hooked = 0, n = sizeof(DISTANCE_FADE_VTABLES) / sizeof(DISTANCE_FADE_VTABLES[0]);
	for ( int i = 0; i < n; i++ ) {
		const uint32_t slot = DISTANCE_FADE_VTABLES[i] + VTABLE_SLOT_DISTANCE_FADE;
		if ( injector::ReadMemory<uint32_t>(slot) != (uint32_t) EIBeast_DistanceFade ) continue;

		injector::WriteMemory( slot, &DistanceFade_Hook );
		hooked++;
	}
	if ( hooked != n ) mp_log( "[MP] Distance fade : %d of %d kinds of creature hooked; the others may still fade out.\n", hooked, n );
}

// Evil Harry's state callbacks are a table of (function, state name) built when the
// game starts (0x84A4B0). In his boss fight, falling in the water puts him in
// "thrown from water", whose enter callback (0x47D490) shuts him in his ice cube
// (0x54B480 : added to the level as an instance of its own, where he is) and counts
// down something of the level's ([0x917034]+0xB38). A puppet runs Evil
// Harry's state machine where its player is : when they swam, the game put the
// puppet in that state, and the others saw them as a block of ice. Puppets skip
// that callback; the game's own Evil Harry still freezes.
typedef void (__thiscall *StateCallback)( EIEvilHarryP* self );
static StateCallback g_origThrownFromWater = 0;

static void __stdcall _ThrownFromWater_Hook( EIEvilHarryP* self )
{
	if ( FindPeerFromBeast(self) && !g_allowPuppetFreeze ) {
		if ( InterlockedIncrement(&g_puppetFreezesStopped) <= 3 ) mp_log( "[MP] A puppet was about to be frozen (Evil Harry's \"thrown from water\") : skipped.\n" );
		return;
	}
	g_origThrownFromWater( self );
}
MAKE_THISCALL_WRAPPER( ThrownFromWater_Hook, _ThrownFromWater_Hook );

// Each state of the state machine keeps its own copy of its callbacks (enter,
// update, leave), and every Evil Harry shares the one state machine : the hooks go
// there, checked on each Evil Harry tick (a level load may build it again).
void HookThrownFromWater( EIEvilHarryP* b )
{
	static bool warned = false;
	EBeastStateMachine* sm = b->GetStateMachine();
	if ( !sm || !sm->m_states ) return;
	int hooked = 0;
	for ( int i = 0; i < (int) sm->m_numStates; i++ ) {
		EBeastState& st = sm->m_states[i];
		MemberFuncCallback* cbs[3] = { &st.m_onEnter, &st.m_onUpdate, &st.m_onLeave };
		for ( int k = 0; k < 3; k++ ) {
			uint32_t f = (uint32_t) cbs[k]->m_func;
			if ( f == (uint32_t) &ThrownFromWater_Hook ) { hooked++; continue; }
			if ( f != 0x47D490 ) continue;
			g_origThrownFromWater = (StateCallback) f;
			cbs[k]->m_func = (void (*)()) &ThrownFromWater_Hook;
			hooked++;
		}
	}
	if ( !hooked && !warned ) warned = true, mp_log( "[MP] Evil Harry's \"thrown from water\" isn't where we expect : puppets may freeze in water.\n" );
}
