#include "LevelSky.h"

#include "CustomLevels.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "Multiplayer.h"
#include "PuppetAnims.h"
#include "Render.h"

#include "injector/injector.hpp"

#include "ptle/math/Matrix4f.h"

#include "utils/func.h"

#include <math.h>
#include <string.h>

#include <Windows.h>


// --------------------------------------------------------------------------------
// The game's skies. It draws them first of all (0x40B560), and does it in the level's fog, as a
// frame can only have one (tested) : so ours are so small that they're all in front of it
// (SKY_SCALE, PlaceLoad.cpp), and the near plane is moved closer for them.
// --------------------------------------------------------------------------------

static uint8_t** const RENDERER  = (uint8_t**) 0x90F0AC;
static const uint32_t  FAR_PLANE = 0x5D64;
GET_METHOD( 0x647280, void, Renderer_SetProjection, void*, int );

static void* const    DRAW_SKY      = (void*) 0x40B560;
static const uint32_t DRAW_SKY_CALL = 0x5EC8D5;
static void* const    SET_SCALE      = (void*) 0x6EC920;
static const uint32_t SCALE_SKY_CALL = 0x40A984;
GET_METHOD( 0x40AD10, void, Backgrounds_Add, void*, uint32_t, uint32_t, uint32_t, void* );

struct Background            // One of them : 0x40A950 draws it.
{
	Matrix4f turn;           // Round the camera (ScaleSkyHook).
	bool     shown;
};

struct BackgroundNode        // They're in a map, by their model's CRC.
{
	uint8_t         _pad[0x10];
	BackgroundNode* next;
	uint32_t        _pad14;
	uint32_t        crc;
	Background*     background;
};

struct Backgrounds
{
	uint32_t        count;
	BackgroundNode* first;
};

bool IsSky( const CustomLevel& level, int model )
{
	for ( const LevelSky& sky : level.skies )
		if ( sky.model == model ) return true;
	return false;
}

void AddSkies( const CustomLevel& level, void* backgrounds )
{
	for ( const LevelSky& sky : level.skies ) Backgrounds_Add( backgrounds, PlaceModelCRC( level.hash, sky.model ), 0, 0, 0 );
}


// --------------------------------------------------------------------------------
// How they move.
// --------------------------------------------------------------------------------

// Always the same for the same two numbers, from 0 to 1.
static float Chance( uint32_t a, uint32_t b )
{
	uint32_t h = a * 0x9E3779B1 ^ (b + 0x7F4A7C15) * 0x85EBCA6B;
	h = (h ^ h >> 15) * 0xC2B2AE35;
	return (float) (h >> 8 & 0xFFFF) / 65535.0F;
}

// Turned from one of the axes to another (0 : X, 1 : Y, 2 : Z), that many degrees.
static Matrix4f Turned( int from, int to, float degrees )
{
	const float a = degrees * MP_PI / 180.0F;
	Matrix4f m;
	for ( int i = 0; i < 4; i++ )
		for ( int j = 0; j < 4; j++ ) m.data[i][j] = i == j ? 1.0F : 0.0F;
	m.data[from][from] = m.data[to][to] = cosf( a );
	m.data[from][to]   = sinf( a );
	m.data[to][from]   = -sinf( a );
	return m;
}

// First a, then b.
static Matrix4f Then( const Matrix4f& a, const Matrix4f& b )
{
	Matrix4f m;
	for ( int i = 0; i < 4; i++ )
		for ( int j = 0; j < 4; j++ ) {
			m.data[i][j] = 0.0F;
			for ( int k = 0; k < 4; k++ ) m.data[i][j] += a.data[i][k] * b.data[k][j];
		}
	return m;
}

// A falling star : for a moment, somewhere else each time. Its tail grows and is gone again.
static bool Falls( const LevelSky& sky, double seconds, Matrix4f& turn )
{
	static const float LASTS = 0.9F, TRAVELS = 26.0F;      // Seconds, and degrees.
	static const float LOW = 26.0F, HIGH = 52.0F;          // How high over the horizon.

	const uint32_t which = (uint32_t) (seconds / sky.fallsEvery);
	const float    begun = Chance( which, 1 ) * (sky.fallsEvery - LASTS), t = ((float) (seconds - (double) which * sky.fallsEvery) - begun) / LASTS;
	if ( t <= 0.0F || t >= 1.0F ) return false;
	const float slope = 20.0F + 40.0F * Chance( which, 2 ), long_ = sinf( t * MP_PI );
	turn = Turned( 0, 1, (0.5F - t) * TRAVELS );
	for ( int k = 0; k < 3; k++ ) turn.data[1][k] *= long_;
	turn = Then( turn, Turned( 1, 2, Chance( which, 3 ) < 0.5F ? slope : 180.0F - slope ) );
	turn = Then( turn, Turned( 0, 2, LOW + (HIGH - LOW) * Chance( which, 4 ) ) );
	turn = Then( turn, Turned( 0, 1, sky.from + (sky.to - sky.from) * Chance( which, 5 ) ) );
	return true;
}

