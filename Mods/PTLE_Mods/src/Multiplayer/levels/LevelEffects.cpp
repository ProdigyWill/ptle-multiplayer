#include "LevelEffects.h"

#include "CustomLevels.h"
#include "LevelClock.h"
#include "LevelFile.h"
#include "LevelHits.h"
#include "LevelObjects.h"
#include "LevelPieces.h"
#include "LevelShots.h"
#include "LevelSignals.h"
#include "Multiplayer.h"
#include "Projectiles.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EInstance.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"
#include "ptle/math/Vector3f.h"

#include "utils/func.h"

#include <math.h>


static const uint32_t FIRST_EFFECT_ID = 0x4C580000;

uint32_t EffectID( int index )
{
	return FIRST_EFFECT_ID + index;
}

// Whether an EIParticleEmit makes new particles. (Those it made live on for as long as they do.)
static const uint32_t EMITS = 0x1DD;
GET_METHOD( 0x6339E0, void, ParticleEmit_SetOn, EInstance*, bool );

static bool IsOn( const LevelEffect& e )
{
	if ( e.until >= 0 && SignalIsOn( e.until ) ) return false;
	if ( e.when < 0 ) return true;
	const float age = SignalAge( e.when );
	return age >= e.afterSeconds && (e.forSeconds == 0.0F || age < e.afterSeconds + e.forSeconds);
}

static void SetEffects( const CustomLevel& level, ERLevel* world )
{
	if ( level.effects.empty() ) return;
	for ( HashMapEntry* e = world->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* effect = (EInstance*) e->m_ptr;
		if ( !effect ) continue;
		const uint32_t index = effect->m_uniqueID - EffectID( 0 );
		if ( index >= level.effects.size() ) continue;
		const bool on = IsOn( level.effects[index] );
		if ( (*((uint8_t*) effect + EMITS) != 0) != on ) ParticleEmit_SetOn( effect, on );
	}
}

static bool IsNear( const LevelThrower& thrower, const Vector3f& at, float distance )
{
	const float dx = thrower.position[0] - at.x, dy = thrower.position[1] - at.y, dz = thrower.position[2] - at.z;
	return dx * dx + dy * dy + dz * dz < distance * distance;
}

// Whether it does by now.
static bool Throws( const LevelThrower& thrower )
{
	return SignalsLetGo( thrower.when, thrower.whens, thrower.afterSeconds );
}

// Which way he came : back from where he's going. (Kept while he stands still.)
static Vector3f CameFrom( const EIHarry* harry )
{
	static const float MOVED = 0.05F, FAR_OFF = 5.0F;     // In a tick. (Farther : he was put somewhere.)
	static Vector3f last = harry->m_position, back = { 0.0F, -1.0F, 0.0F };

	const Vector3f at = harry->m_position;
	const float x = last.x - at.x, y = last.y - at.y, moved = sqrtf( x * x + y * y );
	last = at;
	// (Not while he's thrown back : that's the other way.)
	if ( moved > MOVED && moved < FAR_OFF && !IsThrownBack( harry ) ) { back.x = x / moved; back.y = y / moved; }
	return back;
}

static Vector3f g_cameFrom = { 0.0F, -1.0F, 0.0F };

// Being shaken stops him for a good half second, so under many of them he hardly got anywhere : not again until
// this long after the last time. The others burst on his shield all the same.
static bool IsShakenAgain()
{
	static const ULONGLONG APART_MS = 1400;
	static ULONGLONG shakenAt = 0;
	const ULONGLONG now = GetTickCount64();
	if ( now - shakenAt < APART_MS ) return false;
	shakenAt = now;
	return true;
}

// What the throwers throw takes no heart : on the shield it only shakes him, and without it it throws him back
// where he came from. (As the game has it each took one, on the shield now and then too.)
Rain WhatRainsOnHim( EIHarry* harry, Vector3f* back )
{
	static const float UNDER_THEM = 50.0F;

	const CustomLevel* level = PlayingLevel();
	bool under = false;
	if ( level ) for ( const LevelThrower& t : level->throwers ) under |= Throws( t ) && IsNear( t, harry->m_position, UNDER_THEM );
	if ( !under ) return RAIN_NONE;
	if ( ShieldIsUp( harry ) ) return IsShakenAgain() ? RAIN_ON_SHIELD : RAIN_IGNORED;
	if ( IsThrownBack( harry ) ) return RAIN_IGNORED;      // (Down already.)
	*back = g_cameFrom;
	return RAIN_THROWS_BACK;
}

