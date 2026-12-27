#include "LevelObjects.h"

#include "CustomLevels.h"
#include "GameStream.h"
#include "LevelEffects.h"
#include "LevelGear.h"
#include "LevelFile.h"
#include "LevelHits.h"
#include "LevelLevers.h"
#include "LevelLook.h"
#include "LevelSounds.h"
#include "Multiplayer.h"
#include "tests.h"
#include "PlaceLoad.h"

#include "injector/injector.hpp"

#include "gizmod/Gizmod.h"

#include "ptle/EInstance.h"
#include "ptle/ERLevel.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#include <math.h>
#include <string.h>

#include <map>
#include <vector>


// --------------------------------------------------------------------------------
// How a level lists its objects (levels.arc, read by 0x625C20) : how many in all, then a
// section per class :
//
//	char  name[], ends with 0       "EIGamePlatform"
//	u16   version                   must be the game's own, or it skips the section
//	u32   count, size               objects, and the bytes they take
//	      count times : u32 id, then what the class's Deserialize (vtable +0x6C) reads
//	u32   0x900DBEEF
//
// It's called while a level loads (0x625883) and again to put it back after a death
// (0x625949). Both calls get our stream instead, holding the changed list.
// --------------------------------------------------------------------------------

static void* const CREATE_OBJECTS = (void*) 0x625C20;
static const uint32_t CREATE_CALLS[] = { 0x625883, 0x625949 };
static const uint32_t SECTION_END = 0x900DBEEF;

static const CustomLevel* g_level = 0;   // The one being loaded, or shown (0 : the game's own).

struct Section
{
	char     name[128];
	uint16_t version;
	uint32_t count;
	std::vector<uint8_t> data;
};


// --------------------------------------------------------------------------------
// Our pieces.
// --------------------------------------------------------------------------------

static const uint32_t FIRST_PIECE_ID = 0x4C560000;

unsigned int PieceID( int index )
{
	return FIRST_PIECE_ID + index;
}

EInstance* FindObject( ERLevel* level, unsigned int id )
{
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EInstance* instance = (EInstance*) e->m_ptr;
		if ( instance && instance->m_uniqueID == id ) return instance;
	}
	return 0;
}

// A still, solid EIGamePlatform, as the game's levels have them (version 5) : read by 0x48D590.
#pragma pack( push, 1 )
struct PlatformRecord
{
	uint32_t id;
	float    position[3];
	float    scale[3];
	float    rotation[4];         // A quaternion, w last.
	uint8_t  flags[3];            // All on : drawn and solid.
	uint32_t updateScript, collisionScript;
	uint32_t model;
	uint32_t unknown0[2];
	uint32_t kind;                // 0xBD1B1FC9 on nearly all of them.
	float    unknown1;            // 10.
	uint8_t  unknown2[2];
	uint32_t departScript, shotScript;
	uint8_t  unknown3;
	uint32_t unknown4;
	float    unknown5[3];
	uint8_t  unknown6;            // 1.
	uint32_t unknown7[2];
	uint8_t  unknown8;            // 1.
	char     lodFile, lodName;    // Two empty strings.
};
#pragma pack( pop )
static_assert( sizeof(PlatformRecord) == 114, "EIGamePlatform's record, version 5" );

static const uint16_t PLATFORM_VERSION = 5;

void Quaternion( float turn, float pitch, float roll, float out[4] )
{
	const float HALF_RADIAN = 3.14159265F / 360.0F;
	const float cx = cosf( pitch * HALF_RADIAN ), sx = sinf( pitch * HALF_RADIAN );
	const float cy = cosf( roll * HALF_RADIAN ),  sy = sinf( roll * HALF_RADIAN );
	const float cz = cosf( turn * HALF_RADIAN ),  sz = sinf( turn * HALF_RADIAN );
	out[0] = sx * cy * cz - cx * sy * sz;
	out[1] = cx * sy * cz + sx * cy * sz;
	out[2] = cx * cy * sz - sx * sy * cz;
	out[3] = cx * cy * cz + sx * sy * sz;
}

