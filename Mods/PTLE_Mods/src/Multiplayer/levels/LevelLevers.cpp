#include "LevelLevers.h"

#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelSignals.h"
#include "Multiplayer.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EInstance.h"
#include "ptle/ERLevel.h"

#include "utils/func.h"

#include <string.h>


static const uint32_t FIRST_LEVER_ID = 0x4C5A0000;

uint32_t LeverID( int index )
{
	return FIRST_LEVER_ID + index;
}


// What an EILever remembers is in the game's variables, "lever.on" and "lever.useable" : it has their
// numbers, and a table to look them up in.
static const uint32_t LEVER_VTABLE = 0x882FA8;
static const uint32_t ON           = 0x24C, USEABLE = 0x250;

typedef EInstance EILever;
GET_METHOD( 0x5E1CA0, int, Lever_GetVariable, EILever*, uint32_t );
GET_METHOD( 0x5E16E0, void, Lever_SetVariable, EILever*, uint32_t, int, bool );      // (True : it moves as it should.)

static bool Get( EILever* lever, uint32_t what )
{
	return Lever_GetVariable( lever, *(uint32_t*) ((uint8_t*) lever + what) ) != 0;
}

static void Set( EILever* lever, uint32_t what, bool on )
{
	if ( Get( lever, what ) != on ) Lever_SetVariable( lever, *(uint32_t*) ((uint8_t*) lever + what), on, true );
}


static bool g_flipped[MAX_LEVERS];      // As we last saw them.

void LeversAreNew()
{
	memset( g_flipped, 0, sizeof(g_flipped) );
}

void LetGoOfLever( EIHarry* harry )
{
	static const uint16_t IDLE = 0, SNAP_TO_LEVER = 85, LEVER_MOVE = 87;    // And leveridle between those two.
	static const uint32_t SET_STATE = 0x198;                                // In his vtable.

	if ( harry->m_stateID < SNAP_TO_LEVER || harry->m_stateID > LEVER_MOVE ) return;
	typedef bool (__thiscall* SetState)( EIHarry*, int, int );
	(*(SetState*) (*(uint8_t**) harry + SET_STATE))( harry, IDLE, 1 );
}

void LeversTick( const CustomLevel& level )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;
	for ( size_t i = 0; i < level.levers.size(); i++ ) {
		const LevelLever& l = level.levers[i];
		EILever* lever = FindObject( world, LeverID( (int) i ) );
		if ( !lever || *(uint32_t*) lever != LEVER_VTABLE ) continue;
		const bool flipped = Get( lever, ON );
		if ( flipped != g_flipped[i] ) {
			mp_log( "[LV] Lever %u flipped %s : \"%s\".\n", (unsigned) i + 1, flipped ? "over" : "back", level.signals[l.gives].name.c_str() );
			if ( flipped ) GiveSignal( l.gives );
			else TakeSignalBack( l.gives );
		}
		else if ( flipped != SignalIsOn( l.gives ) ) Set( lever, ON, SignalIsOn( l.gives ) );
		g_flipped[i] = SignalIsOn( l.gives );
		Set( lever, USEABLE, l.until < 0 || !SignalIsOn( l.until ) );
	}
}
