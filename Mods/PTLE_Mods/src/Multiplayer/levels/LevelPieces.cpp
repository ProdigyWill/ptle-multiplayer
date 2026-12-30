#include "LevelPieces.h"

#include "LevelClock.h"
#include "LevelEffects.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelShots.h"
#include "LevelSignals.h"
#include "PieceGrab.h"
#include "PieceMarks.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"

#include "injector/injector.hpp"

#include "utils/func.h"

#include <Windows.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>


// An EIGamePlatform's own position and rotation (a quaternion). Its tick (0x48DFB0) builds
// its transform, box and collision from them, and carries whoever stands on it.
static const uint32_t PLATFORM_POSITION = 0x1EC;
static const uint32_t PLATFORM_ROTATION = 0x204;

static const float HARRY_HEIGHT = 5.5F;
static const float REACH        = 2.5F;   // From Harry's middle : the game stops him 2 units from a wall.
static const float TOUCH_MARGIN = 0.4F;
static const float SMALL_PIECE  = 8.0F;

static const uint32_t VISIBLE     = 1;       // In m_flags.
static const uint32_t WARNING_MS  = 600;     // It flickers this long before it goes (or for a third of its time, if that's less).
static const uint32_t FLICKER_MS  = 60;

static bool g_gone[MAX_PIECES];              // Blinked away or crumbled.
static uint32_t g_steppedOn[MAX_PIECES];     // The crumbling ones : when (GetTickCount, 0 : not yet).

static float g_went[MAX_PIECES];             // Those that go once : seconds into their move.
static float g_haste[MAX_PIECES];            // Those that chase him : how many times as fast they go now (less than 1 : they haven't begun).
static bool  g_taken[MAX_PIECES];
static bool  g_inHand[MAX_PIECES];           // He's taking it : it's in his hand, and nothing to bump into.
static bool  g_passes[MAX_PIECES];           // What falls on him goes through him : he'd be carried up when it starts over.
static bool  g_stopped[MAX_PIECES];          // His shield stopped it : it's gone until its move starts over.
static float g_wasAlong[MAX_PIECES];         // How far into that move it was at the last tick.
static uint8_t g_hitBy[MAX_PIECES];          // What it was hit by since the last tick (a bit for each HitBy).
static float g_height[MAX_PIECES];           // Those that crush : where they were at the last tick...
static bool  g_sinks[MAX_PIECES];            // ...and whether they're on their way down.
static uint32_t g_lastTick = 0;
static int  g_treasures = 0;                 // Found.

// How far into something that takes this many seconds we are, 0 to 1. By the level's clock,
// so the pieces are at the same place for everyone, whenever they came.
static float Progress( float seconds, float phase, int aheadMs )
{
	const uint64_t ms = LevelClockMs() + aheadMs;
	const uint64_t period = (uint64_t) (fabsf( seconds ) * 1000.0F);
	const float at = (float) (ms % period) / period + phase;
	return at - floorf( at );
}

void PiecePosition( const LevelPiece& piece, int aheadMs, float position[3] )
{
	float along = 0.0F;
	if ( piece.moveSeconds && !piece.Goes() ) {
		along = Progress( piece.moveSeconds, piece.phase, aheadMs );
		if ( !piece.loops ) along = 0.5F - 0.5F * cosf( along * 2.0F * MP_PI );   // Slower towards both ends.
		else if ( !piece.steady ) along *= along;   // It falls.
	}
	for ( int k = 0; k < 3; k++ ) position[k] = piece.position[k] + piece.move[k] * along;
	if ( !piece.circleSeconds ) return;

	const float round = Progress( piece.circleSeconds, piece.phase, aheadMs ) * (piece.circleSeconds > 0.0F ? 2.0F : -2.0F) * MP_PI;
	const float out = piece.circleRadius * cosf( round ), aside = piece.circleRadius * sinf( round );
	if ( piece.upright ) {
		const float turn = piece.turn * MP_PI / 180.0F;
		position[0] += cosf( turn ) * out;
		position[1] += sinf( turn ) * out;
		position[2] += aside;
	}
	else {
		position[0] += out;
		position[1] += aside;
	}
}

// How far it has spun and swung then, in degrees.
static float Turned( const LevelPiece& p, int aheadMs )
{
	return p.spinSeconds ? Progress( p.spinSeconds, p.phase, aheadMs ) * (p.spinSeconds > 0.0F ? 360.0F : -360.0F) : 0.0F;
}

static float Swung( const LevelPiece& p, int aheadMs )
{
	return p.swingSeconds ? p.swingDegrees * sinf( Progress( p.swingSeconds, p.phase, aheadMs ) * 2.0F * MP_PI ) : 0.0F;
}


// --------------------------------------------------------------------------------
// Pieces that vanish : not drawn, and not there for the game's lines and sweeps (Harry's
// ground, walls and ledges). They stay where they are : a platform sent away would carry
// whoever stands on it along.
// --------------------------------------------------------------------------------

