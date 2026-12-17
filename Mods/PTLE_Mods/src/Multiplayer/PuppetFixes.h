#pragma once

#include "Multiplayer.h"


// Where the game would treat a puppet as one of its own creatures : pitfalls eat it,
// distance fades it out, water freezes it in an ice cube. Each is kept off the puppets.

	/// Hooks Evil Harry's "thrown from water" state (checked on each Evil Harry tick).
void HookThrownFromWater( EIEvilHarryP* b );

void InstallPitHooks();
void InstallFadeHooks();


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern bool g_allowPuppetFreeze;
extern volatile LONG g_puppetFreezesStopped;   // Puppets kept out of the ice cube (ThrownFromWater_Hook).
extern volatile LONG g_fadesStopped;
extern float g_lastPuppetFade;   // What the game wanted for a puppet (tests).
extern volatile LONG g_puppetFadeCalls;
extern bool g_allowPuppetFade;

#endif
