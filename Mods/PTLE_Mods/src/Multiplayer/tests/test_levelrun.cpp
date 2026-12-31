// A run through a custom level (PTLE_MP_LEVELTEST=6) : its flags, falls, finish and dying in
// it, then leaving, and the game's own level as it was.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/FlagDraw.h"
#include "levels/LevelFile.h"
#include "levels/LevelGear.h"
#include "levels/LevelObjects.h"
#include "levels/LevelSignals.h"
#include "levels/LevelShare.h"
#include "levels/LevelsMenu.h"
#include "levels/LevelShots.h"
#include "Idles.h"
#include "Render.h"
#include "menu.h"

#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );
static void* const WORLD_LOADER = (void*) 0x917028;

static const uint32_t OTHER_LEVEL = 0x93F89D45;   // Gates of El Dorado, next to the arena.
static const uint32_t KABOOM      = 0xE411440A;   // The other base (the arena : 0xCFD2FE10).
static const uint32_t KABOOM_HUD  = 0xF23DCD7E;   // EGamesUIBomb.
static const int      PILLARS     = 12;
static uint32_t g_base = 0;

int g_wrong = 0;

void Check( const char* what, bool ok )
{
	mp_log( "[AT] RUN : %s : %s\n", what, ok ? "ok" : "WRONG" );
	if ( !ok ) g_wrong++;
}

bool At( EIHarry* harry, const LevelFlag& flag )
{
	const Vector3f p = harry->m_position;
	const float dx = p.x - flag.position[0], dy = p.y - flag.position[1], dz = p.z - flag.position[2];
	mp_log( "[AT] RUN : at (%.1f, %.1f, %.1f), the flag (%.1f, %.1f, %.1f).\n", p.x, p.y, p.z, flag.position[0], flag.position[1], flag.position[2] );
	return dx * dx + dy * dy < 4.0F && fabsf( dz ) < 3.0F;
}

int CountPieces()
{
	int count = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		if ( i && i->m_uniqueID >= PieceID( 0 ) && i->m_uniqueID < PieceID( MAX_PIECES ) ) count++;
	}
	return count;
}

static int CountObjects( const char* className )
{
	int count = 0;
	for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* i = (EInstance*) e->m_ptr;
		const ETypeInfo* type = i ? i->GetType() : 0;
		if ( type && type->m_typeName && strcmp( type->m_typeName, className ) == 0 ) count++;
	}
	return count;
}

// Over the floor, away from the pieces : he falls. (In Kaboom that's by the wall : the middle
// is where a tower stands.)
static void DropHarry( EIHarry* harry, float fall )
{
	const float x = g_base == KABOOM ? 100.0F : 0.0F;
	const LevelFlag over = { { x, 0.0F, fall + 6.0F }, 0.0F };
	PutHarry( harry, over );
}

// The number the level's data asks for its HUD by.
static uint32_t LevelHud()
{
	const uint8_t* level = *(uint8_t**) ((uint8_t*) WORLD_LOADER + 4);
	const uint8_t* data  = level ? *(uint8_t**) (level + 4) : 0;
	const uint32_t hud   = data ? *(uint32_t*) (data + 0x88) : 0;
	mp_log( "[AT] RUN : the HUD is 0x%08X.\n", hud );
	return hud;
}

// The world as it's drawn : the camera near him, looking the flag's way.
static bool CameraBehind( EIHarry* harry, const LevelFlag& flag )
{
	const float least = PlayingLevel() && PlayingLevel()->place ? 4.0F : 15.0F;   // (Walls all round, in one of those.)
	const Vector3f p = harry->m_position;
	const float* c = g_rendCam.data[3];
	const float dx = p.x - c[0], dy = p.y - c[1], dz = p.z - c[2];
	const float away = sqrtf( dx * dx + dy * dy + dz * dz );
	const short state = *(short*) ((uint8_t*) harry + HARRY_STATE);
	mp_log( "[AT] RUN : the camera is at (%.1f, %.1f, %.1f), %.1f away; Harry's state %d %s.\n", c[0], c[1], c[2], away, state, *(const char**) (0x8EAB38 + state * 0x30 + 4) );
	const float angle = flag.turn * MP_PI / 180.0F, along = dx * -sinf( angle ) + dy * cosf( angle );   // How far ahead of it he is, his way.
	return away < 40.0F && along > least;   // (34 as a rule : closer with a wall behind him, as at the tower's start.)
}