static const uint32_t PLATFORM_VTABLE  = 0x8779C0;
static const uint32_t PLATFORM_SEGMENT = 0x48E420, PLATFORM_SWEEP = 0x48E450;   // Its +0x44 and +0x48.

static bool IsGone( const EInstance* platform )
{
	const uint32_t index = platform->m_uniqueID - PieceID( 0 );
	return index < (uint32_t) MAX_PIECES && (g_gone[index] || g_inHand[index] || g_passes[index]);
}

static bool __fastcall PlatformSegment( EInstance* self, void*, void* filter, void* from, void* to, void* hit )
{
	typedef bool (__thiscall *Func)( EInstance*, void*, void*, void*, void* );
	return !IsGone( self ) && ((Func) PLATFORM_SEGMENT)( self, filter, from, to, hit );
}

static bool __fastcall PlatformSweep( EInstance* self, void*, void* filter, void* from, void* to, void* shape, void* hit )
{
	typedef bool (__thiscall *Func)( EInstance*, void*, void*, void*, void*, void* );
	return !IsGone( self ) && ((Func) PLATFORM_SWEEP)( self, filter, from, to, shape, hit );
}

// Far things fade out, small ones first : an idol wasn't seen from 100 away. The pieces don't, nor
// do the level's effects (their class, EIParticleEmit, has the same function there).
static const uint32_t FADE_SLOT = 0x108, FADE_WITH_DISTANCE = 0x613410;
static const uint32_t PARTICLE_VTABLE = 0x8A6098;

static bool __fastcall FadeWithDistance( EInstance* self, void*, float distance )
{
	typedef bool (__thiscall *Func)( EInstance*, float );
	static const uint32_t FADE = 0x24, ALPHA = 0x1C;    // What it sets, and what comes of it with the two others (+0x20, +0x28).

	const bool gone = ((Func) FADE_WITH_DISTANCE)( self, distance );
	if ( self->m_uniqueID - PieceID( 0 ) >= (uint32_t) MAX_PIECES && self->m_uniqueID - EffectID( 0 ) >= (uint32_t) MAX_EFFECTS ) return gone;
	uint8_t* const at = (uint8_t*) self;
	*(float*) (at + FADE)  = 1.0F;
	*(float*) (at + ALPHA) = *(float*) (at + 0x20) * *(float*) (at + 0x28);
	return false;
}

static void InstallFadeHook()
{
	for ( uint32_t vtable : { PLATFORM_VTABLE, PARTICLE_VTABLE } ) {
		uint32_t* const slot = (uint32_t*) (vtable + FADE_SLOT);
		if ( *slot == FADE_WITH_DISTANCE ) injector::WriteMemory( slot, (uint32_t) &FadeWithDistance, true );
		else mp_log( "[LV] The fade at 0x%.8X isn't what we expect : small things vanish from afar.\n", (uint32_t) slot );
	}
}

// --------------------------------------------------------------------------------
// What hits the pieces : anything of the game's that hits a thing calls its OnHit (vtable +0xC8).
// --------------------------------------------------------------------------------

static const uint32_t PLATFORM_ON_HIT = 0x8779C0 + 0xC8;
static void* g_onHit;

static const uint32_t FLAG_SLING = 0x1, FLAG_TNT = 0x400, FLAG_TORCH = 0x800;
static const uint32_t FLAG_STRIKES = 0x4 | 0x8 | 0x10 | 0x20 | 0x80000;   // Charge, spin, jump, rising kick, down.

static __declspec(naked) void __stdcall CallOnHit( void* function, void* self, float damage, EInstance* source, uint32_t flags, float* direction, float force, void* params )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		push dword ptr [ebp + 36]
		push dword ptr [ebp + 32]
		push dword ptr [ebp + 28]
		push dword ptr [ebp + 24]
		push dword ptr [ebp + 20]
		push dword ptr [ebp + 16]
		mov  ecx, [ebp + 12]
		call dword ptr [ebp + 8]
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  32
	}
}

static void __stdcall _PlatformOnHit( EInstance* self, float damage, EInstance* source, uint32_t flags, float* direction, float force, void* params )
{
	const uint32_t index = self->m_uniqueID - PieceID( 0 );
	if ( index < (uint32_t) MAX_PIECES ) {
		static const struct { uint32_t flags; HitBy by; } ALL[] = { { FLAG_SLING, HIT_SLING }, { FLAG_TNT, HIT_TNT }, { FLAG_TORCH, HIT_TORCH }, { FLAG_STRIKES, HIT_STRIKE } };
		for ( const auto& a : ALL )
			if ( flags & a.flags ) PieceWasHit( self, a.by );
#ifdef PTLE_MP_EMBEDTESTS
		if ( !(flags & FLAG_TORCH) ) mp_log( "[AT] Piece %d hit : flags 0x%X, force %.1f.\n", index + 1, flags, force );
#endif
	}
	CallOnHit( g_onHit, self, damage, source, flags, direction, force, params );
}
MAKE_THISCALL_WRAPPER( PlatformOnHit, _PlatformOnHit );