static void AddPlatform( Section& s, uint32_t id, uint32_t model, const float position[3], float turn, float pitch, float roll )
{
	PlatformRecord r;
	memset( &r, 0, sizeof(r) );
	r.id = id;
	memcpy( r.position, position, sizeof(r.position) );
	r.scale[0] = r.scale[1] = r.scale[2] = 1.0F;
	Quaternion( turn, pitch, roll, r.rotation );
	r.flags[0] = r.flags[1] = r.flags[2] = 1;
	r.model    = model;
	r.kind     = 0xBD1B1FC9;
	r.unknown1 = 10.0F;
	r.unknown6 = 1;
	r.unknown8 = 1;
	s.data.insert( s.data.end(), (uint8_t*) &r, (uint8_t*) (&r + 1) );
	s.count++;
}

static void AddPieces( const CustomLevel& level, std::vector<Section>& sections )
{
	Section s;
	strcpy_s( s.name, "EIGamePlatform" );
	s.version = PLATFORM_VERSION;
	s.count   = 0;
	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		AddPlatform( s, PieceID( (int) i ), p.model, p.position, p.turn, p.pitch, p.roll );
	}
	if ( s.count ) sections.push_back( s );
}

// The game's water, as its levels have it (EIWaterType, version 1) : read by 0x5E6970. Its place
// is the middle of its surface. Harry swims where he's under it. (How far down it goes wasn't
// tried : he has swum 11 units under it.)
#pragma pack( push, 1 )
struct WaterRecord
{
	uint32_t id;
	float    size[3];
	float    position[3];
	float    unknown0[3];
	float    unknown1;            // 1 in most. (Its corners' brightness. No difference to be seen.)
	uint8_t  hasLightmap;         // 1 in all of them : the light on it is a picture (LevelLook.cpp).
	uint32_t kind;                // 0 to 9 : its look, and whether it freezes him (2, 5, 7 to 9) or gives him a shock (3) : 0x8F7510.
	char     data[53];            // The file that says what each kind looks like.
};
#pragma pack( pop )

static const uint32_t FIRST_WATER_ID = 0x4C570000;
static const uint16_t WATER_VERSION  = 1;

const LevelWater* FindWater( const CustomLevel& level, uint32_t id )
{
	const uint32_t index = id - FIRST_WATER_ID;
	return index < level.waters.size() ? &level.waters[index] : 0;
}

static void AddWaters( const CustomLevel& level, std::vector<Section>& sections )
{
	Section s;
	strcpy_s( s.name, "EIWaterType" );
	s.version = WATER_VERSION;
	s.count   = 0;
	for ( const LevelWater& w : level.waters ) {
		WaterRecord r;
		memset( &r, 0, sizeof(r) );
		r.id = FIRST_WATER_ID + s.count++;
		memcpy( r.position, w.position, sizeof(r.position) );
		r.size[0]  = w.size[0];
		r.size[1]  = w.size[1];
		r.size[2]  = 1.0F;
		r.unknown1    = 1.0F;
		r.hasLightmap = 1;
		r.kind        = w.kind;
		// (Its end, and an empty name after it. Not strcpy_s : in a Debug build it fills the rest with other bytes.)
		static const char WATER_DATA[] = "\\eor_projects\\pitfall\\qdata\\waterdata\\waterdata.qdp";
		static_assert( sizeof(WATER_DATA) + 1 == sizeof(r.data), "and one more zero" );
		memcpy( r.data, WATER_DATA, sizeof(WATER_DATA) );
		s.data.insert( s.data.end(), (uint8_t*) &r, (uint8_t*) (&r + 1) );
	}
	if ( s.count ) sections.push_back( s );
}

// The game's vines, as its levels have them (EIHavokVine, version 5) : read by 0x4F9690. Every one
// of its 99 is 25 long, and hangs from its place.
#pragma pack( push, 1 )
struct VineRecord
{
	uint32_t id;
	float    position[3];         // Its top.
	uint32_t length;
	uint32_t skeleton, model;     // (The skeleton is in the characters' archive.)
	uint32_t idle;                // The animation it has when nobody's on it.
	uint32_t farModel;            // What's drawn of it from far away.
	float    unknown0[3];         // 0.2 each.
	float    unknown1;            // 15.
	uint32_t unknown2;            // 0 in most of them.
	uint32_t idle2;               // Another animation.
};
#pragma pack( pop )
static_assert( sizeof(VineRecord) == 60, "EIHavokVine's record, version 5" );

static const uint32_t FIRST_VINE_ID = 0x4C590000;
static const uint16_t VINE_VERSION  = 5;

