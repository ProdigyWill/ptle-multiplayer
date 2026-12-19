// Prop hunt's disguises (PTLE_MP_DISGUISETEST=1) : a prop's disguise drawn for Harry and
// for his puppet, the keys that choose it and lock him in place.
// PTLE_MP_DISGUISETEST=2 : the level's objects (the survey for the disguise lists) :
// Harry wears each drawable model below the size limit for a picture.
// tools/contact-sheet.py puts the pictures on one sheet.

#include "tests/autotest.h"

#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/DisguiseBrowser.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERModel.h"
#include "ptle/ERLevel.h"
#include "ptle/types/types.h"
#include "ptle/containers/HashMap/HashMap.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );


static Disguise g_testDisguise;
static bool g_testDisguiseOn = false;
static int g_disguiseDraws[MAX_PEERS + 1];

const Disguise* TestDisguise()
{
	return g_testDisguiseOn ? &g_testDisguise : 0;
}

void TestDrewDisguise( int slot )
{
	if ( slot >= 0 && slot <= MAX_PEERS ) g_disguiseDraws[slot]++;
}


// --------------------------------------------------------------------------------
// The survey (2).
// --------------------------------------------------------------------------------

static const float SURVEY_MAX_SIZE = 30.0F;   // A model's size (LevelModel).

static LevelModel g_models[256];
static int g_numModels = 0;

static void ListModels( EIHarry* harry )
{
	g_numModels = ListLevelModels( g_models, 256, harry->m_position );
	mp_log( "[AT] Disguise survey : level 0x%.8X (%s) has %d models.\n", Gizmod::getCurrentLevelCRC(), LevelName( Gizmod::getCurrentLevelCRC() ), g_numModels );
	for ( int i = 0; i < g_numModels; i++ ) {
		const LevelModel& s = g_models[i];
		mp_log( "[AT] Disguise survey : %2d : model 0x%.8X x %3d, size %6.2f, height %6.2f, nearest %6.1f, %-20s%s\n", i, s.crc, s.count, s.size, s.height, s.nearest, s.type, s.drawable ? "" : " (not drawn by the level)" );
	}
}

static void StepSurvey( EIHarry* harry, DWORD now )
{
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int model = 0, drawsBefore = 0;

	if ( step == 0 ) {
		if ( t < 3000 ) return;
		ListModels( harry );
		g_puppetOffset.x = 60.0F;   // The puppet out of the pictures.
		model = 0;
		step = 1; phaseStart = now;
		return;
	}
	if ( model >= g_numModels ) {
		g_testDisguiseOn = false;
		mp_log( "[AT] Disguise survey : done.\n" );
		InterlockedExchange( &g_autotestDone, 1 );
		return;
	}
	const LevelModel& s = g_models[model];
	if ( step == 1 ) {   // Wear it.
		if ( !s.drawable || s.size >= SURVEY_MAX_SIZE ) { model++; return; }
		g_testDisguise.level = Gizmod::getCurrentLevelCRC();
		g_testDisguise.model = s.crc;
		g_testDisguise.scale = 1.0F;
		g_testDisguise.lift  = 0.0F;
		g_testDisguise.name  = "survey";
		g_testDisguiseOn = true;
		drawsBefore = g_disguiseDraws[MAX_PEERS];
		step = 2; phaseStart = now;
	}
	else if ( step == 2 && t >= 1200 ) {   // Its picture.
		char shot[64];
		sprintf_s( shot, "disguise_survey_%02d_%.8X", model, s.crc );
		RequestSnapshot( shot );
		mp_log( "[AT] Disguise survey : %2d : model 0x%.8X drawn %d times as Harry.\n", model, s.crc, g_disguiseDraws[MAX_PEERS] - drawsBefore );
		mp_log( "[AT] Disguise survey shot %s : x %d, size %.1f, height %.1f, %s\n", shot, s.count, s.size, s.height, s.type );
		step = 3; phaseStart = now;
	}
	else if ( step == 3 && t >= 300 ) {
		model++;
		step = 1; phaseStart = now;
	}
}


// --------------------------------------------------------------------------------
// The steps.
// --------------------------------------------------------------------------------

static const uint32_t OTHER_LEVEL = 0x7652BAFC;   // Spinja Lair : no disguises (too few objects).

// Which way the camera looks (degrees, about the vertical).
static float CameraYaw()
{
	return atan2f( g_cameraWorld.data[0][1], g_cameraWorld.data[0][0] ) * 57.29578F;
}

