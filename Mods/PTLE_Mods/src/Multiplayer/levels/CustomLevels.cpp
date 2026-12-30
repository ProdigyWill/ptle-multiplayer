#include "CustomLevels.h"

#include "FlagDraw.h"
#include "LevelCamera.h"
#include "LevelEffects.h"
#include "LevelFile.h"
#include "LevelGear.h"
#include "LevelHits.h"
#include "LevelLibrary.h"
#include "LevelLook.h"
#include "LevelLevers.h"
#include "LevelObjects.h"
#include "LevelPieces.h"
#include "LevelRace.h"
#include "LevelRoom.h"
#include "LevelShare.h"
#include "LevelShots.h"
#include "LevelSignals.h"
#include "LevelSounds.h"
#include "Multiplayer.h"
#include "Network.h"
#include "PlaceBuild.h"
#include "PuppetAnims.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"

#include "gizmod/Gizmod.h"
#include "ptle/EICameraFollow.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#include <Windows.h>

#include <math.h>
#include <stdio.h>

#include <string>


GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );   // As Gizmod's "Go to" menu.
static void* const WORLD_LOADER = (void*) 0x917028;

GET_METHOD( 0x4B55F0, void, EIHarry_Teleport, EIHarry*, Matrix4f*, bool, float );   // As CheatLab's save slots.

static const uint32_t GATES_OF_EL_DORADO  = 0x93F89D45;
static const uint32_t FOLLOW_CAMERA_VTABLE = 0x8715F0;

static const uint32_t CAMERA_HOLD_MS = 150, CAMERA_LOAD_HOLD_MS = 600;   // Held behind him this long (after a load the game sets it up again).

static const float FLAG_REACH = 5.0F, FLAG_HEIGHT = 9.0F;   // This close, Harry grabs it.

static CustomLevel g_level;

// What the menu asked for. It runs on the thread that draws, the level on the game's.
static SRWLOCK g_requestLock  = SRWLOCK_INIT;
static LevelRequest g_request = LEVEL_NOTHING;
static std::string g_requestPath;

static bool g_playing = false;
static uint32_t g_cameFrom = 0;    // The level he was in before.

static bool g_asked    = false;    // StartCustomLevel asked the game for the level; it hasn't loaded it yet.
static bool g_loaded   = false;    // The level shown is ours.
static bool g_placed   = false;    // Harry was put at the start (or, after dying, at his last flag).
static bool g_arrived  = false;    // He was, once : dying doesn't take him out of the level.
static uint32_t g_key  = 0;        // The level's number for the others.
static LevelFlag g_cameraAt;       // Where he was put last...
static uint32_t g_cameraSince = 0, g_cameraHold = 0;   // ...when (GetTickCount), and how long the camera is held there.
static Vector3f g_standsAt, g_stoodAt;   // Where he was last on something that stays there, and before : the ice brings him back to that.
static bool g_finished = false;
static int  g_checkpoint = -1;     // The last one grabbed (-1 : the start).
static std::vector<uint32_t> g_grabbedAt;   // Each flag, the finish last : when (GetTickCount, 0 : not yet).


const CustomLevel* PlayingLevel()
{
	return g_playing ? &g_level : 0;
}

uint32_t LevelForTheOthers( uint32_t crc )
{
	if ( !g_playing ) return crc;
	return g_arrived && crc == g_level.base ? g_key : 0;
}

bool LevelFinished()
{
	return g_playing && g_finished;
}

// Some flags are only there once something has happened. (The finish comes after the last checkpoint.)
static bool FlagIsThere( size_t index )
{
	const bool finish = index == g_level.checkpoints.size();
	const int waits   = finish ? g_level.finishWaits : g_level.waits[index];
	return (!finish || g_level.hasFinish) && (waits < 0 || SignalIsOn( waits ));
}

