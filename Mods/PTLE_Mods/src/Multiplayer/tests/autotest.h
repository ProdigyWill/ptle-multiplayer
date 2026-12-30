#pragma once

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EItemBase.h"

#include "utils/func.h"
#include "injector/injector.hpp"

#include <Windows.h>
#include <dinput.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "Multiplayer.h"
#include "Network.h"
#include "Puppets.h"
#include "PuppetAnims.h"
#include "PuppetItems.h"
#include "PuppetFixes.h"
#include "Render.h"
#include "Outfits.h"
#include "Input.h"
#include "MenuPages.h"
#include "AnimViewer.h"
#include "Idles.h"
#include "tests.h"

#include "menu.h"
#include "net/protocol.h"
#include "net/snapshot.h"
#include "net/transport.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "emotes_data.h"


// --------------------------------------------------------------------------------
// The autotests' insides (Debug builds only; the mod itself sees tests.h). The
// test thread, the hooks and the start of every test are in tests/autotest.cpp;
// each test's steps are in tests/test_<name>.cpp. These are what they share.
// --------------------------------------------------------------------------------

#ifdef PTLE_MP_EMBEDTESTS

// Where the running test is, each Harry tick : its phase (the case of its step
// function), the step within it, when that began, and whether its picture is taken.
extern uint32_t g_firstLevelModel;          // Harry's model in the first level (the one loaded from the main menu).
extern int   g_phase;
extern DWORD g_phaseStart;
extern int   g_step;
extern bool  g_snapped;
extern bool  g_survey;                     // The level survey (PTLE_MP_SURVEY).

extern volatile LONG g_autotestDone;      // 1 = pass, 2 = fail.
extern volatile LONG g_windowFailures;    // Game window checks (always on top).

// Keys the autotest thread presses for the game.
extern volatile LONG g_holdKey;           // Virtual key the autotest thread should hold...
extern volatile LONG g_holdMs;            // ...for this long.
extern volatile LONG g_holdKey2;          // Second key held at the same time (e.g. crouch + walk).
extern volatile LONG g_holdMs2;
extern volatile LONG g_tapKey;            // Virtual key the autotest thread should tap.
extern volatile LONG g_tapLaterKey;       // ... and this one at g_tapLaterAt (GetTickCount) : the game's
extern volatile LONG g_tapLaterAt;        // tick (the test script) doesn't run while it's paused.

// Which test (EnableTests, from the PTLE_MP_*TEST variables).
extern int g_pitTest, g_iceTest, g_pauseTest, g_aimTest, g_distTest, g_hsTest, g_disguiseTest, g_hitTest;
extern int g_roomTest;                     // PTLE_MP_ROOMTEST=1 / 2 : joining another room (two games).
extern int g_levelTest;                    // PTLE_MP_LEVELTEST : a custom level (PTLE_MP_LEVELFILE).
extern int g_soakTest;                     // PTLE_MP_SOAKTEST=1 : prop hunt at random (two games or more).
extern int g_stallTest;                    // PTLE_MP_STALLTEST=1 : the game's thread stalls, the drawing one takes over the network.
extern int g_shotTest;                     // PTLE_MP_SHOTTEST=1 / 2 : other players' shots (two games).
extern int g_fullPart;                     // PTLE_MP_FULLPART=1 / 2 : only the full test's moves, or only its items.

// The puppet, as the tests place and dress it.
extern Vector3f g_puppetOffset;           // Beside Harry, this far.
extern Vector3f g_puppetPin;              // Or pinned here...
extern bool     g_puppetPinned;           // ...when this is set.
extern int g_testOutfit;                  // Every puppet wears this.
extern bool g_testStallPuppet;            // The puppet's ticks are skipped...
extern EIEvilHarryP* g_testStalled;       // ...this one's.
extern bool g_testSkipHarryItemDraw;      // Harry's item isn't drawn (as with the camera in his head).