// The controller's L1 (the swap button) held, then the d-pad (hundredths of a degree).
static void PadStep( int step, DWORD t, DWORD from, int hat, int* next )
{
	if ( t < from ) return;
	if ( step == 0 ) g_testPad[PAD_BUTTONS + g_swapButton] = 0x80;
	if ( step == 1 ) *(DWORD*) (g_testPad + PAD_HAT) = hat;
	if ( step == 2 ) *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF;
	if ( step == 3 ) g_testPad[PAD_BUTTONS + g_swapButton] = 0;
	(*next)++;
}

// The two crates used to keep the same lighting, from the far side of the cavern.
// Ask the level what light there is at each crate and check what Render used.
GET_METHOD( 0x639820, void, SampleLights, void*, EIStaticModel*, const Vector3f*, bool );

static bool LitAtDisguise( int slot )
{
	const Disguise* disguise = PhMyDisguise();
	if ( !disguise ) return false;
	bool passable;
	EIStaticModel* model = PlacedDisguise( slot, *disguise, passable );
	if ( !model || !model->bool0 ) return false;

	const AABB& b = model->m_bounds;
	Vector3f centre;
	centre.x = (b.m_min.x + b.m_max.x) * 0.5F;
	centre.y = (b.m_min.y + b.m_max.y) * 0.5F;
	centre.z = (b.m_min.z + b.m_max.z) * 0.5F;
	float sample[32] = {};
	SampleLights( sample, model, &centre, false );
	const float* lights = (const float*) ((const uint8_t*) model + 0x160);
	for ( int i = 0; i < 28; i++ ) {
		if ( i % 4 == 3 ) continue;   // Only the three colour or direction components.
		if ( fabsf( sample[i] - lights[i] ) > 0.02F ) return false;
	}
	return true;
}