static int FlagsThere()
{
	int there = 0;
	for ( size_t i = 0; i <= g_level.checkpoints.size(); i++ ) there += FlagIsThere( i );
	return there;
}

static int g_flagsShown = 0;       // How many were there when they were last handed over.

// Hands the flags, as they are now, to the thread that draws them. A level with rooms of its own
// shows the last one and the next. (Quiet ones never are, and the one after them is the next.)
static void ShowLevelFlags()
{
	std::vector<ShownFlag> flags;
	const size_t count = g_level.checkpoints.size();
	const auto isQuiet = []( int i ) { return i >= 0 && i < (int) g_level.quiet.size() && g_level.quiet[i]; };
	int last = g_checkpoint, next = g_checkpoint + 1;
	while ( isQuiet( last ) ) last--;
	while ( isQuiet( next ) ) next++;
	for ( size_t i = 0; i <= count; i++ ) {
		const bool isNear = (int) i == last || (int) i == next;
		if ( !FlagIsThere( i ) || isQuiet( (int) i ) || (g_level.place && !isNear) ) continue;
		const ShownFlag shown = { i < count ? g_level.checkpoints[i] : g_level.finish, i == count, g_grabbedAt[i] };
		flags.push_back( shown );
	}
	g_flagsShown = FlagsThere();
	ShowFlags( flags );
}

static void HideFlags()
{
	ShowFlags( std::vector<ShownFlag>() );
}

bool StartCustomLevel( const char* path, bool invite )
{
	if ( !CustomLevelsWork() ) return false;
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || harry->m_healthValue <= 0 ) return false;   // At the title, or dying.

	CustomLevel level;
	char error[256];
	if ( !ReadLevelFile( path, level, error, sizeof(error) ) ) {
		mp_log( "[LV] %s : %s.\n", path, error );
		return false;
	}
	if ( !GameHasModels( level ) ) {
		mp_log( "[LV] %s : it has something the game doesn't.\n", path );
		return false;
	}
	if ( level.place && !PlaceCanBeMade( *level.place ) ) {
		mp_log( "[LV] %s : its place is too much for the game.\n", path );
		return false;
	}

	HideFlags();
	if ( !g_playing ) g_cameFrom = Gizmod::getCurrentLevelCRC();
	g_arrived    = false;
	g_key        = LevelKey( level.hash );
	g_level      = level;
	g_playing    = true;
	g_asked      = true;
	g_loaded     = false;
	g_placed     = false;
	g_finished   = false;
	g_checkpoint = -1;
	g_grabbedAt.assign( g_level.checkpoints.size() + 1, 0 );
	mp_log( "[LV] Going to \"%s\" (in level 0x%.8X, %u pieces, file 0x%.8X).\n", g_level.name, g_level.base, (unsigned) g_level.pieces.size(), g_level.hash );
	ForgetSignals();
	ForgetPieces();
	ForgetShown();
	LeaveRace();
	EnterLevel( g_level, invite && !PlayersInLevel( g_level.hash, 0 ) );
	OfferLevel( &g_level );
	ScheduleWorldLoad( WORLD_LOADER, g_level.base, false );
	return true;
}

// Back to where he starts, as if he had just come.
static void StartOver( EIHarry* harry, const LevelFlag& at )
{
	g_finished   = false;
	g_checkpoint = -1;
	g_grabbedAt.assign( g_level.checkpoints.size() + 1, 0 );
	ForgetSignals();
	ForgetPieces();
	ForgetShown();
	ShowLevelFlags();
	PutHarry( harry, at );
	Heal( harry );
}

void RestartCustomLevel()
{
	EIHarry* harry = Gizmod::getHarry();
	if ( g_loaded && harry && harry->m_healthValue > 0 ) StartOver( harry, g_level.start );
}

void LeaveCustomLevel()
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !g_loaded || !harry || harry->m_healthValue <= 0 ) return;

	// From the level's own arena, not back into the fight.
	const bool same = !g_cameFrom || g_cameFrom == g_level.base;
	ScheduleWorldLoad( WORLD_LOADER, same ? GATES_OF_EL_DORADO : g_cameFrom, false );
}

