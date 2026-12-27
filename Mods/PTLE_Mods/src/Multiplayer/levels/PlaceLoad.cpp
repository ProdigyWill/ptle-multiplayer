#include "PlaceLoad.h"

#include "CustomLevels.h"
#include "GameStream.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "LevelSky.h"
#include "Multiplayer.h"
#include "PlaceBuild.h"

#include "injector/injector.hpp"

#include "utils/func.h"

#include <stdio.h>

#include <Windows.h>

#include <vector>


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
static std::vector<void*> g_ownModels;   // Its pieces' and its sky's, kept while it's there : they come and go.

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

// Has the game read a model of ours. 0 : it can't be made.
static void* LoadModel( const PlaceShape& shape, uint32_t crc, float scale = 1.0F )
{
	MemoryStream model;
	if ( !WritePlaceModel( shape, scale, model ) ) return 0;
	MemoryFile file( model );
	void* loaded = Resources_AddRef( MODELS, crc, &file, 0, true );
	if ( model.m_at != model.m_data.size() ) mp_log( "[LV] The game read %u of the %u bytes of model 0x%.8X.\n", (unsigned) model.m_at, (unsigned) model.m_data.size(), crc );
	return loaded;
}

// (The level they were for is gone by now, and its pieces with it.)
static void ReleaseOwnModels()
{
	for ( void* model : g_ownModels ) Resource_Release( model );
	g_ownModels.clear();
}

static void LoadOwnModels( const CustomLevel& level )
{
	// The game draws its skies 1500 times their size, all round the camera. Ours is made 400 in
	// radius, and drawn 5 : it has to be in front of the fog (LevelSky.cpp).
	static const float SKY_SCALE = 5.0F / 1500.0F / 400.0F;

	const std::vector<PlaceShape>& models = level.place->models;
	for ( size_t i = 0; i < models.size(); i++ ) {
		void* loaded = LoadModel( models[i], PlaceModelCRC( level.hash, (int) i + 1 ), IsSky( level, (int) i + 1 ) ? SKY_SCALE : 1.0F );
		if ( loaded ) g_ownModels.push_back( loaded );
		else mp_log( "[LV] The place's model %u can't be made.\n", (unsigned) i + 1 );
	}
}

static void* __cdecl LoadLevelHook( GameStream* original )
{
	const CustomLevel* level = CustomLevelAboutToLoad();
	g_placeModel = 0;
	ReleaseOwnModels();
	if ( !level || !level->place ) return CallLoadLevel( LOAD_LEVEL, original );

	const DWORD started = GetTickCount();
	const uint32_t crc = PlaceModelCRC( level->hash, 0 );
	void* loaded = LoadModel( level->place->ground, crc );
	mp_log( "[LV] The level's own place : model 0x%.8X %s.\n", crc, loaded ? "loaded" : "NOT LOADED" );
	if ( !loaded ) return CallLoadLevel( LOAD_LEVEL, original );
	LoadOwnModels( *level );

	char name[32];
	PlaceModelName( level->hash, 0, name, sizeof(name) );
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


bool InstallPlaceHooks()
{
	if ( !IsCallTo( LOAD_LEVEL_CALL, LOAD_LEVEL ) ) return false;
	for ( uint32_t at : LEVEL_MODEL_CALLS )
		if ( !IsCallTo( at, GET_RESOURCE ) ) return false;
	injector::MakeCALL( LOAD_LEVEL_CALL, &LoadLevelHook );
	for ( uint32_t at : LEVEL_MODEL_CALLS ) injector::MakeCALL( at, &LevelModelHook );
	return true;
}