static void MoveSky( const LevelSky& sky, int index, double seconds, Background& background )
{
	static const double BLINK_SECONDS = 0.11;
	static const float  MOSTLY_SEEN   = 0.66F;

	if ( sky.swaysBy )    background.turn  = Turned( 0, 1, sky.swaysBy * (float) sin( seconds / sky.swaySeconds * 2.0 * MP_PI ) );
	if ( sky.twinkles )   background.shown = Chance( index, (uint32_t) (seconds / BLINK_SECONDS) ) < MOSTLY_SEEN;
	if ( sky.fallsEvery ) background.shown = Falls( sky, seconds, background.turn );
}


// --------------------------------------------------------------------------------
// Drawing them.
// --------------------------------------------------------------------------------

static void DrawInFront( void* backgrounds, void* context )
{
	typedef void (__thiscall *Func)( void*, void* );
	// The sky's near plane is to its far plane (20000) as the level's are. Its middle isn't the
	// camera, but always the same place : (0, 0, -221).
	static const float NEAR_ENOUGH = 2.0e7F;
	static Vector3f* const SKY_MIDDLE = (Vector3f*) 0x90D28C;
	float* const farPlane = (float*) (*RENDERER + FAR_PLANE);
	const float    ownFarPlane = *farPlane;
	const Vector3f ownMiddle   = *SKY_MIDDLE;
	*farPlane = NEAR_ENOUGH;
	*SKY_MIDDLE = *(const Vector3f*) &g_rendCam.data[3][0];
	((Func) DRAW_SKY)( backgrounds, context );
	*farPlane   = ownFarPlane;
	*SKY_MIDDLE = ownMiddle;
	Renderer_SetProjection( *RENDERER, 0 );
}

static void __fastcall DrawSkyHook( Backgrounds* backgrounds, void*, void* context )
{
	typedef void (__thiscall *Func)( void*, void* );
	const CustomLevel* level = PlayingLevel();
	if ( !level || level->skies.empty() ) {
		((Func) DRAW_SKY)( backgrounds, context );
		return;
	}

	// The game draws them in the order of their CRCs, but clouds go over stars : for as long as it
	// draws, the first in its map is our first.
	BackgroundNode* nodes[MAX_SKIES];
	Background*     own[MAX_SKIES];
	int count = 0;
	for ( BackgroundNode* node = backgrounds->first; node && count < MAX_SKIES; node = node->next ) {
		nodes[count] = node;
		own[count++] = node->background;
	}
	const double seconds = GetTickCount64() / 1000.0;
	int at = 0;
	for ( size_t i = 0; i < level->skies.size(); i++ ) {
		const uint32_t crc = PlaceModelCRC( level->hash, level->skies[i].model );
		for ( int k = 0; k < count; k++ ) {
			if ( nodes[k]->crc != crc ) continue;
			MoveSky( level->skies[i], (int) i, seconds, *own[k] );
			nodes[at++]->background = own[k];
		}
	}
	DrawInFront( backgrounds, context );
	for ( int k = 0; k < count; k++ ) nodes[k]->background = own[k];
}

// The game copies a sky's turn, and then makes it that big with a function that forgets what was there : none ever turns.
// This one keeps it.
static Matrix4f* __fastcall ScaleSkyHook( Matrix4f* turn, void*, const float* scale )
{
	typedef Matrix4f* (__thiscall *Func)( Matrix4f*, const float* );
	const CustomLevel* level = PlayingLevel();
	if ( !level || level->skies.empty() ) return ((Func) SET_SCALE)( turn, scale );
	for ( int i = 0; i < 3; i++ )
		for ( int j = 0; j < 3; j++ ) turn->data[i][j] *= scale[i];
	return turn;
}

bool InstallSkyHook()
{
	if ( !IsCallTo( DRAW_SKY_CALL, DRAW_SKY ) || !IsCallTo( SCALE_SKY_CALL, SET_SCALE ) ) return false;
	injector::MakeCALL( DRAW_SKY_CALL, &DrawSkyHook );
	injector::MakeCALL( SCALE_SKY_CALL, &ScaleSkyHook );
	return true;
}
