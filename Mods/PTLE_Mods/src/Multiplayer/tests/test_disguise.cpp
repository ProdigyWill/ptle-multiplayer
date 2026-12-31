// Prop hunt's disguises (PTLE_MP_DISGUISETEST=1) : a prop's disguise drawn for Harry and
// for his puppet, the keys that choose it and lock him in place.
// PTLE_MP_DISGUISETEST=2 : the level's objects (the survey for the disguise lists) :
// Harry wears each drawable model below the size limit for a picture.
// tools/contact-sheet.py puts the pictures on one sheet.
// PTLE_MP_DISGUISETEST=3 : the same for the models not in the level's list yet, each at
// its own size, then scaled to fit the picture.

#include "tests/autotest.h"

#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Placement.h"
#include "gamemodes/PropHunt/PropHelp.h"
#include "gamemodes/PropHunt/DisguiseBrowser.h"

#include "Input.h"
#include "MenuPages.h"
#include "menu.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERModel.h"
#include "ptle/ERLevel.h"
#include "ptle/types/types.h"
#include "ptle/containers/HashMap/HashMap.h"

#include <vector>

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

static const float SURVEY_MAX_SIZE = 120.0F;   // A model's size (LevelModel).
static const float SURVEY_FIT_SIZE = 20.0F;    // Scaled to this, a model fits the picture.

