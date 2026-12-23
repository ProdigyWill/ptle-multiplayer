#include "LevelsMenu.h"

#include "CustomLevels.h"
#include "LevelFile.h"
#include "Multiplayer.h"
#include "MenuPages.h"
#include "menu.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>


struct FoundLevel
{
	std::string path;
	std::string name;     // The level's own, or the file's when it can't be read.
	std::string detail;   // What's in it, or what's wrong with it.
	bool        valid;
};

static const size_t MAX_LEVELS = 64;

static std::string g_folder;
static std::vector<FoundLevel> g_found;
static bool g_read = false;


void SetLevelsFolder( const char* config, bool autotest )
{
	g_folder = std::string( config ) + "\\Levels";
#ifdef PTLE_MP_EMBEDTESTS
	char folder[MAX_PATH];
	const DWORD n = autotest ? GetEnvironmentVariableA( "PTLE_MP_LEVELSDIR", folder, sizeof(folder) ) : 0;
	if ( n && n < sizeof(folder) ) g_folder = folder;
#endif
}

static FoundLevel ReadFound( const char* file )
{
	FoundLevel found;
	found.path  = g_folder + "\\" + file;
	found.name  = file;

	CustomLevel level;
	char error[256], detail[128];
	found.valid = ReadLevelFile( found.path.c_str(), level, error, sizeof(error) );
	if ( !found.valid ) {
		found.detail = error;
		return found;
	}
	found.name = level.name;
	sprintf_s( detail, "%u pieces, %u checkpoints.", (unsigned) level.pieces.size(), (unsigned) level.checkpoints.size() );
	found.detail = detail;
	return found;
}

static void FindLevels()
{
	g_found.clear();
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( (g_folder + "\\*.level").c_str(), &entry );
	if ( search == INVALID_HANDLE_VALUE ) return;
	do {
		if ( !(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ) g_found.push_back( ReadFound( entry.cFileName ) );
	} while ( g_found.size() < MAX_LEVELS && FindNextFileA( search, &entry ) );
	FindClose( search );
	std::sort( g_found.begin(), g_found.end(), []( const FoundLevel& a, const FoundLevel& b ) { return _stricmp( a.name.c_str(), b.name.c_str() ) < 0; } );
}

void LevelsPage()
{
	if ( !g_read ) FindLevels();
	g_read = true;

	const CustomLevel* playing = PlayingLevel();
	if ( playing ) {
		g_menu.Section( "Now" );
		g_menu.Info( "Playing", playing->name, Menu::GREEN );
		if ( g_menu.Action( "Start again", "Back to the start, with no flags grabbed." ) ) {
			RestartCustomLevel();
			g_menu.Close();
		}
		if ( g_menu.Action( "Leave", "Back to the level you came from. Custom levels have no doors." ) ) {
			LeaveCustomLevel();
			g_menu.Close();
		}
	}

	g_menu.Section( "Levels" );
	for ( const FoundLevel& level : g_found ) {
		if ( !level.valid ) {
			g_menu.Info( level.name.c_str(), "Can't be read", Menu::DIM );
			g_menu.Notice( level.name.c_str(), level.detail.c_str() );
			continue;
		}
		char hint[256];
		sprintf_s( hint, "%s Grab a flag and falling takes you back to it. To race, everyone starts the same level.", level.detail.c_str() );
		if ( !g_menu.Button( level.name.c_str(), "Start", hint ) ) continue;
		if ( StartCustomLevel( level.path.c_str() ) ) g_menu.Close();
		else Toast( "That level can't be started now" );
	}
	if ( g_found.empty() ) g_menu.Info( "None found", "config\\Multiplayer\\Levels", Menu::DIM );
}

void LevelsPageClosed()
{
	g_read = false;
}