void InstallPieceHooks()
{
	g_onHit = injector::ReadMemory<void*>( PLATFORM_ON_HIT, true );
	injector::WriteMemory<void*>( PLATFORM_ON_HIT, (void*) PlatformOnHit, true );

	InstallFadeHook();

	uint32_t* const segment = (uint32_t*) (PLATFORM_VTABLE + 0x44);
	uint32_t* const sweep   = (uint32_t*) (PLATFORM_VTABLE + 0x48);
	if ( *segment != PLATFORM_SEGMENT || *sweep != PLATFORM_SWEEP ) {
		mp_log( "[LV] The platforms' collision isn't what we expect : pieces that vanish stay solid.\n" );
		return;
	}
	injector::WriteMemory( segment, (uint32_t) &PlatformSegment, true );
	injector::WriteMemory( sweep, (uint32_t) &PlatformSweep, true );
}

bool PieceIsThere( int index )
{
	return !g_gone[index];
}

// How far into its blinking it is, in seconds : there first, then gone.
static float IntoBlink( const LevelPiece& p, int aheadMs )
{
	const float period = p.thereSeconds + p.goneSeconds;
	return Progress( period, p.phase, aheadMs ) * period;
}

bool PieceThereIn( const LevelPiece& piece, int aheadMs )
{
	return !piece.goneSeconds || IntoBlink( piece, aheadMs ) < piece.thereSeconds;
}

void MendPieces( const CustomLevel& level )
{
	memset( g_gone, 0, sizeof(g_gone) );
	memset( g_steppedOn, 0, sizeof(g_steppedOn) );
	memset( g_hitBy, 0, sizeof(g_hitBy) );
	memset( g_stopped, 0, sizeof(g_stopped) );
	// (What he was just taking is his.)
	for ( int i = 0; i < MAX_PIECES; i++ ) g_taken[i] |= g_inHand[i];
	memset( g_inHand, 0, sizeof(g_inHand) );
	LetGoOfPiece();
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( p.Goes() && !SignalsLetGo( p ) ) g_went[i] = 0.0F;
		g_haste[i] = 0.0F;
		// What gave a signal that's forgotten now has to be there to give it again.
		if ( p.gives >= 0 && IsRepeated( level, p.gives ) && !p.treasure ) g_taken[i] = false;
	}
}

void ForgetPieces()
{
	memset( g_taken, 0, sizeof(g_taken) );
	memset( g_inHand, 0, sizeof(g_inHand) );
	memset( g_passes, 0, sizeof(g_passes) );
	memset( g_went, 0, sizeof(g_went) );
	memset( g_haste, 0, sizeof(g_haste) );
	g_treasures = 0;
}

int TreasuresFound()
{
	return g_treasures;
}

static bool LineHits( EInstance* piece, uint32_t* filter, Vector3f from, Vector3f to );

static bool IsUnder( EInstance* piece, EIHarry* harry, const float position[3] )
{
	static const float ABOVE = 1.0F, BELOW = 0.7F;

	const Vector3f at = { position[0], position[1], position[2] };
	const AABB& b = piece->m_bounds;
	if ( at.x < b.m_min.x || at.x > b.m_max.x || at.y < b.m_min.y || at.y > b.m_max.y ) return false;
	if ( at.z < b.m_min.z || at.z > b.m_max.z + BELOW ) return false;
	const Vector3f from = { at.x, at.y, at.z + ABOVE }, to = { at.x, at.y, at.z - BELOW };
	return LineHits( piece, &harry->m_collisionFilter, from, to );
}

bool PieceUnder( int index, EIHarry* harry, const float position[3] )
{
	ERLevel* world = Gizmod::getLevel();
	EInstance* piece = world ? FindObject( world, PieceID( index ) ) : 0;
	return piece && !g_gone[index] && IsUnder( piece, harry, position );
}

static bool NotYetThere( const LevelPiece& p )
{
	const float after = p.whens || p.until >= 0 ? 0.0F : p.afterSeconds;
	return (p.from >= 0 && (!SignalIsOn( p.from ) || SignalAge( p.from ) < after)) || (p.Waits() && !p.Goes() && !SignalsLetGo( p ));
}

// What's thrown : until it's down (seconds), then it lies there, sinks into the ground and is gone.
static const float FALLS = 45.0F, LIES_SECONDS = 2.5F, SINKS_SECONDS = 1.2F;     // (FALLS : units a second, faster every second.)

static float DownAfter( const LevelPiece& p )
{
	const float up = p.flight[2];
	return (up + sqrtf( up * up + 2.0F * FALLS * (p.position[2] - p.floor) )) / FALLS;
}

static float SinceThrown( const LevelPiece& p )
{
	return SignalAge( p.from ) - p.afterSeconds;
}

