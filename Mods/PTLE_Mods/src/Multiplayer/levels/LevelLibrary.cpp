#include "LevelLibrary.h"

#include "LevelPlace.h"
#include "PlaceBuild.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>


static const size_t MAX_LEVELS = 200;

static std::string g_folder;   // Set once, at the start : read from any thread.


void SetLevelsFolder( const char* config, bool autotest, const char* instance )
{
	g_folder = std::string( config ) + "\\Levels";
	if ( instance ) g_folder += std::string( "-" ) + instance;
#ifdef PTLE_MP_EMBEDTESTS
	char folder[MAX_PATH];
	const DWORD n = autotest ? GetEnvironmentVariableA( "PTLE_MP_LEVELSDIR", folder, sizeof(folder) ) : 0;
	if ( n && n < sizeof(folder) ) g_folder = folder;
#endif
}

#ifdef PTLE_MP_EMBEDTESTS
void TestLevelsFolder( const char* folder ) { g_folder = folder; }
#endif

static std::string DownloadedFolder()
{
	return g_folder + "\\Downloaded";
}

// What the game has, by the tables in its index (data\index.ind : for each kind a count, their
// CRCs in order, then where each is in its archive). In "Multiplayer findings.md", Custom levels.
static const long MODELS_TABLE = 0x14E4, SHADERS_TABLE = 0xCF50, STREAMS_TABLE = 0x246F0, PARTICLES_TABLE = 0xB0CC;

struct GameHas
{
	std::vector<uint32_t> models, shaders, streams, particles;
};

static bool ReadTable( FILE* index, long at, std::vector<uint32_t>& out )
{
	static const uint32_t MOST = 100000;

	uint32_t count = 0;
	if ( fseek( index, at, SEEK_SET ) != 0 || fread( &count, 4, 1, index ) != 1 || !count || count >= MOST ) return false;
	out.resize( count );
	return fread( &out[0], 4, count, index ) == count && std::is_sorted( out.begin(), out.end() );
}

static bool ReadGameHas( GameHas& out )
{
	char path[MAX_PATH];
	GetModuleFileNameA( 0, path, MAX_PATH );
	char* slash = strrchr( path, '\\' );
	if ( slash ) *slash = 0;
	strcat_s( path, "\\data\\index.ind" );
	FILE* f = 0;
	if ( fopen_s( &f, path, "rb" ) != 0 || !f ) return false;
	const bool ok = ReadTable( f, MODELS_TABLE, out.models ) && ReadTable( f, SHADERS_TABLE, out.shaders ) && ReadTable( f, STREAMS_TABLE, out.streams ) && ReadTable( f, PARTICLES_TABLE, out.particles );
	fclose( f );
	return ok;
}

static bool Has( const std::vector<uint32_t>& list, uint32_t crc )
{
	return std::binary_search( list.begin(), list.end(), crc );
}

bool GameHasModels( const CustomLevel& level )
{
	GameHas game;
	if ( !ReadGameHas( game ) ) return false;
	for ( const LevelPiece& piece : level.pieces )
		if ( !piece.own && !Has( game.models, piece.model ) ) return false;
	if ( level.place ) {
		for ( uint32_t shader : level.place->shaders )
			if ( !Has( game.shaders, shader ) ) return false;
		// Its own models can't be called as one of the game's : they'd be mistaken for each other.
		for ( size_t i = 0; i <= level.place->models.size(); i++ )
			if ( Has( game.models, PlaceModelCRC( level.hash, (int) i ) ) ) return false;
	}
	if ( level.music && !Has( game.streams, level.music ) ) return false;
	for ( const LevelMood& mood : level.moods )
		if ( mood.music && !Has( game.streams, mood.music ) ) return false;
	for ( const LevelEffect& effect : level.effects )
		if ( !Has( game.particles, effect.type ) ) return false;
	return true;
}

static const char NO_MODEL[] = "it has something the game doesn't";

static void ReadFolder( const std::string& folder, std::vector<FoundLevel>& out )
{
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( (folder + "\\*.level").c_str(), &entry );
	if ( search == INVALID_HANDLE_VALUE ) return;
	do {
		if ( entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) continue;
		FoundLevel found;
		found.path = folder + "\\" + entry.cFileName;
		found.name = entry.cFileName;
		found.hash = 0;
		found.pieces = found.checkpoints = 0;

		CustomLevel level;
		char error[256];
		if ( ReadLevelFile( found.path.c_str(), level, error, sizeof(error) ) ) {
			found.name        = level.name;
			found.author      = level.author;
			found.hash        = level.hash;
			found.pieces      = (int) level.pieces.size();
			found.checkpoints = (int) std::count( level.quiet.begin(), level.quiet.end(), false );
		}
		else found.error = error;
		if ( found.hash && !GameHasModels( level ) ) found.error = NO_MODEL;

		// The same file twice (the player's own, and one they got) : once is enough.
		bool twice = false;
		for ( const FoundLevel& other : out ) twice |= found.hash && other.hash == found.hash;
		if ( !twice ) out.push_back( found );
	} while ( out.size() < MAX_LEVELS && FindNextFileA( search, &entry ) );
	FindClose( search );
}

