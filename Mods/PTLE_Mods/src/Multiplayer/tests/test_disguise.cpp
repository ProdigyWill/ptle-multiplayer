// Prop hunt's disguises (PTLE_MP_DISGUISETEST=1) : a prop's disguise drawn for Harry and
// for his puppet, the keys that choose it and lock him in place.
// PTLE_MP_DISGUISETEST=2 : the level's objects (the survey for the disguise lists) :
// each model the level has, worn by Harry for a picture.

#include "tests/autotest.h"

#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/PropHunt.h"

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

struct SurveyModel
{
	uint32_t    crc;
	int         count;
	float       size;       // The diagonal of its bounds, as placed (Harry is about 7 tall).
	float       height;
	const char* type;
	bool        drawable;   // Its render items are made (the level draws it).
};
static SurveyModel g_models[128];
static int g_numModels = 0;

static const char* TypeName( EInstance* i )
{
	const type_info_t* t = get_object_type( i );
	return (t && t->get_name()) ? t->get_name() : "(no name)";
}

static void ListModels()
{
	ERLevel* level = Gizmod::getLevel();
	if ( !level ) return;

	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EIStaticModel* m = type_cast<EIStaticModel>( (EInstance*) e->m_ptr );
		if ( !m || !m->m_modelResource ) continue;

		int i = 0;
		while ( i < g_numModels && g_models[i].crc != m->m_modelCRC ) i++;
		if ( i == g_numModels ) {
			if ( g_numModels == 128 ) continue;
			const AABB& b = m->m_bounds;
			const float dx = b.m_max.x - b.m_min.x, dy = b.m_max.y - b.m_min.y, dz = b.m_max.z - b.m_min.z;
			SurveyModel& s = g_models[g_numModels++];
			s.crc      = m->m_modelCRC;
			s.count    = 0;
			s.size     = sqrtf( dx * dx + dy * dy + dz * dz );
			s.height   = dz;
			s.type     = TypeName( m );
			s.drawable = *(void**) ((uint8_t*) m + 0x158) != 0;
		}
		g_models[i].count++;
	}
	mp_log( "[AT] Disguise survey : level 0x%.8X (%s) has %d models.\n", Gizmod::getCurrentLevelCRC(), LevelName( Gizmod::getCurrentLevelCRC() ), g_numModels );
	for ( int i = 0; i < g_numModels; i++ ) {
		const SurveyModel& s = g_models[i];
		mp_log( "[AT] Disguise survey : %2d : model 0x%.8X x %3d, size %6.2f, height %6.2f, %-20s%s\n", i, s.crc, s.count, s.size, s.height, s.type, s.drawable ? "" : " (not drawn by the level)" );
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
		ListModels();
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
	const SurveyModel& s = g_models[model];
	if ( step == 1 ) {   // Wear it.
		if ( !s.drawable ) { model++; return; }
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

static const uint32_t OTHER_LEVEL = 0x7A9B3870;   // Jungle Trail : no disguises (yet).

// The controller's L1 (the swap button) held, then the d-pad (hundredths of a degree).
static void PadStep( int step, DWORD t, DWORD from, int hat, int* next )
{
	if ( t < from ) return;
	if ( step == 0 ) g_testPad[PAD_BUTTONS + 4] = 0x80;
	if ( step == 1 ) *(DWORD*) (g_testPad + PAD_HAT) = hat;
	if ( step == 2 ) *(DWORD*) (g_testPad + PAD_HAT) = 0xFFFFFFFF;
	if ( step == 3 ) g_testPad[PAD_BUTTONS + 4] = 0;
	(*next)++;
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

	case 1:   // L1 + right : the first disguise.
		PadStep( sub, t, 300 * sub, 9000, &sub );
		if ( sub < 4 || t < 2500 ) break;
		harryDraws = g_disguiseDraws[MAX_PEERS];
		puppetDraws = g_disguiseDraws[puppet];
		mp_log( "[AT] Disguise : me %d, the puppet's player %d; drawn as Harry %d times, as the puppet %d.\n", me, puppet, harryDraws, puppetDraws );
		Local::Check( "L1 + right : the first disguise", g_phDisguise == 0 );
		Local::Check( "drawn instead of Harry", harryDraws > 20 );
		Local::Check( "the room hears it", me >= 0 && g_players[me].disguise == 0 && g_players[me].mode == MODE_PROP_HUNT );
		Local::Check( "the puppet is drawn as it too", puppetDraws > 20 );
		RequestSnapshot( "disguise_1_first" );
		sub = 0; step = 2; phaseStart = now;
		break;

	case 2:   // Left Shift + Left : back to Harry; again : the last one.
		if ( t == 0 ) break;
		if ( t >= 100 && t < 200 ) SendKey( VK_LSHIFT, true );
		if ( t >= 300 && t < 400 ) SendKey( VK_LEFT, true );
		if ( t >= 600 && t < 700 ) SendKey( VK_LEFT, false );
		if ( t < 1500 ) break;
		if ( sub == 0 ) {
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
		from = harry->m_position;
		InterlockedExchange( &g_holdMs, 1200 ); InterlockedExchange( &g_holdKey, 'W' );
		step = 6; phaseStart = now;
		break;

	case 6:   // A hunter : no disguise.
		if ( t < 2000 ) break;
		mp_log( "[AT] Disguise : W held, free : moved %.2f.\n", Local::Moved( harry, from ) );
		Local::Check( "free : W moves Harry, disguised", Local::Moved( harry, from ) > 1.0F && g_phDisguise != NO_DISGUISE );
		HsSetRole( ROLE_SEEKER );
		step = 7; phaseStart = now;
		break;

	case 7:   // A prop again, disguised, then another level.
		if ( t < 500 ) break;
		Local::Check( "a hunter : no disguise", g_phDisguise == NO_DISGUISE && !g_phLocked );
		HsSetRole( ROLE_HIDER );
		PhCycleDisguise( 1, "test" );
		g_testPadOn = false;
		mp_log( "[AT] Disguise : going to Jungle Trail, disguised.\n" );
		ScheduleWorldLoad( (void*) 0x917028, OTHER_LEVEL, false );
		step = 8; phaseStart = now;
		break;

	case 8:   // Arrived : no disguise, none to choose.
		if ( Gizmod::getCurrentLevelCRC() != OTHER_LEVEL || harry->m_world == 0 ) {
			if ( t > 60000 ) { Local::Check( "Jungle Trail loads", false ); step = 9; }
			break;
		}
		if ( t < 5000 ) break;
		Local::Check( "another level : no disguise", g_phDisguise == NO_DISGUISE );
		PhCycleDisguise( 1, "test" );
		Local::Check( "a level with no list : nothing to choose", g_phDisguise == NO_DISGUISE );
		step = 9; phaseStart = now;
		break;

	case 9:
		g_gameMode = MODE_OFF;
		InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