static void FlownTo( const LevelPiece& p, int index, float position[3], float rotation[4] )
{
	static const float SINKS = 3.0F, TURNS = 260.0F;     // Units, and degrees a second.

	const float since = max( 0.0F, SinceThrown( p ) ), down = DownAfter( p ), flown = min( since, down );
	position[0] = p.position[0] + p.flight[0] * flown;
	position[1] = p.position[1] + p.flight[1] * flown;
	position[2] = p.position[2] + p.flight[2] * flown - FALLS / 2.0F * flown * flown;
	const float sunk = (since - down - LIES_SECONDS) / SINKS_SECONDS;
	if ( sunk > 0.0F ) position[2] -= SINKS * sunk;
	// (Each its own way round.)
	const float turned = TURNS * flown * (index % 2 ? 1.0F : -1.0F), share = (index % 5) / 4.0F;
	Quaternion( p.turn + turned * 0.3F, p.pitch + turned * share, p.roll + turned * (1.0F - share), rotation );
}

// How long it's still there (0 : gone), in ms.
static uint32_t ThereFor( const LevelPiece& p, int index, EInstance* piece, EIHarry* harry )
{
	uint32_t left = 0xFFFFFFFF;
	if ( g_taken[index] || g_stopped[index] || SignalsEnd( p ) ) return 0;
	if ( NotYetThere( p ) ) return 0;
	if ( p.flies && SinceThrown( p ) > DownAfter( p ) + LIES_SECONDS + SINKS_SECONDS ) return 0;
	if ( p.goneSeconds ) {
		const float at = IntoBlink( p, 0 );
		if ( at >= p.thereSeconds ) return 0;
		left = 1 + (uint32_t) ((p.thereSeconds - at) * 1000.0F);
	}
	if ( p.holdsSeconds ) {
		const uint32_t now = GetTickCount(), holds = (uint32_t) (p.holdsSeconds * 1000.0F);
		if ( g_steppedOn[index] && now - g_steppedOn[index] >= holds + (uint32_t) (p.backSeconds * 1000.0F) ) g_steppedOn[index] = 0;
		if ( !g_steppedOn[index] && harry->m_onGround && IsUnder( piece, harry, &harry->m_position.x ) ) {
			g_steppedOn[index] = now ? now : 0xFFFFFFFF;
#ifdef PTLE_MP_EMBEDTESTS
			mp_log( "[AT] Piece %d crumbles : he's at (%.1f, %.1f, %.1f).\n", index + 1, harry->m_position.x, harry->m_position.y, harry->m_position.z );
#endif
		}
		if ( g_steppedOn[index] ) {
			const uint32_t since = now - g_steppedOn[index];
			if ( since >= holds ) return 0;
			if ( holds - since < left ) left = holds - since;
		}
	}
	return left;
}

// How much of its time away has passed, 0 to 1. Less than 0 : it's there, or it isn't coming back.
static float TimeAway( const LevelPiece& p, int index )
{
	if ( !g_gone[index] || !p.Vanishes() || g_taken[index] || SignalsEnd( p ) || NotYetThere( p ) ) return -1.0F;
	float share = -1.0F;
	if ( p.goneSeconds ) {
		const float at = IntoBlink( p, 0 ) - p.thereSeconds;
		if ( at >= 0.0F ) share = at / p.goneSeconds;
	}
	if ( g_steppedOn[index] ) {
		const float at = (GetTickCount() - g_steppedOn[index]) / 1000.0F - p.holdsSeconds;
		if ( at >= 0.0F && (share < 0.0F || at / p.backSeconds < share) ) share = at / p.backSeconds;
	}
	return share < 1.0F ? share : 1.0F;
}

static void ShowPiece( const LevelPiece& p, EInstance* piece, int index, uint32_t left )
{
	const float lasts = p.holdsSeconds ? p.holdsSeconds : p.thereSeconds;
	const uint32_t third = (uint32_t) (lasts * 1000.0F / 3.0F), warning = third < WARNING_MS ? third : WARNING_MS;
	g_gone[index] = left == 0;
	const bool shown = left > warning || (left / FLICKER_MS) % 2;
	if ( shown ) piece->m_flags |= VISIBLE;
	else piece->m_flags &= ~VISIBLE;
}


// What a piece says : an @ is how many with the same text have given their signal by now.
static std::string SaidBy( const CustomLevel& level, const LevelPiece& p )
{
	std::string said = p.says;
	const size_t at  = said.find( '@' );
	if ( at == std::string::npos ) return said;
	int count = 0;
	for ( const LevelPiece& other : level.pieces ) count += other.says == p.says && other.gives >= 0 && SignalIsOn( other.gives );
	return said.replace( at, 1, std::to_string( count ) );
}

// What comes of a piece he stepped on, took or hit.
static void Happens( const CustomLevel& level, const LevelPiece& p, int index, const char* how )
{
	const bool isNew = p.gives < 0 || GiveSignal( p.gives );
	if ( p.treasure ) {
		char text[64];
		sprintf_s( text, "Treasure %d of %d!", ++g_treasures, level.treasures );
		Toast( text );
	}
	if ( !isNew || (p.gives < 0 && !p.taken) ) return;
	mp_log( "[LV] Piece %d %s (signal %d).\n", index + 1, how, p.gives );
	if ( !p.says.empty() ) Toast( "%s", SaidBy( level, p ).c_str() );
}

