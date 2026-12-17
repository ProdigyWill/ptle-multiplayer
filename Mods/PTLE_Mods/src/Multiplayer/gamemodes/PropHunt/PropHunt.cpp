#include "PropHunt.h"

#include "Multiplayer.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"


bool PlayingPropHunt()
{
	return g_gameMode == MODE_PROP_HUNT;
}

void PhToggleRole( const char* how )
{
	HsSetRole( g_hsMyRole == ROLE_HIDER ? ROLE_SEEKER : ROLE_HIDER );
	mp_log( "[PH] Role swapped (%s) : now a %s.\n", how, g_hsMyRole == ROLE_HIDER ? "prop" : "hunter" );
	Toast( g_hsMyRole == ROLE_HIDER ? "You are now a prop" : "You are now a hunter" );
}

void PhExit()
{
	HsSetRole( ROLE_SEEKER );   // Back as a hunter, next time.
}
