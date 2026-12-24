#include "LevelObjects.h"

#include "CustomLevels.h"
#include "LevelFile.h"
#include "Multiplayer.h"

#include "injector/injector.hpp"

#include "gizmod/Gizmod.h"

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

// The game's stream (vtable 0x89A1E4 and others). Reading into 0 skips.
class LevelStream
{
public:
	virtual ~LevelStream() { }
	virtual void Unknown1() { }
	virtual void Read( void* out, int size ) = 0;
	virtual void Write( const void*, int ) { }
	virtual int  Unknown4() { return 0; }
};

class ListStream : public LevelStream
{
public:
	std::vector<uint8_t> m_data;
	size_t m_at;

	ListStream() : m_at( 0 ) { }

	virtual void Read( void* out, int size )
	{
		const size_t left = m_data.size() - m_at;
		const size_t n = (size_t) size < left ? size : left;
		if ( out ) {
			memset( out, 0, size );
			if ( n ) memcpy( out, &m_data[m_at], n );
		}
		m_at += n;
	}

	void Add( const void* what, size_t size )
	{
		m_data.insert( m_data.end(), (const uint8_t*) what, (const uint8_t*) what + size );
	}

	template<typename T> void Add( const T& value ) { Add( &value, sizeof(T) ); }
};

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

static bool ReadSections( LevelStream* stream, std::vector<Section>& sections )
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

static void WriteSections( const std::vector<Section>& sections, ListStream& out )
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

static void ChangeSections( const CustomLevel& level, std::vector<Section>& sections )
{
	uint32_t removed = 0;
	for ( size_t i = 0; i < sections.size(); ) {
		bool remove = false;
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
	mp_log( "[LV] \"%s\" : %u of the level's objects left out, %u pieces added.\n", level.name, removed, (unsigned) level.pieces.size() );
}

// The game's function, called so that the registers a caller expects kept really are (see
// CallHarryTick in main.cpp : other mods' hooks run inside it).
static __declspec(naked) void __stdcall CallCreateObjects( void* function, void* level, LevelStream* stream, bool again, void* made )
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

static void __stdcall CreateObjects( void* world, LevelStream* stream, bool again, void* made )
{
	g_level = CustomLevelLoading( again );
	if ( !g_level ) {
		CallCreateObjects( CREATE_OBJECTS, world, stream, again, made );
		return;
	}

	std::vector<Section> sections;
	if ( !ReadSections( stream, sections ) ) mp_log( "[LV] The level's object list isn't what we expect.\n" );
	ChangeSections( *g_level, sections );
	ListStream list;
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


static bool IsCallTo( uint32_t at, const void* function )
{
	const uint8_t* code = (const uint8_t*) at;
	if ( code[0] == 0xE8 && at + 5 + *(const int32_t*) (code + 1) == (uint32_t) function ) return true;
	mp_log( "[LV] The call at 0x%.8X isn't what we expect : no custom levels.\n", at );
	return false;
}

void InstallLevelObjectHooks()
{
	for ( uint32_t at : CREATE_CALLS )
		if ( !IsCallTo( at, CREATE_OBJECTS ) ) return;
	if ( !IsCallTo( RUN_LEVEL_SCRIPT_CALL, RUN_LEVEL_SCRIPT ) || !IsCallTo( CREATE_HUD_CALL, CREATE_HUD ) ) return;

	for ( uint32_t at : CREATE_CALLS ) injector::MakeCALL( at, &CreateObjectsHook );
	injector::MakeCALL( RUN_LEVEL_SCRIPT_CALL, &RunLevelScriptHook );
	injector::MakeCALL( CREATE_HUD_CALL, &CreateHudHook );
}
