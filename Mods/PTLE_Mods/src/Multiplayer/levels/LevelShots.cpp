#include "LevelShots.h"

#include "LevelFile.h"
#include "LevelSignals.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EIPlayer.h"
#include "ptle/math/Vector3f.h"
#include "utils/func.h"

#include <Windows.h>

#include <math.h>


// Black bars above and below, as CameraStartWideScreen and CameraEndWideScreen (the scripts' own) do.
static void** const RENDERER = (void**) 0x90F0AC;
GET_METHOD( 0x471830, void, Renderer_StartWideScreen, void* );
GET_METHOD( 0x471930, void, Renderer_EndWideScreen, void*, bool );

// As a cutscene of the game's begins and ends : no hearts and no items on the screen (0x910C1C), and the buttons
// go to it instead of to Harry. (Whose they are is a pile : the last one to ask has them.)
GET_FUNC( 0x53E970, void, TakeControls );
GET_FUNC( 0x53E9D0, void, GiveControlsBack );

// The buttons, as the last one to ask has them, and whether one of an action's has just been pressed.
static uint8_t** const CONTROLLER = (uint8_t**) 0x9200EC;
static const uint32_t  CONTROLS_NOW = 0x10;
static const int       SKIP_CINEMATIC = 0x22;
GET_METHOD( 0x662EA0, bool, Controls_JustPressed, void*, int );

static EItemBase* g_aimedWith = 0;      // What he aimed with as the shot began.

static bool g_was[MAX_SHOTS];       // Its signal was on at the last tick.
static bool g_shown[MAX_SHOTS];     // He has seen it.
static bool g_waits[MAX_SHOTS];     // Another one is still shown.
static int  g_showing = -1;         // Which one is.

// For the thread that draws.
static SRWLOCK   g_lock = SRWLOCK_INIT;
static bool      g_on = false;
static LevelShot g_shot;
static uint32_t  g_since = 0;


void ForgetShown()
{
	EndLevelShot();
	for ( int i = 0; i < MAX_SHOTS; i++ ) g_was[i] = g_shown[i] = g_waits[i] = false;
}

static void SetShot( const LevelShot* shot )
{
	AcquireSRWLockExclusive( &g_lock );
	g_on = shot != 0;
	if ( shot ) g_shot = *shot;
	g_since = GetTickCount();
	ReleaseSRWLockExclusive( &g_lock );
}

// The mark for aiming stands in the world, and is drawn for as long as he aims : in a shot too. So he
// lowers what he aims with, and takes it up again afterwards.
static void StopAiming()
{
	static const short SLING_AIM = 19, OTHER_AIM = 17;

	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || g_aimedWith || (harry->m_stateID != SLING_AIM && harry->m_stateID != OTHER_AIM) ) return;
	g_aimedWith = harry->m_inventory->m_itemInHandNext;
	harry->m_inventory->m_itemInHandNext = 0;
}

static void AimAgain()
{
	EIHarry* harry = Gizmod::getHarry();
	if ( harry && g_aimedWith && !harry->m_inventory->m_itemInHandNext ) harry->m_inventory->m_itemInHandNext = g_aimedWith;
}

static void BeginShot( const CustomLevel& level, int index )
{
	g_showing      = index;
	g_shown[index] = true;
	g_waits[index] = false;
	SetShot( &level.shots[index] );
	Renderer_StartWideScreen( *RENDERER );
	TakeControls();
	StopAiming();
	mp_log( "[LV] Shot %d, for \"%s\".\n", index + 1, level.signals[level.shots[index].signal[0]].name.c_str() );
}

void EndLevelShot()
{
	if ( g_showing < 0 ) return;
	g_showing = -1;
	SetShot( 0 );
	Renderer_EndWideScreen( *RENDERER, false );
	GiveControlsBack();
	g_aimedWith = 0;
}

static bool HasCome( const LevelShot& shot )
{
	for ( int signal : shot.signal )
		if ( signal >= 0 && SignalAge( signal ) < shot.afterSeconds ) return false;
	return true;
}

// With the button that skips the game's own cutscenes. (Not one that was pressed just as this one began.)
static bool IsSkipped()
{
	static const uint32_t TOO_SOON_MS = 250;

	uint8_t* const controller = *CONTROLLER;
	void* const    controls   = controller ? *(void**) (controller + CONTROLS_NOW) : 0;
	const uint32_t age        = GetTickCount() - g_since;
	if ( !controls || !Controls_JustPressed( controls, SKIP_CINEMATIC ) || age < TOO_SOON_MS ) return false;
	mp_log( "[LV] Shot %d skipped after %u ms.\n", g_showing + 1, age );
	return true;
}

void LevelShotsTick( const CustomLevel& level )
{
	if ( g_showing >= 0 && (GetTickCount() - g_since >= (uint32_t) (level.shots[g_showing].seconds * 1000.0F) || IsSkipped()) ) {
		const int then = level.shots[g_showing].then;
		AimAgain();
		EndLevelShot();
		if ( then >= 0 ) GiveSignal( then );
	}
	for ( int i = 0; i < (int) level.shots.size(); i++ ) {
		const LevelShot& shot = level.shots[i];
		const bool on  = HasCome( shot );
		const bool now = on && !g_was[i];
		g_was[i] = on;
		if ( now && g_shown[i] && shot.then >= 0 ) GiveSignal( shot.then );
		if ( now && !g_shown[i] ) g_waits[i] = true;
		if ( g_waits[i] && g_showing < 0 ) BeginShot( level, i );
	}
}

bool LevelShotShown()
{
	AcquireSRWLockShared( &g_lock );
	const bool on = g_on;
	ReleaseSRWLockShared( &g_lock );
	return on;
}

bool LevelShotCamera( Vector3f* eye, Vector3f* target )
{
	AcquireSRWLockShared( &g_lock );
	const bool on        = g_on;
	const LevelShot shot = g_shot;
	const uint32_t since = g_since;
	ReleaseSRWLockShared( &g_lock );
	if ( !on ) return false;

	float share = (GetTickCount() - since) / 1000.0F / shot.seconds;
	if ( share > 1.0F ) share = 1.0F;
	share = 0.5F - 0.5F * cosf( share * MP_PI );
	eye->x = shot.eye[0] + (shot.to[0] - shot.eye[0]) * share;
	eye->y = shot.eye[1] + (shot.to[1] - shot.eye[1]) * share;
	eye->z = shot.eye[2] + (shot.to[2] - shot.eye[2]) * share;
	target->x = shot.target[0];
	target->y = shot.target[1];
	target->z = shot.target[2];
	return true;
}
