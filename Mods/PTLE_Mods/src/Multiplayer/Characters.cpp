#include "Characters.h"

#include "Multiplayer.h"
#include "MenuPages.h"
#include "Settings.h"
#include "menu.h"

#include <stdio.h>
#include <string.h>


// A skin is self-contained. Only list files directly inside the character folder.
static const int MAX_CHARACTERS = 64;
struct CharacterFile
{
	char name[32];
	char path[MAX_PATH];
};

static CharacterFile files[MAX_CHARACTERS];
static const char* paths[MAX_CHARACTERS + 1] = {};
static const char* labels[MAX_CHARACTERS + 1] = { "Off" };
static int count = 0;
static int choice = 0;

void FindCharacters( const char* config, bool autotest )
{
	char folder[MAX_PATH];
#ifdef PTLE_MP_EMBEDTESTS
	if ( autotest ) {
		DWORD n = GetEnvironmentVariableA( "PTLE_MP_CHARACTERDIR", folder, MAX_PATH );
		if ( !n || n >= MAX_PATH ) return;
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
	if ( g_menu.Choice("Local character", &choice, labels, count + 1,
		"Only you see this model. Other players see your regular outfit. Choose Off to see it too.") ) {
		SaveSettings();
	}
	if ( CharacterLoadFailed() ) g_menu.Info( "Couldn't load character", "Using regular outfit", Menu::GOLD );
}