const CustomLevel* CustomLevelAboutToLoad()
{
	EndLevelLook();
	return g_playing && g_asked && Gizmod::getCurrentLevelCRC() == g_level.base ? &g_level : 0;
}

// The raft lies that deep under the top of its water. In the game's levels one still sees its ring, but
// in a custom level's water there was nothing left of it but Harry's head and shoulders. (Mostly the fog's doing :
// LevelLook.cpp, the waves.)
static float* const RAFT_DEPTH = (float*) 0x8EE080;

static void FloatRaft( bool higher )
{
	static const float GAMES_OWN = 0.7F, OURS = 0.1F;     // (Above the water he never gets off the ground with it.)
	*RAFT_DEPTH = higher ? OURS : GAMES_OWN;
}

// The rings a raft and its oars make, and the splashes, are drawn before a water one sees through : the water
// goes over them, and they're gone. The electric kind is one of those (0.5). Whole (1) it looks the same, and is drawn
// before them, as the jungle's is.
static float* const ELECTRIC_WATER_WHOLE = (float*) (0x8F7510 + 3 * 0x34 + 0xC);     // In the game's table of kinds.

static void ShowRings( bool onElectricWater )
{
	static const float GAMES_OWN = 0.5F, WHOLE = 1.0F;
	*ELECTRIC_WATER_WHOLE = onElectricWater ? WHOLE : GAMES_OWN;
}

const CustomLevel* CustomLevelLoading( bool again )
{
	if ( !g_playing ) return 0;
	HideFlags();
	EndLevelShot();
	ForgetCameraWalls();
	ForgetSafePlace();

	// Again : Harry comes back to life. A first load that we didn't ask for is a door, or the
	// game's own arena.
	const bool ours = Gizmod::getCurrentLevelCRC() == g_level.base && (again || g_asked);
	g_asked  = false;
	g_loaded = ours;
	g_placed = false;
	FloatRaft( ours );
	ShowRings( ours );
	if ( ours ) return &g_level;

	mp_log( "[LV] Left \"%s\".\n", g_level.name );
	g_playing = false;
	TakeGearBack();
	ReleaseLevelSounds();
	LeaveRace();
	LeftLevel();
	OfferLevel( 0 );
	return 0;
}


// --------------------------------------------------------------------------------
// The run.
// --------------------------------------------------------------------------------

static EICameraFollow* FollowCamera()
{
	ERLevel* level = Gizmod::getLevel();
	if ( !level ) return 0;
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* instance = (EInstance*) e->m_ptr;
		if ( instance && *(uint32_t*) instance == FOLLOW_CAMERA_VTABLE ) return (EICameraFollow*) instance;
	}
	return 0;
}

