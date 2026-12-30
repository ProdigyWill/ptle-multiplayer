#include "Settings.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Outfits.h"
#include "Characters.h"
#include "levels/LevelLibrary.h"
#include "levels/LevelMusic.h"
#include "Input.h"
#include "MenuPad.h"
#include "Emotes.h"
#include "Render.h"
#include "tests.h"

#include <Windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


// --------------------------------------------------------------------------------
// Reading the settings file.
// --------------------------------------------------------------------------------
static char g_iniPath[MAX_PATH] = { 0, };

static const char DEFAULT_INI[] =
	"; Multiplayer mod settings.\r\n"
	"[Network]\r\n"
	"; Relay server (host:port). Empty : no network.\r\n"
	"Server=\r\n"
	"; Players in the same room see each other.\r\n"
	"Room=default\r\n"
	"Name=Harry\r\n"
	"; 1 : the server sends your own moves back to you (Evil Harry replays you\r\n"
	"; through the internet, to test alone).\r\n"
	"Echo=0\r\n"
	"; How far behind the other players are shown : Auto (each one as their connection\r\n"
	"; needs), or 133, 250, 500, 1000, 1500 or 3000 (ms).\r\n"
	"; Shorter : closer to where they really are, but they stutter when the connection does.\r\n"
	"Delay=Auto\r\n";

static void GetEnvOverride( const char* var, char* value, int size )
{
	char buf[128];
	DWORD n = GetEnvironmentVariableA( var, buf, sizeof(buf) );
	if ( n > 0 && n < sizeof(buf) ) strncpy_s( value, size, buf, _TRUNCATE );
}

// Where the settings are : config\Multiplayer\Multiplayer.ini in the game folder (this
// plugin is in its mods folder), like the other mods' settings, written with the
// defaults the first time. It used to be mods\Multiplayer.ini : that one is still read
// if it's the only one there. Another copy of the game, or an autotest, has its own.
static void FindSettingsFile( char (&ini)[MAX_PATH] )
{
	char old[MAX_PATH] = { 0, }, dir[MAX_PATH] = { 0, };
	HMODULE self = 0;
	GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) &FindSettingsFile, &self );
	GetModuleFileNameA( self, dir, MAX_PATH );
	char* slash = strrchr( dir, '\\' );
	if ( slash ) *slash = 0;                                    // ...\Game\mods
	sprintf_s( old, "%s\\Multiplayer.ini", dir );
	slash = strrchr( dir, '\\' );
	if ( slash ) *slash = 0;                                    // ...\Game
	strcat_s( dir, "\\config" );
	CreateDirectoryA( dir, 0 );
	strcat_s( dir, "\\Multiplayer" );
	CreateDirectoryA( dir, 0 );
	sprintf_s( ini, "%s\\Multiplayer.ini", dir );

	// Settings in the old place (packages before config\Multiplayer) move here.
	bool haveIni = GetFileAttributesA( ini ) != INVALID_FILE_ATTRIBUTES;
	bool haveOld = GetFileAttributesA( old ) != INVALID_FILE_ATTRIBUTES;
	if ( !haveIni && haveOld ) {
		if ( CopyFileA( old, ini, TRUE ) ) {
			DeleteFileA( old );
			mp_log( "[NET] Settings moved from %s to config\\Multiplayer.\n", old );
		}
		else {
			strcpy_s( ini, old );
			mp_log( "[NET] Settings : %s (the old place; they now belong in config\\Multiplayer).\n", ini );
		}
	}
	else if ( !haveIni ) {
		FILE* f = 0;
		if ( fopen_s( &f, ini, "wb" ) == 0 && f ) {
			fwrite( DEFAULT_INI, 1, sizeof(DEFAULT_INI) - 1, f );
			fclose( f );
			mp_log( "[NET] Wrote default settings to %s.\n", ini );
		}
	}
	// Another copy of the game on this computer (PTLE_MP_INSTANCE, outside the
	// autotests) : its own settings, Multiplayer-<instance>.ini, so its name, outfit
	// and colours aren't the first copy's. Made from Multiplayer.ini the first time,
	// with the instance after the name.
	char instance[32] = { 0, }, autotestEnv[8] = { 0, };
	DWORD instanceLength = GetEnvironmentVariableA( "PTLE_MP_INSTANCE", instance, sizeof(instance) );
	bool autotestRun = GetEnvironmentVariableA( "PTLE_MP_AUTOTEST", autotestEnv, sizeof(autotestEnv) ) && autotestEnv[0] == '1';
	bool ownCopy = instanceLength > 0 && instanceLength < sizeof(instance) && !autotestRun;
	FindCharacters( dir, autotestRun, ownCopy ? instance : 0 );
	SetLevelsFolder( dir, autotestRun, ownCopy ? instance : 0 );
	SetMusicChoicesFile( dir, autotestRun );
	if ( ownCopy ) {
		char own[MAX_PATH];
		sprintf_s( own, "%s\\Multiplayer-%s.ini", dir, instance );
		if ( GetFileAttributesA( own ) == INVALID_FILE_ATTRIBUTES && CopyFileA( ini, own, TRUE ) ) {
			char name[64] = { 0, }, renamed[96];
			GetPrivateProfileStringA( "Network", "Name", "Harry", name, sizeof(name), own );
			sprintf_s( renamed, "%s %s", name, instance );
			WritePrivateProfileStringA( "Network", "Name", renamed, own );
			mp_log( "[NET] Instance \"%s\" : its own settings, made from %s.\n", instance, ini );
		}
		if ( GetFileAttributesA( own ) != INVALID_FILE_ATTRIBUTES ) strcpy_s( ini, own );
		mp_log( "[NET] Settings : %s.\n", ini );
	}
	// The autotests : the default settings, written afresh each run to autotest.ini in
	// the data folder, so the player's own choices (name tags off...) don't change them.
	// Each game of a duo has its own (autotest-<instance>.ini) : they start together.
	char autotestIni[MAX_PATH];
	if ( autotestRun && GetDataDir( autotestIni ) ) {
		if ( instanceLength > 0 && instanceLength < sizeof(instance) ) {
			strcat_s( autotestIni, "\\autotest-" );
			strcat_s( autotestIni, instance );
			strcat_s( autotestIni, ".ini" );
		}
		else strcat_s( autotestIni, "\\autotest.ini" );
		FILE* f = 0;
		if ( fopen_s( &f, autotestIni, "wb" ) == 0 && f ) {
			fwrite( DEFAULT_INI, 1, sizeof(DEFAULT_INI) - 1, f );
			fclose( f );
			strcpy_s( ini, autotestIni );
		}
		mp_log( "[NET] Settings : %s (the autotests' own).\n", ini );
	}
}

