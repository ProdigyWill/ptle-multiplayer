#include "Characters.h"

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

// Match the complete SKN1 file, including its texture. No filenames on the wire.
static bool HashSkin( FILE* file, uint8_t* id )
{
	if ( fseek(file, 0, SEEK_END) ) return false;
	long size = ftell( file );
	rewind( file );
	if ( size < 8 + 512 * 512 * 4 || size > 8 + 30000 * 40 + 512 * 512 * 4 ) return false;

	uint8_t* data = (uint8_t*) malloc( size );
	if ( !data ) return false;
	bool ok = fread( data, 1, size, file ) == (size_t) size && !memcmp( data, "SKN1", 4 );
	if ( ok ) {
		BCRYPT_ALG_HANDLE sha = 0;
		ok = BCRYPT_SUCCESS( BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, 0, 0) );
		if ( ok ) {
			ok = BCRYPT_SUCCESS( BCryptHash(sha, 0, 0, data, size, id, CHARACTER_ID_SIZE) );
			BCryptCloseAlgorithmProvider( sha, 0 );
		}
	}
	free( data );
	rewind( file );
	return ok;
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

void FindCharacters( const char* config, bool autotest )
{
	char folder[MAX_PATH];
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
		if ( strlen(config) + sizeof("\\Characters") > MAX_PATH ) return;
		sprintf_s( folder, "%s\\Characters", config );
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
	if ( !count ) return;
	if ( g_menu.Choice("Custom character", &choice, labels, count + 1,
		"Players with the same skin see it too. Everyone else sees your regular outfit. Choose Off to go back.") ) {
		SaveSettings();
	}
	if ( CharacterLoadFailed() ) g_menu.Info( "Couldn't load character", "Using regular outfit", Menu::GOLD );
}
