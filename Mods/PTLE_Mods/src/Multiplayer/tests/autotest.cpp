#include "tests/autotest.h"

#include "levels/CustomLevels.h"
#include "levels/LevelClock.h"
#include "levels/LevelFile.h"


#ifdef PTLE_MP_EMBEDTESTS

// --------------------------------------------------------------------------------
// Autotest mode (environment variable PTLE_MP_AUTOTEST=1, set by whatever starts
// the test game). Presses Enter through the menus, auto-skips cutscenes,
// then runs a scripted test on the game thread, takes screenshots into
// logs\shots\ and exits the game. Normal launches are unaffected.
//
// It runs in the background : the game never takes focus, its keys come from the
// test (fed into the game's keyboard poll) and screenshots come from the window
// itself, so the computer stays usable meanwhile. PTLE_MP_FOREGROUND=1 instead
// brings the game to the front and sends real key presses (the old way).
// --------------------------------------------------------------------------------
GET_METHOD( 0x4B55F0, void, EIHarry_Teleport, EIHarry*, Matrix4f*, bool, float );

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );

static volatile LONG g_settled = 0;           // 1 = cutscene/book dismissed, game runs.

static bool g_background = false;            // Autotest without focus (see above).
static volatile uint8_t g_fakeKeys[256];      // Background : the keys the test holds (DirectInput codes).
static bool g_skipPuppetAI = false;           // true = don't run Evil Harry's own tick (no animation).
static volatile LONG g_snapPending = 0;
volatile LONG g_windowFailures = 0;    // Game window checks (always on top).
volatile LONG g_holdKey = 0;           // Virtual key the autotest thread should hold...
volatile LONG g_holdMs = 0;            // ...for this long.
volatile LONG g_holdKey2 = 0;          // Second key held at the same time (e.g. crouch + walk).
volatile LONG g_holdMs2 = 0;
volatile LONG g_tapKey = 0;            // Virtual key the autotest thread should tap.
volatile LONG g_tapLaterKey = 0;       // ... and this one at g_tapLaterAt (GetTickCount) : the game's
volatile LONG g_tapLaterAt = 0;        // tick (the test script) doesn't run while it's paused.
static char g_snapName[64];

static uint32_t AUTOTEST_LEVEL = 0x7567D75A;   // The ice test's walk : Spinja Lair (cold water just ahead).
volatile LONG g_autotestDone = 0;      // 1 = pass, 2 = fail.

int g_testOutfit = -1;                  // Every puppet wears this.
bool g_testStallPuppet = false;         // The puppet's ticks are skipped...
EIEvilHarryP* g_testStalled = 0;        // ...this one's.
bool g_testSkipHarryItemDraw = false;   // Harry's item isn't drawn (as with the camera in his head).

TestMouse g_testMouse;
char g_testPaste[128];                  // Stands in for the clipboard.
volatile LONG g_testArrowFrames = 0, g_testHatFrames = 0;   // Polls in which the game got the right arrow / the d-pad.

bool g_testHideReport = false;          // Hide and seek : log the hide time each second.
int g_testCaughtBy = -1, g_testCaughtHider = -1;   // The last catch heard.
float g_testNearestSeeker = -1.0F;      // This tick's nearest seeker (-1 : none shown).

void RequestSnapshot( const char* name )
{
	strcpy_s( g_snapName, name );
	InterlockedExchange( &g_snapPending, 1 );
}

// Saves the game's picture into logs\shots\<name>.bmp.
static void TakeSnapshot( const char* name )
{
	if ( !*((HWND*) HWND_GAME_WINDOW) || !g_logDir[0] ) return;
	if ( !g_background ) { GrabScreen( name ); return; }
	if ( !HookPresent() ) { mp_log( "[AT] Screenshot %s skipped : no Direct3D device yet.\n", name ); return; }
	strcpy_s( g_grabName, name );
	ResetEvent( g_grabDone );
	InterlockedExchange( &g_grabRequested, 1 );
	if ( WaitForSingleObject( g_grabDone, 3000 ) != WAIT_OBJECT_0 ) {
		InterlockedExchange( &g_grabRequested, 0 );
		mp_log( "[AT] Screenshot %s skipped : no frame presented.\n", name );
	}
}

// Same patch as CheatLab's "Auto Skip Cutscene".
static void EnableAutoSkipCutscenes()
{
	static float skipTime = 0.1F;
	injector::MakeJMP( 0x42FE93, 0x42FF45 );
	injector::WriteMemory( 0x42FE84, &skipTime, true );
}

// Brings the game back in front (a click elsewhere steals focus mid-test) and
// waits up to a second for it. Keys are only ever sent to the game itself.
static bool EnsureGameFocus( HWND wnd )
{
	if ( g_background ) return true;   // Keys reach the game whatever is in front.
	for ( int i = 0; i < 10 && !GameHasFocus(); i++ ) {
		// Windows ignores SetForegroundWindow from a background thread unless it
		// shares input with the current foreground window, so attach briefly.
		DWORD fgThread = GetWindowThreadProcessId( GetForegroundWindow(), 0 );
		DWORD me = GetCurrentThreadId();
		bool attached = fgThread && fgThread != me && AttachThreadInput( me, fgThread, TRUE );
		BringWindowToTop( wnd );
		SetForegroundWindow( wnd );
		if ( attached ) AttachThreadInput( me, fgThread, FALSE );
		Sleep( 100 );
	}
	return GameHasFocus();
}



static char g_levelFile[MAX_PATH];                // PTLE_MP_LEVELFILE : the custom level to go to (none : the game's own).
bool g_autotest = false;                       // PTLE_MP_AUTOTEST=1 (see the autotest section).

