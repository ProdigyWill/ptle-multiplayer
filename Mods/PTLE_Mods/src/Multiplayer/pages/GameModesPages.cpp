#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Input.h"
#include "MenuPages.h"

#include "net/transport.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "levels/CustomLevels.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>


void SetGameMode( int mode )
{
	if ( mode == g_gameMode ) return;
	if ( g_gameMode == MODE_HIDE_AND_SEEK ) HsExit();
	if ( g_gameMode == MODE_PROP_HUNT ) PhExit();
	g_gameMode = mode;
	mp_log( "[HS] Game mode : %s.\n", MODE_NAMES[mode] );
	SaveSettings();
}

// What differs between the pages of the game modes with roles and hide time (hide
// and seek, prop hunt).
struct RolesPageText
{
	int mode;
	const char* enabled;      // The Enabled row's description.
	const char* roles[2];     // ROLE_SEEKER's name, ROLE_HIDER's.
	const char* swap;         // The role row's description : %s the button, %s the key.
	void (*rows)();           // The mode's own rows, under the role (0 : none).
};

// Gamemodes : hide and seek or prop hunt. Its settings, then who's playing.
static void RolesPage( const RolesPageText& text )
{
	g_menu.Section( "Settings" );
	bool on = g_gameMode == text.mode;
	if ( text.mode == MODE_PROP_HUNT && PlayingLevel() ) {   // (Turned off there : PhUpdate.)
		g_menu.Info( "Enabled", "Not in custom levels", Menu::DIM );
		on = false;
	}
	else if ( g_menu.Toggle( "Enabled", &on, text.enabled ) ) SetGameMode( on ? text.mode : MODE_OFF );
	char hidden[16];
	if ( on ) {
		int role = g_hsMyRole;
		char swapHint[300];
		sprintf_s( swapHint, text.swap, PadButtonName( g_swapButton ), KeyName( g_swapKey ) );
		if ( g_menu.Choice("Your role", &role, text.roles, 2, swapHint) ) HsSetRole( role );
		if ( text.rows ) text.rows();
		FormatHideTime( g_hsMyHideMs, hidden, sizeof(hidden) );
		g_menu.Info( "Your hide time", hidden );
		static uint32_t resetAsked = 0;
		bool asking = resetAsked && GetTickCount() - resetAsked < 4000;
		if ( g_menu.Action(asking ? "Reset my timer : press again to be sure" : "Reset my timer",
			"Your hide time back to 0:00. Only you can reset it : leaving, restarting and being caught keep it.", true) ) {
			if ( asking ) {
				mp_log( "[HS] Hide time reset (was %u ms).\n", g_hsMyHideMs );
				HsResetHideTime();
				resetAsked = 0;
			}
			else resetAsked = GetTickCount();
		}
	}

	// Who's playing : a table of the players who have it on.
	// Where before Time, so it has the room an area's long name needs (Time, the
	// shortest, against the right edge like "Your hide time" above).
	static const float COLUMNS[] = { 0.0F, 0.34F, 0.48F, 1.0F };
	static const char* const TITLES[] = { "Name", "Role", "Where", "Time" };
	g_menu.Columns( COLUMNS, 4 );
	g_menu.Section( "Who's playing", TITLES, 4 );
	int me = g_transport ? g_transport->PlayerId() : -1;
	uint32_t here = ShownLevel();
	int listed = 0;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		bool mine = i == me;
		const PlayerInfo& info = g_players[i];
		if ( mine ? !on : (!info.present || info.role == ROLE_NONE || info.mode != text.mode) ) continue;

		int r = mine ? g_hsMyRole : info.role;
		char name[48], where[64];
		FormatHideTime( mine ? g_hsMyHideMs : info.hideMs, hidden, sizeof(hidden) );
		sprintf_s( name, "%s%s", mine ? g_myName : info.name, mine ? " (you)" : "" );
		uint32_t level = mine ? (g_haveLocal ? here : 0) : info.level;
		if ( HiddenFromMe(i) ) strcpy_s( where, "Hiding" );
		else if ( !mine && level && level == here ) strcpy_s( where, "Here" );
		else strcpy_s( where, LevelName(level) );
		const char* cells[4] = { name, text.roles[r == ROLE_HIDER], where, hidden };
		g_menu.TableRow( cells, 4, mine ? Menu::GREEN : (r == ROLE_HIDER ? Menu::GOLD : Menu::WHITE) );
		listed++;
	}
	if ( !listed ) {
		const char* cells[1] = { me < 0 ? "Not in a room" : "Nobody here is playing" };
		g_menu.TableRow( cells, 1, Menu::DIM );
	}
}

void HideAndSeekPage()
{
	static const RolesPageText TEXT = {
		MODE_HIDE_AND_SEEK,
		"On : you're playing. You get a role, your hide time adds up while you're a hider, and seekers can catch you. "
		"Everyone who plays turns it on. Off : you just see each other.",
		{ "Seeker", "Hider" },
		"Hold %s or %s and press down : the other role. "
		"Caught : you're a seeker. Only seekers see name tags.",
		0,
	};
	RolesPage( TEXT );
}

// Prop hunt's rows : this level's disguises, and ours.
static void PropHuntRows()
{
	char text[64];
	const int count = NumDisguises( ShownLevel() );
	if ( count ) sprintf_s( text, "%d", count );
	else strcpy_s( text, "none : no disguising here yet" );
	g_menu.Info( "Disguises in this level", text );
	if ( g_hsMyRole != ROLE_HIDER ) return;

	const Disguise* d = PhMyDisguise();
	sprintf_s( text, "%s%s", d ? d->name : "none", g_phLocked ? ", locked" : "" );
	g_menu.Info( "Your disguise", text );
}

void PropHuntPage()
{
	static const RolesPageText TEXT = {
		MODE_PROP_HUNT,
		"On : you're playing. You get a role : props hide and their hide time adds up, hunters find them. "
		"Everyone who plays turns it on. Off : you just see each other.",
		{ "Hunter", "Prop" },
		"Hold %s or %s and press down for the other role. A prop : left or right for a disguise, "
		"up to lock it in place.",
		PropHuntRows,
	};
	RolesPage( TEXT );
}
