#include "PlaceLoad.h"

#include "CustomLevels.h"
#include "GameStream.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "Multiplayer.h"
#include "PlaceBuild.h"

#include "injector/injector.hpp"

#include "utils/func.h"

#include <stdio.h>

#include <Windows.h>


// --------------------------------------------------------------------------------
// How a level loads : 0x6257A0 reads its file (levels.arc). First how long the first half
// is, then that half, an ERLevel : the parts of its model, its lights, and their trees. Then
// its physics and its objects (LevelObjects.cpp). The parts ask for the level's model by its CRC,
// and so does the level once it's read : for itself (0x62737F), then for what's solid in it
// (0x6B3F8C). Its physics asks for a model with the level's name (0x67CEA0), so ours has a CRC that
// is its name's.
//
// For a custom level with a place of its own we give the game the model first, from memory,
// under a CRC of our own, then a first half of ours in the file's place. (Coming back to life
// reads the file again, but skips the first half.)
// --------------------------------------------------------------------------------

static void* const LOAD_LEVEL = (void*) 0x6257A0;
static const uint32_t LOAD_LEVEL_CALL = 0x68847B;

static void* const MODELS = (void*) 0x91A9B8;                    // The game's models (an EResourceManager).
GET_METHOD( 0x620D50, void*, Resources_AddRef, void*, uint32_t, GameFile*, int, bool );   // Read from the stream, if it isn't loaded.
GET_METHOD( 0x6180B0, void, Resource_Release, void* );

static void* const GET_RESOURCE = (void*) 0x621120;
static const uint32_t LEVEL_MODEL_CALLS[] = { 0x62737F, 0x6B3F8C };

static uint32_t g_placeModel = 0;   // The CRC the level that loaded last has its model under (0 : its own).

// Our first half, then the rest of the level's own file.
class PlaceStream : public MemoryStream
{
public:
	GameStream* m_rest;

	virtual void Read( void* out, int size )
	{
		if ( m_at < m_data.size() ) MemoryStream::Read( out, size );
		else m_rest->Read( out, size );
	}
};

// As CallCreateObjects (LevelObjects.cpp) : other mods' hooks run in it.
static __declspec(naked) void* __stdcall CallLoadLevel( void* function, GameStream* stream )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		push dword ptr [ebp + 12]
		call dword ptr [ebp + 8]
		add  esp, 4
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  8
	}
}

static void* __cdecl LoadLevelHook( GameStream* original )
{
	const CustomLevel* level = CustomLevelAboutToLoad();
	g_placeModel = 0;
	if ( !level || !level->place ) return CallLoadLevel( LOAD_LEVEL, original );

	const DWORD started = GetTickCount();
	char name[32];   // In capitals : that's how the game makes a CRC of it.
	sprintf_s( name, "PLACE_%.8X", level->hash );
	const uint32_t crc = NameCRC( name );
	MemoryStream model;
	MemoryFile file( model );
	void* loaded = WritePlaceModel( *level->place, model ) ? Resources_AddRef( MODELS, crc, &file, 0, true ) : 0;
	mp_log( "[LV] The level's own place : %u bytes, model 0x%.8X %s.\n", (unsigned) model.m_data.size(), crc, loaded ? "loaded" : "NOT LOADED" );
	if ( !loaded ) return CallLoadLevel( LOAD_LEVEL, original );
	if ( model.m_at != model.m_data.size() ) mp_log( "[LV] The game read %u bytes of its model.\n", (unsigned) model.m_at );

	PlaceStream stream;
	WritePlaceLevel( *level->place, name, stream );
	uint32_t half = 0;
	original->Read( &half, 4 );
	original->Read( 0, half );
	stream.m_rest = original;

	g_placeModel = crc;
	void* made = CallLoadLevel( LOAD_LEVEL, &stream );
	mp_log( "[LV] The game read %u of its %u bytes, %u ms in all.\n", (unsigned) stream.m_at, (unsigned) stream.m_data.size(), GetTickCount() - started );
	Resource_Release( loaded );    // The parts keep it.
	return made;
}

static void* __fastcall LevelModelHook( void* models, void*, uint32_t crc, GameFile* file, int unknown )
{
	if ( g_placeModel ) crc = g_placeModel;
	return ((void* (__thiscall*)( void*, uint32_t, GameFile*, int )) GET_RESOURCE)( models, crc, file, unknown );
}


// --------------------------------------------------------------------------------
// The view. The levels' own scripts set these (SetFarPlane, SetBackgroundFillColor), and
// custom levels don't run them.
// --------------------------------------------------------------------------------

static uint8_t** const RENDERER = (uint8_t**) 0x90F0AC;
static const uint32_t FAR_PLANE = 0x5D64;
GET_METHOD( 0x647280, void, Renderer_SetProjection, void*, int );

GET_FUNC( 0x5E2ED0, void*, GetBackground );
GET_METHOD( 0x50A7F0, void, Background_SetColor, void*, const float* );
GET_METHOD( 0x50A820, void, Background_Restore, void* );

static float g_ownFarPlane = 0.0F;   // The one it was before (0 : it's still that).
static bool  g_ownSky = true;

static void SetFarPlane( float distance )
{
	*(float*) (*RENDERER + FAR_PLANE) = distance;
	Renderer_SetProjection( *RENDERER, 0 );
}

void ApplyLevelLook( const CustomLevel& level )
{
	if ( level.farPlane > 0.0F ) {
		if ( g_ownFarPlane == 0.0F ) g_ownFarPlane = *(float*) (*RENDERER + FAR_PLANE);
		SetFarPlane( level.farPlane );
	}
	if ( level.hasSky ) {
		const float color[4] = { level.sky[0], level.sky[1], level.sky[2], 1.0F };
		Background_SetColor( GetBackground(), color );
		g_ownSky = false;
	}
}

void EndLevelLook()
{
	if ( g_ownFarPlane > 0.0F ) SetFarPlane( g_ownFarPlane );
	if ( !g_ownSky ) Background_Restore( GetBackground() );
	g_ownFarPlane = 0.0F;
	g_ownSky = true;
}

void InstallPlaceHooks()
{
	if ( !IsCallTo( LOAD_LEVEL_CALL, LOAD_LEVEL ) ) return;
	for ( uint32_t at : LEVEL_MODEL_CALLS )
		if ( !IsCallTo( at, GET_RESOURCE ) ) return;
	injector::MakeCALL( LOAD_LEVEL_CALL, &LoadLevelHook );
	for ( uint32_t at : LEVEL_MODEL_CALLS ) injector::MakeCALL( at, &LevelModelHook );
}
