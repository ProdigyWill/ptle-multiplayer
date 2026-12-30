#pragma once

#include <stdint.h>

class EIHarry;


// Hide and seek (the "PTLE Multiplayer: Hide-and-Seek Plan" doc). No rounds and no
// host : each player chooses their own role. A hider's hide time adds up while
// they're one and Harry is in a level (not loading, not paused); only they can
// reset it, and it's kept in a file so restarts and crashes don't lose it.
// Prop hunt (gamemodes/PropHunt) uses the same roles and hide time : a hunter is a
// seeker, a prop a hider.
enum { ROLE_SEEKER, ROLE_HIDER, ROLE_NONE };   // ROLE_NONE (sent) : not playing, the game mode is off.

// Caught : a seeker as close as this to a hider, as the hider's game shows him
// (Harry is about 7 units tall). The hider's game decides, so a catch is never a
// surprise to the one caught.
static const float CATCH_DISTANCE = 3.5F;
static const int CAUGHT_SENDS = 5;             // The CAUGHT packet, this many times...
static const uint32_t CAUGHT_RESEND_MS = 200;  // ...this far apart.

// Safe : a hider can't be caught for this long after Harry arrives in a level (a
// loadzone, or a respawn, which walks him out of the last loadzone). Harry sometimes
// plays an animation on arrival, and a seeker following him through could tag him
// before he can move (issue #6).
static const uint32_t SAFE_ARRIVAL_MS = 3000;


extern int g_hsMyRole;
extern uint32_t g_hsMyHideMs;

// Used to track packet sends when caught.
extern struct HsCaughtOut { int seeker; uint32_t number; int left; uint32_t lastSent; } g_caughtOut;


// Definitions.

bool PlayingHs();      // The game mode is hide and seek.
bool PlayingRoles();   // The game mode has roles and hide time : hide and seek or prop hunt.
bool HiddenFromMe( int id );   // A hider's name tag and whereabouts are hidden from everyone else.


	/// Our role from now on (ROLE_SEEKER, ROLE_HIDER), saved with the hide time.
void HsSetRole( int role );
	/// Hider to seeker or back, with a message. how : what did it, for the log.
void HsToggleRole( const char* how );
	/// Our total hide time back to 0.
void HsResetHideTime();

	/// A CAUGHT packet : player (a hider) was caught by seeker. seq : the catch's
	/// number (it's sent a few times; the same number again is ignored).
void HsReceiveCaught( int player, int seeker, int seq, int me );
	/// We're caught by seeker (or found, in prop hunt) : the room is told, Harry dies
	/// the game's way, and we're a seeker from now on.
void HsCaughtBy( EIHarry* harry, int seeker );

	/// Each of Harry's ticks : the hide time goes on, and a hider touched by a seeker is caught.
void HsUpdate( EIHarry* context );
void HsLevelLoaded();     // A level has loaded : a hider is safe for a moment, from Harry's next tick.
uint32_t HsArrivedAt();   // When Harry last arrived : a level, or back from a death (GetTickCount).
bool HsArrivalSafe( const EIHarry* harry );   // Within SAFE_ARRIVAL_MS of arriving, or about to : not to be caught (or hit) yet.

	/// The game mode ends (another one chosen in F1) : we're a seeker again. HsEnter is for its start,
	/// with nothing to do yet (not called).
void HsEnter();
void HsExit();

	/// "12:34", or "1:02:03" from an hour.
void FormatHideTime( uint32_t ms, char* out, size_t size );

	/// The hide time is kept in a file (HideTimePath, MAX_PATH chars) : read once, saved
	/// on role changes and every few seconds while hiding.
void HideTimePath( char* path );
void LoadHideTime();
void SaveHideTime();