// EmoteWheelButton since its default moved off L1 (the role swap's) : an older EmoteButton
// still counts, but for L1 itself (the old default, nearly always). It stays there if the
// new one is taken.
int ReadWheelButton( const char* ini, int listButton, int swapButton )
{
	static const int L1 = 4, SELECT = 8;
	const int button = GetPrivateProfileIntA( "Keys", "EmoteWheelButton", -1, ini );
	if ( button >= 0 ) return button;

	const int old = GetPrivateProfileIntA( "Keys", "EmoteButton", L1, ini );
	return old == L1 && listButton != SELECT && swapButton != SELECT ? SELECT : old;
}

// The menu's settings : the game mode, the keys, the emote wheels, the outfit and Retro
// Harry's colors, and the display. (Some tests set them with environment variables.)
static void ReadSettings( const char* ini )
{
	{
		char name[32] = { 0, };
		GetPrivateProfileStringA( "Gamemodes", "Mode", "Off", name, sizeof(name), ini );
		for ( int i = 0; i < NUM_MODES; i++ ) if ( _stricmp( name, MODE_NAMES[i] ) == 0 ) g_gameMode = i;
		g_swapButton = GetPrivateProfileIntA( "Keys", "RoleSwapButton", 4, ini );
		g_swapKey = GetPrivateProfileIntA( "Keys", "RoleSwapKey", 0x2A, ini );
		g_listButton = GetPrivateProfileIntA( "Keys", "PlayerListButton", -1, ini );
		g_menuButton = GetPrivateProfileIntA( "Keys", "MenuButton", -1, ini );
		g_emoteButton = ReadWheelButton( ini, g_listButton, g_swapButton );
		g_emoteNeedsR1 = GetPrivateProfileIntA( "Keys", "EmoteNeedsR1", 0, ini ) != 0;
		g_emoteKey = GetPrivateProfileIntA( "Keys", "EmoteKey", 0x14, ini );
		g_listKey = GetPrivateProfileIntA( "Keys", "PlayerListKey", -1, ini );
		LoadEmoteWheels( ini );
		GetPrivateProfileStringA( "Appearance", "Outfit", "Default", name, sizeof(name), ini );
		g_myOutfit = OUTFIT_DEFAULT;
		for ( int i = 0; i < NUM_OUTFITS; i++ ) if ( _stricmp( name, OUTFITS[i].name ) == 0 ) g_myOutfit = i;
	}
	char colors[64] = { 0, };
	GetEnvOverride( "PTLE_MP_FAKEVERSION", g_myVersion, sizeof(g_myVersion) );
	GetEnvOverride( "PTLE_MP_COLORS", colors, sizeof(colors) );   // Tests : "RRGGBB,RRGGBB,RRGGBB,RRGGBB" (hair, head, shirt, pants).
	for ( int i = 0; i < RETRO_PARTS; i++ ) {
		char key[32], value[16];
		sprintf_s( key, "Retro%s", RETRO_PART_NAMES[i] );
		GetPrivateProfileStringA( "Appearance", key, "", value, sizeof(value), ini );
		if ( strlen( colors ) >= (size_t) (i * 7 + 6) ) strncpy_s( value, colors + i * 7, 6 );
		unsigned rgb = 0;
		if ( strlen( value ) == 6 && sscanf_s( value, "%x", &rgb ) == 1 ) {
			g_myColors[i][0] = (uint8_t) (rgb >> 16); g_myColors[i][1] = (uint8_t) (rgb >> 8); g_myColors[i][2] = (uint8_t) rgb;
		}
		else memcpy( g_myColors[i], RETRO_DEFAULT[i], 3 );
	}
	char outfit[8] = { 0, };
	GetEnvOverride( "PTLE_MP_OUTFIT", outfit, sizeof(outfit) );   // Tests.
	if ( outfit[0] ) g_myOutfit = atoi( outfit );   // (-1 : Default.)
	if ( g_myOutfit < 0 || g_myOutfit >= NUM_OUTFITS ) g_myOutfit = OUTFIT_DEFAULT;
	g_showTags = GetPrivateProfileIntA( "Display", "NameTags", 1, ini ) != 0;
	g_tagFadeFrom = GetPrivateProfileIntA( "Display", "TagFadeFrom", 100, ini );
	g_tagFadeTo = GetPrivateProfileIntA( "Display", "TagFadeTo", 200, ini );
	g_tagFadeFrom = max( 0, min( g_tagFadeFrom, TAG_FADE_MAX - TAG_FADE_STEP ) );
	g_tagFadeTo = max( g_tagFadeFrom + TAG_FADE_STEP, min( g_tagFadeTo, TAG_FADE_MAX ) );
	g_showList = GetPrivateProfileIntA( "Display", "PlayerList", 0, ini ) != 0;
}

