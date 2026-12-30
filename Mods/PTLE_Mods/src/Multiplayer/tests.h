#pragma once

#include <stdint.h>

#include <Windows.h>


class EIHarry;
class EIEvilHarryP;
class EItemBase;
class EIProjectile;
class Vector3f;

struct DIJOYSTATE2;
struct Disguise;
struct MenuInput;
struct Peer;
struct PlayerSnapshot;


// The autotests (Debug builds only, PTLE_MP_EMBEDTESTS : see Multiplayer.h). Their
// scripts are in tests/ : autotest.cpp, and test_<name>.cpp for each test. The mod
// calls the hooks below where the tests watch or steer the game; in Release builds
// they do nothing (and g_autotest is false).


#ifdef PTLE_MP_EMBEDTESTS

extern bool g_zoneTest;
void TestZoneFrame();
bool TestLocalSkinDrawn();
struct SkinViews { int draws, off, stock; float worst; };
SkinViews TestSkinViews();   // Since the last call.
void TestSkinFault( int fault );
void TestRivalDownload( int requests );
void TestHoldSkinAction( int frames );
bool TestDownloadsAllowed();
bool TestDisclaimerBlocks( int player, bool open );
bool TestSkinError();
int TestDownloadBytes();
bool TestAwaitingConsent();
const char* TestSkinName();
void TestShare();
bool TestInvalidSkins();
int TestCharacterTriangles();
int TestRemoteTriangles( int slot );
extern bool g_autotest;   // PTLE_MP_AUTOTEST=1 : a test is running.

void EnableTests();

// Harry's tick : before the game's (the crash test), after ours (the test script).
void TestBeforeHarryTick();
void TestAfterHarryTick( EIHarry* harry );

// The renderer's view : true, the test looks from eye at target instead.
bool TestCamera( Vector3f* eye, Vector3f* target );

// The puppets.
bool TestSpawnsPuppet( const Peer* peer );          // The test spawns this one itself (not when its player arrives).
void TestFiredShot( int player, EIProjectile* shot );   // Another player's shot left their puppet.
void TestBlockedShot( const char* what, const EIProjectile* shot );   // A shown shot's hit, blast... was held back.
void TestMovePuppetTarget( Vector3f* position );    // Pinned where the test wants it, or beside Harry.
int  TestPuppetOutfit();                            // Every puppet wears this one (-1 : their own).
bool TestStallsPuppet( EIEvilHarryP* puppet );      // Its tick is skipped (as if a pitfall caught it).
bool TestSkipsPuppetAI();                           // No AI, no animation : the puppet is only placed.
bool TestHidesHarryItem( EItemBase* item );         // Harry's item isn't drawn (as with the camera in his head).
bool TestAnimSurveyOn();                            // The animation survey : the puppet plays its clip, no overlay.

// Network.
void TestCheckPacking( const PlayerSnapshot& sent );   // How much packing a snapshot loses.
void TestEnterNetwork();                               // A thread starts using the network...
void TestLeaveNetwork();                               // ...and is done with it (two at once : a bug).

// Input : in background tests, the keys and the controller come from the test.
bool TestInBackground();
bool TestPollKeyboard( void (*poll)(), uint8_t* keysNow, uint8_t* keysBefore );   // True : polled (the test's keys).
void TestSawKeys( const uint8_t* keys );
DIJOYSTATE2* TestPollGamepad( int index, DIJOYSTATE2* state );
void TestSawGamepad( const DIJOYSTATE2* state );
bool TestMenuInput( MenuInput* in, char* pasted, size_t size );   // True : the test has the mouse.

// As if another mod had changed one of the game's calls before us (PTLE_MP_BLOCKEDCALL : its address).
void TestBlocksCall();

// Hide and seek.
void TestHsTick( EIHarry* harry );
void TestHsHeardCatch( int hider, int seeker );

// Prop hunt.
const Disguise* TestDisguise();       // Harry wears this one (the disguise test's survey), or 0 : his own.
void TestDrewDisguise( int slot );    // A disguise was drawn (slot : a peer's id, or MAX_PEERS : Harry's).
void TestSawCamera( void* camera, uint32_t flags );   // A puppet's visibility was asked (the camera, its flags).

#else

#	define g_autotest false

static inline void EnableTests() { }

static inline void TestBeforeHarryTick() { }
static inline void TestAfterHarryTick( EIHarry* ) { }

static inline bool TestCamera( Vector3f*, Vector3f* ) { return false; }

static inline bool TestSpawnsPuppet( const Peer* ) { return false; }
static inline void TestFiredShot( int, EIProjectile* ) { }
static inline void TestBlockedShot( const char*, const EIProjectile* ) { }
static inline void TestMovePuppetTarget( Vector3f* ) { }
static inline int  TestPuppetOutfit() { return -1; }
static inline bool TestStallsPuppet( EIEvilHarryP* ) { return false; }
static inline bool TestSkipsPuppetAI() { return false; }
static inline bool TestHidesHarryItem( EItemBase* ) { return false; }
static inline bool TestAnimSurveyOn() { return false; }

static inline void TestCheckPacking( const PlayerSnapshot& ) { }
static inline void TestEnterNetwork() { }
static inline void TestLeaveNetwork() { }

static inline bool TestInBackground() { return false; }
static inline bool TestPollKeyboard( void (*)(), uint8_t*, uint8_t* ) { return false; }
static inline void TestSawKeys( const uint8_t* ) { }
static inline DIJOYSTATE2* TestPollGamepad( int, DIJOYSTATE2* state ) { return state; }
static inline void TestSawGamepad( const DIJOYSTATE2* ) { }
static inline bool TestMenuInput( MenuInput*, char*, size_t ) { return false; }

static inline void TestBlocksCall() { }

static inline void TestHsTick( EIHarry* ) { }
static inline void TestHsHeardCatch( int, int ) { }

static inline const Disguise* TestDisguise() { return 0; }
static inline void TestDrewDisguise( int ) { }
static inline void TestSawCamera( void*, uint32_t ) { }

#endif
