#include "Characters.h"
#include "SkinFile.h"

#include "Multiplayer.h"
#include "MenuPages.h"
#include "Settings.h"
#include "menu.h"

#include <bcrypt.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#pragma comment( lib, "bcrypt.lib" )


// A skin is self-contained. Only list files directly inside the character folder.
static const int MAX_CHARACTERS = 64;
struct CharacterFile
{
	char name[32];
	char path[MAX_PATH];
	uint8_t id[CHARACTER_ID_SIZE];
	bool hashed;
};

static CharacterFile files[MAX_CHARACTERS];
static const char* paths[MAX_CHARACTERS + 1] = {};
static const char* labels[MAX_CHARACTERS + 1] = { "Off" };
static int count = 0;
static int choice = 0;
static char folder[MAX_PATH];

// Match the complete SKN1 file, including its texture. No filenames on the wire.
static bool SkinHash( const uint8_t* data, int size, uint8_t* id )
{
	BCRYPT_ALG_HANDLE sha = 0;
	if ( !BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, 0, 0)) ) return false;
	bool ok = BCRYPT_SUCCESS( BCryptHash(sha, 0, 0, (PUCHAR) data, size, id, CHARACTER_ID_SIZE) );
	BCryptCloseAlgorithmProvider( sha, 0 );
	return ok;
}

static bool HashSkin( FILE* file, uint8_t* id )
{
	if ( fseek(file, 0, SEEK_END) ) return false;
	long size = ftell( file );
	rewind( file );
	if ( size < SkinFile::MIN_BYTES || size > SkinFile::MAX_BYTES ) return false;
	uint8_t* data = (uint8_t*) malloc( size );
	if ( !data ) return false;
	bool ok = fread( data, 1, size, file ) == (size_t) size && !memcmp(data, "SKN1", 4) && SkinHash(data, size, id);
	free( data );
	rewind( file );
	return ok;
}

static bool ValidSkin( const uint8_t* data, int size, const uint8_t* expected )
{
	if ( size < 8 || size > SkinFile::MAX_BYTES || memcmp(data, "SKN1", 4) ) return false;
	uint32_t corners;
	memcpy( &corners, data + 4, 4 );
	if ( !SkinFile::ValidCount(corners) ) return false;
	if ( size != 8 + sizeof(SkinFile::WeightedCorner) * corners + SkinFile::TEXTURE_BYTES ) return false;
	for ( uint32_t i = 0; i < corners; i++ ) {
		SkinFile::WeightedCorner c;
		memcpy( &c, data + 8 + sizeof(c) * i, sizeof(c) );
		if ( !SkinFile::Influences(c) ) return false;
	}
	uint8_t digest[CHARACTER_ID_SIZE];
	return SkinHash( data, size, digest ) && !memcmp(digest, expected, sizeof(digest));
}

bool ReadSkin( const char* path, const uint8_t* id, uint8_t* data, int* size )
{
	FILE* file = 0;
	if ( !path || fopen_s(&file, path, "rb") ) return false;
	*size = (int) fread( data, 1, SkinFile::MAX_BYTES, file );
	bool complete = fgetc(file) == EOF && !ferror(file);
	fclose( file );
	return complete && ValidSkin( data, *size, id );
}

const char* InstallSkin( const uint8_t* data, int size, const uint8_t* id )
{
	if ( !ValidSkin(data, size, id) ) return "Invalid skin or checksum";
	if ( count == MAX_CHARACTERS ) return "Character list full";
	if ( !folder[0] || strlen(folder) + 40 >= MAX_PATH ) return "Invalid folder";
#ifdef PTLE_MP_EMBEDTESTS
	// Keep pair downloads out of both fixture libraries on the next run.
	char scratch[MAX_PATH];
	bool testing = GetEnvironmentVariableA( "PTLE_MP_CHARACTERTEST", 0, 0 ) != 0;
	if ( testing ) {
		if ( strlen(folder) + 60 >= MAX_PATH ) return "Invalid test folder";
		sprintf_s( scratch, "%s\\run-%lu", folder, GetCurrentProcessId() );
	}
	const char* destination = testing ? scratch : folder;
#else
	const char* destination = folder;
#endif
	CreateDirectoryA( destination, 0 );
	DWORD flags = GetFileAttributesA( destination );
	if ( flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT) ) return "Check character folder";

	// Local name only. Never replace another file, even if the short prefix collides.
	CharacterFile& item = files[count];
	strcpy_s( item.name, "Shared-" );
	for ( int i = 0; i < 10; i++ ) sprintf_s( item.name + 7 + i * 2, 3, "%02x", id[i] );
	sprintf_s( item.path, "%s\\%s.skin", destination, item.name );
	char temp[MAX_PATH];
	sprintf_s( temp, "%s.part", item.path );
	HANDLE file = CreateFileA( temp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0 );
	if ( file == INVALID_HANDLE_VALUE ) return "Cannot create file";
	DWORD written = 0;
	bool ok = WriteFile( file, data, size, &written, 0 ) && written == (DWORD) size && FlushFileBuffers( file );
	CloseHandle( file );
	if ( !ok || !MoveFileA(temp, item.path) ) {
		DeleteFileA( temp );
		return "Cannot save skin";
	}
	memcpy( item.id, id, CHARACTER_ID_SIZE );
	item.hashed = true;
	count++;
	labels[count] = item.name;
	paths[count] = item.path;
	return 0;
}