// Behind him, looking his way, as when it has followed him there. It eases towards him from
// where it was otherwise, across the whole level, and keeps looking the old way.
void PlaceCamera( const LevelFlag& at )
{
	// The places it eases : what it looks at (now, and in the end), and where it is itself (its matrix too).
	static const uint32_t LOOKS_AT[] = { 0xB4, 0xC0, 0x158, 0x164, 0x18C, 0x198 }, STANDS_AT[] = { 0xCC, 0x110 };
	static const uint32_t FLOOR_HEIGHT = 0x170, FLOOR = 0x174;   // Where he stood last.
	static const float LOOK_HEIGHT = 4.1F, DISTANCE = 34.8F, RISE = 3.5F;

	EICameraFollow* camera = FollowCamera();
	if ( !camera ) return;

	const float angle = at.turn * MP_PI / 180.0F;
	const Vector3f look  = { at.position[0], at.position[1], at.position[2] + LOOK_HEIGHT };
	float distance = sqrtf( DISTANCE * DISTANCE + RISE * RISE );
	Vector3f stand = { look.x + sinf( angle ) * DISTANCE, look.y - cosf( angle ) * DISTANCE, look.z + RISE };
	if ( g_level.place ) {
		// In front of the wall behind him, if there is one : the game would put it anywhere.
		static const float BEFORE_WALL = 2.0F / DISTANCE;
		const float wall = PlaceWallAlong( *g_level.place, &look.x, &stand.x );
		const float share = wall < 1.0F ? (wall - BEFORE_WALL > 0.1F ? wall - BEFORE_WALL : 0.1F) : 1.0F;
		distance *= share;
		stand.x = look.x + (stand.x - look.x) * share;
		stand.y = look.y + (stand.y - look.y) * share;
		stand.z = look.z + (stand.z - look.z) * share;
	}
	for ( uint32_t offset : LOOKS_AT )  *(Vector3f*) ((uint8_t*) camera + offset) = look;
	for ( uint32_t offset : STANDS_AT ) *(Vector3f*) ((uint8_t*) camera + offset) = stand;
	*(float*) ((uint8_t*) camera + FLOOR_HEIGHT) = at.position[2];
	memcpy( (uint8_t*) camera + FLOOR, at.position, 3 * sizeof(float) );
	camera->m_distance = camera->m_targetDistance = distance;
	camera->m_pitch    = camera->m_targetPitch    = atan2f( RISE, DISTANCE );
	// (Its yaw is 0 when it looks along -Y, and turns the other way.)
	camera->m_yaw = camera->m_targetYaw = remainderf( MP_PI - angle, 2.0F * MP_PI );
}

void PutHarry( EIHarry* harry, const LevelFlag& at )
{
	LetGoOfLever( harry );
	const float angle = at.turn * MP_PI / 180.0F;
	Matrix4f m = { {
		{  cosf( angle ), sinf( angle ), 0.0F, 0.0F },
		{ -sinf( angle ), cosf( angle ), 0.0F, 0.0F },
		{ 0.0F, 0.0F, 1.0F, 0.0F },
		{ at.position[0], at.position[1], at.position[2], 1.0F } } };
	EIHarry_Teleport( harry, &m, true, 1.0F );

	if ( !g_finished ) ForgetRepeatedSignals( g_level );    // (The water stays where he left it.)
	MendPieces( g_level );
	PlaceCamera( at );
	memcpy( &g_standsAt.x, at.position, sizeof(at.position) );
	g_stoodAt     = g_standsAt;
	g_cameraAt    = at;
	g_cameraSince = GetTickCount();
	g_cameraHold  = CAMERA_HOLD_MS;
}

// In some boxes the camera doesn't follow him from as far as it likes to : what chases him would be round it.
static void KeepCameraClose( const Vector3f& harry )
{
	for ( const LevelCloseup& c : g_level.closeups ) {
		if ( !c.box.Has( &harry.x ) ) continue;
		EICameraFollow* camera = FollowCamera();
		if ( !camera ) return;
		if ( camera->m_targetDistance > c.distance ) camera->m_targetDistance = c.distance;
		if ( camera->m_distance > c.distance ) camera->m_distance = c.distance;
		return;
	}
}

static const LevelFlag& LastFlag()
{
	if ( g_finished ) return g_level.finish;
	return g_checkpoint < 0 ? g_level.start : g_level.checkpoints[g_checkpoint];
}

// Below this, he's back there.
static float FallHeight()
{
	if ( g_finished ) return g_level.finishFall;
	return g_checkpoint < 0 ? g_level.fall : g_level.falls[g_checkpoint];
}

static bool Reached( const Vector3f& harry, const LevelFlag& flag )
{
	const float dx = harry.x - flag.position[0], dy = harry.y - flag.position[1], dz = harry.z - flag.position[2];
	return dx * dx + dy * dy < FLAG_REACH * FLAG_REACH && fabsf( dz ) < FLAG_HEIGHT;
}

