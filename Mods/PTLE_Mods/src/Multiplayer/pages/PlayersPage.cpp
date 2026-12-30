#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "MenuPages.h"

#include "overlay.h"
#include "version.h"
#include "net/protocol.h"
#include "net/transport.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"

#include <Windows.h>

#include <stdio.h>
#include <string.h>


int BuildPlayerRows( PlayerRow* rows )
{
	int count = 0;
	int me = g_transport ? g_transport->PlayerId() : -1;
	uint32_t here = ShownLevel();
	{   // Us, online or not.
		PlayerRow& r = rows[count++];
		ZeroMemory( &r, sizeof(r) );
		r.id = me >= 0 ? me : 0;
		r.me = true;
		strcpy_s( r.name, g_myName );
		strcpy_s( r.where, LevelName( g_haveLocal ? here : 0 ) );
	}
	for ( int i = 0; i < MAX_PEERS && count < MAX_LIST_ROWS; i++ ) {
		const PlayerInfo& info = g_players[i];
		if ( !info.present || i == me ) continue;
		PlayerRow& r = rows[count++];
		ZeroMemory( &r, sizeof(r) );
		r.id = i;
		strcpy_s( r.name, info.name );
		if ( strcmp( info.version, MP_VERSION ) != 0 ) strcpy_s( r.version, info.version[0] ? info.version : "older" );
		if ( HiddenFromMe( i ) ) strcpy_s( r.where, "Hiding" );
		else if ( info.level && info.level == here ) strcpy_s( r.where, "Here" );
		else strcpy_s( r.where, LevelName( info.level ) );
		if ( g_peers[i].heard && g_peers[i].delayMs > 0 ) r.delayMs = g_peers[i].delayMs;   // (Known since we've had their moves.)
	}
	return count;
}

const char* RoomStatus( uint32_t* color, int* ping )
{
	static char text[96];
	int me = g_transport ? g_transport->PlayerId() : -1;
	*ping = g_transport ? g_transport->RoundTripMs() : -1;
	if ( !g_networked ) {
		*color = UI_TEXT_FAINT;
		return "Not online";
	}
	if ( me < 0 ) {
		*color = UI_WARN;
		const int refusal = g_transport ? g_transport->Refusal() : 0;
		if ( refusal == REJECT_ROOM_FULL )        return "Room full, waiting for a place";
		if ( refusal == REJECT_TOO_MANY_FROM_IP ) return "Too many players from your connection";
		return refusal ? "The server turned you down" : "Connecting" OVERLAY_ELLIPSIS;
	}
	int count = 1;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( g_players[i].present && i != me ) count++;
	sprintf_s( text, "%s  " OVERLAY_DOT "  %d player%s", g_roomName, count, count == 1 ? "" : "s" );
	*color = UI_GOOD;
	return text;
}

// Who's in the room, and where they are.
void PlayersPage()
{
	uint32_t color;
	int ping;
	const char* status = RoomStatus( &color, &ping );
	char latency[48];
	if ( ping >= 0 ) sprintf_s( latency, "%d ms", ping );
	else strcpy_s( latency, status );

	static PlayerRow rows[MAX_LIST_ROWS];
	const int count = BuildPlayerRows( rows );
	if ( count <= 6 ) {
		g_menu.Section( "Connection" );
		if ( !g_networked ) g_menu.Info( "Not online", "No server on the Connection page", Menu::DIM );
		else g_menu.Info( g_roomName, latency );
	}
	g_menu.Section( "Players" );
	for ( int i = 0; i < count; i++ ) {
		const PlayerRow& r = rows[i];
		char detail[96], tag[24] = "";
		if ( r.delayMs > 0 ) sprintf_s( detail, "%s  " OVERLAY_DOT "  shown %d ms behind", r.where, r.delayMs );
		else strcpy_s( detail, r.where );
		if ( r.version[0] ) sprintf_s( tag, strcmp( r.version, "older" ) ? "Version %s" : "Older version", r.version );
		g_menu.Person( r.id, r.name, r.me ? "You" : tag, r.me ? UI_GOOD : UI_WARN, detail, count > 6 && r.me && g_networked ? latency : 0 );
	}
}