void StepDisguise( EIHarry* harry, DWORD now )
{
	if ( g_disguiseTest == 2 ) {
		StepSurvey( harry, now );
		return;
	}

	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int failures = 0, sub = 0, harryDraws = 0, puppetDraws = 0;
	static Vector3f from;
	static Matrix4f pose;
	static float camYaw, camMost;
	struct Local {
		static void Check( const char* what, bool ok ) { mp_log( "[AT] Disguise : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; }
		static float Moved( EIHarry* h, const Vector3f& a ) { const float dx = h->m_position.x - a.x, dy = h->m_position.y - a.y; return sqrtf( dx * dx + dy * dy ); }
	};
	const int me = g_transport ? g_transport->PlayerId() : -1;
	const int puppet = MainPeer()->id;

	switch ( step ) {
	case 0:   // A prop in prop hunt, the controller ready.
		if ( t < 3000 ) break;
		g_gameMode = MODE_PROP_HUNT;
		HsSetRole( ROLE_HIDER );
		Local::Check( "a prop starts as Harry", g_phDisguise == NO_DISGUISE && PhMyDisguise() == 0 );
		Local::Check( "Abandoned Cavern has disguises", NumDisguises( Gizmod::getCurrentLevelCRC() ) >= 2 );
		memset( g_testPad, 0, sizeof(g_testPad) );
		for ( int i = 0; i < 4; i++ ) *(DWORD*) (g_testPad + PAD_HAT + 4 * i) = 0xFFFFFFFF;
		g_testPadOn = true;
		sub = 0; step = 1; phaseStart = now;
		break;

	case 1:   // L1 + right : the first disguise. With JoyToKey the d-pad comes as keys too
		      // (numpad 5 + Right, the item keys) : the game gets neither (no item comes out).
		if ( sub == 1 && t >= 300 ) { InterlockedExchange( &g_testArrowFrames, 0 ); SendKey( VK_NUMPAD5, true ); SendKey( VK_RIGHT, true ); }
		if ( sub == 2 && t >= 600 ) { SendKey( VK_RIGHT, false ); SendKey( VK_NUMPAD5, false ); }
		PadStep( sub, t, 300 * sub, 9000, &sub );
		if ( sub < 4 || t < 2500 ) break;
		mp_log( "[AT] Disguise : L1 + d-pad and its keys : the game got the arrow in %d polls.\n", g_testArrowFrames );
		Local::Check( "L1 + d-pad, as keys too (JoyToKey) : the game doesn't get them", g_testArrowFrames == 0 );
		harryDraws = g_disguiseDraws[MAX_PEERS];
		puppetDraws = g_disguiseDraws[puppet];
		mp_log( "[AT] Disguise : me %d, the puppet's player %d; drawn as Harry %d times, as the puppet %d.\n", me, puppet, harryDraws, puppetDraws );
		Local::Check( "L1 + right : the first disguise", g_phDisguise == 0 );
		Local::Check( "drawn instead of Harry", harryDraws > 20 );
		Local::Check( "the room hears it", me >= 0 && g_players[me].disguise == 0 && g_players[me].mode == MODE_PROP_HUNT );
		Local::Check( "the puppet is drawn as it too", puppetDraws > 20 );
		Local::Check( "the crate is lit at Harry", LitAtDisguise( MAX_PEERS ) );
		Local::Check( "the crate is lit at the puppet", LitAtDisguise( puppet ) );
		RequestSnapshot( "disguise_1_first" );
		RequestPlayEmote( FindEmoteByName( "Jig" ) );   // (Refused : checked next step.)
		sub = 0; step = 2; phaseStart = now;
		break;

	case 2:   // Left Shift + Left : back to Harry; again : the last one.
		if ( t == 0 ) break;
		if ( t >= 100 && t < 200 ) SendKey( VK_LSHIFT, true );
		if ( t >= 300 && t < 400 ) SendKey( VK_LEFT, true );
		if ( t >= 600 && t < 700 ) SendKey( VK_LEFT, false );
		if ( t < 1500 ) break;
		if ( sub == 0 ) {
			Local::Check( "a prop can't emote", !g_emoteState.active );
			Local::Check( "Left Shift + Left : back to Harry", g_phDisguise == NO_DISGUISE );
			sub = 1;
		}
		if ( t >= 1600 && t < 1700 ) SendKey( VK_LEFT, true );
		if ( t >= 1900 && t < 2000 ) SendKey( VK_LEFT, false );
		if ( t >= 2200 && t < 2300 ) SendKey( VK_LSHIFT, false );
		if ( t < 3000 ) break;
		Local::Check( "and Left again : the last one", g_phDisguise == NumDisguises( Gizmod::getCurrentLevelCRC() ) - 1 );
		RequestSnapshot( "disguise_2_last" );
		sub = 0; step = 3; phaseStart = now;
		break;

	case 3:   // L1 + up : locked.
		PadStep( sub, t, 300 * sub, 0, &sub );
		if ( sub < 4 || t < 1500 ) break;
		Local::Check( "L1 + up : locked", g_phLocked );
		PhCycleDisguise( -1, "test" );   // Porcupine crate : a long name beside the padlock.
		from = harry->m_position;
		InterlockedExchange( &g_holdMs, 1200 ); InterlockedExchange( &g_holdKey, 'W' );
		step = 4; phaseStart = now;
		break;

	case 4:
		if ( t < 2000 ) break;
		mp_log( "[AT] Disguise : W held while locked : moved %.2f.\n", Local::Moved( harry, from ) );
		Local::Check( "locked : W doesn't move Harry", Local::Moved( harry, from ) < 0.5F );
		RequestSnapshot( "disguise_3_locked" );
		sub = 0; step = 5; phaseStart = now;
		break;

	case 5:   // L1 + up again : free.
		PadStep( sub, t, 300 * sub, 0, &sub );
		if ( sub < 4 || t < 1500 ) break;
		Local::Check( "L1 + up again : free", !g_phLocked );
		sub = 0; step = 20; phaseStart = now;
		break;

	case 6:   // Free : W moves him. Then a hunter : no disguise.
		if ( t < 2000 ) break;
		mp_log( "[AT] Disguise : W held, free : moved %.2f.\n", Local::Moved( harry, from ) );
		Local::Check( "free : W moves Harry, disguised", Local::Moved( harry, from ) > 1.0F && g_phDisguise != NO_DISGUISE );
		HsSetRole( ROLE_SEEKER );
		step = 7; phaseStart = now;
		break;

	case 20:   // A jump, locked on its way up : Harry stays there, in the air, his pose still.
		if ( t < 1000 ) break;
		if ( sub == 0 ) { InterlockedExchange( &g_holdMs, 300 ); InterlockedExchange( &g_holdKey, VK_NUMPAD2 ); sub = 1; break; }   // Jump (numpad 2).
		{   // A little after he leaves the ground (on his way up).
			static DWORD airborne = 0;
			if ( harry->m_onGround ) airborne = 0;
			else if ( !airborne ) airborne = now;
			if ( (!airborne || now - airborne < 150) && t < 4000 ) break;
		}
		PhToggleLock( "test" );
		from = harry->m_position;
		pose = g_local.pose[1];
		mp_log( "[AT] Disguise : locked mid-jump at height %.2f (%s).\n", harry->m_position.z, harry->m_onGround ? "ground" : "air" );
		Local::Check( "locked in the air", g_phLocked && !harry->m_onGround );
		RequestSnapshot( "disguise_5_midair" );
		sub = 0; step = 21; phaseStart = now;
		break;

	case 21:
		if ( t < 1500 ) break;
		{
			const float dz = harry->m_position.z - from.z;
			const bool still = memcmp( &pose, &g_local.pose[1], sizeof(pose) ) == 0;
			mp_log( "[AT] Disguise : 1.5 s locked : moved %.2f, %.2f up, pose %s.\n", Local::Moved( harry, from ), dz, still ? "still" : "moving" );
			Local::Check( "locked mid-jump : Harry stays in the air", Local::Moved( harry, from ) < 0.05F && fabsf( dz ) < 0.05F && !harry->m_onGround );
			Local::Check( "locked mid-jump : his pose stays", still );
		}
		RequestSnapshot( "disguise_6_midair_camera" );
		sub = 0; step = 22; phaseStart = now;
		break;

	case 22:   // Free : he falls and lands.
		if ( t < 300 ) break;
		if ( g_phLocked ) PhToggleLock( "test" );
		if ( t < 2300 ) break;
		mp_log( "[AT] Disguise : free again : %.2f up from the lock, %s.\n", harry->m_position.z - from.z, harry->m_onGround ? "ground" : "air" );
		Local::Check( "free again : Harry lands", harry->m_onGround && harry->m_position.z < from.z );
		from = harry->m_position;
		InterlockedExchange( &g_holdMs, 1200 ); InterlockedExchange( &g_holdKey, 'W' );
		step = 6; phaseStart = now;
		break;

	case 7:   // A prop again, disguised, then another level.
		if ( t < 500 ) break;
		Local::Check( "a hunter : no disguise", g_phDisguise == NO_DISGUISE && !g_phLocked );
		HsSetRole( ROLE_HIDER );
		PhCycleDisguise( 1, "test" );
		g_testPadOn = false;
		mp_log( "[AT] Disguise : going to Spinja Lair, disguised.\n" );
		ScheduleWorldLoad( (void*) 0x917028, OTHER_LEVEL, false );
		step = 8; phaseStart = now;
		break;

	case 8:   // Arrived : no disguise, none to choose.
		if ( Gizmod::getCurrentLevelCRC() != OTHER_LEVEL || harry->m_world == 0 ) {
			if ( t > 60000 ) { Local::Check( "Spinja Lair loads", false ); step = 9; }
			break;
		}
		if ( t < 5000 ) break;
		Local::Check( "another level : no disguise", g_phDisguise == NO_DISGUISE );
		PhCycleDisguise( 1, "test" );
		Local::Check( "a level with no list : nothing to choose", g_phDisguise == NO_DISGUISE );
		sub = 0; step = 30; phaseStart = now;
		break;

	case 30:   // The camera turns (numpad 7 : L2, the camera's key), free, then locked too.
	case 31:
		if ( sub == 0 ) {
			if ( step == 31 ) PhToggleLock( "test" );
			sub = 1;
		}
		if ( t >= 500 && sub == 1 ) {
			camYaw = CameraYaw();
			camMost = 0.0F;
			InterlockedExchange( &g_holdMs, 800 ); InterlockedExchange( &g_holdKey, VK_NUMPAD7 );
			sub = 2;
		}
		if ( sub == 2 ) {
			float turned = fabsf( CameraYaw() - camYaw );
			if ( turned > 180.0F ) turned = 360.0F - turned;
			camMost = max( camMost, turned );
		}
		if ( t < 1600 ) break;
		mp_log( "[AT] Disguise : %s, numpad 7 (L2) held : the camera turned %.1f degrees.\n", g_phLocked ? "locked" : "free", camMost );
		Local::Check( step == 30 ? "free : L2 turns the camera" : "locked : L2 still turns the camera", camMost > 10.0F && g_phLocked == (step == 31) );
		if ( step == 31 ) {
			PhToggleLock( "test" );
			step = 9;
		}
		else step = 31;
		sub = 0; phaseStart = now;
		break;

	case 9:   // The disguise browser (F9) : Harry wears the level's models, ] the next.
		g_gameMode = MODE_OFF;
		InterlockedIncrement( &g_reqBrowser );
		step = 10; phaseStart = now;
		break;

	case 10:
		if ( t < 1000 ) break;
		{
			static uint32_t first = 0;
			const Disguise* d = BrowsedDisguise();
			if ( !first ) {
				Local::Check( "F9 : the browser, Harry wears a model", d != 0 && PhMyDisguise() == d );
				first = d ? d->model : 1;
				RequestSnapshot( "disguise_4_browser" );
				InterlockedIncrement( &g_reqNext );
				break;
			}
			if ( t < 2000 ) break;
			Local::Check( "] : another model", d != 0 && d->model != first );
		}
		InterlockedIncrement( &g_reqBrowser );
		step = 11; phaseStart = now;
		break;

	case 11:
		if ( t < 1000 ) break;
		Local::Check( "F9 again : closed, Harry is himself", BrowsedDisguise() == 0 && PhMyDisguise() == 0 );
		InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