void PieceWasHit( EInstance* instance, HitBy by )
{
	const uint32_t index = instance->m_uniqueID - PieceID( 0 );
	if ( index < (uint32_t) MAX_PIECES ) g_hitBy[index] |= 1 << by;
}

// Those taken by hand : the arm finds one, holds it for a moment, and then it's his.
static void GrabPiece( const CustomLevel& level, const LevelPiece& p, int index, EInstance* piece, EIHarry* harry )
{
	if ( g_inHand[index] ) {
		if ( HoldsPiece( harry ) ) {
			PutInHand( harry, (float*) ((uint8_t*) piece + PLATFORM_POSITION), (float*) ((uint8_t*) piece + PLATFORM_ROTATION) );
			return;
		}
		g_inHand[index] = false;
		g_taken[index]  = true;
		return;
	}
	if ( g_gone[index] || g_taken[index] || harry->m_healthValue <= 0 || !HandIsAt( harry, piece->m_bounds ) ) return;
	TakeInHand( harry );
	g_inHand[index] = true;
	Happens( level, p, index, "grabbed" );
}

// He steps on it, or takes it.
static void TouchPiece( const CustomLevel& level, const LevelPiece& p, int index, EInstance* piece, EIHarry* harry )
{
	static const float TAKE_REACH = 3.0F, TAKE_HEIGHT = 7.0F;

	if ( p.by != HIT_NOTHING ) {
		static const uint16_t SMASH_LANDS = 91;   // dubjumpstrikeland
		if ( p.by == HIT_SMASH && harry->m_stateID == SMASH_LANDS && IsUnder( piece, harry, &harry->m_position.x ) ) PieceWasHit( piece, HIT_SMASH );
		if ( (g_hitBy[index] & (1 << p.by)) && !g_gone[index] ) Happens( level, p, index, "hit" );
		g_hitBy[index] = 0;
		return;
	}
	if ( g_gone[index] || g_taken[index] || harry->m_healthValue <= 0 ) return;
	const Vector3f at = harry->m_position;
	if ( p.taken ) {
		const AABB& b = piece->m_bounds;
		if ( at.x + TAKE_REACH < b.m_min.x || at.x - TAKE_REACH > b.m_max.x || at.y + TAKE_REACH < b.m_min.y || at.y - TAKE_REACH > b.m_max.y ) return;
		if ( at.z + TAKE_HEIGHT < b.m_min.z || at.z - 1.0F > b.m_max.z ) return;
		g_taken[index] = true;
	}
	else if ( !harry->m_onGround || !IsUnder( piece, harry, &harry->m_position.x ) ) return;

	Happens( level, p, index, p.taken ? "taken" : "stepped on" );
}

// How many times as fast as its own speed something goes that chases him : more the farther he is ahead of it on
// its way. It gets there within a second or so, or one would see it jerk.
static float Haste( const LevelPiece& p, int index, float passed, const Vector3f& harry )
{
	static const float SECONDS = 0.5F;

	if ( p.chasesTimes == 0.0F ) return 1.0F;
	const float whole = sqrtf( p.move[0] * p.move[0] + p.move[1] * p.move[1] + p.move[2] * p.move[2] );
	const float his   = ((harry.x - p.position[0]) * p.move[0] + (harry.y - p.position[1]) * p.move[1] + (harry.z - p.position[2]) * p.move[2]) / whole;
	const float ahead = his - whole * g_went[index] / p.moveSeconds;
	const float share = his < p.chasesPast ? 0.0F : min( 1.0F, max( 0.0F, ahead / p.chasesFrom - 1.0F ) );
	float& haste = g_haste[index];
	if ( haste < 1.0F ) haste = 1.0F;
	haste += (1.0F + (p.chasesTimes - 1.0F) * share - haste) * (1.0F - expf( -passed / SECONDS ));
	return haste;
}

// How much of its way something has behind it that long into its move, 0 to 1, if it gathers speed at first.
static float Gathered( const LevelPiece& p, float went )
{
	const float first = p.gathersFrom, seconds = p.gathersSeconds;
	const float early = went < seconds ? went : seconds;
	const float way   = first * early + (1.0F - first) * early * early / (2.0F * seconds) + (went - early);
	return way / (p.moveSeconds - seconds * (1.0F - first) / 2.0F);
}

// Where a piece is that goes once, when its signals say so.
static void WentPosition( const LevelPiece& p, int index, float passed, const Vector3f& harry, float position[3] )
{
	if ( p.Harms() && LevelShotShown() ) passed = 0.0F;    // (He's held, so it waits for him.)
	passed *= Haste( p, index, passed, harry );
	const bool on = SignalsLetGo( p );
	float& went = g_went[index];
	went += on ? passed : -passed;
	if ( went < 0.0F ) went = 0.0F;
	if ( went > p.moveSeconds ) went = p.moveSeconds;
	const float share = went / p.moveSeconds;
	const float along = p.gathersSeconds ? Gathered( p, went ) : p.steady ? share : 0.5F - 0.5F * cosf( share * MP_PI );
	for ( int k = 0; k < 3; k++ ) position[k] = p.position[k] + p.move[k] * along;
}

