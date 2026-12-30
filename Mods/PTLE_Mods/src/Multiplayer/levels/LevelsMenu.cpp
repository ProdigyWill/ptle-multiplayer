#include "LevelsMenu.h"

#include "CustomLevels.h"
#include "LevelLibrary.h"
#include "LevelMusic.h"
#include "LevelRace.h"
#include "LevelRoom.h"
#include "LevelShare.h"
#include "Multiplayer.h"
#include "MenuPages.h"
#include "menu.h"
#include "overlay.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>


static const int PRESS_AGAIN_MS = 4000;

static std::vector<FoundLevel> g_found;   // Ours.
static bool g_shown = false;              // The page was, in the menu's last frame.
static int g_cursor = 0, g_scroll = 0;    // The list's.
static DWORD g_raceAskedAt = 0;           // Race pressed once while one is on (GetTickCount).
static bool g_wasGetting = false;         // The page showed a level on its way, the last time it was drawn.

// A line of the list : a level we have, one others are in, or both.
struct ListedLevel
{
	std::string label, tag, hint;
	std::string name;        // To sort by.
	std::string path;        // Empty : we don't have it.
	uint32_t    hash;        // 0 : its file can't be read.
	int         players;     // Others in it.
	const char* version;     // Which one it is, next to another of the same name.
};


// --------------------------------------------------------------------------------
// The list.
// --------------------------------------------------------------------------------

static std::string Label( const char* name, const char* author )
{
	return author[0] ? std::string( name ) + "  " OVERLAY_DOT "  " + author : name;
}

// Who else is in it : "Blupee", "Blupee and Kit", "3 players".
static std::string WhoIsIn( const int* ids, int count )
{
	char text[96] = "";
	if ( count == 1 ) sprintf_s( text, "%s", PlayerName( ids[0] ) );
	if ( count == 2 ) sprintf_s( text, "%s and %s", PlayerName( ids[0] ), PlayerName( ids[1] ) );
	if ( count > 2 )  sprintf_s( text, "%d players", count );
	return text;
}

static ListedLevel OneOfOurs( const FoundLevel& found )
{
	ListedLevel level;
	level.name  = found.name;
	level.label = Label( found.name.c_str(), found.author.c_str() );
	level.path  = found.path;
	level.hash  = found.error.empty() ? found.hash : 0;
	level.players = 0;
	level.version = found.downloaded ? "downloaded" : "";
	if ( !found.error.empty() ) {
		level.tag  = "Can't be read";
		level.hint = "This file can't be read : " + found.error + ".";
		return level;
	}

	int ids[MAX_PEERS];
	level.players = PlayersInLevel( found.hash, ids );
	char contents[96];
	sprintf_s( contents, "%d piece%s", found.pieces, found.pieces == 1 ? "" : "s" );
	level.hint = contents;
	sprintf_s( contents, ", %d checkpoint%s", found.checkpoints, found.checkpoints == 1 ? "" : "s" );
	if ( found.checkpoints ) level.hint += contents;      // (Some levels keep theirs to themselves.)
	level.hint += ". ";
	LevelState mine;
	if ( MyLevelState( mine ) && mine.hash == found.hash ) {
		level.tag  = level.players ? "You and " + WhoIsIn( ids, level.players ) : "You're here";
		level.hint += "You're in it. Choosing it takes you back to its start.";
	}
	else if ( level.players ) {
		level.tag  = WhoIsIn( ids, level.players );
		level.hint += "Choosing it joins them.";
	}
	else level.hint += "Choosing it takes you there, and invites the room.";
	return level;
}

static void AddOneOfTheirs( const LevelState& state, std::vector<ListedLevel>& list )
{
	bool sameName = false;
	for ( const ListedLevel& other : list ) {
		if ( other.hash == state.hash ) return;   // We have it, or it's listed already.
		sameName |= other.name == state.name;
	}
	int ids[MAX_PEERS];
	ListedLevel level;
	level.name    = state.name;
	level.label   = Label( state.name, state.author );
	level.hash    = state.hash;
	level.players = PlayersInLevel( state.hash, ids );
	level.tag     = WhoIsIn( ids, level.players );
	level.version = "another version";
	level.hint    = sameName ? "Another version than yours. Choosing it gets theirs too (yours stays as it is), then joins them."
	                         : "You don't have this one yet. Choosing it gets it from them, then joins them.";
	list.push_back( level );
}

