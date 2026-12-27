#include "LevelMusic.h"

#include "LevelSignals.h"
#include "Multiplayer.h"
#include "version.h"

#include "ptle/EIHarry.h"

#include <Windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const uint32_t* const PLAYING = (const uint32_t*) 0x910850;     // The game's : what plays, first.

static SRWLOCK g_lock = SRWLOCK_INIT;      // For everything here.
static MusicTool g_tool = MUSIC_TOOL_OFF;
static std::vector<MusicArea> g_areas;     // The level's moods in their order, and last what plays anywhere else.
static uint32_t    g_level = 0;            // Which level's they are (its hash).
static std::string g_levelName;
static int         g_here = -1;
static Vector3f    g_harry;
static std::string g_file;


// --------------------------------------------------------------------------------
// The tracks.
// --------------------------------------------------------------------------------

static const MusicTrack TRACKS[] = {
	{ 0x486AD460, "Pitfall Harry Theme",      "Gates of El Dorado" },
	{ 0x06F6407F, "jungle explore",           "Altar of Huitaca" },
	{ 0xB968A56C, "jungle go",                "Crash Site, Native Jungle" },
	{ 0x940B925A, "jungle combat",            "Battered Bridge, St. Claire's camp" },
	{ 0x7DDE4BA1, "Jungle 2 Explore",         "Mouth of Inti, Great Tree" },
	{ 0x37B1AE46, "jungle 2 go",              "Battered Bridge, Fire-bombed Towers" },
	{ 0x0D2BE290, "Jungle 2 Combat",          "Renegade Headquarters" },
	{ 0x6AA55FE2, "jungle 3 explore",         "Chameleon Temple, St. Claire's camp" },
	{ 0x8F0DC923, "jungle 3 go",              "Altar of Huitaca" },
	{ 0x12DAF19A, "jungle 4 go",              "Renegade Headquarters, Turtle Monument" },
	{ 0x7741D3AD, "native jungle explore",    "Flooded Courtyard" },
	{ 0xF6DF1212, "native jungle go",         "Jungle Trail, Jungle Canyon" },
	{ 0x921DC91E, "native jungle combat",     "Native Jungle, Ruins of El Dorado" },
	{ 0xE9B6DA62, "native village",           "Native Village" },
	{ 0x0739EF59, "spooky cave",              "Mouth of Inti, Jungle Trail, Turtle Monument" },
	{ 0x591969DE, "spooky cave v2",           "" },
	{ 0xE42324E0, "spooky cave combat",       "Twin Outposts" },
	{ 0x9FF4EDAE, "interior ruins ambient",   "" },
	{ 0xB8E7AF07, "underwater tunnel",        "" },
	{ 0xAB4855BC, "snow explore",             "Mountain Sled Run, Penguin Den" },
	{ 0x08C15385, "snow go",                  "" },
	{ 0x4D961730, "snow combat",              "" },
	{ 0x4968BC71, "high suspense orch",       "Mountain Sled Run" },
	{ 0xBCF3C6CE, "st clairs camp sneek",     "St. Claire's camp at night" },
	{ 0xC4AA4EB1, "St Clair Boss",            "Mouth of Inti" },
	{ 0xB05ADA8F, "Penguin Boss",             "the spirit fights" },
	{ 0x9B79A487, "pusca boss",               "" },
	{ 0x7C0C83EF, "olympics high paced",      "the native games" },
	{ 0x71B47683, "b05 native admit mx",      "" },
	{ 0x20E7D367, "b05 native prevent mx",    "" },
	{ 0x6330BDDB, "scene 3 mx",               "a cutscene" },
	{ 0x9DFCF117, "scene 05 mx",              "a cutscene" },
	{ 0x8F495EF9, "scene 06 mx",              "a cutscene" },
	{ 0xAB74BBFE, "scene 8_16 mx",            "a cutscene" },
	{ 0xEA4A671F, "scene 19 mx",              "a cutscene" },
	{ 0x7AEB9ACE, "scene 22 mx",              "a cutscene" },
	{ 0x5F80C512, "scene 24 mx",              "a cutscene" },
	{ 0x15567AAA, "scene 28 mx",              "a cutscene" },
	{ 0x478BB37E, "scene 32 mx",              "a cutscene" },
	{ 0xFF37D41B, "scene 33 mx",              "a cutscene" },
	{ 0xD585935E, "scene 036 mx",             "a cutscene" },
	{ 0x2836531A, "scene 38 mx",              "a cutscene" },
	{ 0xE71EC080, "scene 41 mx",              "a cutscene" },
	{ 0xF5AB6F6E, "scene 42 mx",              "a cutscene" },
	{ 0xE32A8758, "scene 045",                "a cutscene" },
	{ 0xDDFEA297, "scene_45_mix2",            "a cutscene" },
	{ 0xC2759F5C, "scene 47 mx",              "a cutscene" },
	{ 0x9A168F0A, "scene 48 mx",              "a cutscene" },
	{ 0x22AAE86F, "scene 49 mx",              "a cutscene" },
	{ 0xEDA01902, "scene 54 mx",              "a cutscene" },
	{ 0x47A9D189, "scene 56 mx",              "a cutscene" },
	{ 0x3565AFCA, "scene 58 mx v2",           "a cutscene" },
	{ 0xC29AD4BB, "scene 59_02 mx",           "a cutscene" },
	{ 0x9DDE93E0, "scene 61 mx",              "a cutscene" },
	{ 0x8F6B3C0E, "scene 62 mx",              "a cutscene" },
	{ 0x0009AB59, "scene 66 mx",              "a cutscene" },
	{ 0x6E0DE1A0, "scene 69",                 "a cutscene" },
	{ 0x542E5354, "scene 69-1",               "a cutscene" },
	{ 0x5343974D, "scene 69-5",               "a cutscene" },
	{ 0xA0BEBA50, "scene 71 mx",              "a cutscene" },
	{ 0x97C339FF, "scene 73",                 "a cutscene" },
	{ 0xF3DD1DE8, "scene 74_01 mx",           "a cutscene" },
	{ 0x2374F2E8, "scene 075_51 mx",          "a cutscene" },
	{ 0xC0E481E9, "scene 75.5 mx",            "a cutscene" },
	{ 0xE7A9CD70, "scene 76",                 "a cutscene" },
	{ 0x2EC2538A, "scene 76 b",               "a cutscene" },
	{ 0x4C11D598, "scene a02",                "a cutscene" },
	{ 0x0533A286, "scene a02 part a",         "a cutscene" },
};