static bool IsListed( uint32_t level, uint32_t model )
{
	for ( int i = 0; i < NumDisguises( level ); i++ )
		if ( GetDisguise( level, i )->model == model ) return true;
	return false;
}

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
		const bool skip = g_disguiseTest == 3 && IsListed( Gizmod::getCurrentLevelCRC(), s.crc );
		if ( !s.drawable || s.size >= SURVEY_MAX_SIZE || skip ) { model++; return; }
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
	else if ( step == 3 && t >= 300 && g_disguiseTest == 3 ) {   // Again, to fit the picture.
		g_testDisguise.scale = SURVEY_FIT_SIZE / max( s.size, 0.1F );
		step = 4; phaseStart = now;
	}
	else if ( step == 4 && t >= 500 ) {
		char shot[64];
		sprintf_s( shot, "disguise_fit_%02d_%.8X", model, s.crc );
		RequestSnapshot( shot );
		step = 5; phaseStart = now;
	}
	else if ( (step == 3 || step == 5) && t >= 300 ) {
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

// The placed copy of our disguise in slot : which way it faces, and where it is from
// its player (base).
struct Placed { bool found; float yaw, x, y, z; };

static Placed PlacedNow( int slot, const Matrix4f& base )
{
	Placed p = {};
	bool passable;
	const Disguise* disguise = PhMyDisguise();
	EIStaticModel* model = disguise ? PlacedDisguise( slot, *disguise, passable ) : 0;
	if ( !model ) return p;

	p.found = true;
	p.yaw   = FacingOf( model->m_worldTransform );
	p.x     = model->m_worldTransform.data[3][0] - base.data[3][0];
	p.y     = model->m_worldTransform.data[3][1] - base.data[3][1];
	p.z     = model->m_worldTransform.data[3][2] - base.data[3][2];
	return p;
}

static float DegreesApart( float a, float b )
{
	return WrapAngle( a - b ) * 57.29578F;
}

// The level's nearest wall from Harry, 2 units up.
struct Wall { float x, y, away; };   // Its direction, and how far (1000 : none).
GET_METHOD( 0x6291A0, bool, WorldSegment, ERLevel*, uint32_t*, Vector3f*, Vector3f*, void* );

static float WallAway( EIHarry* harry, float x, float y )
{
	const float* at = harry->m_transformMatrix.data[3];
	Vector3f start = { at[0], at[1], at[2] + 2.0F };
	Vector3f end   = { at[0] + x * 100.0F, at[1] + y * 100.0F, start.z };
	float hit[32] = {};   // The fraction first (Collision.cpp, Intersection).
	return WorldSegment( harry->m_world, &harry->m_collisionFilter, &start, &end, hit ) ? hit[0] * 100.0F : 1000.0F;
}

static Wall NearestWall( EIHarry* harry )
{
	Wall best = { 1.0F, 0.0F, 1000.0F };
	for ( int i = 0; i < 72; i++ ) {
		const float a = i * 0.0872665F;
		const Wall w = { cosf( a ), sinf( a ), WallAway( harry, cosf( a ), sinf( a ) ) };
		if ( w.away < best.away ) best = w;
	}
	return best;
}

// Steps 40 .. 52 : a locked prop turned, moved, raised and sunk, then let go. True when done.
static bool StepPlacement( EIHarry* harry, DWORD now, int puppetId, int& failures )
{
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int sub = 0;
	static Placed mine, theirs;      // At the start of the step.
	static Vector3f from;
	static float walked[2], kept;
	static Wall wall;
	static Matrix4f saved;
	EIEvilHarryP* beast = g_peers[puppetId].puppet.beast;
	auto Check = [&]( const char* what, bool ok ) {
		mp_log( "[AT] Placement : %s : %s\n", what, ok ? "ok" : "WRONG" );
		if ( !ok ) failures++;
	};
	if ( !beast ) { Check( "the puppet is there", false ); return true; }

	const Placed me  = PlacedNow( MAX_PEERS, harry->m_transformMatrix );
	const Placed him = PlacedNow( puppetId, beast->m_transformMatrix );
	auto Next = [&]() {
		mine = me;
		theirs = him;
		from = harry->m_position;
		sub = 0;
		phaseStart = now;
		step++;
	};
	auto Moved = [&]() { return fabsf( harry->m_position.x - from.x ) + fabsf( harry->m_position.y - from.y ); };

	switch ( step ) {
	case 40:   // Harry walks (W), to compare with later. Then locked, W still held : it doesn't move the prop.
		if ( sub == 0 ) { from = harry->m_position; SendKey( 'W', true ); sub = 1; }
		if ( t < 600 ) break;
		if ( sub == 1 ) {
			walked[0] = harry->m_position.x - from.x;
			walked[1] = harry->m_position.y - from.y;
			SendKey( VK_LSHIFT, true );
			PhToggleLock( "test" );
			sub = 2;
		}
		if ( t < 1400 ) break;
		if ( sub == 2 ) {
			Check( "both copies are placed", me.found && him.found );
			Check( "locked while walking : the held key doesn't move the prop", PhMyPlacement().x == 0.0F && PhMyPlacement().y == 0.0F );
			SendKey( 'W', false );
			SendKey( VK_LSHIFT, false );
			sub = 3;
		}
		if ( t < 1800 ) break;
		Next();
		break;

	case 41:   // A tap of the d-pad : a little turn.
		if ( sub == 0 ) { *(DWORD*) (g_testPad + PAD_HAT) = 27000; sub = 1; }
		if ( sub == 1 && t >= 100 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF; sub = 2; }
		if ( t < 1200 ) break;
		{
			const float a = DegreesApart( me.yaw, mine.yaw ), b = DegreesApart( him.yaw, theirs.yaw );
			mp_log( "[AT] Placement : a tap turned it %.2f degrees, on the puppet %.2f.\n", a, b );
			Check( "a tap of the d-pad turns a locked prop a little", a < -0.2F && a > -6.0F );
			Check( "and on the puppet", fabsf( a - b ) < 0.5F );
		}
		Next();
		break;

	case 42:   // The right arrow held : much further, the other way. The game doesn't get it.
		if ( sub == 0 ) { InterlockedExchange( &g_testArrowFrames, 0 ); SendKey( VK_RIGHT, true ); sub = 1; }
		if ( sub == 1 && t >= 1500 ) { SendKey( VK_RIGHT, false ); sub = 2; }
		if ( t < 2600 ) break;
		{
			const float a = DegreesApart( me.yaw, mine.yaw ), b = DegreesApart( him.yaw, theirs.yaw );
			mp_log( "[AT] Placement : Right held turned it %.2f degrees, on the puppet %.2f; Harry moved %.3f.\n", a, b, Moved() );
			Check( "the right arrow turns it the other way, faster", a > 30.0F && a < 150.0F );
			Check( "and on the puppet", fabsf( a - b ) < 0.5F );
			Check( "Harry himself stays", Moved() < 0.01F );
			Check( "the game doesn't get the arrow", g_testArrowFrames == 0 );
			RequestSnapshot( "disguise_7_turned" );
		}
		Next();
		break;

	case 43:   // Left Shift + W : a little forward, as Harry would walk.
		if ( sub == 0 ) { SendKey( VK_LSHIFT, true ); SendKey( 'W', true ); sub = 1; }
		if ( sub == 1 && t >= 700 ) { SendKey( 'W', false ); SendKey( VK_LSHIFT, false ); sub = 2; }
		if ( t < 1800 ) break;
		{
			const float dx = me.x - mine.x, dy = me.y - mine.y, l = sqrtf( dx * dx + dy * dy );
			const float w = sqrtf( walked[0] * walked[0] + walked[1] * walked[1] );
			const float along = (dx * walked[0] + dy * walked[1]) / (l * w + 1e-6F);
			mp_log( "[AT] Placement : Shift + W moved it %.2f (%.2f along Harry's walk), on the puppet %.2f %.2f for %.2f %.2f.\n", l, along, him.x - theirs.x, him.y - theirs.y, dx, dy );
			Check( "Shift + W moves it a little", l > 0.2F && l < 1.2F );
			Check( "the way Harry walked", along > 0.8F );
			Check( "and on the puppet", fabsf( him.x - theirs.x - dx ) < 0.05F && fabsf( him.y - theirs.y - dy ) < 0.05F );
			Check( "Harry himself stays", Moved() < 0.01F );
		}
		Next();
		break;

	case 44:   // L1 + the left stick to the left, held : it stops near Harry.
		if ( sub == 0 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0x80; *(LONG*) g_testPad = -1000; sub = 1; }
		if ( sub == 1 && t >= 9000 ) { g_testPad[PAD_BUTTONS + g_swapButton] = 0; *(LONG*) g_testPad = 0; sub = 2; }
		if ( t < 9700 ) break;
		{
			const PropPlacement& p = PhMyPlacement();
			const float away = sqrtf( p.x * p.x + p.y * p.y );
			mp_log( "[AT] Placement : L1 + the stick held : %.2f from Harry.\n", away );
			Check( "L1 + the left stick moves it", fabsf( me.x - mine.x ) + fabsf( me.y - mine.y ) > 0.5F );
			Check( "never further than the limit", away <= NUDGE_MAX + 0.001F );
		}
		RequestSnapshot( "disguise_8_moved" );
		Next();
		break;

	case 45:   // The d-pad up : raised, straight up.
		if ( sub == 0 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0; sub = 1; }
		if ( sub == 1 && t >= 700 ) { *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF; sub = 2; }
		if ( t < 1800 ) break;
		mp_log( "[AT] Placement : the d-pad up raised it %.2f, on the puppet %.2f.\n", me.z - mine.z, him.z - theirs.z );
		Check( "the d-pad up raises it", me.z - mine.z > 0.4F && me.z - mine.z < 1.0F );
		Check( "and on the puppet", fabsf( (him.z - theirs.z) - (me.z - mine.z) ) < 0.05F );
		Check( "straight up, not turned", fabsf( me.x - mine.x ) + fabsf( me.y - mine.y ) < 0.01F && fabsf( DegreesApart( me.yaw, mine.yaw ) ) < 0.1F );
		Next();
		break;

	case 46:   // The down arrow held : through the ground, as far as it goes.
		if ( sub == 0 ) { SendKey( VK_DOWN, true ); sub = 1; }
		if ( sub == 1 && t >= 9500 ) { SendKey( VK_DOWN, false ); sub = 2; }
		if ( t < 10600 ) break;
		mp_log( "[AT] Placement : Down held : %.2f from Harry, moved %.2f, on the puppet %.2f; Harry moved %.3f.\n", PhMyPlacement().z, me.z - mine.z, him.z - theirs.z, Moved() );
		Check( "the down arrow sinks it into the ground, to the limit", fabsf( PhMyPlacement().z + RISE_MAX ) < 0.001F && me.z - mine.z < -RISE_MAX );
		Check( "and on the puppet", fabsf( (him.z - theirs.z) - (me.z - mine.z) ) < 0.05F );
		Check( "still a prop, locked", g_phLocked && Moved() < 0.01F );
		RequestSnapshot( "disguise_9_sunk" );
		Next();
		break;

	case 47:   // Free : back on Harry, not turned.
		if ( t < 500 ) break;
		if ( g_phLocked ) PhToggleLock( "test" );
		if ( t < 1800 ) break;
		{
			const PropPlacement& p = PhMyPlacement();
			Check( "free : back on Harry, not turned", !p.turned && p.x == 0.0F && p.y == 0.0F && p.z == 0.0F && fabsf( DegreesApart( me.yaw, mine.yaw ) ) > 5.0F && me.z - mine.z > 5.0F );
			Check( "and on the puppet", fabsf( DegreesApart( me.yaw, him.yaw ) ) < 0.5F && fabsf( (him.z - theirs.z) - (me.z - mine.z) ) < 0.05F );
		}
		// Turned again, then another disguise : as it comes.
		PhToggleLock( "test" );
		SendKey( VK_RIGHT, true );
		Next();
		break;

	case 48:
		if ( sub == 0 && t >= 400 ) { SendKey( VK_RIGHT, false ); sub = 1; }
		if ( t < 700 ) break;
		if ( sub == 1 ) {
			Check( "turned again", PhMyPlacement().turned );
			PhCycleDisguise( 1, "test" );
			Check( "another disguise : not turned", !PhMyPlacement().turned && g_phLocked );
			SendKey( VK_RIGHT, true );
			sub = 2;
		}
		if ( t < 1100 ) break;
		SendKey( VK_RIGHT, false );
		Check( "turned once more", PhMyPlacement().turned );
		// Turned once more, then a hunter : nothing left of it.
		HsSetRole( ROLE_SEEKER );
		Next();
		break;

	case 49:
		if ( t < 500 ) break;
		Check( "a hunter : nothing kept", !PhMyPlacement().turned && !g_phLocked );
		HsSetRole( ROLE_HIDER );
		PhCycleDisguise( 1, "test" );
		PhToggleLock( "test" );
		Next();
		break;

	case 50:   // The menu opened (on Prop hunt's page) with the d-pad held : the prop stops turning.
		if ( sub == 0 && t >= 200 ) {
			*(DWORD*) (g_testPad + PAD_HAT) = 9000;
			sub = -1;
		}
		if ( sub == -1 && t >= 500 ) { InterlockedIncrement( &g_reqMenu ); sub = 1; }
		if ( sub == 1 && t >= 1000 ) {
			kept = PhMyPlacement().yaw;
			for ( int i = g_menu.CurrentPage(); i < g_menu.PageIndex( "Prop hunt" ); i++ ) InterlockedIncrement( &g_menuKeys[MK_NEXT] );
			sub = 2;
		}
		if ( sub == 2 && t >= 1500 ) {
			InterlockedExchangeAdd( &g_menuKeys[MK_DOWN], 1 );   // Onto "Your role", whose hint has the keys.
			sub = 3;
		}
		if ( t < 2300 ) break;
		if ( sub == 3 ) {
			mp_log( "[AT] Placement : the menu open : turned %.2f degrees since.\n", DegreesApart( PhMyPlacement().yaw, kept ) );
			Check( "the menu shows Prop hunt's page", g_menu.IsOpen() && g_menu.CurrentPage() == g_menu.PageIndex( "Prop hunt" ) );
			Check( "the menu open : the d-pad doesn't turn the prop", PhMyPlacement().turned && PhMyPlacement().yaw == kept );
			RequestSnapshot( "disguise_10_menu" );
			sub = 4;
		}
		if ( t < 2700 ) break;
		*(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF;
		SetMenuOpen( false );
		PhToggleLock( "test" );
		Next();
		break;

	case 51:   // Locked, then his transform put a unit from the nearest wall : his tick doesn't run, so it stays there.
		if ( t < 500 ) break;
		wall = NearestWall( harry );
		Check( "a wall to try", wall.away < 500.0F );
		PhToggleLock( "test" );
		saved = harry->m_transformMatrix;
		harry->m_transformMatrix.data[3][0] += wall.x * (wall.away - 1.0F);
		harry->m_transformMatrix.data[3][1] += wall.y * (wall.away - 1.0F);
		wall.away = WallAway( harry, wall.x, wall.y );
		mp_log( "[AT] Placement : Harry's middle is %.2f from the wall.\n", wall.away );
		Next();
		break;

	case 52:   // L1 + the stick towards the wall : the prop goes through it.
		if ( sub == 0 && t >= 200 ) {
			const float cx = g_cameraWorld.data[0][0], cy = g_cameraWorld.data[0][1], l = sqrtf( cx * cx + cy * cy );
			const float right = (wall.x * cx + wall.y * cy) / l, up = (wall.y * cx - wall.x * cy) / l;
			g_testPad[PAD_BUTTONS + g_swapButton] = 0x80;
			((LONG*) g_testPad)[0] = (LONG) (right * 1000.0F);
			((LONG*) g_testPad)[1] = (LONG) (up * -1000.0F);
			sub = 1;
		}
		if ( t < 3500 ) break;
		if ( sub == 1 ) {
			g_testPad[PAD_BUTTONS + g_swapButton] = 0;
			((LONG*) g_testPad)[0] = ((LONG*) g_testPad)[1] = 0;
			const float towards = PhMyPlacement().x * wall.x + PhMyPlacement().y * wall.y;
			mp_log( "[AT] Placement : pushed towards the wall : %.2f of %.2f.\n", towards, wall.away );
			Check( "a prop goes through a wall", towards > wall.away + 0.5F );
			harry->m_transformMatrix = saved;
			PhToggleLock( "test" );
			return true;
		}
		break;
	}
	return false;
}

// The level's objects with that model : true if all of them are broken (they stay in the level).
static const uint32_t BREAKABLE_BROKEN = 0x2A8;   // EIHavokBreakable : 1 once it's smashed.

static bool AllBroken( uint32_t model )
{
	int all = 0, drawable = 0, broken = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EIStaticModel* m = type_cast<EIStaticModel>( (EInstance*) e->m_ptr );
		if ( !m || m->m_modelCRC != model ) continue;
		all++;
		if ( m->m_modelResource && *(void**) ((uint8_t*) m + 0x158) ) drawable++;
		if ( *(const uint32_t*) ((const uint8_t*) m + BREAKABLE_BROKEN) ) broken++;
	}
	mp_log( "[AT] Disguise : %d objects with model 0x%.8X, %d with render items, %d broken.\n", all, model, drawable, broken );
	return all > 0 && broken == all;
}

// Harry hits each of them, as with a charged strike.
static void SmashObjects( EIHarry* harry, uint32_t model )
{
	std::vector<EInstance*> objects;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EIStaticModel* m = type_cast<EIStaticModel>( (EInstance*) e->m_ptr );
		if ( m && m->m_modelCRC == model ) objects.push_back( m );
	}
	for ( EInstance* object : objects ) {
		GET_METHOD( (*(void***) object)[0xC8 / 4], void, OnHit, EInstance*, float, EInstance*, uint32_t, Vector3f*, float, void* );
		Vector3f direction = { 1.0F, 0.0F, 0.0F };
		OnHit( object, 10.0F, harry, 0x4, &direction, 1.0F, 0 );
	}
}