// Animation survey (PTLE_MP_ANIMSURVEY=1) : every clip loaded on Harry and on Evil
// Harry, played in turn on the puppet (which then stops copying Harry's pose), each
// filmed in a few cropped frames (logs\shots\anim_<n>_f<k>.bmp).
static bool g_animSurvey = false;
static int g_crashTest = 0;                       // PTLE_MP_CRASHTEST=av|div|stack : the autotest crashes the game (the crash logger's test).
int g_pitTest = 0;                        // PTLE_MP_PITTEST=1 : Harry walks into Crash Site's pitfall, the puppet right behind him; 2 : the puppet (ahead of him) goes in alone, as another player's does.
int g_iceTest = 0;                         // PTLE_MP_ICETEST=1 : the autotest puts the puppet in "thrown from water"; 2 : walks Harry (and the puppet) into Spinja Lair's cold water. PTLE_MP_ICEALLOW=1 : let it freeze, as before the fix.

int g_pauseTest = 0;   // PTLE_MP_PAUSETEST=1 : (two games) Harry runs, the game is paused mid-run for 8 s, then goes on; 2 : watches the other.
static int g_raftTest = 0;    // PTLE_MP_RAFTTEST=1 : Spinja Lair's wading water, the raft out, Harry turns paddling one side : the puppet must face as he does.
int g_aimTest = 0;   // 2 : with the raft out instead (Down looks from Harry's head, the raft isn't drawn).
// PTLE_MP_AIMTEST=1 : the autotest holds Down (first-person look) with the puppet ahead, to check its tag.
int g_distTest = 0;                        // PTLE_MP_DISTTEST=1 : the autotest moves the puppet away, to see how far it's drawn; two games : 2 runs away, 3 watches. PTLE_MP_FADEALLOW=1 : puppets fade as before.
static int g_emoteTest = 0;                       // PTLE_MP_EMOTETEST=1 : emotes, one game.
int g_roomTest = 0;                        // PTLE_MP_ROOMTEST=1 / 2 : joining another room (two games).
static int g_characterTest = 0;
static bool g_skinViewTest = false;               // PTLE_MP_SKINVIEWTEST=1 : a custom skin, running, aiming and in the Great Tree's opening.
int g_soakTest = 0;                        // PTLE_MP_SOAKTEST=1 : prop hunt played at random (two games or more).
int g_stallTest = 0;                       // PTLE_MP_STALLTEST=1 : the game's thread stalls, the drawing one takes over the network.
int g_shotTest = 0;                        // PTLE_MP_SHOTTEST=1 : fires a sling rock and a TNT; 2 : sees them, unhurt (two games).
int g_fullPart = 0;                        // PTLE_MP_FULLPART=1 : the full test's moves only; 2 : its items only (two games at once : quicker).
int g_hsTest = 0;                          // PTLE_MP_HSTEST=1 : hide and seek, one game (role, hide time).
uint32_t g_firstLevelModel = 0;                  // Harry's model in the first level (the one loaded from the main menu).
int g_hitTest = 0;                         // PTLE_MP_HITTEST=1 : prop hunt's hits, two games : the prop; 2 : the hunter.
int g_disguiseTest = 0;                    // PTLE_MP_DISGUISETEST=1 : prop hunt's disguises; 2 : the level's objects, each worn; 3 : only those not in its list.
static bool g_skinTest = false;                  // PTLE_MP_SKINTEST=1 : the autotest puts each outfit's model on the puppet.
static bool g_menuTest = false;                  // PTLE_MP_MENUTEST=1 : the autotest drives the menu (F1).
static bool g_viewerTest = false;                // PTLE_MP_VIEWERTEST=1 : the autotest drives the animation viewer.
static bool g_deathTest = false;                 // PTLE_MP_DEATHTEST=1 : the autotest kills Harry beside his puppet.
static bool g_delayTest = false;                 // PTLE_MP_DELAYTEST=1 : the Auto playback delay.

uint8_t g_testPad[PAD_STATE_SIZE];
bool g_testPadOn = false;

bool g_puppetPinned = false;
Vector3f g_puppetPin = { 0, 0, 0 };
Vector3f g_puppetOffset = { 0, 0, 0 };



static const DWORD AUTOTEST_MENU_TIMEOUT_MS  = 180000;
static const DWORD SETTLE_MS                 = 4000;     // After arriving in the test level, before the puppet spawns (the level's own start is skipped by then).
static DWORD AUTOTEST_TOTAL_TIMEOUT_MS = 360000;   // Longer for the level survey.

// Level survey (PTLE_MP_SURVEY=1) : instead of the scripted test, visit these levels
// and spawn Evil Harry beside Harry in each, to see where his model loads and draws.
bool g_survey = false;
bool g_zoneTest = false;
static const SurveyLevel SURVEY_ALL[] = {
	{ 0x7A9B3870, "a55_jungle_trail" },
	{ 0xEE8F6900, "a03_crash_site" },
	{ 0x07ECCC35, "a05_mama_oullo_tower" },
	{ 0x05AA726C, "b05_native_village" },
	{ 0x72AD42FA, "b04_st_claire_night" },
	{ 0x0C1C3E47, "b09_renegade_fort" },
	{ 0x8147EA91, "s06_copacanti_lake" },
	{ 0x1553BBE1, "s50_penguin_den" },
	{ 0x907C492B, "c53_mountain_overlook" },
	{ 0xEA667977, "c07_abandoned_cavern" },
	{ 0x93F89D45, "a53_gates_of_el_dorado" },
	{ 0x0081082C, "a01_chameleon_temple" },
};
// PTLE_MP_SURVEY=2 : only these (a small level, then the big ones where name tags were off).
static const SurveyLevel SURVEY_BIG[] = {
	{ 0x7A9B3870, "a55_jungle_trail" },
	{ 0x07ECCC35, "a05_mama_oullo_tower" },
	{ 0x3292B6C9, "great_tree" },
	{ 0x69F0CDE2, "battered_bridge" },
	{ 0xCD944049, "butterfly_glade" },
	{ 0x62548B77, "white_valley" },
};
// PTLE_MP_SURVEY=3 : every level with water, as William listed them after the
// 2026-11-14 playtest (name tags flickered on the Great Tree and were gone in Jungle
// Canyon). Water may draw the scene a second time for its reflection; see
// tests/water-levels.md.
static const SurveyLevel SURVEY_WATER[] = {
	{ 0x0EF63551, "m05_bittenbinders_camp" },
	{ 0xCD944049, "b62_butterfly_glade" },
	{ 0x8B372E42, "s57_cavern_lake" },
	{ 0x8147EA91, "s06_copacanti_lake" },
	{ 0x3E7EE822, "s60_ekkeko_ice_cavern" },
	{ 0xECC9D759, "b03_flooded_courtyard" },
	{ 0x3292B6C9, "a202_great_tree" },
	{ 0xDEDA69BC, "a100_jungle_canyon" },
	{ 0x619E1126, "save_a3_ladder_of_miles" },
	{ 0x07ECCC35, "a05_mama_oullo_tower" },
	{ 0x1B8833D3, "s58_mountain_sled_run" },   // Water at the very end only.
	{ 0x1553BBE1, "s50_penguin_den" },
	{ 0x7652BAFC, "s14_spinja_lair" },
	{ 0xBA9370DF, "b63_st_claire_day" },
	{ 0x72AD42FA, "b04_st_claire_night" },
	{ 0xE6B9138A, "b52_twin_outposts" },
	{ 0x9D6149E1, "c06_underground_dam" },
	{ 0x6F498BBD, "s04_viracocha_monoliths" },
	{ 0x62548B77, "s51_white_valley" },
};
const SurveyLevel* SURVEY_LEVELS = SURVEY_ALL;
int NUM_SURVEY_LEVELS = sizeof(SURVEY_ALL) / sizeof(SURVEY_ALL[0]);