int NumMusicTracks()
{
	return _countof( TRACKS );
}

const MusicTrack& GetMusicTrack( int index )
{
	return TRACKS[index];
}

int FindMusicTrack( uint32_t crc )
{
	for ( int i = 0; i < NumMusicTracks(); i++ )
		if ( TRACKS[i].crc == crc ) return i;
	return -1;
}


// --------------------------------------------------------------------------------
// What was chosen, in a file one can read : a section for each level, a line for each place.
// --------------------------------------------------------------------------------

void SetMusicChoicesFile( const char* config, bool autotest )
{
	char data[MAX_PATH];
	g_file = std::string( config ) + "\\Music choices.ini";
	if ( !autotest || !GetDataDir( data ) ) return;
	char name[48];
	sprintf_s( name, "\\music-autotest-%lu.ini", GetCurrentProcessId() );
	g_file = std::string( data ) + name;
	DeleteFileA( g_file.c_str() );
}

// (With the lock.)
static void ReadChoice( MusicArea& area )
{
	char text[96];
	GetPrivateProfileStringA( g_levelName.c_str(), area.name.c_str(), "", text, sizeof(text), g_file.c_str() );
	const uint32_t crc = strtoul( text, 0, 16 );
	area.chosen = FindMusicTrack( crc ) >= 0 ? crc : 0;
}

// (With the lock.)
static void WriteChoice( const MusicArea& area )
{
	char text[96];
	const int track = FindMusicTrack( area.chosen );
	if ( track >= 0 ) sprintf_s( text, "%.8X %s", area.chosen, TRACKS[track].name );
	if ( !WritePrivateProfileStringA( g_levelName.c_str(), area.name.c_str(), track >= 0 ? text : 0, g_file.c_str() ) )
		mp_log( "[LV] Couldn't write %s.\n", g_file.c_str() );
	mp_log( "[LV] Music of \"%s\" : %s.\n", area.name.c_str(), track >= 0 ? text : "the level's own" );
}