// The relay, the room, our name, the echo and the playback delay. The autotests choose
// their own, with environment variables.
static void ReadNetSettings( NetConfig* c, const char* ini )
{
	GetPrivateProfileStringA( "Network", "Server", "", c->server, sizeof(c->server), ini );
	GetPrivateProfileStringA( "Network", "Room", "default", c->room, sizeof(c->room), ini );
	GetPrivateProfileStringA( "Network", "Name", "Harry", c->name, sizeof(c->name), ini );
	char echo[8] = "0";
	GetPrivateProfileStringA( "Network", "Echo", "0", echo, sizeof(echo), ini );

	// The autotests choose their server themselves (none : loopback), whatever the ini says.
	char autotest[8] = { 0, };
	if ( GetEnvironmentVariableA( "PTLE_MP_AUTOTEST", autotest, sizeof(autotest) ) && autotest[0] == '1' ) {
		c->server[0] = 0;
		strcpy_s( echo, "0" );
	}
	GetEnvOverride( "PTLE_MP_SERVER", c->server, sizeof(c->server) );
	GetEnvOverride( "PTLE_MP_ROOM", c->room, sizeof(c->room) );
	GetEnvOverride( "PTLE_MP_NAME", c->name, sizeof(c->name) );
	GetEnvOverride( "PTLE_MP_ECHO", echo, sizeof(echo) );
	char delay[16] = { 0, };
	GetPrivateProfileStringA( "Network", "Delay", "", delay, sizeof(delay), ini );
	GetEnvOverride( "PTLE_MP_DELAY", delay, sizeof(delay) );
	c->delayMs = _stricmp( delay, "Auto" ) == 0 ? 0 : atoi( delay );   // Not there : Auto too.
	c->echo = echo[0] == '1';
}

