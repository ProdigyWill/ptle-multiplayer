#pragma once

#include <stdint.h>

class EIHarry;
class Matrix4f;
struct Disguise;
struct PlayerSnapshot;


// Prop hunt (the "PTLE Multiplayer: Prop Hunt Plan" doc). Built like hide and seek :
// no rounds and no host, each player chooses their own role. Props hide, hunters
// find them. The roles and the hide time are hide and seek's (HideAndSeek.h) : a
// hunter is ROLE_SEEKER, a prop ROLE_HIDER, and a prop's hide time is its score.
//
// A prop can disguise as one of the level's objects (Disguises.h) : the swap key or
// L1 held, then left or right, goes through the level's list (and back to Harry past
// its end). Up locks the prop at once, wherever it is (in the air, mid-animation); the
// camera still turns. Locked, its object can be turned, raised and moved a little (Placement.h).
//
// A hunter finds a prop by hitting it (Hits.h) : the prop dies and becomes a hunter.
//
// TODO : playtest hits at the far edges of large props and on hanging props.


extern int  g_phDisguise;   // Our disguise : its number in this level's list, or NO_DISGUISE.
extern bool g_phLocked;     // We're locked in place.


// Definitions.

bool PlayingPropHunt();   // The game mode is prop hunt.
bool PhIsProp();          // We're a prop in prop hunt (no emotes).

	/// Prop to hunter or back, with a message. how : what did it, for the log.
void PhToggleRole( const char* how );
	/// The next disguise in this level's list (step 1) or the one before (-1), past
	/// either end back to Harry. Props only. how : what did it, for the log.
void PhCycleDisguise( int step, const char* how );
	/// Locked in place, or free again. Props only.
void PhToggleLock( const char* how );

	/// Whether they use the controller for those, to name its buttons (the last one used; none
	/// yet : if there is one).
bool PhUsesController();

	/// Our disguise now (the test's, if it set one), or 0.
const Disguise* PhMyDisguise();
	/// Locked : only the start of Harry's tick runs (his controls, for the camera; main.cpp),
	/// so he stays as he is, even in the air or mid-animation, and the input hooks keep the
	/// keys from the game (but for the camera's).
bool PhHoldsHarry();
	/// A puppet's render : player id's disguise, at the puppet's transform (following
	/// their pose, body), if they're a disguised prop. False : not disguised (draw the puppet).
bool PhDrawPuppetDisguise( int id, const Matrix4f& at, const PlayerSnapshot* body, void* context, void* arg );

	/// Each of Harry's ticks : no disguise or lock unless we're a prop in prop hunt, and
	/// no prop hunt in a custom level.
void PhUpdate( EIHarry* harry );
	/// A level has loaded : no disguise (each level has its own list).
void PhLevelLoaded();
	/// The game mode ends (another one chosen in F1) : we're a hunter again.
void PhExit();

	/// Harry's render : his disguise instead of him, when he has one.
void InstallHarryRenderHook();
	/// Harry's and the puppets' visibility : a disguise is seen by its own box.
void InstallDisguiseVisibilityHooks();