void ReadLibrary( std::vector<FoundLevel>& out )
{
	out.clear();
	ReadFolder( g_folder, out );
	const size_t own = out.size();
	ReadFolder( DownloadedFolder(), out );
	for ( size_t i = 0; i < out.size(); i++ ) out[i].downloaded = i >= own;
	std::sort( out.begin(), out.end(), []( const FoundLevel& a, const FoundLevel& b ) { return _stricmp( a.name.c_str(), b.name.c_str() ) < 0; } );
}

bool FindLevel( uint32_t hash, std::string& path )
{
	std::vector<FoundLevel> found;
	ReadLibrary( found );
	for ( const FoundLevel& level : found ) {
		if ( !hash || level.hash != hash ) continue;
		path = level.path;
		return true;
	}
	return false;
}


// --------------------------------------------------------------------------------
// A level from another player.
// --------------------------------------------------------------------------------

// The game's levels we've built on : another may need objects we'd take out, or its script.
static const uint32_t KNOWN_BASES[] = { 0xCFD2FE10, 0xE411440A };   // Pusca's arena, Kaboom (a native game).

// What may be taken out : these were, and nothing in the game missed them. Without its
// player start, for instance, it would crash.
static const char* const SAFE_TO_REMOVE[] = {
	"EIPusca", "EIPuscaMinion", "EIPuscaRigidBody", "EIProjectileGen", "EICinematic",
	"EIParticleEmitDanger", "EICameraBossPenguin", "EICameraWatch",
	"EIHavokBreakable", "EIOlympicBomberman", "EITreasureIdol",
};

static const char* WhatsUnsafe( const CustomLevel& level )
{
	bool known = false;
	for ( uint32_t base : KNOWN_BASES ) known |= base == level.base;
	if ( !known ) return "it's built on a level this version doesn't know";

	for ( uint32_t removed : level.removed ) {
		bool safe = false;
		for ( const char* name : SAFE_TO_REMOVE ) safe |= NameCRC( name ) == removed;
		if ( !safe ) return "it takes out something the game may need";
	}

	if ( !GameHasModels( level ) ) return NO_MODEL;
	return level.place && !PlaceCanBeMade( *level.place ) ? "its place is too much for the game" : 0;
}

static bool IsRealFolder( const std::string& folder )   // Not a link to somewhere else.
{
	const DWORD flags = GetFileAttributesA( folder.c_str() );
	return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) && !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool SaveReceivedLevel( const std::string& text, uint32_t hash, std::string& path, char* error, int errorSize )
{
	if ( NameCRC( text.c_str(), (int) text.size() ) != hash ) {
		sprintf_s( error, errorSize, "it was damaged on the way" );
		return false;
	}
	CustomLevel level;
	if ( !ReadLevelText( text, level, error, errorSize ) ) return false;
	if ( const char* unsafe = WhatsUnsafe( level ) ) {
		sprintf_s( error, errorSize, "%s", unsafe );
		return false;
	}

	const std::string folder = DownloadedFolder();
	CreateDirectoryA( g_folder.c_str(), 0 );
	CreateDirectoryA( folder.c_str(), 0 );
	if ( !IsRealFolder( g_folder ) || !IsRealFolder( folder ) ) {
		sprintf_s( error, errorSize, "the Levels folder can't be used" );
		return false;
	}

	// Written beside it first, then named : MoveFile doesn't replace one that's there.
	char name[32], temp[32];
	sprintf_s( temp, "\\%lu.part", GetCurrentProcessId() );
	const std::string part = folder + temp;
	HANDLE file = CreateFileA( part.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0 );
	DWORD written = 0;
	bool ok = file != INVALID_HANDLE_VALUE && WriteFile( file, text.c_str(), (DWORD) text.size(), &written, 0 ) && written == text.size();
	if ( file != INVALID_HANDLE_VALUE ) CloseHandle( file );
	for ( int i = 1; ok; i++ ) {
		sprintf_s( name, i == 1 ? "\\%.8X.level" : "\\%.8X-%d.level", hash, i );
		path = folder + name;
		if ( MoveFileA( part.c_str(), path.c_str() ) ) return true;
		ok = i < 100 && GetLastError() == ERROR_ALREADY_EXISTS;
	}
	DeleteFileA( part.c_str() );
	sprintf_s( error, errorSize, "the file can't be written" );
	return false;
}