void ReadSettingsFile( NetConfig* c )
{
	char ini[MAX_PATH] = { 0, };
	FindSettingsFile( ini );
	strcpy_s( g_iniPath, ini );
	ReadSettings( ini );
	char character[64];
	GetPrivateProfileStringA( "Appearance", "Character", "Off", character, sizeof(character), ini );
	ChooseCharacter( character );
	ReadNetSettings( c, ini );
}



// --------------------------------------------------------------------------------
// Saving.
// --------------------------------------------------------------------------------
// The menu's settings, kept in the ini (not the autotests' : they leave it alone).
void SaveConnection( const char* server, const char* room, const char* name )
{
	if ( g_autotest || !g_iniPath[0] ) return;   // (The tests leave the player's settings alone.)

	WritePrivateProfileStringA( "Network", "Server", server, g_iniPath );
	WritePrivateProfileStringA( "Network", "Room", room, g_iniPath );
	WritePrivateProfileStringA( "Network", "Name", name, g_iniPath );
}

void SaveSettings()
{
	if ( g_autotest || !g_iniPath[0] ) return;   // (The tests leave the player's settings alone.)

	WritePrivateProfileStringA( "Appearance", "Character", CharacterName(), g_iniPath );
	WritePrivateProfileStringA( "Appearance", "Outfit", g_myOutfit < 0 ? "Default" : OUTFITS[g_myOutfit].name, g_iniPath );
	WritePrivateProfileStringA( "Gamemodes", "Mode", MODE_NAMES[g_gameMode], g_iniPath );
	{
		char n[16];
		sprintf_s( n, "%d", g_swapButton ); WritePrivateProfileStringA( "Keys", "RoleSwapButton", n, g_iniPath );
		sprintf_s( n, "%d", g_swapKey );    WritePrivateProfileStringA( "Keys", "RoleSwapKey", n, g_iniPath );
		sprintf_s( n, "%d", g_emoteButton ); WritePrivateProfileStringA( "Keys", "EmoteWheelButton", n, g_iniPath );
		WritePrivateProfileStringA( "Keys", "EmoteButton", 0, g_iniPath );   // (The old key, gone.)
		WritePrivateProfileStringA( "Keys", "EmoteNeedsR1", g_emoteNeedsR1 ? "1" : "0", g_iniPath );
		sprintf_s( n, "%d", g_emoteKey );   WritePrivateProfileStringA( "Keys", "EmoteKey", n, g_iniPath );
		sprintf_s( n, "%d", g_menuButton ); WritePrivateProfileStringA( "Keys", "MenuButton", n, g_iniPath );
		sprintf_s( n, "%d", g_listButton ); WritePrivateProfileStringA( "Keys", "PlayerListButton", n, g_iniPath );
		sprintf_s( n, "%d", g_listKey );    WritePrivateProfileStringA( "Keys", "PlayerListKey", n, g_iniPath );
	}
	SaveEmoteWheels( g_iniPath );
	for ( int i = 0; i < RETRO_PARTS; i++ ) {
		char key[32], value[16];
		sprintf_s( key, "Retro%s", RETRO_PART_NAMES[i] );
		sprintf_s( value, "%02X%02X%02X", g_myColors[i][0], g_myColors[i][1], g_myColors[i][2] );
		WritePrivateProfileStringA( "Appearance", key, value, g_iniPath );
	}
	// Gone from older versions : no longer read.
	WritePrivateProfileStringA( "Appearance", "RetroSkin", 0, g_iniPath );
	WritePrivateProfileStringA( "Appearance", "RetroTrousers", 0, g_iniPath );
	WritePrivateProfileStringA( "Display", "TagFade", 0, g_iniPath );
	char delay[16];
	if ( g_delayIndex == DELAY_AUTO ) strcpy_s( delay, "Auto" );
	else sprintf_s( delay, "%d", DELAY_CHOICES[g_delayIndex] );
	WritePrivateProfileStringA( "Display", "NameTags", g_showTags ? "1" : "0", g_iniPath );
	char fade[16];
	sprintf_s( fade, "%d", g_tagFadeFrom );
	WritePrivateProfileStringA( "Display", "TagFadeFrom", fade, g_iniPath );
	sprintf_s( fade, "%d", g_tagFadeTo );
	WritePrivateProfileStringA( "Display", "TagFadeTo", fade, g_iniPath );
	WritePrivateProfileStringA( "Display", "PlayerList", g_showList ? "1" : "0", g_iniPath );
	WritePrivateProfileStringA( "Network", "Delay", delay, g_iniPath );
}
