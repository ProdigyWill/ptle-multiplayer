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
	if ( level ) for ( const LevelThrower& t : level->throwers ) under |= IsNear( t, harry->m_position, UNDER_THEM );
	if ( !under ) return RAIN_NONE;
	if ( ShieldIsUp( harry ) ) return IsShakenAgain() ? RAIN_ON_SHIELD : RAIN_IGNORED;
	if ( IsThrownBack( harry ) ) return RAIN_IGNORED;      // (Down already.)
	*back = g_cameFrom;
	return RAIN_THROWS_BACK;
}

// By the level's clock, so that they fall together for everyone. (Each player's own hit only him.)
static void Throw( const CustomLevel& level, ERLevel* world, EIHarry* harry )
{
	static const float NEAR_ENOUGH = 130.0F;
	static uint64_t lastMs = 0;

	const uint64_t now = LevelClockMs(), before = lastMs;
	lastMs = now;
	if ( now <= before || now - before > 1000 || LevelShotShown() ) return;

	// (It asks its thrower which level it's in, and never hits it : any piece will do.)
	EInstance* thrower = FindObject( world, PieceID( 0 ) );
	if ( !thrower ) return;
	for ( const LevelThrower& t : level.throwers ) {
		const uint64_t period = (uint64_t) (t.seconds * 1000.0F), ahead = (uint64_t) (t.phase * period);
		if ( (now + ahead) / period == (before + ahead) / period ) continue;
		if ( !IsNear( t, harry->m_position, NEAR_ENOUGH ) ) continue;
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
