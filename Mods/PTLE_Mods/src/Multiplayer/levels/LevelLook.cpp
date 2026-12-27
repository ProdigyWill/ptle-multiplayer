#include "LevelLook.h"

#include "CustomLevels.h"
#include "LevelFile.h"
#include "LevelMusic.h"
#include "LevelObjects.h"
#include "LevelShots.h"
#include "LevelSignals.h"
#include "LevelSky.h"
#include "Multiplayer.h"
#include "Render.h"
#include "tests.h"

#include "injector/injector.hpp"

#include "ptle/EIHarry.h"

#include "utils/func.h"

#include <math.h>
#include <string.h>

#include <Windows.h>


// The game's fog begins at the near plane, and is whole at a quarter of the far one (0x648B20).
static uint8_t** const RENDERER = (uint8_t**) 0x90F0AC;
static const uint32_t FAR_PLANE = 0x5D64;
static const float    FOG_OF_FAR_PLANE = 4.0F;
GET_METHOD( 0x647280, void, Renderer_SetProjection, void*, int );
GET_METHOD( 0x648C00, void, Renderer_SetFog, void*, bool, float, float, float );   // As the scripts' fog.

GET_FUNC( 0x5E2ED0, void*, GetBackground );
GET_METHOD( 0x50A7F0, void, Background_SetColor, void*, const float* );
GET_METHOD( 0x50A820, void, Background_Restore, void* );

static uint32_t* const MUSIC = (uint32_t*) 0x910850;             // What plays, first.
GET_METHOD( 0x522A60, void, Music_Transition, void*, uint32_t, float, uint32_t );

static float    g_ownFarPlane = 0.0F;   // The one it was before (0 : it's still that).
static bool     g_ownSky = true;
static bool     g_ownFog = true;
static LevelFog g_fog;                  // As it is now.
static uint32_t g_lastTick = 0;
static uint32_t g_ownMusic = 0;         // The level's, once a mood's plays (0 : it's still that).


static void SetFarPlane( float distance )
{
	if ( g_ownFarPlane == 0.0F ) g_ownFarPlane = *(float*) (*RENDERER + FAR_PLANE);
	*(float*) (*RENDERER + FAR_PLANE) = distance;
	Renderer_SetProjection( *RENDERER, 0 );
}

static void SetSky( const float color[3] )
{
	const float whole[4] = { color[0], color[1], color[2], 1.0F };
	Background_SetColor( GetBackground(), whole );
	g_ownSky = false;
}

static const LevelMood* MoodAt( const CustomLevel& level, const float at[3] )
{
	for ( size_t i = level.moods.size(); i-- > 0; ) {
		const LevelMood& mood = level.moods[i];
		if ( mood.box.Has( at ) && (mood.waits < 0 || SignalIsOn( mood.waits )) ) return &mood;
	}
	return 0;
}

// Towards the fog of where he is, over a second or two.
static void EaseFog( const LevelFog& to, bool atOnce )
{
	static const float SECONDS = 0.7F;

	const uint32_t now = GetTickCount();
	const float passed = (now - g_lastTick) / 1000.0F;
	g_lastTick = now;
	const float step = atOnce || g_ownFog ? 1.0F : 1.0F - expf( -passed / SECONDS );
	for ( int i = 0; i < 3; i++ ) g_fog.color[i] += (to.color[i] - g_fog.color[i]) * step;
	g_fog.distance += (to.distance - g_fog.distance) * step;
	g_ownFog = false;

	SetFarPlane( g_fog.distance * FOG_OF_FAR_PLANE );
	Renderer_SetFog( *RENDERER, true, g_fog.color[0], g_fog.color[1], g_fog.color[2] );
	SetSky( g_fog.color );
}

static void PutOwnLookBack()
{
	if ( g_ownFarPlane > 0.0F ) SetFarPlane( g_ownFarPlane );
	if ( !g_ownSky ) Background_Restore( GetBackground() );
	if ( !g_ownFog ) Renderer_SetFog( *RENDERER, false, 0.0F, 0.0F, 0.0F );
	g_ownFarPlane = 0.0F;
	g_ownSky = g_ownFog = true;
	memset( &g_fog, 0, sizeof(g_fog) );
}


