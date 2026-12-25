#include "LevelEffects.h"

#include "LevelClock.h"
#include "LevelFile.h"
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

// What breaks on his shield, held up, sometimes takes a heart all the same (seen : two in 5 seconds
// under three throwers) : he gets it back.
static void KeepShielded( const CustomLevel& level, EIHarry* harry )
{
	static const float UNDER_THEM = 50.0F;
	static bool wasUp = false;
	static auto had = harry->m_healthValue;

	const bool up = ShieldIsUp( harry );
	if ( up && wasUp && harry->m_healthValue > 0 && harry->m_healthValue < had ) {
		for ( const LevelThrower& t : level.throwers ) {
			if ( !IsNear( t, harry->m_position, UNDER_THEM ) ) continue;
			harry->m_healthValue = had;
			break;
		}
	}
	wasUp = up;
	had   = harry->m_healthValue;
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
	KeepShielded( level, harry );
}