// He's at a checkpoint, or in the room it stands for.
static bool ReachedCheckpoint( const Vector3f& harry, int index )
{
#ifdef PTLE_MP_EMBEDTESTS
	// (A test runs past all of them : only their rooms count, where they have one.)
	static const bool pastFlags = GetEnvironmentVariableA( "PTLE_MP_NOFLAGS", 0, 0 ) > 1;
	const LevelBox& room = g_level.rooms[index];
	if ( pastFlags && room.low[0] < room.high[0] ) return FlagIsThere( index ) && room.Has( &harry.x );
#endif
	return FlagIsThere( index ) && (Reached( harry, g_level.checkpoints[index] ) || g_level.rooms[index].Has( &harry.x ));
}

void AskForLevel( LevelRequest request, const char* path )
{
	AcquireSRWLockExclusive( &g_requestLock );
	g_request     = request;
	g_requestPath = path;
	ReleaseSRWLockExclusive( &g_requestLock );
}

// Whether he can be sent to another level now. Just back from a death (or in from another level) the
// game drops it : it says he's in the new level, and he stays where he is, unseen by the others. His next
// death was for good then. So what's asked for waits, as it does while he's dying.
static bool CanGoNow( const EIHarry* harry )
{
	static const uint32_t SETTLED_MS = 1000;
	return harry->m_healthValue > 0 && !g_levelLeaving && GetTickCount() - HsArrivedAt() >= SETTLED_MS;
}

// True : something was.
static bool DoWhatWasAsked( const EIHarry* harry )
{
	if ( !CanGoNow( harry ) ) return false;

	AcquireSRWLockExclusive( &g_requestLock );
	const LevelRequest request = g_request;
	const std::string path     = g_requestPath;
	g_request = LEVEL_NOTHING;
	ReleaseSRWLockExclusive( &g_requestLock );

	if ( request == LEVEL_RESTART ) RestartCustomLevel();
	if ( request == LEVEL_LEAVE )   LeaveCustomLevel();
	if ( request == LEVEL_START || request == LEVEL_JOIN )
		if ( !StartCustomLevel( path.c_str(), request == LEVEL_START ) )
			Toast( CustomLevelsWork() ? "That level can't be started now" : "Another mod is in the way of custom levels" );
	if ( request == LEVEL_RACE && g_placed && !StartRace() ) Toast( "Not everyone is ready : try again in a moment" );
	return request != LEVEL_NOTHING;
}

// Back at a flag, what goes back to its place with him takes a tick or two : it can't touch him yet.
static uint32_t g_backAt = 0;
static const uint32_t SAFE_MS = 250;

static void BackToFlag( EIHarry* harry, const char* why )
{
	const Vector3f at = harry->m_position;
	if ( g_finished ) mp_log( "[LV] %s at (%.1f, %.1f, %.1f) : back to the finish.\n", why, at.x, at.y, at.z );
	else mp_log( "[LV] %s at (%.1f, %.1f, %.1f) : back to checkpoint %d.\n", why, at.x, at.y, at.z, g_checkpoint + 1 );
	EndLevelShot();
	PutHarry( harry, LastFlag() );
	Heal( harry );
	g_backAt = GetTickCount();
}

static void RememberGround( EIHarry* harry )
{
	static const uint32_t EVERY_MS = 400;    // (Not where he ran into the ice.)
	static uint32_t lookedAt = 0;

	if ( !g_level.freezes || !harry->m_onGround || GetTickCount() - lookedAt < EVERY_MS ) return;
	lookedAt = GetTickCount();
	const Vector3f at = harry->m_position;
	if ( GroundBelow( g_level, harry, &at.x ) || (g_level.place && PlaceGroundBelow( *g_level.place, &at.x, 4.0F )) ) {
		g_stoodAt = g_standsAt;
		g_standsAt = at;
	}
}