// How late one of its throws is, 0 to 1 : anything, but the same for everyone.
static float HowLate( uint32_t thrower, uint32_t turn )
{
	uint32_t n = (turn * 0x9E3779B1) ^ (thrower * 0x85EBCA77);
	n = (n ^ (n >> 15)) * 0x2C1B3C6D;
	n = (n ^ (n >> 12)) * 0x297A2D39;
	return ((n ^ (n >> 15)) & 0xFFFF) / 65536.0F;
}

// It throws once in each of its turns, at one moment of it or another.
static bool IsItsTurn( const LevelThrower& t, uint32_t index, uint64_t before, uint64_t now )
{
	const uint64_t period = (uint64_t) (t.seconds * 1000.0F), ahead = (uint64_t) (t.phase * period);
	for ( uint64_t turn = (before + ahead) / period; turn <= (now + ahead) / period; turn++ ) {
		const uint64_t at = turn * period + (uint64_t) (t.uneven * HowLate( index, (uint32_t) turn ) * (period - 1));
		if ( at > before + ahead && at <= now + ahead ) return true;
	}
	return false;
}

// How long what's thrown down takes to come down that far, in seconds (measured : a coconut).
static float FallTime( float height )
{
	static const float IN_A_SECOND = 30.0F;
	return height > 0.0F ? sqrtf( height / IN_A_SECOND ) : 0.0F;
}

// Those that seek him : he's on his way to where one thrown now would come down on his head, with no shield over it. So
// the others can fall as they like, and nobody gets through between them.
static bool FindsHim( const LevelThrower& t, uint32_t index, EIHarry* harry, const Vector3f& speed )
{
	static const float HALF_APART = 2.0F, HEAD = 5.0F;
	static const uint32_t REST_MS = 120;    // (Dashing he isn't always as fast : then another, a little later.)
	static uint32_t threwAt[MAX_THROWERS];

	if ( t.seeksFrom == 0.0F || ShieldIsUp( harry ) || IsThrownBack( harry ) ) return false;
	const Vector3f at = harry->m_position;
	const float falls = FallTime( t.seeksFrom - HEAD );
	if ( fabsf( at.x + speed.x * falls - t.position[0] ) > HALF_APART || fabsf( at.y + speed.y * falls - t.position[1] ) > HALF_APART ) return false;
	if ( GetTickCount() - threwAt[index] < REST_MS ) return false;
	threwAt[index] = GetTickCount();
	return true;
}

// How fast he goes, a second.
static Vector3f SpeedOf( const EIHarry* harry )
{
	static const uint32_t LONGEST_TICK = 100;
	static const float    FASTEST = 100.0F;      // (He was put somewhere.)
	static Vector3f last = harry->m_position;
	static uint32_t lastTick = 0;

	const uint32_t now = GetTickCount(), passed = now - lastTick;
	const Vector3f at = harry->m_position;
	Vector3f speed = { 0.0F, 0.0F, 0.0F };
	if ( passed && passed < LONGEST_TICK ) {
		speed.x = (at.x - last.x) * 1000.0F / passed;
		speed.y = (at.y - last.y) * 1000.0F / passed;
		if ( fabsf( speed.x ) + fabsf( speed.y ) > FASTEST ) speed.x = speed.y = 0.0F;
	}
	last     = at;
	lastTick = now;
	return speed;
}

// By the level's clock, so that they fall together for everyone, but for those that seek him. (Each player's own hit only him.)
static void Throw( const CustomLevel& level, ERLevel* world, EIHarry* harry )
{
	static const float NEAR_ENOUGH = 130.0F;
	static uint64_t lastMs = 0;

	const uint64_t now = LevelClockMs(), before = lastMs;
	const Vector3f speed = SpeedOf( harry );
	lastMs = now;
	if ( now <= before || now - before > 1000 || LevelShotShown() ) return;

	// (It asks its thrower which level it's in, and never hits it : any piece will do.)
	EInstance* thrower = FindObject( world, PieceID( 0 ) );
	if ( !thrower ) return;
	for ( size_t i = 0; i < level.throwers.size(); i++ ) {
		const LevelThrower& t = level.throwers[i];
		if ( !IsNear( t, harry->m_position, NEAR_ENOUGH ) || !Throws( t ) ) continue;
		if ( !IsItsTurn( t, (uint32_t) i, before, now ) && !FindsHim( t, (uint32_t) i, harry, speed ) ) continue;
		const Vector3f from = { t.position[0], t.position[1], t.position[2] }, way = { t.way[0], t.way[1], t.way[2] };
		ThrowProjectile( t.type, from, way, thrower );
	}
}

void LevelEffectsTick( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;
	SetEffects( level, world );
	if ( level.throwers.empty() ) return;
	Throw( level, world, harry );
	g_cameFrom = CameFrom( harry );
}