// --------------------------------------------------------------------------------
// The tool.
// --------------------------------------------------------------------------------

bool MusicToolOffered()
{
	if ( !strchr( MP_VERSION, '-' ) ) return false;
	AcquireSRWLockShared( &g_lock );
	const bool any = !g_areas.empty();
	ReleaseSRWLockShared( &g_lock );
	return any;
}

MusicTool GetMusicTool()
{
	return g_tool;
}

void SetMusicTool( MusicTool tool )
{
	AcquireSRWLockExclusive( &g_lock );
	g_tool = tool;
	ReleaseSRWLockExclusive( &g_lock );
}

bool GetMusicView( MusicView& view )
{
	AcquireSRWLockShared( &g_lock );
	const bool any = g_tool != MUSIC_TOOL_OFF && !g_areas.empty() && g_here >= 0;
	if ( any ) {
		view.areas   = g_areas;
		view.here    = g_here;
		view.harry   = g_harry;
		view.playing = *PLAYING;
	}
	ReleaseSRWLockShared( &g_lock );
	return any;
}

// 0 : the level's own.
static void Choose( uint32_t crc )
{
	AcquireSRWLockExclusive( &g_lock );
	if ( g_here >= 0 && g_here < (int) g_areas.size() ) {
		MusicArea& area = g_areas[g_here];
		area.chosen = crc == area.own ? 0 : crc;
		WriteChoice( area );
	}
	ReleaseSRWLockExclusive( &g_lock );
}

void ChooseMusic( int track )
{
	if ( track >= 0 && track < NumMusicTracks() ) Choose( TRACKS[track].crc );
}

void StepMusic( int step )
{
	MusicView view;
	if ( !GetMusicView( view ) ) return;
	const int count = NumMusicTracks(), now = FindMusicTrack( view.areas[view.here].Plays() );
	ChooseMusic( now < 0 ? 0 : (now + step + count) % count );
}

void ForgetMusicChoice()
{
	Choose( 0 );
}

void MusicToolKey( int vk )
{
	if ( g_tool != MUSIC_TOOL_SHOWN || !MusicToolOffered() ) return;
	if ( vk == VK_OEM_4 ) StepMusic( -1 );
	if ( vk == VK_OEM_6 ) StepMusic( 1 );
	if ( vk == VK_BACK )  ForgetMusicChoice();
}

// (With the lock.)
static void FindAreas( const CustomLevel& level )
{
	g_level     = level.hash;
	g_levelName = level.name;
	g_areas.clear();
	if ( level.moods.empty() && !level.music ) return;
	for ( size_t i = 0; i <= level.moods.size(); i++ ) {
		MusicArea area;
		area.anywhere = i == level.moods.size();
		area.there    = true;
		area.box      = area.anywhere ? LevelBox() : level.moods[i].box;
		area.name     = area.anywhere ? level.musicCalled : level.moods[i].called;
		area.own      = area.anywhere || !level.moods[i].music ? level.music : level.moods[i].music;
		if ( area.name.empty() ) area.name = area.anywhere ? "Anywhere else" : "Place " + std::to_string( i + 1 );
		ReadChoice( area );
		g_areas.push_back( area );
	}
}

uint32_t MusicHere( const CustomLevel& level, EIHarry* harry, int mood )
{
	const uint32_t own = mood >= 0 && level.moods[mood].music ? level.moods[mood].music : level.music;

	AcquireSRWLockExclusive( &g_lock );
	if ( g_level != level.hash ) FindAreas( level );
	g_here  = mood >= 0 ? mood : (int) g_areas.size() - 1;
	g_harry = harry->m_position;
	uint32_t music = own;
	if ( g_tool != MUSIC_TOOL_OFF && !g_areas.empty() ) {
		for ( size_t i = 0; i < level.moods.size(); i++ ) g_areas[i].there = level.moods[i].waits < 0 || SignalIsOn( level.moods[i].waits );
		music = g_areas[g_here].Plays();
	}
	ReleaseSRWLockExclusive( &g_lock );
	return music;
}

void ForgetMusicAreas()
{
	AcquireSRWLockExclusive( &g_lock );
	g_areas.clear();
	g_level = 0;
	g_here  = -1;
	ReleaseSRWLockExclusive( &g_lock );
}