static uint32_t g_hurtAt = 0;

// Something that hurts or freezes him touches him.
static void HurtHarry( EIHarry* harry, PieceTouch touch, const Vector3f& away )
{
	static const uint32_t REST_MS = 1500;    // Not again so soon : he gets up first.

	if ( GetTickCount() - g_hurtAt < REST_MS ) return;
	g_hurtAt = GetTickCount();
	const bool alive = touch == TOUCH_FREEZES ? Freeze( harry, g_stoodAt ) : ThrowBack( harry, away );
	if ( !alive ) BackToFlag( harry, "Out of hearts" );
}

static bool IsInDeadlyWater( const EIHarry* harry, float deep )
{
	static const uint16_t RAFT_FIRST = 107, RAFT_LAST = 110;   // His states with the raft : raftintrofalling to raftland.

	if ( harry->m_stateID >= RAFT_FIRST && harry->m_stateID <= RAFT_LAST ) return false;
	const Vector3f at = harry->m_position;
	for ( const LevelWater& w : g_level.waters ) {
		if ( !w.deadly || fabsf( at.x - w.position[0] ) > w.size[0] / 2.0F || fabsf( at.y - w.position[1] ) > w.size[1] / 2.0F ) continue;
		if ( at.z < w.position[2] - deep && at.z > w.position[2] - 30.0F ) return true;
	}
	return false;
}

// In water that's deadly, for longer than it takes to get on his raft.
static bool StaysInDeadlyWater( const EIHarry* harry )
{
	static const float WADES = 2.0F;    // (That's where he gets on it.)
	static const uint32_t LONG_ENOUGH_MS = 1200, PAUSE_MS = 100;
	static uint32_t lastTick = 0, inItMs = 0;

	// (The time he's looking in his backpack for the raft doesn't count.)
	const uint32_t now = GetTickCount(), since = now - lastTick;
	lastTick = now;
	if ( !IsInDeadlyWater( harry, WADES ) ) inItMs = 0;
	else if ( since < PAUSE_MS )            inItMs += since;
	return inItMs > LONG_ENOUGH_MS;
}

// The game itself gives him a shock where he'd begin to swim in electric water, and puts him down where it
// thinks he was safe : at his last flag here. The camera is its own too. True : he was put back without all that.
static bool WaterTick( EIHarry* harry )
{
	static const float LOWEST_DROP = 5.0F, HIS_ROOM = 8.0F;      // (Harry is 5.5 high.)
	static const float NEARLY_SWIMS = 2.6F;   // (From 3.5 on the game takes a heart.)
	static bool dropping = false;

	DropTick( harry );
	if ( IsDroppedByShock( harry ) ) {
		if ( dropping ) return false;
		dropping = true;
		mp_log( "[LV] A shock : he comes down at checkpoint %d, %d hearts left.\n", g_checkpoint + 1, harry->m_healthValue );
		if ( !g_finished ) ForgetRepeatedSignals( g_level );
		MendPieces( g_level );
		return false;
	}
	dropping = false;
	const bool stays = StaysInDeadlyWater( harry );
	if ( !IsInDeadlyWater( harry, 0.0F ) ) return false;
	const LevelFlag& flag = LastFlag();
	const Vector3f place = { flag.position[0], flag.position[1], flag.position[2] };
	SetSafePlace( harry, place, max( LOWEST_DROP, RoomOver( place, DROP_HEIGHT + HIS_ROOM ) - HIS_ROOM ) );
	if ( IsFrozen( harry ) ) return false;
	if ( harry->m_healthValue <= 1 && (stays || IsInDeadlyWater( harry, NEARLY_SWIMS )) ) {
		BackToFlag( harry, "Out of hearts in the water" );
		return true;
	}
	if ( stays ) Shock( harry );      // (Where the ground is just too high for the game's own.)
	return false;
}