// --------------------------------------------------------------------------------
// Fire. What's seen through is drawn in the order of a number in its shader : the waterfalls'
// are 3 to 11, but this flame's is 0, so a fall behind a fire was drawn over it. And it's drawn
// without looking at what's in front of it, so torches showed through the floor. In a place of
// our own both are put right.
// --------------------------------------------------------------------------------

struct DrawShader        // The renderer's part of a shader : its description, copied (0x6A7030), and what 0x6CA1A0 makes of it.
{
	uint8_t unknown0[0x14];
	int     order;
	uint8_t unknown1[0xB0];
	int     testsDepth, writesDepth;    // As D3DRS_ZENABLE and D3DRS_ZWRITEENABLE get them.
};

static void* const    SHADERS     = (void*) 0x91EF00;
static const uint32_t FLAME       = 0x7B1A4C85;    // flame_wall_scroll_left.
static const int      FLAME_ORDER = 12;
static const uint32_t DRAW_SHADER = 0x14;          // In a shader.

GET_METHOD( 0x621120, uint8_t*, FindShader, void*, uint32_t, int, int );

static bool g_ownFire = true;      // It's as the game has it.
static int  g_flameOrder, g_flameTests, g_flameWrites;

static DrawShader* Flame()
{
	uint8_t* shader = FindShader( SHADERS, FLAME, 0, 0 );
	return shader ? *(DrawShader**) (shader + DRAW_SHADER) : 0;
}

static void SetFireRight()
{
	DrawShader* flame = g_ownFire ? Flame() : 0;
	if ( !flame ) return;
	g_ownFire     = false;
	g_flameOrder  = flame->order;
	g_flameTests  = flame->testsDepth;
	g_flameWrites = flame->writesDepth;
	flame->order       = FLAME_ORDER;
	flame->testsDepth  = 1;
	flame->writesDepth = 0;
}

static void PutFireBack()
{
	DrawShader* flame = g_ownFire ? 0 : Flame();
	if ( flame ) {
		flame->order       = g_flameOrder;
		flame->testsDepth  = g_flameTests;
		flame->writesDepth = g_flameWrites;
	}
	g_ownFire = true;
}


static void PlayMusic( uint32_t music )
{
	static const float FADE_SECONDS = 2.0F;
	if ( music && *MUSIC != music ) Music_Transition( MUSIC, music, FADE_SECONDS, 0 );
}

void LevelLookTick( const CustomLevel& level, EIHarry* harry, bool atOnce )
{
	Vector3f at = harry->m_position, target;
	const LevelMood* const his = MoodAt( level, &at.x );
	if ( !TestCamera( &at, &target ) ) LevelShotCamera( &at, &target );   // (The fog of where one looks from, but his music.)
	const LevelMood* mood = MoodAt( level, &at.x );
	const LevelFog& fog = mood ? mood->fog : level.fog;
	if ( fog.distance > 0.0F ) EaseFog( fog, atOnce );
	else if ( atOnce || !g_ownFog ) {
		if ( !g_ownFog ) PutOwnLookBack();   // Out of a mood, in a level without fog.
		if ( level.farPlane > 0.0F ) SetFarPlane( level.farPlane );
		if ( level.hasSky ) SetSky( level.sky );
	}

	const uint32_t music = MusicHere( level, harry, his ? (int) (his - &level.moods[0]) : -1 );
	if ( music && !g_ownMusic ) g_ownMusic = *MUSIC;
	// Not before he has been there a second : the game crashed when it had to change twice in one
	// (thrown back out of a room he had just come into).
	static const uint32_t MUSIC_WAITS_MS = 1000;
	static uint32_t wanted = 0, since = 0;
	if ( wanted != music ) {
		wanted = music;
		since  = GetTickCount();
	}
	if ( GetTickCount() - since < MUSIC_WAITS_MS ) return;
	PlayMusic( music ? music : g_ownMusic );
	if ( !music ) g_ownMusic = 0;
}

void EndLevelLook()
{
	PutOwnLookBack();
	PutFireBack();
	ForgetMusicAreas();
	g_ownMusic = 0;    // (The next level plays its own.)
}


// --------------------------------------------------------------------------------
// Water. The game works its waves out on the graphics card, as little pictures, and none of its
// shaders for water says anything of fog. With fog on, all of it came out in the fog's own color : no
// waves, water over a unit higher than where its mirror image and the raft are, and a face as even as
// a plate. So a water is drawn with the fog off. (What's drawn goes in a list that another thread
// works through, and fog on and fog off are things in that list.)
// --------------------------------------------------------------------------------

