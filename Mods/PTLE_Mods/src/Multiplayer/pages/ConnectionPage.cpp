#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Settings.h"
#include "MenuPages.h"

#include "overlay.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>


// Our name, the room and the server : typed in, then joined (AskToJoin). The fields
// hold what we joined with whenever the page opens.
static char g_editName[MAX_NAME + 1], g_editRoom[64], g_editServer[128];
static bool g_editLoaded = false;
static bool g_editJoining = false;   // Join was pressed : the fields are read again once we're in.

static void LoadConnectionFields()
{
	strcpy_s( g_editName, g_myName );
	strcpy_s( g_editRoom, g_roomName );
	strcpy_s( g_editServer, g_serverName );
	g_editLoaded = true;
}

// Without the spaces at either end ("host:port " typed or pasted).
static void Trim( char* s )
{
	size_t n = strlen( s );
	while ( n > 0 && s[n - 1] == ' ' ) s[--n] = 0;
	size_t first = 0;
	while ( s[first] == ' ' ) first++;
	if ( first ) memmove( s, s + first, n - first + 1 );
}

void ConnectionPage()
{
	if ( g_editJoining && !JoinAsked() ) {   // As joined (the name cleaned up, no room : "default").
		g_editJoining = false;
		g_editLoaded  = false;
	}
	if ( !g_editLoaded ) LoadConnectionFields();
	g_menu.Section( "You" );
	g_menu.TextField( "Name", g_editName, sizeof(g_editName), "Harry",
		"What the others see over your head and in their player list. Enter, type it, Enter; then Join below." );
	g_menu.Section( "Room" );
	g_menu.TextField( "Room", g_editRoom, sizeof(g_editRoom), "default",
		"Everyone in the same room on the same server plays together. Pick a name only your friends know for a private game." );
	g_menu.TextField( "Server", g_editServer, sizeof(g_editServer), "Not online",
		"The relay to connect through (host:port). Empty : you play alone, offline." );
	if ( strcmp( g_editServer, DEFAULT_SERVER ) != 0 && g_menu.Action( "Use the default server", "The public relay the mod comes with." ) )
		strcpy_s( g_editServer, DEFAULT_SERVER );
	const bool changed = strcmp( g_editName, g_myName ) != 0 || strcmp( g_editRoom, g_roomName ) != 0 || strcmp( g_editServer, g_serverName ) != 0;
	if ( g_menu.Action( changed ? "Join" : "Join again",
		changed ? "Leaves the room you're in and joins this one, with this name. Kept for next time."
		        : "Leaves the room and joins it again : a fresh connection." ) ) {
		Trim( g_editName );
		Trim( g_editRoom );
		Trim( g_editServer );
		SaveConnection( g_editServer, g_editRoom, g_editName );
		AskToJoin( g_editServer, g_editRoom, g_editName, JoinedWithEcho() );
		g_editJoining = true;
	}
	g_menu.Section( "Now" );
	uint32_t color;
	int ping;
	const char* status = RoomStatus( &color, &ping );
	char text[96];
	if ( g_networked && ping >= 0 ) sprintf_s( text, "%s  " OVERLAY_DOT "  %d ms", status, ping );
	else strcpy_s( text, status );
	g_menu.Info( "Status", text );
}

void ConnectionPageLeft()
{
	g_editLoaded = false;
}