// Turned over as far as it has gone from its place.
static void RolledRotation( const LevelPiece& p, const float position[3], float out[4] )
{
	const float dx = position[0] - p.position[0], dy = position[1] - p.position[1], dz = position[2] - p.position[2];
	const float flat = sqrtf( p.move[0] * p.move[0] + p.move[1] * p.move[1] ) + 0.0001F;
	const float half = sqrtf( dx * dx + dy * dy + dz * dz ) / p.rollRadius / 2.0F;
	out[0] = -p.move[1] / flat * sinf( half );
	out[1] =  p.move[0] / flat * sinf( half );
	out[2] = 0.0F;
	out[3] = cosf( half );
}

// The game only ticks what's near Harry, and goes by where it was seen last : a boulder that rolls to him
// from far away would never get there. So those that go once are ticked here when the game left them behind.
static bool WasLeftBehind( const LevelPiece& p, EInstance* piece, const float position[3] )
{
	static const float TOO_FAR = 0.01F;
	if ( !p.Goes() && !p.flies ) return false;
	const float* seen = ((EIStaticModel*) piece)->m_worldTransform.data[3];
	return fabsf( seen[0] - position[0] ) + fabsf( seen[1] - position[1] ) + fabsf( seen[2] - position[2] ) > TOO_FAR;
}

void MovePieces( const CustomLevel& level, EIHarry* harry )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return;

	static const uint32_t LONGEST_TICK = 100;
	const uint32_t now = GetTickCount(), since = now - g_lastTick;
	const float passed = (since < LONGEST_TICK ? since : LONGEST_TICK) / 1000.0F;
	g_lastTick = now;
	std::vector<PieceMark> marks;

	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		const bool vanishes = p.Vanishes() || p.Appears();
		if ( !p.Moves() && !vanishes && p.gives < 0 ) continue;
		EInstance* piece = FindObject( world, PieceID( (int) i ) );
		if ( !piece ) continue;

		if ( vanishes ) ShowPiece( p, piece, (int) i, ThereFor( p, (int) i, piece, harry ) );
		g_passes[i] = p.loops && p.Harms();
		if ( p.loops ) {
			const float along = Progress( p.moveSeconds, p.phase, 0 );
			if ( along < g_wasAlong[i] ) g_stopped[i] = false;
			g_wasAlong[i] = along;
		}
		if ( p.grabbed ) GrabPiece( level, p, (int) i, piece, harry );
		else if ( p.gives >= 0 || p.taken ) TouchPiece( level, p, (int) i, piece, harry );
		if ( g_taken[i] ) ShowPiece( p, piece, (int) i, 0 );
		if ( g_inHand[i] ) continue;
		float* const position = (float*) ((uint8_t*) piece + PLATFORM_POSITION);
		float* const rotation = (float*) ((uint8_t*) piece + PLATFORM_ROTATION);
		const bool behind = WasLeftBehind( p, piece, position );
		if ( p.Goes() ) WentPosition( p, (int) i, passed, harry->m_position, position );
		else if ( p.Travels() ) PiecePosition( p, 0, position );
		else if ( p.grabbed ) memcpy( position, p.position, sizeof(p.position) );   // (It was in his hand : if it's there again, it's in its own place.)
		if ( p.flies ) FlownTo( p, (int) i, position, rotation );
		else if ( p.rollRadius ) RolledRotation( p, position, rotation );
		else if ( p.spinSeconds || p.swingSeconds ) {
			Quaternion( p.turn + Turned( p, 0 ), p.pitch, p.roll + Swung( p, 0 ), rotation );
		}
		else if ( p.grabbed ) Quaternion( p.turn, p.pitch, p.roll, rotation );
		if ( behind ) piece->Tick();
		g_sinks[i]  = position[2] < g_height[i] - 0.001F;
		g_height[i] = position[2];
		const float away = p.Harms() ? -1.0F : TimeAway( p, (int) i );
		if ( away >= 0.0F ) marks.push_back( MarkOf( (EIStaticModel*) piece, position, rotation, away ) );
	}
	ShowMarks( marks );
}

// The game's own test of a line against a piece's shape (vtable +0x44).
struct Intersection
{
	float      fraction;
	Vector3f   center, contact, normal;
	EInstance* instance;
	uint32_t   unknown[8];
};

static bool LineHits( EInstance* piece, uint32_t* filter, Vector3f from, Vector3f to )
{
	typedef bool (__thiscall *SegmentFunc)( EInstance*, uint32_t*, Vector3f*, Vector3f*, Intersection* );
	static const int VTABLE_SEGMENT = 0x44 / 4;

	Intersection hit;
	memset( &hit, 0, sizeof(hit) );
	hit.fraction = 1.0F;
	return ((SegmentFunc) (*(void***) piece)[VTABLE_SEGMENT])( piece, filter, &from, &to, &hit );
}

// Lines out of Harry's middle : all round at three heights, and down. (Boxes alone would
// catch him beside a spike, not on it.)
static const int DIRECTIONS = 12, BODY_LINES = 3 * DIRECTIONS + 1;