// Levels with the same name can be told apart.
static void AddVersions( std::vector<ListedLevel>& list )
{
	for ( ListedLevel& level : list ) {
		bool sameName = false;
		for ( const ListedLevel& other : list ) sameName |= &other != &level && other.name == level.name;
		if ( sameName && level.version[0] ) level.label = Label( level.name.c_str(), level.version );
	}
}

static void ListLevels( std::vector<ListedLevel>& list )
{
	for ( const FoundLevel& found : g_found ) list.push_back( OneOfOurs( found ) );
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		LevelState theirs;
		if ( PlayerLevelState( i, theirs ) ) AddOneOfTheirs( theirs, list );
	}
	AddVersions( list );
	std::stable_sort( list.begin(), list.end(), []( const ListedLevel& a, const ListedLevel& b ) { return _stricmp( a.name.c_str(), b.name.c_str() ) < 0; } );
}

static void Join( uint32_t hash )
{
	JoinLevel( hash );
	LevelDownload download;
	GetLevelDownload( download );
	if ( !download.on ) g_menu.Close();   // On our way. (Else it stays open, to show how far it is.)
}

static void Choose( const ListedLevel& level )
{
	if ( !level.hash ) return;
	ForgetDownloadError();
	CancelLevelDownload();
	LevelState mine;
	if ( MyLevelState( mine ) && mine.hash == level.hash ) {
		AskForLevel( LEVEL_RESTART );
		g_menu.Close();
	}
	else if ( level.players ) Join( level.hash );
	else {
		AskForLevel( LEVEL_START, level.path.c_str() );
		g_menu.Close();
	}
}

static void LevelList( int visible )
{
	std::vector<ListedLevel> list;
	ListLevels( list );

	g_menu.Section( "Levels" );
	if ( list.empty() ) {
		g_menu.Info( "None found", "config\\Multiplayer\\Levels", Menu::DIM );
		return;
	}
	std::vector<const char*> labels, tags;
	for ( const ListedLevel& level : list ) {
		labels.push_back( level.label.c_str() );
		tags.push_back( level.tag.c_str() );
	}
	if ( g_cursor >= (int) list.size() ) g_cursor = (int) list.size() - 1;
	if ( visible > (int) list.size() ) visible = (int) list.size();
	if ( g_menu.List( &labels[0], &tags[0], (int) list.size(), &g_cursor, &g_scroll, visible, list[g_cursor].hint.c_str() ) ) Choose( list[g_cursor] );
}


// --------------------------------------------------------------------------------
// Over it : what's going on. Each returns the room it took, in rows.
// --------------------------------------------------------------------------------

static const float SECTION_ROWS = 1.4F;   // A section's title and the room round its card.

static float Download()
{
	LevelDownload download;
	GetLevelDownload( download );
	if ( g_wasGetting && !download.on && !download.error[0] ) g_menu.Close();   // It's here : we're on our way.
	g_wasGetting = download.on;
	if ( download.on ) {
		g_menu.Section( "Getting a level" );
		g_menu.Progress( download.name, download.percent );
		if ( g_menu.Action( "Cancel", "You go there by itself once it's all here." ) ) {
			CancelLevelDownload();
			g_wasGetting = false;
		}
		return SECTION_ROWS + 2.6F;
	}
	if ( !download.error[0] ) return 0.0F;
	g_menu.Section( "Couldn't get it" );
	g_menu.Info( download.error, "", Menu::DIM );
	return SECTION_ROWS + 1.0F;
}

static float InvitationRow()
{
	Invitation invitation;
	if ( !LevelInvitation( invitation ) ) return 0.0F;

	char label[160];
	sprintf_s( label, "%s : %s", PlayerName( invitation.player ), invitation.level.name );
	g_menu.Section( "Invitation" );
	if ( g_menu.Button( label, "Join", "Takes you there. If you don't have the level, you get it from them first." ) ) {
		ForgetDownloadError();
		Join( invitation.level.hash );
	}
	return SECTION_ROWS + 1.0F;
}