static void AddVines( const CustomLevel& level, std::vector<Section>& sections )
{
	static const uint32_t MODELS[VINE_LOOKS]     = { 0xE0D5ADE1, 0xA5276118, 0xB442E0F3 };
	static const uint32_t FAR_MODELS[VINE_LOOKS] = { 0x2EDC5943, 0x6D3B596A, 0xFE8851F4 };

	Section s;
	strcpy_s( s.name, "EIHavokVine" );
	s.version = VINE_VERSION;
	s.count   = 0;
	for ( const LevelVine& v : level.vines ) {
		VineRecord r;
		memset( &r, 0, sizeof(r) );
		r.id = FIRST_VINE_ID + s.count++;
		memcpy( r.position, v.position, sizeof(r.position) );
		r.length      = 25;
		r.skeleton    = 0x211C5D5D;
		r.model       = MODELS[v.look];
		r.idle        = 0xD4C18ECD;
		r.farModel    = FAR_MODELS[v.look];
		r.unknown0[0] = r.unknown0[1] = r.unknown0[2] = 0.2F;
		r.unknown1    = 15.0F;
		r.idle2       = 0xE5293CAB;
		s.data.insert( s.data.end(), (uint8_t*) &r, (uint8_t*) (&r + 1) );
	}
	if ( s.count ) sections.push_back( s );
}

// The game's levers, as its levels have them (EILever, version 2) : read by 0x50B010.
#pragma pack( push, 1 )
struct LeverRecord
{
	uint32_t id;
	uint32_t model;
	float    rotation[4];         // Its place is its foot.
	float    position[3];
	float    scale[3];
	uint32_t skeleton;            // (In the characters' archive.)
	uint32_t backAnim, overAnim;  // It goes back, and it goes over.
	uint32_t side;                // Where Harry can stand.
};
#pragma pack( pop )
static_assert( sizeof(LeverRecord) == 64, "EILever's record, version 2" );

static const uint16_t LEVER_VERSION = 2;

static void AddLevers( const CustomLevel& level, std::vector<Section>& sections )
{
	static const uint32_t WOOD = 0xD1D68707, METAL = 0x2CB93F9D;
	static const uint32_t EITHER_SIDE = 0xCD4FD4A5;

	Section s;
	strcpy_s( s.name, "EILever" );
	s.version = LEVER_VERSION;
	s.count   = 0;
	for ( const LevelLever& l : level.levers ) {
		LeverRecord r;
		memset( &r, 0, sizeof(r) );
		r.id    = LeverID( s.count++ );
		r.model = l.metal ? METAL : WOOD;
		Quaternion( l.turn, 0.0F, 0.0F, r.rotation );
		memcpy( r.position, l.position, sizeof(r.position) );
		r.scale[0] = r.scale[1] = r.scale[2] = 1.0F;
		r.skeleton = 0x97B133C0;
		r.backAnim = 0xF59BD942;
		r.overAnim = 0x9D19D35D;
		r.side     = EITHER_SIDE;
		s.data.insert( s.data.end(), (uint8_t*) &r, (uint8_t*) (&r + 1) );
	}
	if ( s.count ) sections.push_back( s );
}

// The game's particle effects, as its levels have them (EIParticleEmit, version 1) : read by 0x631930.
#pragma pack( push, 1 )
struct EffectRecord
{
	uint32_t id;
	float    position[3];
	float    rotation[4];
	uint32_t type;
	uint8_t  on;
	uint32_t unknown0[3];         // 0 in most of them.
};
#pragma pack( pop )
static_assert( sizeof(EffectRecord) == 49, "EIParticleEmit's record, version 1" );

static const uint16_t EFFECT_VERSION = 1;

static void AddEffects( const CustomLevel& level, std::vector<Section>& sections )
{
	Section s;
	strcpy_s( s.name, "EIParticleEmit" );
	s.version = EFFECT_VERSION;
	s.count   = 0;
	for ( const LevelEffect& e : level.effects ) {
		EffectRecord r;
		memset( &r, 0, sizeof(r) );
		r.id = EffectID( s.count++ );
		memcpy( r.position, e.position, sizeof(r.position) );
		Quaternion( e.turn, e.pitch, e.roll, r.rotation );
		r.type = e.type;
		r.on   = e.when < 0;
		s.data.insert( s.data.end(), (uint8_t*) &r, (uint8_t*) (&r + 1) );
	}
	if ( s.count ) sections.push_back( s );
}