static void* const    DRAW_WATER      = (void*) 0x65B740;
static const uint32_t DRAW_WATER_CALL = 0x5E695B;
static const uint32_t FOG_IS_ON       = 0x5E0C;     // In the renderer.
static const int      FOG_ON = 0x11C, FOG_OFF = 0x120;

static void Tell( void* list, int what )
{
	typedef void (__thiscall *Func)( void* );
	(*(Func*) (*(uint8_t**) list + what))( list );
}

static void __fastcall DrawWaterHook( void* water, void*, void* list )
{
	typedef void (__thiscall *Func)( void*, void* );
	const bool fog = PlayingLevel() && (*RENDERER)[FOG_IS_ON];
	if ( fog ) Tell( list, FOG_OFF );
	((Func) DRAW_WATER)( water, list );
	if ( fog ) Tell( list, FOG_ON );
}

// The light on a water is a picture in the game's files, called by its level and its id. A water of
// ours has none, and without one it's drawn in full light, however dark the place is. So it can have
// that of one of the game's own waters : it's looked for by that one's name.
static void* const    WRITE_NAME          = (void*) 0x823D4D;     // sprintf.
static const uint32_t WRITE_LIGHTMAP_NAME = 0x66B67C;

static int __cdecl LightmapNameHook( char* out, const char* format, uint32_t levelCRC, uint32_t waterID )
{
	typedef int (__cdecl *Func)( char*, const char*, uint32_t, uint32_t );
	const CustomLevel* level = PlayingLevel();
	const LevelWater*  water = level ? FindWater( *level, waterID ) : 0;
	if ( water && water->litAs[0] ) {
		levelCRC = water->litAs[0];
		waterID  = water->litAs[1];
	}
	return ((Func) WRITE_NAME)( out, format, levelCRC, waterID );
}


// --------------------------------------------------------------------------------
// As a level begins. Its data has the CRCs of up to three skies, and of its music : 0x509490 has
// them made and played. For a place of our own there are none for as long as that call takes, and
// then we add ours (LevelSky.cpp) : it only takes models that are in the game's files.
// --------------------------------------------------------------------------------

static void* const BEGIN_LEVEL = (void*) 0x509490;
static const uint32_t BEGIN_LEVEL_CALL = 0x5EC03D;
static const uint32_t LEVEL_SKIES = 0x28, LEVEL_MUSIC = 0x34;      // In the level's data.
static const int      SKIES = 3;

static void __fastcall BeginLevelHook( uint8_t* world, void*, void* context, void* backgrounds )
{
	typedef void (__thiscall *Func)( uint8_t*, void*, void* );
	const CustomLevel* level = PlayingLevel();
	uint8_t* const data = *(uint8_t**) (world + 4);
	if ( !level || !level->place || !data ) {
		((Func) BEGIN_LEVEL)( world, context, backgrounds );
		return;
	}

	SetFireRight();
	uint32_t* const skies = (uint32_t*) (data + LEVEL_SKIES);
	uint32_t* const music = (uint32_t*) (data + LEVEL_MUSIC);
	uint32_t ownSkies[SKIES];
	const uint32_t ownMusic = *music;
	memcpy( ownSkies, skies, sizeof(ownSkies) );
	memset( skies, 0, sizeof(ownSkies) );
	if ( level->music ) *music = level->music;
	((Func) BEGIN_LEVEL)( world, context, backgrounds );
	memcpy( skies, ownSkies, sizeof(ownSkies) );
	*music = ownMusic;
	AddSkies( *level, backgrounds );
}

void InstallLookHooks()
{
	if ( !IsCallTo( BEGIN_LEVEL_CALL, BEGIN_LEVEL ) || !InstallSkyHook() ) return;
	injector::MakeCALL( BEGIN_LEVEL_CALL, &BeginLevelHook );
	if ( IsCallTo( DRAW_WATER_CALL, DRAW_WATER ) ) injector::MakeCALL( DRAW_WATER_CALL, &DrawWaterHook );
	if ( IsCallTo( WRITE_LIGHTMAP_NAME, WRITE_NAME ) ) injector::MakeCALL( WRITE_LIGHTMAP_NAME, &LightmapNameHook );
}
