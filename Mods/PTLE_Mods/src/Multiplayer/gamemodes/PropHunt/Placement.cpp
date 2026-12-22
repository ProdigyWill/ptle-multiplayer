#include "Placement.h"

#include "PropHunt.h"

#include "Input.h"
#include "MenuPages.h"
#include "Multiplayer.h"
#include "Network.h"
#include "Render.h"
#include "net/transport.h"   // NetNowMs.

#include "gizmod/Gizmod.h"

#include "ptle/EIHarry.h"
#include "ptle/ERLevel.h"

#include "utils/func.h"

#include <math.h>


static const float PI = 3.1415927F;

// Turning starts slowly, so a tap is about a degree, and speeds up while it's held.
static const float TURN_SLOW = 15.0F, TURN_FAST = 120.0F;           // Degrees a second.
static const float TURN_SLOW_FOR = 0.4F, TURN_FASTEST_AT = 1.6F;    // Seconds held.
static const float NUDGE_SPEED = 1.0F;                              // Units a second.
static const uint32_t INPUT_STALE_MS = 100;    // No poll for this long (the menu is open, the controller is gone) : let go.
static const uint32_t SEND_EVERY_MS  = 100;    // While it turns or moves, the others hear about it this often...
static const int      SEND_AGAIN     = 3;      // ...and this many times more once it stops (a packet can be lost).

bool g_phKeepFacing = false;

static PropPlacement g_placement;
static PropPlacement g_placementSent;

static struct { float turn, x, y; uint32_t at; } g_input[2];   // The keyboard's, the controller's.


float FacingOf( const Matrix4f& transform )
{
	return atan2f( transform.data[0][1], transform.data[0][0] );
}

float WrapAngle( float a )
{
	return a - 2.0F * PI * floorf( (a + PI) / (2.0F * PI) );
}

const PropPlacement& PhMyPlacement()
{
	return g_placement;
}

void PhPlacementInput( bool controller, float turn, float x, float y )
{
	g_input[controller].turn = turn;
	g_input[controller].x    = x;
	g_input[controller].y    = y;
	g_input[controller].at   = NetNowMs();
}

void PhToggleFacing( const char* how )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || !PhIsProp() ) return;
	if ( !PhMyDisguise() ) {
		Toast( "Choose a disguise first" );
		return;
	}

	g_phKeepFacing = !g_phKeepFacing;
	if ( g_phKeepFacing && !g_placement.turned ) {
		g_placement.turned = true;
		g_placement.yaw    = FacingOf( harry->m_transformMatrix );
	}
	if ( !g_phKeepFacing && !g_phLocked ) g_placement.turned = false;   // (Locked, it stays as it was turned until it's free.)

	mp_log( "[PH] %s (%s).\n", g_phKeepFacing ? "Facing kept" : "Facing with Harry", how );
	if ( !IsMenuOpen() ) Toast( g_phKeepFacing ? "Your prop keeps its facing" : "Your prop turns with you" );   // (The menu shows it.)
}

void PhReleasePlacement()
{
	g_placement.x = g_placement.y = 0.0F;
	if ( !g_phKeepFacing ) g_placement.turned = false;
}

void PhResetPlacement()
{
	g_phKeepFacing = false;
	PhReleasePlacement();
}


// --------------------------------------------------------------------------------
// Turning and moving.
// --------------------------------------------------------------------------------

GET_METHOD( 0x6291A0, bool, LevelSegment, ERLevel*, uint32_t*, Vector3f*, Vector3f*, void* );

// Nothing of the level between Harry and there : a small prop must not go through a wall.
static bool FreeAt( EIHarry* harry, float x, float y )
{
	const float KNEES = 2.0F;   // Over small steps and slopes.
	const float* at = harry->m_transformMatrix.data[3];
	Vector3f start = { at[0], at[1], at[2] + KNEES };
	Vector3f end   = { at[0] + x, at[1] + y, at[2] + KNEES };
	uint8_t hit[128] = {};
	return !LevelSegment( harry->m_world, &harry->m_collisionFilter, &start, &end, hit );
}

static void Turn( EIHarry* harry, float turn, float seconds )
{
	static float heldFor = 0.0F;
	if ( turn == 0.0F ) {
		heldFor = 0.0F;
		return;
	}
	if ( !g_placement.turned ) {
		g_placement.turned = true;
		g_placement.yaw    = FacingOf( harry->m_transformMatrix );
	}
	const float ramp  = fminf( 1.0F, fmaxf( 0.0F, (heldFor - TURN_SLOW_FOR) / (TURN_FASTEST_AT - TURN_SLOW_FOR) ) );
	const float speed = (TURN_SLOW + (TURN_FAST - TURN_SLOW) * ramp) * PI / 180.0F;
	g_placement.yaw = WrapAngle( g_placement.yaw + turn * speed * seconds );
	heldFor += seconds;
}

// right, up : on the screen.
static void Nudge( EIHarry* harry, float right, float up, float seconds )
{
	if ( right == 0.0F && up == 0.0F ) return;

	// The camera's right along the ground, and forward from it.
	float cx = g_cameraWorld.data[0][0], cy = g_cameraWorld.data[0][1];
	const float length = sqrtf( cx * cx + cy * cy );
	if ( length < 1e-4F ) return;
	cx /= length;
	cy /= length;

	const float step = NUDGE_SPEED * seconds;
	float x = g_placement.x + (right * cx - up * cy) * step;
	float y = g_placement.y + (right * cy + up * cx) * step;
	const float away = sqrtf( x * x + y * y );
	if ( away > NUDGE_MAX ) {
		x *= NUDGE_MAX / away;
		y *= NUDGE_MAX / away;
	}
	if ( !FreeAt( harry, x, y ) ) return;
	g_placement.x = x;
	g_placement.y = y;
}

static bool SamePlacement( const PropPlacement& a, const PropPlacement& b )
{
	return a.turned == b.turned && (!a.turned || a.yaw == b.yaw) && a.x == b.x && a.y == b.y;
}

void PhUpdatePlacement( EIHarry* harry )
{
	static uint32_t last = 0, sentAt = 0;
	static int sendsLeft = 0;
	const uint32_t now = NetNowMs();
	const float seconds = fminf( (now - last) * 0.001F, 0.1F );   // (A pause isn't time held.)
	last = now;

	// Both : JoyToKey sends the controller's d-pad as keys too.
	float turn = 0.0F, x = 0.0F, y = 0.0F;
	for ( int i = 0; i < 2; i++ ) {
		if ( now - g_input[i].at > INPUT_STALE_MS ) continue;
		turn += g_input[i].turn;
		x    += g_input[i].x;
		y    += g_input[i].y;
	}
	if ( !PhHoldsHarry() || !PhMyDisguise() || g_inputBlocked ) turn = x = y = 0.0F;
	const float push = sqrtf( x * x + y * y );
	if ( push > 1.0F ) {
		x /= push;
		y /= push;
	}
	Turn( harry, fmaxf( -1.0F, fminf( 1.0F, turn ) ), seconds );
	Nudge( harry, x, y, seconds );

	if ( !SamePlacement( g_placement, g_placementSent ) ) sendsLeft = 1 + SEND_AGAIN;
	if ( sendsLeft > 0 && now - sentAt >= SEND_EVERY_MS ) {
		g_placementSent = g_placement;
		sentAt = now;
		sendsLeft--;
		SendInfoSoon();
	}
}