static void RaceRow( const RaceView& race )
{
	const bool busy  = race.on && race.running > 0;
	const bool asked = busy && g_raceAskedAt && (int) (GetTickCount() - g_raceAskedAt) < PRESS_AGAIN_MS;   // (Signed : it may be set 1 ms ahead.)
	const char* hint = asked ? "Not everyone has finished. Press it again to start over all the same."
	                         : "Everyone in this level goes back to the start. 3, 2, 1, and off you go.";
	if ( !g_menu.Button( "Race", asked ? "Press again" : "Start", hint, asked ) ) return;
	if ( busy && !asked ) {
		g_raceAskedAt = GetTickCount() | 1;
		return;
	}
	g_raceAskedAt = 0;
	AskForLevel( LEVEL_RACE );
	g_menu.Close();
}

// For whoever makes a level : which music plays where (LevelMusic.h).
static float MusicRows()
{
	static const char* const TOOLS[NUM_MUSIC_TOOLS] = { "Off", "Your choices", "Shown" };
	if ( !MusicToolOffered() ) return 0.0F;

	int tool = GetMusicTool();
	if ( g_menu.Choice( "Music areas", &tool, TOOLS, NUM_MUSIC_TOOLS, "Shown : every place with music of its own, and [ and ] try other tracks there. Your choices : they play, with nothing shown." ) )
		SetMusicTool( (MusicTool) tool );
	MusicView view;
	if ( !GetMusicView( view ) ) return 1.0F;

	std::vector<const char*> names;
	for ( int i = 0; i < NumMusicTracks(); i++ ) names.push_back( GetMusicTrack( i ).name );
	const MusicArea& here = view.areas[view.here];
	int track = FindMusicTrack( here.Plays() );
	if ( g_menu.Choice( here.name.c_str(), &track, &names[0], (int) names.size(), "What plays where you are. It's kept in config\\Multiplayer\\Music choices.ini." ) ) ChooseMusic( track );
	return 2.0F;
}

static float Now()
{
	LevelState mine;
	if ( !MyLevelState( mine ) || !mine.there ) return 0.0F;

	RaceView race;
	GetRace( race );
	g_menu.Section( "Now" );
	g_menu.Info( "Playing", mine.name, Menu::GREEN );
	float rows = SECTION_ROWS + 4.0F;
	if ( race.finished ) {
		std::string places;
		for ( int i = 0; i < race.finished && i < 3; i++ ) places += std::string( i ? "    " : "" ) + PlaceName( i + 1 ) + " " + race.order[i];
		g_menu.Info( "Last race", places.c_str() );
		rows += 1.0F;
	}
	RaceRow( race );
	if ( g_menu.Action( "Start again", "Only you : back to the start, with no flags grabbed." ) ) {
		AskForLevel( LEVEL_RESTART );
		g_menu.Close();
	}
	if ( g_menu.Action( "Leave", "Back to the level you came from. Custom levels have no doors." ) ) {
		AskForLevel( LEVEL_LEAVE );
		g_menu.Close();
	}
	return rows + MusicRows();
}

void LevelsPageLeft()
{
	g_shown      = false;
	g_wasGetting = false;   // (One that comes while the page isn't shown : he's there already when it is again.)
}

#ifdef PTLE_MP_EMBEDTESTS
volatile long g_testSlowPage = 0;
#endif

void LevelsPage()
{
	// Read afresh each time the page is opened : files come and go.
	if ( !g_shown ) ReadLibrary( g_found );
	g_shown = true;

	static const float PAGE_ROWS = 13.0F, LIST_ROW = 1.05F;   // (A line of the list next to a row, at most.)
	static const int FEWEST = 3, MOST = 9;
	float used = Download();
	if ( !g_wasGetting ) used += InvitationRow();   // (Still there when it couldn't be got : to try again.)
	used += Now();
	const int visible = (int) ((PAGE_ROWS - used - SECTION_ROWS) / LIST_ROW);
	LevelList( visible < FEWEST ? FEWEST : visible > MOST ? MOST : visible );
#ifdef PTLE_MP_EMBEDTESTS
	if ( const long ms = InterlockedExchange( &g_testSlowPage, 0 ) ) Sleep( ms );
#endif
}