// The input the tests stand in for.
struct TestMouse { bool active; float x, y; bool down; };
extern TestMouse g_testMouse;             // Stands in for the mouse.
extern char g_testPaste[128];             // Stands in for the clipboard.
extern volatile LONG g_testArrowFrames;   // Polls in which the game got the right arrow...
extern volatile LONG g_testHatFrames;     // ...and the d-pad.
static const int PAD_HAT = 0x20, PAD_BUTTONS = 0x30, PAD_STATE_SIZE = 0x110;
extern uint8_t g_testPad[PAD_STATE_SIZE];   // The controller's state, when g_testPadOn.
extern bool g_testPadOn;

// Hide and seek.
extern bool g_testHideReport;             // Log the hide time each second.
extern int g_testCaughtBy, g_testCaughtHider;   // The last catch heard.
extern float g_testNearestSeeker;         // This tick's nearest seeker (-1 : none shown).

// The level survey's levels (PTLE_MP_SURVEY picks the list).
struct SurveyLevel { uint32_t crc; const char* name; };
extern const SurveyLevel* SURVEY_LEVELS;
extern int NUM_SURVEY_LEVELS;

void RequestSnapshot( const char* name );   // A picture, taken on the next frame.
void SendKey( WORD vk, bool down );
void LogTelemetry( EIHarry* harry, const char* tag );   // Where the main peer's puppet and Harry are.

// Each test's steps, every Harry tick while g_phase is one of theirs.
void StepFull( EIHarry* harry, DWORD now );
void StepLevelSurvey( EIHarry* harry, DWORD now );
void StepAnimSurvey( EIHarry* harry, DWORD now );
void StepAnimViewer( EIHarry* harry, DWORD now );
void StepDeath( EIHarry* harry, DWORD now );
void StepDistance( EIHarry* harry, DWORD now );
void StepMenu( EIHarry* harry, DWORD now );
void StepOutfits( EIHarry* harry, DWORD now );
void StepIce( EIHarry* harry, DWORD now );
void StepAim( EIHarry* harry, DWORD now );
void StepPit( EIHarry* harry, DWORD now );
void StepRaft( EIHarry* harry, DWORD now );
void StepHideAndSeek( EIHarry* harry, DWORD now );
void StepDisguise( EIHarry* harry, DWORD now );
void StepHits( EIHarry* harry, DWORD now );
void StepPause( EIHarry* harry, DWORD now );
void StepRooms( EIHarry* harry, DWORD now );
void StepSoak( EIHarry* harry, DWORD now );
void StepStall( EIHarry* harry, DWORD now );

// Watches for two threads in the network at once (tests/test_stall.cpp), from the game's
// thread. slowDrawing, slowGame : how long that thread's uses are made to last (ms; the
// game's only just after Enter in the menu), so they'd meet often.
void WatchNetwork( DWORD slowDrawing, DWORD slowGame );
void NoteMenuEnter();                      // Enter was pressed in the menu.
extern volatile LONG g_netClashes;         // Times a thread came in while the other was there.
extern volatile LONG g_netDrawingUses;     // Times the drawing thread used it.
void StepCharacters( int side, DWORD now );
void StepShots( EIHarry* harry, DWORD now );
void StepLevel( EIHarry* harry, DWORD now );
void StepLevelRun( EIHarry* harry, DWORD now );
void StepLevelRunPaused();   // Every keyboard poll : the native games wait on their first screen, where Harry has no ticks.
void StepLevelMenu( EIHarry* harry, DWORD now );
void StepLevelDuo( EIHarry* harry, DWORD now );
void StepLevelFlags( EIHarry* harry, DWORD now );
void StepLevelRoom( EIHarry* harry, DWORD now );
void StepLevelMoves( EIHarry* harry, DWORD now );
void StepLevelClimb( EIHarry* harry, DWORD now );
void StepLevelWay( EIHarry* harry, DWORD now );
void StepLevelSignals( EIHarry* harry, DWORD now );
void StepLevelMusic( EIHarry* harry, DWORD now );
void StepLevelBlocked( EIHarry* harry, DWORD now );
void StepLevelBack( EIHarry* harry, DWORD now );
void StepSkinView( EIHarry* harry, DWORD now );
void StepEmotes( EIHarry* harry, DWORD now );
void StepPlayback( EIHarry* harry, DWORD now );

#endif // PTLE_MP_EMBEDTESTS