static void BodyLine( int line, const Vector3f& harry, Vector3f& from, Vector3f& to )
{
	static const float HEIGHTS[] = { 0.8F, 2.8F, 4.8F };

	from = to = harry;
	if ( line == BODY_LINES - 1 ) {
		from.z += 2.8F;
		to.z   -= TOUCH_MARGIN;
		return;
	}
	const float angle = (line % DIRECTIONS) * 2.0F * MP_PI / DIRECTIONS;
	from.z += HEIGHTS[line / DIRECTIONS];
	to.x   += cosf( angle ) * REACH;
	to.y   += sinf( angle ) * REACH;
	to.z    = from.z;
}

static bool ShapeTouches( EInstance* piece, EIHarry* self )
{
	for ( int i = 0; i < BODY_LINES; i++ ) {
		Vector3f from, to;
		BodyLine( i, self->m_position, from, to );
		if ( LineHits( piece, &self->m_collisionFilter, from, to ) ) return true;   // (The filter : what stops his body.)
	}
	return false;
}

// Some of the game's things have nothing solid (a snowball) : a line straight through the middle
// meets nothing, any way.
static bool HasShape( EInstance* piece, EIHarry* harry )
{
	static const float BEYOND = 1.0F;

	const AABB& b = piece->m_bounds;
	const Vector3f middle = { (b.m_min.x + b.m_max.x) / 2.0F, (b.m_min.y + b.m_max.y) / 2.0F, (b.m_min.z + b.m_max.z) / 2.0F };
	const Vector3f from[] = { { b.m_min.x - BEYOND, middle.y, middle.z }, { middle.x, b.m_min.y - BEYOND, middle.z }, { middle.x, middle.y, b.m_max.z + BEYOND } };
	const Vector3f to[]   = { { b.m_max.x + BEYOND, middle.y, middle.z }, { middle.x, b.m_max.y + BEYOND, middle.z }, { middle.x, middle.y, b.m_min.z - BEYOND } };
	for ( int i = 0; i < 3; i++ )
		if ( LineHits( piece, &harry->m_collisionFilter, from[i], to[i] ) ) return true;
	return false;
}

// As if it were a ball, as big as its box.
static bool BallTouches( const AABB& b, const Vector3f& harry )
{
	static const float HIS_WIDTH = 1.0F;    // From his middle.

	const float x = (harry.x - (b.m_min.x + b.m_max.x) / 2.0F) / ((b.m_max.x - b.m_min.x) / 2.0F + HIS_WIDTH);
	const float y = (harry.y - (b.m_min.y + b.m_max.y) / 2.0F) / ((b.m_max.y - b.m_min.y) / 2.0F + HIS_WIDTH);
	const float middle = (b.m_min.z + b.m_max.z) / 2.0F, high = (b.m_max.z - b.m_min.z) / 2.0F + TOUCH_MARGIN;
	const float top = harry.z + HARRY_HEIGHT, nearest = middle < harry.z ? harry.z : middle > top ? top : middle;
	const float z = (nearest - middle) / high;
	return x * x + y * y + z * z < 1.0F;
}

static bool Touches( int index, EInstance* piece, EIHarry* harry )
{
	const Vector3f at = harry->m_position;
	const AABB& b = piece->m_bounds;
	if ( at.x + REACH < b.m_min.x || at.x - REACH > b.m_max.x ) return false;
	if ( at.y + REACH < b.m_min.y || at.y - REACH > b.m_max.y ) return false;
	if ( at.z + HARRY_HEIGHT + TOUCH_MARGIN < b.m_min.z || at.z - TOUCH_MARGIN > b.m_max.z ) return false;

	// The small ones (a mine, a ball of fire) have no shape to hit, or slip between the lines.
	const float width = b.m_max.x - b.m_min.x, depth = b.m_max.y - b.m_min.y, height = b.m_max.z - b.m_min.z;
	const bool tiny  = width < SMALL_PIECE && depth < SMALL_PIECE && height < SMALL_PIECE;
	if ( tiny || g_passes[index] ) return true;
	return HasShape( piece, harry ) ? ShapeTouches( piece, harry ) : BallTouches( b, at );
}

// It comes down on his head. (Beside it, it's a wall.)
static bool Crushes( int index, EInstance* piece, EIHarry* harry )
{
	static const float UNDER = 0.5F, SQUEEZED = 0.4F;

	const Vector3f at = harry->m_position;
	const AABB& b = piece->m_bounds;
	if ( !g_sinks[index] || at.x < b.m_min.x - UNDER || at.x > b.m_max.x + UNDER || at.y < b.m_min.y - UNDER || at.y > b.m_max.y + UNDER ) return false;
	return b.m_min.z < at.z + HARRY_HEIGHT - SQUEEZED && b.m_min.z > at.z - 1.0F;
}

bool ShieldIsUp( const EIHarry* harry )
{
	// His states with the shield out, shieldwalk to shieldhit, are the same whether it's over his head or not : that's by
	// how far up the right stick is, as those states take it (0x4CEBF0). They raise it from the half on.
	static const uint16_t FIRST = 100, LAST = 106;
	static const uint32_t STICK_UP = 0x155C;
	static const float    RAISED   = 0.5F;
	return harry->m_stateID >= FIRST && harry->m_stateID <= LAST && *(const float*) ((const uint8_t*) harry + STICK_UP) > RAISED;
}