// The level's own start (EIPlayerStart : id, position, rotation...), moved.
static void MoveStart( const CustomLevel& level, Section& s )
{
	if ( !s.count ) return;
	const size_t size = s.data.size() / s.count;
	if ( size < 32 ) return;

	float rotation[4];
	Quaternion( level.start.turn, 0.0F, 0.0F, rotation );
	for ( uint32_t i = 0; i < s.count; i++ ) {
		memcpy( &s.data[i * size + 4], level.start.position, 12 );
		memcpy( &s.data[i * size + 16], rotation, 16 );
	}
}


// --------------------------------------------------------------------------------
// Changing the list.
// --------------------------------------------------------------------------------

static bool ReadSections( GameStream* stream, std::vector<Section>& sections )
{
	uint32_t left = 0;
	stream->Read( &left, 4 );
	while ( left > 0 ) {
		sections.push_back( Section() );
		Section& s = sections.back();
		size_t n = 0;
		for ( ;; ) {
			char c = 0;
			stream->Read( &c, 1 );
			if ( n < sizeof(s.name) ) s.name[n] = c;
			if ( !c ) break;
			if ( ++n >= sizeof(s.name) ) return false;
		}
		uint32_t size = 0, end = 0;
		stream->Read( &s.version, 2 );
		stream->Read( &s.count, 4 );
		stream->Read( &size, 4 );
		if ( !s.count || s.count > left || size > 16 * 1024 * 1024 ) return false;
		s.data.resize( size );
		if ( size ) stream->Read( &s.data[0], size );
		stream->Read( &end, 4 );
		if ( end != SECTION_END ) return false;
		left -= s.count;
	}
	return true;
}

static void WriteSections( const std::vector<Section>& sections, MemoryStream& out )
{
	uint32_t total = 0;
	for ( const Section& s : sections ) total += s.count;
	out.Add( total );
	for ( const Section& s : sections ) {
		out.Add( s.name, strlen( s.name ) + 1 );
		out.Add( s.version );
		out.Add( s.count );
		out.Add( (uint32_t) s.data.size() );
		if ( !s.data.empty() ) out.Add( &s.data[0], s.data.size() );
		out.Add( SECTION_END );
	}
}

// All a level with a place of its own keeps : where Harry starts, and the lists that say what
// its sounds and dust are. (The rest was put where the base has its ground, and some of it
// follows paths that are in the half of the file it doesn't have : PlaceLoad.h.)
static bool KeptInAPlace( const char* name )
{
	return strcmp( name, "EIPlayerStart" ) == 0 || strcmp( name, "EIDatasetHelper" ) == 0;
}

static void ChangeSections( const CustomLevel& level, std::vector<Section>& sections )
{
	uint32_t removed = 0;
	for ( size_t i = 0; i < sections.size(); ) {
		bool remove = level.place && !KeptInAPlace( sections[i].name );
		const uint32_t crc = NameCRC( sections[i].name );
		for ( uint32_t r : level.removed ) remove |= r == crc;
		if ( remove ) {
			removed += sections[i].count;
			sections.erase( sections.begin() + i );
			continue;
		}
		if ( strcmp( sections[i].name, "EIPlayerStart" ) == 0 ) MoveStart( level, sections[i] );
		i++;
	}
	AddPieces( level, sections );
	AddWaters( level, sections );
	AddVines( level, sections );
	AddLevers( level, sections );
	AddEffects( level, sections );
	mp_log( "[LV] \"%s\" : %u of the level's objects left out, %u pieces added.\n", level.name, removed, (unsigned) level.pieces.size() );
}

// The game's function, called so that the registers a caller expects kept really are (see
// CallHarryTick in main.cpp : other mods' hooks run inside it).
static __declspec(naked) void __stdcall CallCreateObjects( void* function, void* level, GameStream* stream, bool again, void* made )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		push dword ptr [ebp + 24]
		push dword ptr [ebp + 20]
		push dword ptr [ebp + 16]
		mov  ecx, [ebp + 12]
		call dword ptr [ebp + 8]
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  20
	}
}

static void __stdcall CreateObjects( void* world, GameStream* stream, bool again, void* made )
{
	g_level = CustomLevelLoading( again );
	if ( !g_level ) {
		CallCreateObjects( CREATE_OBJECTS, world, stream, again, made );
		return;
	}

	std::vector<Section> sections;
	if ( !ReadSections( stream, sections ) ) mp_log( "[LV] The level's object list isn't what we expect.\n" );
	ChangeSections( *g_level, sections );
	MemoryStream list;
	WriteSections( sections, list );
	CallCreateObjects( CREATE_OBJECTS, world, &list, again, made );
	mp_log( "[LV] The game made the objects (%s, %u of %u bytes read).\n", again ? "again" : "first time", (unsigned) list.m_at, (unsigned) list.m_data.size() );
}
MAKE_THISCALL_WRAPPER( CreateObjectsHook, CreateObjects );