static void Next( DWORD now )
{
	g_step++;
	g_phaseStart = now;
}

// The level's base as the game has it, once the custom level has been left.
static void StepOwnLevel( DWORD now )
{
	const DWORD elapsed = now - g_phaseStart;
	if ( g_step > 10 ) {
		if ( elapsed < 1500 ) return;
		if ( g_autotestDone ) return;
		mp_log( "[AT] RUN : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		return;
	}

	if ( elapsed < 9000 || Gizmod::getCurrentLevelCRC() != g_base ) {
		if ( elapsed < 45000 ) return;
		Check( "back in the game's own level", false );
	}
	if ( g_base == KABOOM ) {
		Check( "the game's own Kaboom has its blocks", CountObjects( "EIHavokBreakable" ) > 100 );
		Check( "and its own HUD", LevelHud() == KABOOM_HUD );
	}
	else {
		Check( "the game's own arena has its pillars", CountObjects( "EIPuscaRigidBody" ) == PILLARS );
		Check( "and Pusca", CountObjects( "EIPusca" ) == 1 );
	}
	Check( "and no pieces", CountPieces() == 0 );
	RequestSnapshot( "level_4_own_arena" );
	Next( now );
}

// The doors on the way are open for who has come this far. (Their shots aren't wanted here.)
static void OpenDoors( const CustomLevel& level )
{
	for ( const LevelPiece& p : level.pieces )
		for ( int i = 0; p.Goes() && !p.Harms() && i < p.whens; i++ )
			if ( !level.signals[p.when[i]].again ) GiveSignal( p.when[i] );
	EndLevelShot();
}

// Every flag but the finish in turn (PTLE_MP_LEVELTEST=19) : brought back there, the camera is
// behind him, at once and after a while.
void StepLevelBack( EIHarry* harry, DWORD now )
{
	const DWORD elapsed = now - g_phaseStart;
	const CustomLevel* level = PlayingLevel();
	if ( !level || g_step > (int) level->checkpoints.size() ) {
		Check( "a level", level != 0 );
		mp_log( "[AT] RUN : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		return;
	}
	OpenDoors( *level );
	const int flag = g_step - 1;   // -1 : the start.
	const LevelFlag& at = flag < 0 ? level->start : level->checkpoints[flag];
	static const DWORD LOOKS_AT[] = { 400, 1500, 4000 };
	static const char* const LOOKS[] = { "back", "later", "still" };
	static bool put = false;
	static int looked = 0;
	if ( !put ) {
		PutHarry( harry, at );
		put    = true;
		looked = 0;
		g_phaseStart = now;
		return;
	}
	if ( looked == _countof(LOOKS) && elapsed > LOOKS_AT[looked - 1] + 300 ) {   // (The picture has been taken.)
		put = false;
		g_step++;
		return;
	}
	if ( looked == _countof(LOOKS) || elapsed < LOOKS_AT[looked] ) return;
	const Vector3f p = harry->m_position;
	const float* c = g_rendCam.data[3];
	const float angle = at.turn * MP_PI / 180.0F, along = (p.x - c[0]) * -sinf( angle ) + (p.y - c[1]) * cosf( angle );
	mp_log( "[AT] RUN : flag %d : the camera is %.1f behind him, at (%.1f, %.1f, %.1f).\n", flag + 1, along, c[0], c[1], c[2] );
	Check( "the camera is behind him", along > 4.0F );
	char name[32];
	sprintf_s( name, "level_%02d_%s", flag + 1, LOOKS[looked] );
	RequestSnapshot( name );
	looked++;
}

void StepLevelRun( EIHarry* harry, DWORD now )
{
	const DWORD elapsed = now - g_phaseStart;
	const CustomLevel* level = PlayingLevel();
	if ( (g_step < 8 || g_step == 20) && (!level || level->checkpoints.size() < 2 || !level->hasFinish) ) {
		Check( "a level with two checkpoints and a finish", false );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}

	switch ( g_step )
	{
	case 0:
		g_base = level->base;
		Check( "he begins at the start", At( harry, level->start ) );
		Check( "with the camera behind him", CameraBehind( harry, level->start ) );
		Check( "every piece is there", CountPieces() == (int) level->pieces.size() );
		Check( "he has the level's items and skills", HasGear() && harry->m_healthValue == 10 && harry->m_heroicDash && harry->m_risingStrike && harry->m_smashStrike );
		Check( "the ordinary HUD", g_base != KABOOM || LevelHud() == 0xEBE9B2CA );
		DropHarry( harry, level->fall );
		Next( now );
		break;
	case 1:   // Fallen, before any flag.
		if ( elapsed < 1500 ) return;
		Check( "a fall takes him back to the start", At( harry, level->start ) );
		PutHarry( harry, level->checkpoints[0] );
		Next( now );
		break;
	case 2:
		if ( elapsed < 1000 ) return;
		RequestSnapshot( "level_1_grabbed" );
		DropHarry( harry, level->falls[0] );
		Next( now );
		break;
	case 3:   // (The fall takes 0.3 s : the camera has to be there at once.)
		if ( elapsed < 700 ) return;
		Check( "a fall takes him back to checkpoint 1", At( harry, level->checkpoints[0] ) );
		Check( "with the camera", CameraBehind( harry, level->checkpoints[0] ) );
		PutHarry( harry, level->checkpoints[1] );
		Next( now );
		break;
	case 4:   // On to the second, then back past the first.
		if ( elapsed < 1000 ) return;
		PutHarry( harry, level->checkpoints[0] );
		Next( now );
		break;
	case 5:
		if ( elapsed < 1000 ) return;
		DropHarry( harry, level->falls[1] );
		Next( now );
		break;
	case 6:
		if ( elapsed < 2500 ) return;
		Check( "an earlier flag doesn't count again", At( harry, level->checkpoints[1] ) );
		mp_log( "[AT] RUN : Harry dies.\n" );
		harry->m_healthValue = 0;
		Next( now );
		break;
	case 7:   // The game brings him back.
		if ( elapsed < 12000 ) return;
		Check( "alive again", harry->m_healthValue > 0 );
		Check( "dying takes him back to his flag", At( harry, level->checkpoints[1] ) );
		Check( "with the level's items and skills", HasGear() && harry->m_healthValue == 10 && harry->m_heroicDash );
		Check( "which aren't in what the game saved", GearIsHisOwn( harry, true ) );
		WriteHisThings( harry, false );
		Check( "(without the mod they would be)", !GearIsHisOwn( harry, true ) );
		WriteHisThings( harry, true );
		Check( "nor when he saves in the level", GearIsHisOwn( harry, true ) );
		Check( "and he keeps them", HasGear() && harry->m_healthValue == 10 && harry->m_heroicDash );
		Check( "the pieces are still there", CountPieces() == (int) level->pieces.size() );
		Check( "and no pillars", CountObjects( "EIPuscaRigidBody" ) == 0 );
		Check( "the camera is with him", CameraBehind( harry, level->checkpoints[1] ) );
		RequestSnapshot( "level_2_after_death" );
		InterlockedExchange( &g_holdMs, 400 );
		InterlockedExchange( &g_holdKey, 'W' );
		g_phaseStart = now;
		g_step = 20;
		break;
	case 20:
		if ( elapsed < 700 ) return;
		Check( "he walks again", !At( harry, level->checkpoints[1] ) );
		if ( level->finishWaits >= 0 ) GiveSignal( level->finishWaits );
		PutHarry( harry, level->finish );
		g_phaseStart = now;
		g_step = 8;
		break;
	case 8:
		if ( elapsed < 1500 ) return;
		Check( "the finish is seen", LevelFinished() );
		RequestSnapshot( "level_3_finish" );
		DropHarry( harry, level->finishFall );
		g_phaseStart = now;
		g_step = 21;
		break;
	case 21:
		if ( elapsed < 1500 ) return;
		Check( "a fall after it takes him back to the finish", At( harry, level->finish ) );
		ScheduleWorldLoad( WORLD_LOADER, OTHER_LEVEL, false );
		g_step = 8;
		Next( now );
		break;
	case 9:
		if ( elapsed < 9000 || Gizmod::getCurrentLevelCRC() != OTHER_LEVEL ) {
			if ( elapsed < 45000 ) return;
			Check( "in the next level", false );
		}
		Check( "leaving ends the custom level", !level );
		Check( "he has his own things back", GearIsHisOwn( harry, false ) );
		Check( "and so has the save", GearIsHisOwn( harry, true ) );
		Check( "no pieces in another level", CountPieces() == 0 );
		ScheduleWorldLoad( WORLD_LOADER, g_base, false );
		Next( now );
		break;
	default:
		StepOwnLevel( now );
	}
}

void StepLevelRunPaused()
{
	if ( g_levelTest == 6 && g_base == KABOOM && (g_step == 10 || g_step == 11) && Gizmod::getLevel() ) StepOwnLevel( GetTickCount() );
}

// --------------------------------------------------------------------------------
// Two players in the course (PTLE_MP_LEVELTEST=8 and 9, PTLE_MP_COURSE : its file) : 8 rides
// the first moving piece, 9 stands by and must see 8's puppet on its own copy of it.
// --------------------------------------------------------------------------------

static EInstance* MovingPiece()
{
	const CustomLevel* level = PlayingLevel();
	for ( size_t i = 0; level && i < level->pieces.size(); i++ ) {
		const LevelPiece& piece = level->pieces[i];
		if ( piece.deadly || (piece.move[0] == 0.0F && piece.move[1] == 0.0F && piece.move[2] == 0.0F) ) continue;
		for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
			EInstance* instance = (EInstance*) e->m_ptr;
			if ( instance && instance->m_uniqueID == PieceID( (int) i ) ) return instance;
		}
	}
	return 0;
}

static LevelFlag Top( const AABB& box )
{
	const LevelFlag top = { { (box.m_min.x + box.m_max.x) / 2.0F, (box.m_min.y + box.m_max.y) / 2.0F, box.m_max.z + 0.5F }, 0.0F };
	return top;
}

void StepLevelDuo( EIHarry* harry, DWORD now )
{
	static const DWORD WATCH_FROM = 9000, WATCH_TO = 23000, RIDE_TO = 30000, RIDE_LONGEST = 70000;
	static int seen = 0, on = 0;
	static float lowest = 1e9F, highest = -1e9F;

	const DWORD elapsed = now - g_phaseStart;
	EInstance* wheel = MovingPiece();
	if ( !wheel ) { Check( "the course is loaded", false ); InterlockedExchange( &g_autotestDone, 2 ); return; }
	const AABB& box = wheel->m_bounds;
	if ( g_step == 0 ) {
		PutHarry( harry, g_levelTest == 8 ? Top( box ) : PlayingLevel()->start );
		g_step = 1;
		return;
	}
	if ( g_levelTest == 8 ) {
		if ( g_step == 1 && elapsed > 2000 ) {   // Again : it moved on while he landed, and he may stand at its edge.
			PutHarry( harry, Top( box ) );
			g_step = 2;
		}
		// Until the watcher has seen enough and left : their game may have started much later.
		bool watched = false;
		for ( int i = 0; i < MAX_PEERS; i++ ) watched |= i != g_transport->PlayerId() && g_players[i].present;
		if ( elapsed < (watched ? RIDE_LONGEST : RIDE_TO) ) return;
		Check( "still riding", harry->m_position.z > box.m_max.z - 1.0F );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		return;
	}

	for ( int i = 0; elapsed > WATCH_FROM && i < MAX_PEERS; i++ ) {
		const EIEvilHarryP* puppet = g_peers[i].puppet.beast;
		if ( !puppet || !g_players[i].present ) continue;
		const Vector3f at = puppet->EIBeast::m_position;
		seen++;
		if ( at.x > box.m_min.x && at.x < box.m_max.x && at.y > box.m_min.y && at.y < box.m_max.y && fabsf( at.z - box.m_max.z ) < 1.5F ) on++;
		if ( at.y < lowest ) lowest = at.y;
		if ( at.y > highest ) highest = at.y;
	}
	if ( elapsed < WATCH_TO ) return;
	RequestSnapshot( "level_duo" );
	mp_log( "[AT] RUN : the puppet on its piece %d of %d ticks, from y %.1f to %.1f.\n", on, seen, lowest, highest );
	Check( "the other player rides the same piece here", seen > 200 && on > seen * 9 / 10 );
	Check( "and moves with it", highest - lowest > 20.0F );
	InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
}


// --------------------------------------------------------------------------------
// The flags are in every frame (PTLE_MP_LEVELTEST=10) : from pieces all over the course,
// facing a flag, standing and then with the camera turning. They blinked (one frame in 20)
// when they waited for the camera the game's other thread sets, and in a level with a sky of its own
// (tests/levels/proving.level) they were drawn with that one's camera. PTLE_MP_MODELFILM=1 films
// consecutive frames of it too (flag_<step>_<frame>), to look at.
// --------------------------------------------------------------------------------

void StepLevelFlags( EIHarry* harry, DWORD now )
{
	static const int FRAMES = 24, PLACES = 9;
	static const DWORD LOOK_MS = 1500;
	static const bool film = GetEnvironmentVariableA( "PTLE_MP_MODELFILM", 0, 0 ) > 1;
	static int filmed = 0, put = -1;
	static bool turning = false;

	const CustomLevel* level = PlayingLevel();
	const DWORD elapsed = now - g_phaseStart;
	if ( g_step >= 2 * PLACES ) {
		mp_log( "[AT] FLAGS : in %d frames, missing in %d, with another camera than the level's in %d.\n", g_flagFrames, g_flagFramesMissed, g_flagFramesWrong );
		Check( "the flags are in every frame", g_flagFrames > 500 && g_flagFramesMissed == 0 );
		Check( "and where they stand, not in the sky", g_flagFramesWrong == 0 );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		return;
	}
	const bool turns = g_step % 2 != 0;
	const int place = g_step / 2;

	if ( !turns && put != place ) {
		put = place;
		int piece = place * (int) level->pieces.size() / PLACES;
		while ( level->pieces[piece].deadly || level->pieces[piece].move[0] != 0.0F || level->pieces[piece].move[1] != 0.0F || level->pieces[piece].move[2] != 0.0F ) piece = (piece + 1) % (int) level->pieces.size();
		const LevelFlag& flag = place % 3 < 2 && place % 3 < (int) level->checkpoints.size() ? level->checkpoints[place % 3] : level->finish;
		for ( HashMapEntry* e = Gizmod::getLevel()->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
			EInstance* instance = (EInstance*) e->m_ptr;
			if ( !instance || instance->m_uniqueID != PieceID( piece ) ) continue;
			LevelFlag at = Top( instance->m_bounds );
			at.turn = atan2f( at.position[0] - flag.position[0], flag.position[1] - at.position[1] ) * 180.0F / MP_PI;
			PutHarry( harry, at );
			mp_log( "[AT] FLAGS : place %d, piece %d, facing (%.0f, %.0f, %.0f).\n", place, piece, flag.position[0], flag.position[1], flag.position[2] );
		}
		g_phaseStart = now;
		return;
	}
	if ( !turns && elapsed < 1000 ) return;   // He lands, the camera settles.
	if ( turns && !turning ) {
		turning = true;
		InterlockedExchange( &g_holdMs, 1200 );
		InterlockedExchange( &g_holdKey, VK_NUMPAD9 );
	}
	if ( film && filmed < FRAMES ) {
		if ( g_cropPending ) return;
		g_crop = { 0, 0, 1280, 1024 };
		sprintf_s( g_cropName, "flag_%02d_%02d", g_step, filmed++ );
		InterlockedExchange( &g_cropPending, 1 );
		return;
	}
	if ( elapsed < LOOK_MS ) return;
	filmed  = 0;
	turning = false;
	Next( now );
}


// --------------------------------------------------------------------------------
// The menu's Custom levels page (PTLE_MP_LEVELTEST=7, PTLE_MP_LEVELSDIR : a folder with one
// good level and one broken one), with the mouse.
// --------------------------------------------------------------------------------

static DWORD g_clickedAt = 0;

static void Click( float x, float y )
{
	g_clickedAt        = GetTickCount();
	g_testMouse.x      = x;
	g_testMouse.y      = y;
	g_testMouse.active = true;
	g_testMouse.down   = true;
}

void LetGo()
{
	if ( GetTickCount() - g_clickedAt > 300 ) g_testMouse.down = false;
}

void ClickRow( int row )
{
	float x = 0.0F, y = 0.0F;
	Check( "the row is there", g_menu.RowCenter( row, &x, &y ) );
	Click( x, y );
}

void ClickItem( int item )
{
	float x = 0.0F, y = 0.0F;
	Check( "the item is there", g_menu.ListItem( item, &x, &y ) );
	Click( x, y );
}

void OpenPage()
{
	float x = 0.0F, y = 0.0F;
	Check( "the tab is there", g_menu.TabCenter( g_menu.PageIndex( LEVELS_PAGE_NAME ), &x, &y ) );
	Click( x, y );
}

void StepLevelMenu( EIHarry* harry, DWORD now )
{
	const DWORD elapsed = now - g_phaseStart;
	if ( elapsed > 300 ) g_testMouse.down = false;

	switch ( g_step )
	{
	case 0: case 4: case 8:   // Open the menu.
		if ( elapsed < 1000 ) return;
		InterlockedIncrement( &g_reqMenu );
		Next( now );
		break;
	case 1: case 5: case 9:   // Its last page.
		if ( elapsed < 800 ) return;
		OpenPage();
		Next( now );
		break;
	case 2: {
		static bool pictured = false;
		if ( elapsed > 500 && !pictured ) RequestSnapshot( "level_1_page" );
		pictured |= elapsed > 500;
		if ( elapsed < 1100 ) return;
		ClickItem( 1 );   // (The broken one is first.)
		Next( now );
		break;
	}
	case 3:
		if ( elapsed < 8000 ) return;
		Check( "clicking a level goes to it", PlayingLevel() && CountPieces() == (int) PlayingLevel()->pieces.size() );
		Check( "and closes the menu", !g_menu.IsOpen() );
		if ( !PlayingLevel() ) { InterlockedExchange( &g_autotestDone, 2 ); return; }
		PutHarry( harry, PlayingLevel()->checkpoints[0] );
		Next( now );
		break;
	case 6:
		if ( elapsed < 900 ) return;
		RequestSnapshot( "level_2_playing" );
		g_phaseStart = now;
		g_step = 60;
		break;
	case 60:   // Prop hunt's page meanwhile : nothing to turn on.
		if ( elapsed < 300 ) return;
		g_menu.GoTo( "Prop hunt" );
		g_phaseStart = now;
		g_step = 61;
		break;
	case 61: {
		if ( elapsed < 700 ) return;
		float x, y;
		Check( "prop hunt can't be turned on in a custom level", g_menu.CurrentPage() == g_menu.PageIndex( "Prop hunt" ) && !g_menu.RowCenter( 0, &x, &y ) );
		RequestSnapshot( "level_2b_prop_hunt" );
		g_phaseStart = now;
		g_step = 62;
		break;
	}
	case 62:
		if ( elapsed < 300 ) return;
		g_menu.GoTo( LEVELS_PAGE_NAME );
		g_phaseStart = now;
		g_step = 63;
		break;
	case 63:
		if ( elapsed < 700 ) return;
		ClickRow( 1 );   // Race, Start again, Leave.
		g_step = 6;
		Next( now );
		break;
	case 7:   // The flag he grabbed is forgotten : a fall goes back to the start too.
		if ( elapsed < 1000 ) return;
		Check( "Start again", At( harry, PlayingLevel()->start ) );
		DropHarry( harry, PlayingLevel()->fall );
		Next( now );
		break;
	case 10:
		if ( elapsed < 2000 ) return;
		Check( "with no flags", At( harry, PlayingLevel()->start ) );
		ClickRow( 2 );
		Next( now );
		break;
	case 11:
		if ( elapsed < 9000 ) return;
		Check( "Leave : back where he came from", !PlayingLevel() && Gizmod::getCurrentLevelCRC() == OTHER_LEVEL );
		RequestSnapshot( "level_3_left" );
		Next( now );
		break;
	case 12:   // A level on its way, that comes in the middle of a slow frame : the menu closes all the same.
		if ( elapsed < 1500 ) return;
		TestDownload( "A slow one", 0x12345678, 100000 );
		InterlockedIncrement( &g_reqMenu );
		Next( now );
		break;
	case 13:
		if ( elapsed < 900 ) return;
		Check( "the page shows it", g_menu.IsOpen() && g_menu.CurrentPage() == g_menu.PageIndex( LEVELS_PAGE_NAME ) );
		InterlockedExchange( &g_testSlowPage, 500 );
		Next( now );
		break;
	case 14:
		if ( g_testSlowPage && elapsed < 2000 ) return;
		CancelLevelDownload();   // (For the page it's the same as having come.)
		Next( now );
		break;
	case 15:
		if ( elapsed < 1500 ) return;
		Check( "a level that comes in a slow frame closes the menu", !g_menu.IsOpen() );
		if ( g_menu.IsOpen() ) InterlockedIncrement( &g_reqMenu );
		Next( now );
		break;
	case 16:   // The menu closed, the level here, and F1 again, all in a moment : it stays open.
		if ( elapsed < 500 ) return;
		TestDownload( "A quick one", 0x12345678, 100000 );
		InterlockedIncrement( &g_reqMenu );
		Next( now );
		break;
	case 17:
		if ( elapsed < 900 ) return;
		Check( "the page shows that one", g_menu.IsOpen() );
		InterlockedIncrement( &g_reqMenu );
		Next( now );
		break;
	case 18:
		if ( g_menu.IsOpen() && elapsed < 2000 ) return;
		CancelLevelDownload();
		InterlockedIncrement( &g_reqMenu );
		mp_log( "[AT] RUN : F1 again %u ms after it closed.\n", now - g_phaseStart );
		Next( now );
		break;
	case 19:
		if ( elapsed < 900 ) return;
		Check( "opened again right after, the menu stays open", g_menu.IsOpen() );
		Next( now );
		break;
	default:
		if ( elapsed < 1500 ) return;
		mp_log( "[AT] RUN : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
	}
}

#endif // PTLE_MP_EMBEDTESTS