// It has done what it was deadly for (a boulder that has rolled out) : only something solid now.
static bool IsSpent( const LevelPiece& p, int index )
{
	return p.spent && g_went[index] >= p.moveSeconds;
}

PieceTouch TouchesDanger( const CustomLevel& level, EIHarry* harry, Vector3f* away )
{
	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return TOUCH_NOTHING;

	PieceTouch touch = TOUCH_NOTHING;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !(p.Harms() || p.crushes) || g_gone[i] || IsSpent( p, (int) i ) ) continue;
		EInstance* piece = FindObject( world, PieceID( (int) i ) );
		if ( !piece ) continue;
		if ( p.crushes && Crushes( (int) i, piece, harry ) ) return TOUCH_DEADLY;
		if ( !p.Harms() || !Touches( (int) i, piece, harry ) ) continue;
		if ( p.shielded && ShieldIsUp( harry ) ) {
			g_stopped[i] = p.loops;
			continue;
		}
		if ( p.deadly ) return TOUCH_DEADLY;
		const AABB& b = piece->m_bounds;
		touch   = p.freezes ? TOUCH_FREEZES : TOUCH_HURTS;
		away->x = harry->m_position.x - (b.m_min.x + b.m_max.x) / 2.0F;
		away->y = harry->m_position.y - (b.m_min.y + b.m_max.y) / 2.0F;
		away->z = 0.0F;
	}
	return touch;
}

bool GroundBelow( const CustomLevel& level, EIHarry* harry, const float position[3] )
{
	static const float ABOVE = 2.0F, BELOW = 8.0F;

	ERLevel* world = Gizmod::getLevel();
	if ( !world ) return false;
	const Vector3f from = { position[0], position[1], position[2] + ABOVE }, to = { position[0], position[1], position[2] - BELOW };
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		if ( level.pieces[i].Harms() || level.pieces[i].Moves() || level.pieces[i].Vanishes() || level.pieces[i].Appears() ) continue;
		EInstance* piece = FindObject( world, PieceID( (int) i ) );
		if ( !piece ) continue;
		const AABB& b = piece->m_bounds;
		if ( from.x < b.m_min.x || from.x > b.m_max.x || from.y < b.m_min.y || from.y > b.m_max.y ) continue;
		if ( LineHits( piece, &harry->m_collisionFilter, from, to ) ) return true;
	}
	return false;
}

#ifdef PTLE_MP_EMBEDTESTS

static Vector3f Rotated( const Vector3f& v, float turn, float roll )
{
	const float c = cosf( turn * MP_PI / 180.0F ), s = sinf( turn * MP_PI / 180.0F ), cr = cosf( roll * MP_PI / 180.0F ), sr = sinf( roll * MP_PI / 180.0F );
	const float x = v.x * cr + v.z * sr;
	const Vector3f out = { x * c - v.y * s, x * s + v.y * c, v.z * cr - v.x * sr };
	return out;
}

static Vector3f RotatedBack( const Vector3f& v, float turn, float roll )
{
	const float c = cosf( turn * MP_PI / 180.0F ), s = sinf( turn * MP_PI / 180.0F ), cr = cosf( roll * MP_PI / 180.0F ), sr = sinf( roll * MP_PI / 180.0F );
	const float x = v.x * c + v.y * s;
	const Vector3f out = { x * cr - v.z * sr, v.y * c - v.x * s, v.z * cr + x * sr };
	return out;
}

bool PieceWouldTouch( const LevelPiece& p, int index, EIHarry* harry, const Vector3f& at, int aheadMs )
{
	// The piece can't be put where it will be : so his lines are, as they are from there.
	ERLevel* world = Gizmod::getLevel();
	EInstance* piece = world ? FindObject( world, PieceID( index ) ) : 0;
	if ( !piece || !PieceThereIn( p, aheadMs ) ) return false;
	float now[3], then[3];
	PiecePosition( p, 0, now );
	PiecePosition( p, aheadMs, then );
	for ( int i = 0; i < BODY_LINES; i++ ) {
		Vector3f ends[2];
		BodyLine( i, at, ends[0], ends[1] );
		for ( Vector3f& e : ends ) {
			const Vector3f from = { e.x - then[0], e.y - then[1], e.z - then[2] };
			const Vector3f seen = Rotated( RotatedBack( from, p.turn + Turned( p, aheadMs ), p.roll + Swung( p, aheadMs ) ), p.turn + Turned( p, 0 ), p.roll + Swung( p, 0 ) );
			e.x = now[0] + seen.x;
			e.y = now[1] + seen.y;
			e.z = now[2] + seen.z;
		}
		if ( LineHits( piece, &harry->m_collisionFilter, ends[0], ends[1] ) ) return true;
	}
	return false;
}

#endif // PTLE_MP_EMBEDTESTS