void CustomLevelTick( EIHarry* harry )
{
	// Not the rest too : his position is still the old one, he'd grab the flag he stood at.
	if ( DoWhatWasAsked( harry ) || !g_loaded ) return;

	if ( !g_placed ) {
		g_placed = true;
		LeversAreNew();
		PutHarry( harry, LastFlag() );
		GiveGear( harry );
		LevelLookTick( g_level, harry, true );
		g_cameraHold = CAMERA_LOAD_HOLD_MS;
		LoadLevelSounds();
		ShowLevelFlags();
		if ( !g_arrived ) ArrivedInLevel();
		g_arrived = true;
		return;
	}
	if ( GetTickCount() - g_cameraSince < g_cameraHold ) PlaceCamera( g_cameraAt );

	const int treasures = TreasuresFound();
	const bool shown = LevelShotShown();
	LeversTick( g_level );
	SignalsTick( g_level, harry );
	LevelShotsTick( g_level );
	const bool cut = LevelShotShown() != shown;    // To another place at once : its fog too.
	if ( LevelShotShown() ) g_backAt = g_hurtAt = GetTickCount();    // (Nothing touches him.)
	LevelEffectsTick( g_level, harry );
	KeepCameraClose( harry->m_position );
	LevelCameraTick( g_level, harry );
	MovePieces( g_level, harry );
	if ( TreasuresFound() > treasures ) PlayLevelSound( harry, SOUND_TREASURE );
	LevelLookTick( g_level, harry, cut );
	if ( RaceTick( harry ) ) {
		LevelFlag start = g_level.start;
		RaceStartPlace( g_level, harry, start.position );
		StartOver( harry, start );
		return;
	}

	if ( WaterTick( harry ) ) return;
	// (He's somewhere above it, while the ice falls down. After a shock too.)
	if ( IsFrozen( harry ) ) {
		g_backAt = g_hurtAt = GetTickCount();
		return;
	}
	RememberGround( harry );

	const Vector3f at = harry->m_position;
	if ( GetTickCount() - g_backAt > SAFE_MS ) {
		Vector3f away;
		const PieceTouch touch = TouchesDanger( g_level, harry, &away );
		if ( touch == TOUCH_DEADLY ) {
			BackToFlag( harry, "Hit" );
			return;
		}
		if ( touch != TOUCH_NOTHING ) HurtHarry( harry, touch, away );
	}
	if ( FlagsThere() != g_flagsShown ) ShowLevelFlags();
	// Only onwards : an earlier flag doesn't take him back.
	for ( int i = g_checkpoint + 1; i < (int) g_level.checkpoints.size() && !g_finished; i++ ) {
		if ( !ReachedCheckpoint( at, i ) ) continue;
		Heal( harry );
		g_checkpoint   = i;
		g_grabbedAt[i] = GetTickCount() | 1;
		ShowLevelFlags();
		mp_log( "[LV] Checkpoint %d of %u.\n", i + 1, (unsigned) g_level.checkpoints.size() );
		if ( !g_level.quiet[i] ) PlayLevelSound( harry, SOUND_FLAG );
	}
	// (After the flags : the next one may be lower than the last one's fall height.)
	if ( at.z < FallHeight() ) {
		BackToFlag( harry, "Fell" );
		return;
	}
	if ( FlagIsThere( g_level.checkpoints.size() ) && !g_finished && Reached( at, g_level.finish ) ) {
		g_finished = true;
		g_grabbedAt.back() = GetTickCount() | 1;
		if ( g_level.finishGives >= 0 ) GiveSignal( g_level.finishGives );
		ShowLevelFlags();
		mp_log( "[LV] Finished \"%s\".\n", g_level.name );
		PlayLevelSound( harry, SOUND_FINISH );
		char text[64] = "Finish!";
		if ( g_level.treasures ) sprintf_s( text, "Finish! %d of %d treasures", TreasuresFound(), g_level.treasures );
		Toast( text );
		FinishRace();
	}
}