void SendKey( WORD vk, bool down )
{
	if ( g_background ) { g_fakeKeys[KeyToDIK( vk )] = down ? 0x80 : 0; return; }
	INPUT in; ZeroMemory( &in, sizeof(in) );
	in.type = INPUT_KEYBOARD;
	in.ki.wScan = (WORD) MapVirtualKeyA( vk, MAPVK_VK_TO_VSC );
	in.ki.dwFlags = KEYEVENTF_SCANCODE | (down ? 0 : KEYEVENTF_KEYUP);
	if ( vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT ) in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
	SendInput( 1, &in, sizeof(INPUT) );
}

static void TapKey( WORD vk )
{
	if ( g_background ) {
		SendKey( vk, true );
		Sleep( 100 );
		SendKey( vk, false );
		return;
	}
	INPUT in[2]; ZeroMemory( in, sizeof(in) );
	WORD scan = (WORD) MapVirtualKeyA( vk, MAPVK_VK_TO_VSC );
	in[0].type = INPUT_KEYBOARD;
	in[0].ki.wScan = scan;
	DWORD ext = (vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) ? KEYEVENTF_EXTENDEDKEY : 0;
	in[0].ki.dwFlags = KEYEVENTF_SCANCODE | ext;
	in[1] = in[0];
	in[1].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP | ext;

	SendInput( 1, &in[0], sizeof(INPUT) );
	Sleep( 100 );
	SendInput( 1, &in[1], sizeof(INPUT) );
}


int   g_phase      = -1;
DWORD g_phaseStart = 0;
int   g_step       = 0;
bool  g_snapped    = false;

