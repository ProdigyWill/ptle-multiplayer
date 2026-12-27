#include "PieceGrab.h"

#include "ptle/EIHarry.h"
#include "ptle/math/AABB.h"

#include <math.h>
#include <string.h>


// --------------------------------------------------------------------------------
// The game looks for an EITreasureIdol within 1 unit of his hand while the arm is out (0x4BB830)
// and calls Harry's vtable +0x1C8 with it. That puts him in the state "grab", which asks the idol
// for nothing but its vtable +0x120 (it was taken) half a second in. So it gets one of ours :
// an idol's vtable, but for that one.
// --------------------------------------------------------------------------------

static const uint32_t ARM_X = 0x368, ARM_Y = 0x36C;       // How far the arm is out. 0 : it hangs.
static const uint32_t GRABBED = 0x660;                    // What he's taking.
static const uint32_t HAND = 0xD90;                       // The matrix an idol goes by once it's in his hand.
static const uint16_t STATE_BEGIN_GRAB = 82, STATE_GRAB = 83;

static const uint32_t IDOL_VTABLE = 0x89A2F8, IDOL_FUNCTIONS = 0x130 / 4, IDOL_TAKEN = 0x120 / 4;

static uint32_t g_vtable[IDOL_FUNCTIONS];
static __declspec(align(16)) uint8_t g_idol[0x400];

static void __fastcall NothingTaken( void* )
{
}

bool HandIsAt( EIHarry* harry, const AABB& box )
{
	static const int VTABLE_MAY_GRAB = 0x248 / 4;
	static const float REACH = 1.2F;

	const float x = *(const float*) ((const uint8_t*) harry + ARM_X), y = *(const float*) ((const uint8_t*) harry + ARM_Y);
	if ( (x == 0.0F && y == 0.0F) || harry->m_stateID == STATE_BEGIN_GRAB || harry->m_stateID == STATE_GRAB ) return false;
	if ( !((bool (__thiscall*)( EIHarry* )) (*(void***) harry)[VTABLE_MAY_GRAB])( harry ) ) return false;
	const float* hand = harry->m_matRHandHold.data[3];
	return hand[0] > box.m_min.x - REACH && hand[0] < box.m_max.x + REACH &&
		hand[1] > box.m_min.y - REACH && hand[1] < box.m_max.y + REACH &&
		hand[2] > box.m_min.z - REACH && hand[2] < box.m_max.z + REACH;
}

// So that the registers a caller expects kept really are (see CallHarryTick in main.cpp).
static __declspec(naked) void __stdcall CallGrab( void* function, EIHarry* harry, void* idol )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push dword ptr [esp + 28]   // idol
		mov  ecx, [esp + 28]        // harry
		call dword ptr [esp + 24]   // function
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  12
	}
}

void TakeInHand( EIHarry* harry )
{
	static const int VTABLE_GRAB = 0x1C8 / 4;

	memcpy( g_vtable, (const void*) IDOL_VTABLE, sizeof(g_vtable) );
	g_vtable[IDOL_TAKEN] = (uint32_t) &NothingTaken;
	memset( g_idol, 0, sizeof(g_idol) );
	*(uint32_t**) g_idol = g_vtable;
	CallGrab( (*(void***) harry)[VTABLE_GRAB], harry, g_idol );
}

bool HoldsPiece( EIHarry* harry )
{
	if ( *(void**) ((uint8_t*) harry + GRABBED) != g_idol ) return false;
	if ( harry->m_stateID == STATE_GRAB ) return true;
	*(void**) ((uint8_t*) harry + GRABBED) = 0;
	return false;
}

void LetGoOfPiece()
{
	EIHarry* harry = *(EIHarry**) 0x917034;
	if ( harry && *(void**) ((uint8_t*) harry + GRABBED) == g_idol ) *(void**) ((uint8_t*) harry + GRABBED) = 0;
}

void PutInHand( EIHarry* harry, float position[3], float rotation[4] )
{
	// As the idol's own tick has it (0x597B70) : a quarter turn, a little off the hand.
	static const float OFFSET[3] = { 0.35F, 0.25F, -0.65F };
	const Matrix4f& hand = *(const Matrix4f*) ((const uint8_t*) harry + HAND);
	for ( int k = 0; k < 3; k++ )
		position[k] = hand.data[3][k] + OFFSET[0] * hand.data[0][k] + OFFSET[1] * hand.data[1][k] + OFFSET[2] * hand.data[2][k];

	// The matrix's rows are its axes. A quaternion's w is last.
	const auto& m = hand.data;
	const float trace = m[0][0] + m[1][1] + m[2][2];
	float q[4];
	if ( trace > 0.0F ) {
		const float s = sqrtf( trace + 1.0F ) * 2.0F;
		q[3] = s / 4.0F;
		q[0] = (m[1][2] - m[2][1]) / s;
		q[1] = (m[2][0] - m[0][2]) / s;
		q[2] = (m[0][1] - m[1][0]) / s;
	}
	else {
		const int i = m[0][0] > m[1][1] && m[0][0] > m[2][2] ? 0 : m[1][1] > m[2][2] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
		const float s = sqrtf( 1.0F + m[i][i] - m[j][j] - m[k][k] ) * 2.0F;
		q[i] = s / 4.0F;
		q[j] = (m[i][j] + m[j][i]) / s;
		q[k] = (m[i][k] + m[k][i]) / s;
		q[3] = (m[j][k] - m[k][j]) / s;
	}
	// A quarter turn round the hand's own X first.
	static const float HALF = 0.70710678F;
	rotation[0] = q[3] * HALF + q[0] * HALF;
	rotation[1] = q[1] * HALF + q[2] * HALF;
	rotation[2] = q[2] * HALF - q[1] * HALF;
	rotation[3] = q[3] * HALF - q[0] * HALF;
}