static const uint8_t* FileId( const char* path )
{
	for ( int i = 0; i < count; i++ )
		if ( files[i].path == path && files[i].hashed ) return files[i].id;
	return 0;
}

const uint8_t* CharacterId()
{
	return CharacterLoadFailed() ? 0 : FileId( CharacterPath() );
}

const char* FindCharacter( const uint8_t* id )
{
	for ( int i = 0; i < count; i++ )
		if ( files[i].hashed && !memcmp(files[i].id, id, CHARACTER_ID_SIZE) ) return files[i].path;
	return 0;
}

// Check the open file again in case the player replaced it since startup.
bool CheckCharacterFile( FILE* file, const char* path )
{
	const uint8_t* expected = FileId( path );
	uint8_t actual[CHARACTER_ID_SIZE];
	return expected && HashSkin(file, actual) && !memcmp(expected, actual, CHARACTER_ID_SIZE);
}

void FindCharacters( const char* config, bool autotest, const char* instance )
{
#ifdef PTLE_MP_EMBEDTESTS
	if ( autotest ) {
		DWORD n = GetEnvironmentVariableA( "PTLE_MP_CHARACTERDIR", folder, MAX_PATH );
		if ( !n || n >= MAX_PATH ) return;
		char side[4];
		if ( GetEnvironmentVariableA("PTLE_MP_CHARACTERTEST", side, sizeof(side)) == 1 && (side[0] == '1' || side[0] == '2') ) {
			if ( n + 3 > MAX_PATH ) return;
			strcat_s( folder, "\\" );
			strcat_s( folder, side );
		}
	}
	else
#endif
	{
		// Another copy of the game on this computer has its own library, like its own
		// settings, so two copies can try sharing a skin with each other.
		if ( strlen(config) + sizeof("\\Characters-") + (instance ? strlen(instance) : 0) > MAX_PATH ) return;
		if ( instance ) sprintf_s( folder, "%s\\Characters-%s", config, instance );
		else sprintf_s( folder, "%s\\Characters", config );
	}

	if ( strlen(folder) + sizeof(files[0].name) + strlen("\\.skin") > MAX_PATH ) return;
	char pattern[MAX_PATH];
	sprintf_s( pattern, "%s\\*.skin", folder );
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( pattern, &entry );
	if ( search == INVALID_HANDLE_VALUE ) return;
	do {
		if ( entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) ) continue;
		const char* file = entry.cFileName;
		size_t n = strspn( file, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-" );
		if ( !n || n >= sizeof(files[0].name) || _stricmp(file + n, ".skin") ) continue;
		if ( file[0] == ' ' || file[n - 1] == ' ' || !_stricmp(file, "Off.skin") ) continue;
		CharacterFile& item = files[count++];
		strncpy_s( item.name, file, n );
		sprintf_s( item.path, "%s\\%s", folder, file );
		FILE* skin = 0;
		if ( !fopen_s(&skin, item.path, "rb") ) {
			item.hashed = HashSkin( skin, item.id );
			fclose( skin );
		}
		int i = count;
		while ( i > 1 && _stricmp(labels[i - 1], item.name) > 0 ) {
			labels[i] = labels[i - 1];
			paths[i]  = paths[i - 1];
			i--;
		}
		labels[i] = item.name;
		paths[i]  = item.path;
	} while ( count < MAX_CHARACTERS && FindNextFileA(search, &entry) );
	FindClose( search );
}

const char* CharacterName()
{
	return labels[choice];
}

const char* CharacterPath()
{
	return paths[choice];
}

void ChooseCharacter( const char* name )
{
	choice = 0;
	for ( int i = 1; i <= count; i++ )
		if ( !_stricmp(name, labels[i]) ) choice = i;
}

void CharacterMenu()
{
	if ( !count ) {
		const char* library = strrchr( folder, '\\' );
		g_menu.Info( "Wearing", "Regular outfit" );
		g_menu.Info( "Add .skin files before launch", library ? library + 1 : "Characters", Menu::GOLD );
		return;
	}
	if ( g_menu.Choice("Wearing", &choice, labels, count + 1,
		"Choose Off to wear your outfit. Changing skins turns sharing off.") ) {
		SaveSettings();
	}
	if ( CharacterLoadFailed() ) g_menu.Info( "Couldn't load skin", "Using regular outfit", Menu::GOLD );
}

#ifdef PTLE_MP_EMBEDTESTS
// A bad mesh must fail even if its sender advertises the correct hash for it.
bool TestInvalidSkins()
{
	uint8_t* data = (uint8_t*) malloc( SkinFile::MAX_BYTES );
	if ( !data ) return false;
	int size = 0;
	bool ok = CharacterId() && ReadSkin( CharacterPath(), CharacterId(), data, &size );
	if ( ok ) {
		uint8_t hash[CHARACTER_ID_SIZE];
		data[size - 1] ^= 1;
		ok = !ValidSkin( data, size, CharacterId() );
		data[size - 1] ^= 1;
		ok = ok && SkinHash(data, size - 1, hash) && !ValidSkin(data, size - 1, hash);
		// Magic, corner count, coordinates, UV, joint index and weights.
		const int offsets[] = { 0, 4, 8, 20, 28, 32 };
		for ( int offset : offsets ) {
			uint32_t saved;
			memcpy( &saved, data + offset, 4 );
			memset( data + offset, 0xFF, 4 );
			if ( !SkinHash(data, size, hash) || ValidSkin(data, size, hash) ) ok = false;
			memcpy( data + offset, &saved, 4 );
		}
	}
	free( data );
	return ok;
}
#endif