// A line down through the placed copy of our disguise meets it.
static bool DisguiseIsSolid( EIHarry* harry )
{
	GET_METHOD( 0x620240, bool, ModelSegment, EIStaticModel*, uint32_t*, Vector3f*, Vector3f*, void* );
	bool passable;
	EIStaticModel* model = PlacedDisguise( MAX_PEERS, *PhMyDisguise(), passable );
	if ( !model ) return false;
	const AABB& b = model->m_bounds;
	Vector3f above = { (b.m_min.x + b.m_max.x) * 0.5F, (b.m_min.y + b.m_max.y) * 0.5F, b.m_max.z + 5.0F };
	Vector3f below = { above.x, above.y, b.m_min.z - 5.0F };
	uint8_t hit[128] = {};
	return ModelSegment( model, &harry->m_collisionFilter, &above, &below, hit );
}

void StepDisguise( EIHarry* harry, DWORD now )
{
	if ( g_disguiseTest >= 2 ) {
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

	if ( step >= 40 && step <= 52 ) {
		if ( StepPlacement( harry, now, puppet, failures ) ) {
			HsSetRole( ROLE_SEEKER );
			sub = 0; step = 7; phaseStart = now;
		}
		return;
	}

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
		sub = 0; step = 90; phaseStart = now;
		break;

	case 90:   // His controls on the screen : the controller's, and whichever button the swap is on.
		if ( sub == 0 && t >= 1500 ) {
			mp_log( "[AT] Disguise : the help says \"%s\".\n", TestPropHelp() );
			Local::Check( "the help names the controller's button", strncmp( TestPropHelp(), "L1 / LB + ", 10 ) == 0 );
			RequestSnapshot( "disguise_0_help" );
			sub = 1;
		}
		if ( sub == 1 && t >= 2200 ) { g_swapButton = 6; sub = 2; }
		if ( sub == 2 && t >= 4000 ) {   // (A picture stops the game for a moment, and the help fades in again.)
			Local::Check( "bound to another button, it names that one", strncmp( TestPropHelp(), "Button 7 + ", 11 ) == 0 );
			RequestSnapshot( "disguise_0_help_rebound" );
			sub = 3;
		}
		if ( sub < 3 || t < 5200 ) break;
		g_swapButton = 4;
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
		{   // Each in its turn, and a while after the one before, however long a frame takes (a busy computer).
			static const struct { WORD key; bool down; } KEYS[] = { { VK_LSHIFT, true }, { VK_LEFT, true }, { VK_LEFT, false }, { VK_LEFT, true }, { VK_LEFT, false }, { VK_LSHIFT, false } };
			static int next = 0;
			static DWORD changedAt = 0;
			const int most = sub == 0 ? 3 : _countof( KEYS );   // (Checked after the first Left.)
			if ( next < most && now - changedAt >= 250 ) {
				SendKey( KEYS[next].key, KEYS[next].down );
				next++;
				changedAt = now;
			}
			if ( next < most || now - changedAt < 600 ) break;
		}
		if ( sub == 0 ) {
			Local::Check( "a prop can't emote", !g_emoteState.active );
			Local::Check( "Left Shift + Left : back to Harry", g_phDisguise == NO_DISGUISE );
			// (Never locked yet : that's what the help is about.)
			const int swapKey = g_swapKey;
			const bool named = strncmp( TestPropHelp(), "Left Shift + ", 13 ) == 0;
			g_swapKey = 0x2F;
			const bool renamed = strncmp( TestPropHelp(), "V + ", 4 ) == 0;
			g_swapKey = swapKey;
			Local::Check( "the help names the keyboard's key once that's used, and another it's bound to", named && renamed );
			sub = 1;
			break;
		}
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

	case 6:   // Free : W moves him. Then turned and moved (StepPlacement), then a hunter : no disguise.
		if ( t < 2000 ) break;
		mp_log( "[AT] Disguise : W held, free : moved %.2f.\n", Local::Moved( harry, from ) );
		Local::Check( "free : W moves Harry, disguised", Local::Moved( harry, from ) > 1.0F && g_phDisguise != NO_DISGUISE );
		sub = 0; step = 40; phaseStart = now;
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
		Local::Check( "(whole crates)", !AllBroken( PhMyDisguise()->model ) );
		SmashObjects( harry, PhMyDisguise()->model );
		sub = 0; step = 60; phaseStart = now;
		break;

	case 60:   // Every object like it smashed : a prop can still pick it.
		if ( t < 3000 ) break;
		if ( sub == 0 ) {   // Its copy made anew, from a broken one.
			Local::Check( "(all of them smashed)", AllBroken( PhMyDisguise()->model ) );
			ForgetDisguiseCopies();
			harryDraws = g_disguiseDraws[MAX_PEERS];
			sub = 1;
		}
		if ( t < 3600 ) break;
		Local::Check( "every crate smashed : still disguised as one", g_disguiseDraws[MAX_PEERS] > harryDraws );
		Local::Check( "and still solid", DisguiseIsSolid( harry ) );
		RequestSnapshot( "disguise_12_smashed" );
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
		// (Spinja Lair now.) A post so big that it reaches around the camera : Harry is drawn instead.
		g_testDisguise.level = Gizmod::getCurrentLevelCRC();
		g_testDisguise.model = 0x37FA19D6;   // The frosty post.
		g_testDisguise.scale = 1.0F;
		g_testDisguise.lift  = 0.0F;
		g_testDisguise.name  = "test";
		g_testDisguiseOn = true;
		step = 12; sub = 0; phaseStart = now;
		break;

	case 12:
		{
			static int drawn = 0;
			if ( t < 500 ) break;
			if ( sub == 0 ) { drawn = g_disguiseDraws[MAX_PEERS]; sub = 1; }
			if ( t < 1000 ) break;
			if ( sub == 1 ) {
				Local::Check( "a post its own size : drawn", g_disguiseDraws[MAX_PEERS] > drawn );
				g_testDisguise.scale = 12.0F;
				sub = 2;
			}
			if ( t < 1500 ) break;
			if ( sub == 2 ) { drawn = g_disguiseDraws[MAX_PEERS]; sub = 3; }
			if ( t < 2000 ) break;
			Local::Check( "the camera inside a huge one : Harry instead", g_disguiseDraws[MAX_PEERS] == drawn );
			RequestSnapshot( "disguise_11_inside" );
			step = 13; phaseStart = now;
		}
		break;

	case 13:
		if ( t < 500 ) break;
		g_testDisguiseOn = false;
		g_gameMode = MODE_PROP_HUNT;
		HsSetRole( ROLE_HIDER );
		PhToggleLock( "test" );
		harry->m_healthValue = 0;   // An enemy's last hit.
		step = 14; phaseStart = now;
		break;

	case 14:   // The lock leaves out the part of his tick where he dies.
		if ( t < 500 ) break;
		if ( sub != 14 ) { sub = 14; Local::Check( "a locked prop that dies is let go", !g_phLocked ); }
		if ( t < 10000 ) break;
		Local::Check( "and comes back", harry->m_healthValue > 0 );
		g_gameMode = MODE_OFF;
		InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