// --------------------------------------------------------------------------------
// The level's own script (the ERScript with the level's CRC), run once at the end of the
// load by 0x509760. In Pusca's arena it starts the fight, and crashes when he isn't there
// (it sets the state of an object it doesn't check). Custom levels don't run it.
// --------------------------------------------------------------------------------

static void* const RUN_LEVEL_SCRIPT = (void*) 0x509760;
static const uint32_t RUN_LEVEL_SCRIPT_CALL = 0x5EC105;

volatile long g_levelsLoaded = 0;

static void __fastcall RunLevelScriptHook( void* level )
{
	InterlockedIncrement( &g_levelsLoaded );
	if ( g_level ) mp_log( "[LV] The level's own script is left out.\n" );
	else ((void (__thiscall*)( void* )) RUN_LEVEL_SCRIPT)( level );
}


// --------------------------------------------------------------------------------
// The HUD a level asks for, by the CRC of its class's name. The native games have their own,
// with a score and a clock that runs out, and pause their own way (0x5EB090 knows them by it).
// A custom level has the ordinary one. The game keeps the level's data after leaving it, so its
// own HUD is put back when that level comes again without a custom one.
// --------------------------------------------------------------------------------

static void* const CREATE_HUD = (void*) 0x5ED450;
static const uint32_t CREATE_HUD_CALL = 0x5EC0ED;
static const uint32_t LEVEL_HUD       = 0x88;         // In the level's data (world +4 +4).
static const uint32_t ORDINARY_HUD    = 0xEBE9B2CA;   // EUIHudMain.

static std::map<uint32_t, uint32_t> g_ownHuds;       // By level : the HUDs a custom level replaced.

static void __fastcall CreateHudHook( uint8_t* world, void*, void* context )
{
	uint8_t* const level = *(uint8_t**) (world + 4);
	uint8_t* const data  = level ? *(uint8_t**) (level + 4) : 0;
	if ( data ) {
		uint32_t& hud = *(uint32_t*) (data + LEVEL_HUD);
		if ( g_level ) {
			g_ownHuds.emplace( g_level->base, hud );   // (Only the first time : later it's the ordinary one.)
			hud = ORDINARY_HUD;
		}
		else {
			const auto own = g_ownHuds.find( Gizmod::getCurrentLevelCRC() );
			if ( own != g_ownHuds.end() ) hud = own->second;
		}
	}
	((void (__thiscall*)( void*, void* )) CREATE_HUD)( world, context );
}


bool IsCallTo( uint32_t at, const void* function )
{
	const uint8_t* code = (const uint8_t*) at;
	if ( code[0] == 0xE8 && at + 5 + *(const int32_t*) (code + 1) == (uint32_t) function ) return true;
	mp_log( "[LV] The call at 0x%.8X isn't what we expect (another mod's ?).\n", at );
	return false;
}

static bool g_work = false;

bool CustomLevelsWork()
{
	return g_work;
}

// The calls the levels' objects are made by, if all of them are the game's own.
static bool InstallObjectHooks()
{
	for ( uint32_t at : CREATE_CALLS )
		if ( !IsCallTo( at, CREATE_OBJECTS ) ) return false;
	if ( !IsCallTo( RUN_LEVEL_SCRIPT_CALL, RUN_LEVEL_SCRIPT ) || !IsCallTo( CREATE_HUD_CALL, CREATE_HUD ) ) return false;

	for ( uint32_t at : CREATE_CALLS ) injector::MakeCALL( at, &CreateObjectsHook );
	injector::MakeCALL( RUN_LEVEL_SCRIPT_CALL, &RunLevelScriptHook );
	injector::MakeCALL( CREATE_HUD_CALL, &CreateHudHook );
	return true;
}

void InstallLevelObjectHooks()
{
	TestBlocksCall();
	g_work = InstallGearHooks() && InstallPlaceHooks() && InstallObjectHooks();
	if ( !g_work ) {
		mp_log( "[LV] No custom levels : Harry's save, or the level itself, wouldn't be safe.\n" );
		return;
	}
	InstallLookHooks();
	InstallSoundHooks();
	InstallHitHooks();
}