// Every Harry tick : the start of every test (to the test level, settled, the
// puppet spawned), then the test's own steps (tests/test_*.cpp).
static void AutotestStep( EIHarry* harry )
{
	// The step state the tests share (autotest.h).
	int&   phase      = g_phase;
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;


	static uint32_t lastLevel = 0;
	static DWORD lastTelemetry = 0, firstTick = 0;
	static int ticksThisSecond = 0;
	static DWORD secondStart = 0;
	static Matrix4f base;

	if ( g_autotestDone ) return;

	DWORD now = GetTickCount();
	if ( !firstTick ) { firstTick = now; secondStart = now; phaseStart = now; }

	// Tick rate, logged once.
	if ( secondStart ) {
		ticksThisSecond++;
		if ( now - secondStart >= 1000 ) {
			mp_log( "[AT] Harry ticks per second : %d\n", ticksThisSecond );
			secondStart = 0;
		}
	}

	if ( MainPeer()->puppet.beast && now - lastTelemetry >= 500 ) {
		LogTelemetry( harry, "tele" );
		lastTelemetry = now;
	}

	if ( g_survey && phase == -1 && g_settled ) { phase = 100; phaseStart = now; step = 0; }

	switch ( phase )
	{

	case -1:  // Go to an open level (same call as the Gizmod "Go to" menu).
		if ( !g_settled ) { phaseStart = now; break; }
		if ( AUTOTEST_LEVEL == 0 ) {
			mp_log( "[AT] Testing in the start level 0x%.8X.\n", Gizmod::getCurrentLevelCRC() );
			phase = 0; phaseStart = now - 1000;   // Already settled : shorter wait.
			break;
		}
		if ( now - phaseStart < 1000 ) break;
		g_firstLevelModel = harry->m_modelCRC;
		mp_log( "[AT] Going to level 0x%.8X (from level 0x%.8X).\n", AUTOTEST_LEVEL, Gizmod::getCurrentLevelCRC() );
		if ( !g_levelFile[0] ) ScheduleWorldLoad( (void*) 0x917028, AUTOTEST_LEVEL, false );
		else if ( StartCustomLevel( g_levelFile ) ) AUTOTEST_LEVEL = PlayingLevel()->base;
		else { InterlockedExchange( &g_autotestDone, 2 ); break; }
		phase = -2; phaseStart = now; lastLevel = Gizmod::getCurrentLevelCRC();
		break;

	case -2:  // Wait for it to load.
		if ( Gizmod::getCurrentLevelCRC() == AUTOTEST_LEVEL ) {
			mp_log( "[AT] Arrived in level 0x%.8X.\n", AUTOTEST_LEVEL );
			phase = 0; phaseStart = now;
		}
		else if ( now - phaseStart > 60000 ) {
			mp_log( "[AT] FAIL : still in level 0x%.8X after 60s.\n", Gizmod::getCurrentLevelCRC() );
			InterlockedExchange( &g_autotestDone, 2 );
		}
		break;

	case 0:   // Let the level settle (cutscenes are auto-skipped).
		if ( now - phaseStart < SETTLE_MS ) break;
		LogTelemetry( harry, "before spawn" );
		RequestSnapshot( "01_before_spawn" );
		base = harry->m_rigidBodyMatrix;
		g_skipPuppetAI = false;
		mp_log( "[AT] Hop test runs with the puppet's AI tick ENABLED (animation test).\n" );
		SpawnPuppet( MainPeer() );
		if ( !MainPeer()->puppet.beast ) {
			mp_log( "[AT] FAIL : puppet did not spawn.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return;
		}
		if ( g_levelTest ) { phase = 2000; phaseStart = now; step = 0; break; }
		if ( g_animSurvey ) { phase = 200; phaseStart = now; step = 0; break; }
		if ( g_viewerTest ) { phase = 300; phaseStart = now; step = 0; break; }
		if ( g_menuTest ) { phase = 600; phaseStart = now; step = 0; break; }
		if ( g_skinTest ) { phase = 700; phaseStart = now; step = 0; break; }
		if ( g_hsTest ) { phase = g_hsTest >= 2 ? 1210 : 1200; phaseStart = now; step = 0; break; }
		if ( g_roomTest ) { phase = 1230; phaseStart = now; step = 0; break; }
		if ( g_soakTest ) { phase = 1250; phaseStart = now; step = 0; break; }
		if ( g_stallTest ) { phase = 1240; phaseStart = now; step = 0; break; }
		if ( g_characterTest ) { phase = 1800; phaseStart = now; step = 0; break; }
		if ( g_skinViewTest ) { phase = 1900; phaseStart = now; step = 0; break; }
		if ( g_shotTest ) { phase = 1700; phaseStart = now; step = 0; break; }
		if ( g_disguiseTest ) { phase = 1500; phaseStart = now; step = 0; break; }
		if ( g_hitTest ) { phase = 1600; phaseStart = now; step = 0; break; }
		if ( g_emoteTest ) { phase = 1300; phaseStart = now; step = 0; break; }
		if ( g_distTest ) { phase = 500; phaseStart = now; step = 0; break; }
		if ( g_aimTest ) { phase = 900; phaseStart = now; step = 0; break; }
		if ( g_deathTest ) { phase = 400; phaseStart = now; step = 0; break; }
		if ( g_delayTest ) { phase = 1400; phaseStart = now; step = 0; break; }
		if ( g_pitTest ) { phase = 1000; phaseStart = now; step = 0; break; }
		if ( g_iceTest ) { phase = 800; phaseStart = now; step = 0; break; }
		if ( g_raftTest ) { phase = 1100; phaseStart = now; step = 0; break; }
		if ( g_pauseTest ) { phase = 1220; phaseStart = now; step = 0; break; }
		phase = g_fullPart == 2 ? 8 : 7; phaseStart = now; step = 0; snapped = false;   // Roll, collision (open space), circle, walk, jumps, items.
		break;










	// The tests' own steps (tests/test_*.cpp).
	case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8:
		StepFull( harry, now );
		break;
	case 100: case 101: case 102:
		StepLevelSurvey( harry, now );
		break;
	case 200: case 201: case 202:
		StepAnimSurvey( harry, now );
		break;
	case 300:
		StepAnimViewer( harry, now );
		break;
	case 400:
		StepDeath( harry, now );
		break;
	case 500:
		StepDistance( harry, now );
		break;
	case 600:
		StepMenu( harry, now );
		break;
	case 700:
		StepOutfits( harry, now );
		break;
	case 800:
		StepIce( harry, now );
		break;
	case 900:
		StepAim( harry, now );
		break;
	case 1000:
		StepPit( harry, now );
		break;
	case 1100:
		StepRaft( harry, now );
		break;
	case 1200: case 1210:
		StepHideAndSeek( harry, now );
		break;
	case 1220:
		StepPause( harry, now );
		break;
	case 1230:
		StepRooms( harry, now );
		break;
	case 1240:
		StepStall( harry, now );
		break;
	case 1250:
		StepSoak( harry, now );
		break;
	case 1800:
		StepCharacters( g_characterTest, now );
		break;
	case 1700:
		StepShots( harry, now );
		break;
	case 1900:
		StepSkinView( harry, now );
		break;
	case 2000:
		StepLevel( harry, now );
		break;
	case 1300:
		StepEmotes( harry, now );
		break;
	case 1400:
		StepPlayback( harry, now );
		break;
	case 1500:
		StepDisguise( harry, now );
		break;
	case 1600:
		StepHits( harry, now );
		break;
	}
}


static void QuitGame( UINT code )
{
	mp_log( "[MP] The game is closing (exit code %u).\n", code );
	LeaveRoom();
	g_origExitProcess( code );
}

static DWORD WINAPI AutotestThread( void* )
{
	DWORD start = GetTickCount();
	mp_log( "[AT] Autotest mode on.\n" );

	HWND wnd = 0;
	while ( !(wnd = *((HWND*) HWND_GAME_WINDOW)) || (g_background && !IsWindowVisible( wnd )) ) {
		if ( GetTickCount() - start > 60000 ) {
			mp_log( "[AT] FAIL : game window never appeared.\n" );
			QuitGame( 2 );
		}
		Sleep( 200 );
	}
	if ( g_background ) {
		// Behind every other window, without activating it : it keeps rendering.
		SetWindowPos( wnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE );
		mp_log( "[AT] Running in the background (game window behind the others, keys fed to it directly).\n" );
	}
	Sleep( 3000 );

	// Menus : keep pressing Enter until Harry starts ticking.
	int presses = 0;
	while ( g_harryTicks == 0 ) {
		if ( GetTickCount() - start > AUTOTEST_MENU_TIMEOUT_MS ) {
			TakeSnapshot( "fail_menu_timeout" );
			mp_log( "[AT] FAIL : never reached gameplay after %d Enter presses.\n", presses );
			QuitGame( 2 );
		}
		if ( presses % 2 == 0 ) {
			char name[32];
			sprintf_s( name, "menu_%02d", presses );
			TakeSnapshot( name );
		}
		if ( EnsureGameFocus( wnd ) ) {
			// Title screen wants Esc ("Press [Esc] to Begin"), menus want Enter.
			// Esc again every 10 presses in case we fell back to the title.
			WORD key = (presses % 10 == 0) ? VK_ESCAPE : VK_RETURN;
			TapKey( key );
			mp_log( "[AT] Pressed %s (#%d).\n", key == VK_ESCAPE ? "Esc" : "Enter", presses );
			presses++;
		}
		else if ( presses % 5 == 0 ) {
			// Never inject keys into another application.
			mp_log( "[AT] Game isn't the active window, not pressing Enter (click the game window).\n" );
		}
		Sleep( 1500 );
	}
	mp_log( "[AT] Gameplay reached after %d Enter presses (%.1fs).\n", presses, (GetTickCount() - start) / 1000.0F );

	// Make sure the game runs freely before the script starts : while a menu or the
	// journal is open Harry doesn't tick, so a stalled tick count means press Esc.
	// (The randomizer's start area plays no cutscene; others are auto-skipped.)
	Sleep( 1000 );
	for ( int attempt = 0; ; attempt++ ) {
		LONG t0 = g_harryTicks;
		Sleep( 1000 );
		LONG rate = g_harryTicks - t0;
		mp_log( "[AT] Harry ticks in the last second : %ld.\n", rate );
		if ( rate >= 30 ) break;
		if ( attempt >= 5 ) {
			TakeSnapshot( "fail_not_settled" );
			mp_log( "[AT] FAIL : game still not running freely.\n" );
			QuitGame( 2 );
		}
		char name[32];
		sprintf_s( name, "settle_stalled_%d", attempt );
		TakeSnapshot( name );
		if ( g_background || GameHasFocus() ) { TapKey( VK_ESCAPE ); mp_log( "[AT] Game looks paused, pressed Esc.\n" ); }
		Sleep( 1500 );
	}
	TakeSnapshot( "settle_2_free" );
	InterlockedExchange( &g_settled, 1 );
	mp_log( "[AT] Game runs freely, starting the test script.\n" );
	// The WindowedMode mod keeps the game from staying above every other window.
	bool topmost = (GetWindowLongA( wnd, GWL_EXSTYLE ) & WS_EX_TOPMOST) != 0;
	mp_log( "[AT] Game window always on top : %s.\n", topmost ? "yes (WRONG)" : "no (ok)" );
	if ( topmost ) InterlockedIncrement( &g_windowFailures );

	// The scripted part runs on the game thread (AutotestStep). Service screenshots
	// and key holds.
	WORD heldKey = 0, heldKey2 = 0;
	DWORD releaseAt = 0, releaseAt2 = 0;
	while ( g_autotestDone == 0 ) {
		if ( g_tapLaterKey && (LONG) (GetTickCount() - (DWORD) g_tapLaterAt) >= 0 ) InterlockedExchange( &g_tapKey, InterlockedExchange(&g_tapLaterKey, 0) );
		if ( g_pauseTest == 1 ) {   // While paused, the script doesn't run : what Harry and the sending do, from here.
			static DWORD lastLog = 0;
			static LONG ticksWas = 0, sentWas = 0;
			if ( GetTickCount() - lastLog >= 100 ) {
				lastLog = GetTickCount();
				LONG ticks = g_harryTicks, sent = (LONG) g_netStats.sent;
				if ( ticks != ticksWas || sent != sentWas || g_tapLaterKey ) mp_log( "[AT] Pause : Harry ticks %ld (+%ld), sent %ld (+%ld).\n", ticks, ticks - ticksWas, sent, sent - sentWas );
				ticksWas = ticks; sentWas = sent;
			}
		}
		LONG tap = InterlockedExchange( &g_tapKey, 0 );
		if ( tap ) {
			if ( EnsureGameFocus( wnd ) ) TapKey( (WORD) tap );
			else mp_log( "[AT] Game isn't the active window, not tapping key 0x%X.\n", tap );
		}

		LONG k = InterlockedExchange( &g_holdKey, 0 );
		if ( k && !heldKey ) {
			if ( EnsureGameFocus( wnd ) ) {
				SendKey( (WORD) k, true );
				heldKey = (WORD) k;
				releaseAt = GetTickCount() + g_holdMs;
			}
			else {
				mp_log( "[AT] Game isn't the active window, not holding key 0x%X.\n", k );
			}
		}
		if ( heldKey && (GetTickCount() >= releaseAt || (!g_background && !GameHasFocus())) ) {
			SendKey( heldKey, false );
			heldKey = 0;
		}

		LONG k2 = InterlockedExchange( &g_holdKey2, 0 );
		if ( k2 && !heldKey2 && EnsureGameFocus( wnd ) ) {
			SendKey( (WORD) k2, true );
			heldKey2 = (WORD) k2;
			releaseAt2 = GetTickCount() + g_holdMs2;
		}
		if ( heldKey2 && (GetTickCount() >= releaseAt2 || (!g_background && !GameHasFocus())) ) {
			SendKey( heldKey2, false );
			heldKey2 = 0;
		}

		if ( GetTickCount() - start > AUTOTEST_TOTAL_TIMEOUT_MS ) {
			TakeSnapshot( "fail_total_timeout" );
			mp_log( "[AT] FAIL : test script timed out.\n" );
			QuitGame( 2 );
		}
		if ( InterlockedExchange( &g_snapPending, 0 ) ) {
			TakeSnapshot( g_snapName );
		}
		Sleep( 30 );
	}

	if ( heldKey ) SendKey( heldKey, false );
	if ( InterlockedExchange( &g_snapPending, 0 ) ) TakeSnapshot( g_snapName );
	LogNetStats();
	mp_log( "[AT] %s\n", g_autotestDone == 1 ? "RESULT : PASS" : "RESULT : FAIL" );
	Sleep( 300 );
	QuitGame( g_autotestDone == 1 ? 0 : 2 );
	return 0;
}

// Where the main peer's puppet and Harry are.
void LogTelemetry( EIHarry* harry, const char* tag )
{
	Peer* peer = MainPeer();
	if ( !peer->puppet.beast ) {
		mp_log( "[AT] %s harry (%.1f, %.1f, %.1f), no puppet\n", tag, harry->m_position.x, harry->m_position.y, harry->m_position.z );
		return;
	}

	EIEvilHarryP* b = peer->puppet.beast;
	const Matrix4f& w = b->m_worldMatrix;
	mp_log( "[AT] %s beast world (%.1f, %.1f, %.1f), anim layer %d, moving %d, speed %.3f, heading %.0f\n", tag,
		w.data[3][0], w.data[3][1], w.data[3][2], b->m_animIndex,
		(int) peer->puppet.moving, peer->puppet.moveSpeed, peer->puppet.heading * 180.0F / MP_PI );
	const Vector3f& r = b->m_scale;
	mp_log( "[AT] %s harry (%.1f, %.1f, %.1f) puppet (%.1f, %.1f, %.1f) scale (%.2f, %.2f, %.2f) matrix (%.1f, %.1f, %.1f) state %d\n", tag,
		harry->m_position.x, harry->m_position.y, harry->m_position.z,
		b->EICharacter::m_position.x, b->EICharacter::m_position.y, b->EICharacter::m_position.z,
		r.x, r.y, r.z,
		b->m_transformMatrix.data[3][0], b->m_transformMatrix.data[3][1], b->m_transformMatrix.data[3][2],
		b->m_stateIndexCurrent );
}

// How much packing a matrix loses (logs the worst ones).
static void CheckPacking( const PlayerSnapshot& sent, const char* what, int index, const Matrix4f& m, bool perAxis = false )
{
	if ( !IsSaneMatrix(m) ) return;   // Sent as nothing.

	float err = PackingError( m, perAxis );
	if ( err <= g_netStats.maxPackingError ) return;

	g_netStats.maxPackingError = err;
	if ( err < 0.01F ) return;

	const float (*a)[4] = m.data;
	mp_log( "[NET] Packing loses %.4f on %s %d (held item %d, drawn %d) : (%.3f %.3f %.3f) (%.3f %.3f %.3f) (%.3f %.3f %.3f) t (%.3f %.3f %.3f)\n",
		err, what, index, sent.heldItem, sent.drawnSlot, a[0][0], a[0][1], a[0][2], a[1][0], a[1][1], a[1][2], a[2][0], a[2][1], a[2][2], a[3][0], a[3][1], a[3][2] );
}

// PTLE_MP_CRASHTEST : the crash logger's test.
#pragma optimize( "", off )
static int CrashTestRecurse( int depth )
{
	volatile char room[4096];
	room[0] = (char) depth;
	return CrashTestRecurse( depth + 1 ) + room[0];
}
static void RunCrashTest()
{
	mp_log( "[AT] Crash test %d : crashing now.\n", g_crashTest );
	if ( g_crashTest == 1 ) *(volatile int*) 0x3B7FB1B1 = 1;
	if ( g_crashTest == 2 ) { volatile int zero = 0; volatile int x = 1 / zero; (void) x; }
	if ( g_crashTest == 3 ) CrashTestRecurse( 0 );
}
#pragma optimize( "", on )


//
// Hooks (see tests.h).
//

void TestBeforeHarryTick()
{
	if ( g_crashTest && g_harryTicks == 300 )
		RunCrashTest();
}

void TestAfterHarryTick( EIHarry* harry )
{
	if ( g_autotest )
		AutotestStep( harry );
}

bool TestSpawnsPuppet( const Peer* peer )
{
	// The two-game tests leave it to the game, as in play.
	return g_autotest && peer == MainPeer() && g_pitTest < 4 && g_distTest < 2 && g_hsTest < 2 && !g_hitTest && !g_shotTest && !g_soakTest && !g_characterTest && g_levelTest < 11;
}

void TestMovePuppetTarget( Vector3f* position )
{
	if ( g_puppetPinned ) {
		*position = g_puppetPin;
		return;
	}
	position->x += g_puppetOffset.x;
	position->y += g_puppetOffset.y;
	position->z += g_puppetOffset.z;
}

int TestPuppetOutfit()
{
	return g_testOutfit;
}

bool TestStallsPuppet( EIEvilHarryP* puppet )
{
	return g_testStallPuppet && puppet == g_testStalled;
}

bool TestSkipsPuppetAI()
{
	return g_skipPuppetAI;
}

bool TestHidesHarryItem( EItemBase* item )
{
	return g_testSkipHarryItemDraw && item->m_harry == Gizmod::getHarry();
}

bool TestAnimSurveyOn()
{
	return g_animSurvey;
}

void TestCheckPacking( const PlayerSnapshot& sent )
{
	if ( !g_autotest ) return;

	for ( int i = 0; i < sent.bones; i++ )
		CheckPacking( sent, "bone", i, sent.pose[i] );
	CheckPacking( sent, "right hand", 0, sent.handR );
	CheckPacking( sent, "left hand", 0, sent.handL );
	for ( int i = 0; i < sent.itemBones; i++ )
		CheckPacking( sent, "item bone", i, sent.itemPose[i], true );
}

bool TestInBackground()
{
	return g_background;
}

bool TestPollKeyboard( void (*poll)(), uint8_t* keysNow, uint8_t* keysBefore )
{
	if ( !g_background ) return false;

	uint8_t before[256];
	memcpy( before, keysNow, sizeof(before) );
	poll();
	memcpy( keysBefore, before, sizeof(before) );   // Not cleared : held keys stay held.
	for ( int i = 0; i < 256; i++ )
		keysNow[i] = g_fakeKeys[i];
	StepLevelRunPaused();
	return true;
}

void TestSawKeys( const uint8_t* keys )
{
	if ( (keys[0xC8] | keys[0xD0] | keys[0xCB] | keys[0xCD]) & 0x80 )   // An arrow.
		InterlockedIncrement( &g_testArrowFrames );
}

DIJOYSTATE2* TestPollGamepad( int index, DIJOYSTATE2* state )
{
	if ( !g_testPadOn || index != 0 ) return state;

	// As the game does : the last state kept, then the new one.
	uint8_t* now = (uint8_t*) (0x940B78 + index * PAD_STATE_SIZE);
	memcpy( (void*) (0x940DA8 + index * PAD_STATE_SIZE), now, PAD_STATE_SIZE );
	memcpy( now, g_testPad, PAD_STATE_SIZE );
	return (DIJOYSTATE2*) now;
}

void TestSawGamepad( const DIJOYSTATE2* state )
{
	if ( LOWORD(state->rgdwPOV[0]) != 0xFFFF )   // The d-pad.
		InterlockedIncrement( &g_testHatFrames );
}

bool TestMenuInput( MenuInput* in, char* pasted, size_t size )
{
	if ( in->accept ) NoteMenuEnter();
	if ( g_testPaste[0] ) {
		strcpy_s( pasted, size, g_testPaste );
		g_testPaste[0] = 0;
		in->pasted = pasted;
	}
	if ( !g_testMouse.active ) return false;

	in->mouseX = g_testMouse.x;
	in->mouseY = g_testMouse.y;
	in->mouseInside = true;
	in->mouseDown = g_testMouse.down;
	return true;
}

// A failed assertion (Debug builds) goes to the log and ends the game : its box would come
// up over the player's own windows, and the test wait for someone to click it.
static int __cdecl NoteAssertion( int type, char* message, int* result )
{
	if ( type == _CRT_WARN ) return FALSE;
	mp_log( "[AT] ASSERTION : %s\n", message );
	mp_log( "[AT] RESULT : FAIL\n" );
	TerminateProcess( GetCurrentProcess(), 3 );
	return TRUE;
}

void EnableTests()
{
	char env[8] = { 0, };
	if ( !GetEnvironmentVariableA("PTLE_MP_AUTOTEST", env, sizeof(env)) || env[0] != '1' ) return;

	g_autotest = true;
	_CrtSetReportHook2( _CRT_RPTHOOK_INSTALL, &NoteAssertion );
	g_background = !(GetEnvironmentVariableA( "PTLE_MP_FOREGROUND", env, sizeof(env) ) && env[0] == '1');
	g_puppetOffset.x = 6.0F;   // Stand beside Harry, so screenshots show whether it follows.
	g_showList = true;         // Screenshots show the player list.
	EnableAutoSkipCutscenes();
	if ( GetEnvironmentVariableA("PTLE_MP_TESTOUTFIT", env, sizeof(env)) ) {   // The outfit Harry starts with.
		g_myOutfit = atoi( env );
		ApplyMyOutfit();
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_CRASHTEST", env, sizeof(env) ) ) {
		g_crashTest = strcmp( env, "div" ) == 0 ? 2 : strcmp( env, "stack" ) == 0 ? 3 : 1;
		mp_log( "[AT] Crash test (%s).\n", env );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_ICETEST", env, sizeof(env) ) && env[0] >= '1' && env[0] <= '3' ) {
		g_iceTest = env[0] - '0';
		if ( g_iceTest >= 2 ) AUTOTEST_LEVEL = 0x7652BAFC;   // Spinja Lair.
		g_allowPuppetFreeze = GetEnvironmentVariableA( "PTLE_MP_ICEALLOW", env, sizeof(env) ) && env[0] == '1';
		mp_log( "[AT] Ice test%s.\n", g_allowPuppetFreeze ? " (puppets may freeze)" : "" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_PITTEST", env, sizeof(env) ) && env[0] >= '1' && env[0] <= '5' ) {
		g_pitTest = env[0] - '0';
		AUTOTEST_LEVEL = 0xEE8F6900;   // Crash Site : a pitfall just ahead of the start (Harry walks down -Y into it).
		g_puppetOffset.x = 0.0F;       // Where Harry was (a quarter second ago), as another player's.
		if ( g_pitTest == 2 ) g_puppetOffset.y = -45.0F;   // Ahead of him : it reaches the pit, he doesn't.
		mp_log( "[AT] Pitfall test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_PAUSETEST", env, sizeof(env) ) && (env[0] == '1' || env[0] == '2') ) {
		g_pauseTest = env[0] - '0';
		mp_log( "[AT] Pause test (%s).\n", g_pauseTest == 1 ? "pausing" : "watching" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_RAFTTEST", env, sizeof(env) ) && env[0] == '1' ) {
		g_raftTest = 1;
		AUTOTEST_LEVEL = 0x7652BAFC;   // Spinja Lair : Harry wades in on arrival.
		mp_log( "[AT] Raft test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_FULLPART", env, sizeof(env) ) && (env[0] == '1' || env[0] == '2') ) {
		g_fullPart = env[0] - '0';
		mp_log( "[AT] Full test, %s only.\n", g_fullPart == 1 ? "the moves" : "the items" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_DEATHTEST", env, sizeof(env) ) && env[0] == '1' ) {
		g_deathTest = true;
		mp_log( "[AT] Death test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_DELAYTEST", env, sizeof(env) ) && env[0] == '1' ) {
		g_delayTest = true;
		mp_log( "[AT] Playback delay test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_AIMTEST", env, sizeof(env) ) && (env[0] == '1' || env[0] == '2') ) {
		g_aimTest = env[0] - '0';
		mp_log( "[AT] Aim test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_DISTTEST", env, sizeof(env) ) && env[0] >= '1' && env[0] <= '3' ) {
		g_distTest = env[0] - '0';
		g_allowPuppetFade = GetEnvironmentVariableA( "PTLE_MP_FADEALLOW", env, sizeof(env) ) && env[0] == '1';
		{ char lv[16] = { 0, }; if ( GetEnvironmentVariableA( "PTLE_MP_LEVEL", lv, sizeof(lv) ) ) AUTOTEST_LEVEL = strtoul( lv, 0, 16 ); }   // Another level (its CRC, hex).
		mp_log( "[AT] Distance test.\n" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_EMOTETEST", env, sizeof(env) ) && env[0] >= '1' && env[0] <= '9' ) {
		g_emoteTest = env[0] - '0';
		mp_log( "[AT] Emote test %d.\n", g_emoteTest );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_ROOMTEST", env, sizeof(env)) && (env[0] == '1' || env[0] == '2') ) {
		g_roomTest = env[0] - '0';
		mp_log( "[AT] Room test %d.\n", g_roomTest );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_SOAKTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_soakTest = 1;
		AUTOTEST_LEVEL = 0xEA667977;   // Abandoned Cavern : it has disguises.
		mp_log( "[AT] Soak test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_STALLTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_stallTest = 1;
		mp_log( "[AT] Stall test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_CHARACTERTEST", env, sizeof(env)) && (env[0] == '1' || env[0] == '2') ) {
		g_characterTest = env[0] - '0';
		g_puppetOffset.x = 3.0F;
	}
	if ( GetEnvironmentVariableA("PTLE_MP_LEVELTEST", env, sizeof(env)) && atoi( env ) > 0 ) {
		g_levelTest = atoi( env );
		AUTOTEST_LEVEL = g_levelTest == 7 || g_levelTest == 21 ? 0x93F89D45 : 0xCFD2FE10;   // Gates of El Dorado (it starts from there, and nobody hurts him), or Pusca's arena.
		char look[16];
		if ( g_levelTest == 1 && GetEnvironmentVariableA( "PTLE_MP_LEVEL", look, sizeof(look) ) ) AUTOTEST_LEVEL = strtoul( look, 0, 16 );   // Another of the game's own, to look at (its CRC).
		GetEnvironmentVariableA( g_levelTest == 8 || g_levelTest == 9 ? "PTLE_MP_COURSE" : "PTLE_MP_LEVELFILE", g_levelFile, sizeof(g_levelFile) );
		if ( GetEnvironmentVariableA( "PTLE_MP_CLOCKSHIFT", env, sizeof(env) ) ) g_testClockShift = atoi( env );   // As if this computer's clock were that far off (ms).
		mp_log( "[AT] Custom level test %d (%s).\n", g_levelTest, g_levelFile[0] ? g_levelFile : "the game's own level" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_SKINVIEWTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_skinViewTest = true;
		g_showList = false;
		mp_log( "[AT] Skin view test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_SHOTTEST", env, sizeof(env)) && (env[0] == '1' || env[0] == '2') ) {
		g_shotTest = env[0] - '0';
		mp_log( "[AT] Shot test %d (%s).\n", g_shotTest, g_shotTest == 1 ? "fires" : "watches" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_HITTEST", env, sizeof(env) ) && (env[0] == '1' || env[0] == '2') ) {
		g_hitTest = env[0] - '0';
		AUTOTEST_LEVEL = 0xEA667977;   // Abandoned Cavern : it has disguises.
		mp_log( "[AT] Hit test %d (%s).\n", g_hitTest, g_hitTest == 1 ? "the prop" : "the hunter" );
	}
	if ( GetEnvironmentVariableA( "PTLE_MP_DISGUISETEST", env, sizeof(env) ) && (env[0] >= '1' && env[0] <= '3') ) {
		g_disguiseTest = env[0] - '0';
		{ char lv[16] = { 0, }; if ( GetEnvironmentVariableA( "PTLE_MP_LEVEL", lv, sizeof(lv) ) ) AUTOTEST_LEVEL = strtoul( lv, 0, 16 ); }   // Its level (its CRC, hex).
		mp_log( "[AT] Disguise test %d.\n", g_disguiseTest );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_HSTEST", env, sizeof(env)) && env[0] >= '1' && env[0] <= '9' ) {
		g_hsTest = env[0] - '0';
		g_testHideReport = true;
		mp_log( "[AT] Hide and seek test %d.\n", g_hsTest );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_SKINTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_skinTest = true;
		g_showList = false;
		g_myOutfit = 1;   // Nicole, chosen before the first level loads (as in Multiplayer.ini).
		ApplyMyOutfit();
		mp_log( "[AT] Outfit test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_MENUTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_menuTest = true;
		g_showList = false;
		mp_log( "[AT] Menu test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_VIEWERTEST", env, sizeof(env)) && env[0] == '1' ) {
		g_viewerTest = true;
		mp_log( "[AT] Animation viewer test.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_ANIMSURVEY", env, sizeof(env)) && env[0] == '1' ) {
		g_animSurvey = true;
		g_puppetOffset.x = 6.0F;   // Placed beside Harry, from the camera, when the survey starts.
		AUTOTEST_TOTAL_TIMEOUT_MS = 3600000;
		mp_log( "[AT] Animation survey mode.\n" );
	}
	if ( GetEnvironmentVariableA("PTLE_MP_LEVELPART", env, sizeof(env)) && strcmp( env, "0" ) == 0 ) AUTOTEST_TOTAL_TIMEOUT_MS = 900000;   // A whole level.
	if ( GetEnvironmentVariableA("PTLE_MP_ZONETEST", env, sizeof(env)) && env[0] == '1' ) {
		g_survey = true;
		g_zoneTest = true;
	}
	if ( GetEnvironmentVariableA("PTLE_MP_SURVEY", env, sizeof(env)) && (env[0] == '1' || env[0] == '2' || env[0] == '3') ) {
		g_survey = true;
		if ( env[0] == '2' ) { SURVEY_LEVELS = SURVEY_BIG; NUM_SURVEY_LEVELS = sizeof(SURVEY_BIG) / sizeof(SURVEY_BIG[0]); }
		if ( env[0] == '3' ) { SURVEY_LEVELS = SURVEY_WATER; NUM_SURVEY_LEVELS = sizeof(SURVEY_WATER) / sizeof(SURVEY_WATER[0]); }
		AUTOTEST_TOTAL_TIMEOUT_MS = 1200000;
		mp_log( "[AT] Level survey mode.\n" );
	}

	CreateThread( 0, 0, AutotestThread, 0, 0, 0 );
}


#endif // PTLE_MP_EMBEDTESTS
