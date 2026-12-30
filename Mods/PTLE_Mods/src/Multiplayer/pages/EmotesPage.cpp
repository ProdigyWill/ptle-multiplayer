#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "MenuPad.h"
#include "MenuPages.h"
#include "Puppets.h"
#include "PuppetAnims.h"
#include "Render.h"
#include "AnimViewer.h"

#include "emotes_data.h"
#include "overlay.h"
#include "net/transport.h"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"

#include <Windows.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>


// --------------------------------------------------------------------------------
// The Emotes page (F1) : a wheel's 8 slots round a ring, and choosing an emote for
// one, with a preview : the animation viewer's puppet beside Harry, playing the
// highlighted emote again and again.
// --------------------------------------------------------------------------------
static int g_editWheel = 0;       // The wheel the page shows.
int g_ringSlot = 0;               // Its slot the ring points at.
bool g_chooser = false;           // Choosing an emote for that slot.
char g_emoteSearch[32] = "";
int g_emoteCategory = 0;          // 0 : favourites, 1 : all, then EMOTE_CATEGORIES.
int g_listCursor = 0, g_listScroll = 0;
static int g_listWant = -2;       // EMOTES index to put the list's cursor on (-1 : "Empty slot"; -2 : none).
static int g_armed = 0;           // Pressed once, to be pressed again : 1 reset, 2 delete.
static DWORD g_armedAt = 0;
int g_previewWant = -2;           // The chooser, each frame : EMOTES index, -1 : none (idle), -2 : no preview.
static bool g_previewFailed = false;
static int g_previewShown = -3;
static int g_previewStage = 0;    // A chain : 0 its intro, 1 - 2 its loop, 3 - 4 its ending.
static bool g_previewArmed = false;   // The clip seen under way (not at its end from last time).
static const uint32_t IDLE_CLIP = 0xB23CB6D0;

static void SetPreviewClip( uint32_t animCRC )
{
	g_animPreviewCRC = animCRC;
	if ( g_viewerPeer ) g_viewerPeer->puppet.mirrorClip = 0;   // Loads it again, from the start.
	g_previewArmed = false;
}

static bool OpenPreview( EIHarry* harry )
{
	// Its puppet : the one parked from last time, else one of a free player slot (not
	// the main one, so a puppet replaying Harry is left alone).
	Peer* vp = (g_parkedPeer && g_parkedPeer->puppet.beast && !g_parkedPeer->target) ? g_parkedPeer : 0;
	if ( !vp ) {
		int me = g_transport ? g_transport->PlayerId() : -1;
		for ( int i = MAX_PEERS - 1; i >= 0 && !vp; i-- )
			if ( i != me && &g_peers[i] != MainPeer() && !g_players[i].present && !g_peers[i].heard && !g_peers[i].target ) vp = &g_peers[i];
		if ( !vp ) { Toast( "No room for the preview (8 players)" ); return false; }
	}
	g_viewerPeer = vp;
	g_emotePreview = true;

	if ( !vp->puppet.beast ) SpawnPuppet( vp );

	if ( !vp->puppet.beast ) {
		g_emotePreview = false;
		g_viewerPeer = 0;
		mp_log( "[EM] No preview : Evil Harry can't be placed here.\n" );
		return false;
	}
	g_parkedPeer = vp;   // Parked when the preview closes.
	// Beside Harry as the camera sees him (along its right axis), facing the camera.
	float rx = 1.0F, ry = 0.0F;
	if ( g_haveCamera ) {
		float x = g_cameraWorld.data[0][0], y = g_cameraWorld.data[0][1], l = sqrtf( x * x + y * y );
		if ( l > 0.01F ) { rx = x / l; ry = y / l; }
	}
	g_viewerPin = harry->m_position;
	g_viewerPin.x += rx * 7.0F;
	g_viewerPin.y += ry * 7.0F;
	g_autoLocomotion = true;
	g_previewShown = -3;
	mp_log( "[EM] Preview : the puppet of slot %d.\n", vp->id );
	return true;
}

static void ClosePreview( const char* why )
{
	if ( !g_emotePreview ) return;
	g_emotePreview = false;
	g_parkedPin = g_viewerPin;
	g_parkedPin.z -= 5000.0F;
	if ( g_viewerPeer ) g_viewerPeer->puppet.mirrorClip = 0;
	g_viewerPeer = 0;
	g_animPreviewCRC = 0;
	mp_log( "[EM] Preview closed (%s); its puppet is parked.\n", why );
}


void EmotePreviewTick( EIHarry* harry )
{
	if ( !IsMenuOpen() ) { g_chooser = false; g_previewWant = -2; }
	// A parked puppet whose slot a player took (or that went with the level) : theirs, or gone.
	if ( g_parkedPeer && !g_emotePreview && (g_parkedPeer->target || !g_parkedPeer->puppet.beast || g_players[g_parkedPeer->id].present) ) g_parkedPeer = 0;
	bool want = g_previewWant >= -1 && !g_animViewer;
	if ( !want ) {
		ClosePreview( "done" );
		g_previewFailed = false;
		return;
	}
	if ( !g_emotePreview ) {
		if ( g_previewFailed ) return;
		if ( !OpenPreview(harry) ) {
			g_previewFailed = true;
			return;
		}
	}
	if ( !g_viewerPeer || !g_viewerPeer->puppet.beast ) {
		ClosePreview( "puppet gone" );
		g_previewFailed = true;
		return;
	}
	int e = g_previewWant;
	bool chain = e >= 0 && EMOTES[e].intro;
	if ( e != g_previewShown ) {
		g_previewShown = e;
		g_previewStage = 0;
		SetPreviewClip( e < 0 ? IDLE_CLIP : chain ? EMOTES[e].intro : EMOTES[e].clip );
		return;
	}
	// At the clip's end : again, or a chain's next (intro, its loop twice, its ending).
	AnimLayer* layer = GetAnimLayer( g_viewerPeer->puppet.beast, MIRROR_LAYERS[g_viewerPeer->puppet.mirrorSlot] );
	if ( !layer || GetLayerClipCRC(layer) != g_animPreviewCRC ) return;
	if ( !layer->m_ended ) {
		g_previewArmed = true;
		return;
	}
	if ( !g_previewArmed ) return;
	if ( !chain ) {
		SetPreviewClip( g_animPreviewCRC );
		return;
	}

	const EmoteDef& d = EMOTES[e];
	g_previewStage = (g_previewStage + 1) % 5;
	if ( g_previewStage == 4 && !d.ending[1] ) g_previewStage = 0;
	if ( g_previewStage == 3 && !d.ending[0] ) g_previewStage = 0;
	SetPreviewClip( g_previewStage == 0 ? d.intro : g_previewStage <= 2 ? d.clip : d.ending[g_previewStage - 3] );
}

static bool EmoteMatches( int e )
{
	const EmoteDef& d = EMOTES[e];
	if ( g_emoteCategory == 0 && !d.favourite ) return false;
	if ( g_emoteCategory >= 2 && d.category != g_emoteCategory - 2 ) return false;
	if ( g_emoteSearch[0] ) {
		char name[96], search[32];
		int n = 0;
		for ( const char* c = d.name; *c && n < 95; c++ ) name[n++] = (char) tolower( (unsigned char) *c );
		name[n] = 0;
		n = 0;
		for ( const char* c = g_emoteSearch; *c && n < 31; c++ ) search[n++] = (char) tolower( (unsigned char) *c );
		search[n] = 0;
		if ( !strstr( name, search ) ) return false;
	}
	return true;
}

static void OpenChooser()
{
	int e = g_emoteWheels[g_editWheel].slot[g_ringSlot];
	g_chooser = true;
	g_emoteSearch[0] = 0;
	g_listCursor = g_listScroll = 0;
	g_listWant = e;
	if ( e >= 0 && !EmoteMatches(e) ) g_emoteCategory = 1;
	mp_log( "[EM] Choosing an emote : %s, slot %d.\n", g_emoteWheels[g_editWheel].name, g_ringSlot + 1 );
}

bool ChoosingEmote()
{
	return g_chooser;
}

void EmotesPageLeft()
{
	g_chooser = false;
	g_previewWant = -2;
}

void EmotesPage()
{
	if ( g_editWheel >= g_wheelCount ) g_editWheel = g_wheelCount - 1;
	if ( g_editWheel < 0 ) g_editWheel = 0;
	EmoteWheel& wheel = g_emoteWheels[g_editWheel];
	if ( g_armed && GetTickCount() - g_armedAt > 4000 ) g_armed = 0;
	if ( !g_chooser ) {
		g_previewWant = -2;
		const char* names[MAX_WHEELS];
		for ( int w = 0; w < g_wheelCount; w++ ) names[w] = g_emoteWheels[w].name[0] ? g_emoteWheels[w].name : "(no name)";
		if ( g_menu.Choice( "Wheel", &g_editWheel, names, g_wheelCount,
			"The wheel shown below. In the game, R1 (Tab on the keyboard) goes from one wheel to the next." ) ) g_armed = 0;
		if ( g_menu.TextField( "Name", wheel.name, WHEEL_NAME_SIZE, "No name", "Shown in the middle of the wheel. Enter, type it, Enter." ) ) SaveSettings();
		const char* slots[WHEEL_SLOTS];
		for ( int i = 0; i < WHEEL_SLOTS; i++ ) slots[i] = wheel.slot[i] >= 0 ? EMOTES[wheel.slot[i]].name : 0;
		int from = 0;
		switch ( g_menu.Ring( slots, &g_ringSlot, wheel.name, &from,
			MenuUsedByPad() ? "Jump : choose the emote for this slot. Left / Right : go round. Attack : empty it. L1 + Left / Right : move it round."
			                : "Enter or a click : choose the emote for this slot. Left / Right : go round. Delete : empty it. Shift + Left / Right : move it round." ) ) {
		case Menu::RING_CHOOSE:
			OpenChooser();
			break;
		case Menu::RING_CLEAR:
			wheel.slot[g_ringSlot] = -1;
			SaveSettings();
			break;
		case Menu::RING_SWAP: {
			int moved = wheel.slot[from];
			wheel.slot[from] = wheel.slot[g_ringSlot];
			wheel.slot[g_ringSlot] = moved;
			SaveSettings();
			break;
		}
		}
		if ( g_wheelCount < MAX_WHEELS && g_menu.Action( "New wheel", "Another wheel, empty, to fill (up to 4)." ) ) {
			EmoteWheel& added = g_emoteWheels[g_wheelCount];
			sprintf_s( added.name, "Wheel %d", g_wheelCount + 1 );
			for ( int i = 0; i < WHEEL_SLOTS; i++ ) added.slot[i] = -1;
			g_editWheel = g_wheelCount++;
			g_armed = 0;
			SaveSettings();
		}
		if ( g_menu.Action( g_armed == 1 ? "Reset this wheel : press again to be sure" : "Reset this wheel",
			"Puts it back as it was at first (Party and Silly; the others empty). Press twice.", true ) ) {
			if ( g_armed == 1 ) {
				char name[WHEEL_NAME_SIZE];
				strcpy_s( name, wheel.name );
				MakeDefaultWheel( g_editWheel );
				if ( g_editWheel >= 2 ) strcpy_s( wheel.name, name );
				g_armed = 0;
				SaveSettings();
				Toast( "Wheel reset" );
			}
			else { g_armed = 1; g_armedAt = GetTickCount(); }
		}
		if ( g_wheelCount > 1 && g_menu.Action( g_armed == 2 ? "Delete this wheel : press again to be sure" : "Delete this wheel", "Gone for good. Press twice.", true ) ) {
			if ( g_armed == 2 ) {
				for ( int w = g_editWheel; w < g_wheelCount - 1; w++ ) g_emoteWheels[w] = g_emoteWheels[w + 1];
				g_wheelCount--;
				if ( g_editWheel >= g_wheelCount ) g_editWheel = g_wheelCount - 1;
				if ( g_wheelIndex >= g_wheelCount ) g_wheelIndex = 0;
				g_armed = 0;
				SaveSettings();
				Toast( "Wheel deleted" );
			}
			else { g_armed = 2; g_armedAt = GetTickCount(); }
		}
		return;
	}

	// Choosing : the menu at the left, the preview at the right.
	g_menu.SetKeys( "Enter : choose    Esc : back    " OVERLAY_UP OVERLAY_DOWN " : move    PgUp PgDn : faster",
		"Jump : choose    Run : back    " OVERLAY_UP OVERLAY_DOWN " : move    L2 / R2 : faster" );
	char title[64];
	sprintf_s( title, "%s, slot %d", wheel.name, g_ringSlot + 1 );
	g_menu.Info( "Choosing for", title, Menu::GOLD );
	if ( g_menu.TextField( "Search", g_emoteSearch, sizeof(g_emoteSearch), "Enter to type",
		"Only the emotes with this in their name. Enter, type, Enter." ) ) g_listCursor = g_listScroll = 0;
	static const char* categories[2 + NUM_EMOTE_CATEGORIES];
	categories[0] = "Favourites";
	categories[1] = "All";
	for ( int i = 0; i < NUM_EMOTE_CATEGORIES; i++ ) categories[2 + i] = EMOTE_CATEGORIES[i];
	if ( g_menu.Choice( "Category", &g_emoteCategory, categories, 2 + NUM_EMOTE_CATEGORIES,
		"Favourites : the ones picked out for dancing and fooling about. All : every one of Harry's animations." ) ) g_listCursor = g_listScroll = 0;
	static int items[NUM_EMOTES + 1];
	static const char* names[NUM_EMOTES + 1];
	static const char* tags[NUM_EMOTES + 1];
	int n = 0;
	items[n] = -1; names[n] = "Empty slot"; tags[n] = ""; n++;
	for ( int e = 0; e < NUM_EMOTES; e++ ) {
		if ( !EmoteMatches( e ) ) continue;
		items[n] = e;
		names[n] = EMOTES[e].name;
		tags[n] = EMOTES[e].intro ? "chain" : EMOTES[e].loops ? "loop" : "once";
		n++;
	}
	if ( g_listWant != -2 ) {
		for ( int i = 0; i < n; i++ ) if ( items[i] == g_listWant ) g_listCursor = i;
		g_listWant = -2;
	}
	if ( g_menu.List( names, tags, n, &g_listCursor, &g_listScroll, 8,
		"once : plays, then it's over. loop : plays until you move. chain : a start, then a loop until you move." ) ) {
		int e = items[g_listCursor];
		wheel.slot[g_ringSlot] = e;
		mp_log( "[EM] %s, slot %d : %s.\n", wheel.name, g_ringSlot + 1, e >= 0 ? EMOTES[e].name : "empty" );
		SaveSettings();
		g_chooser = false;
	}
	if ( g_menu.Back() ) g_chooser = false;
	g_previewWant = g_chooser && g_listCursor >= 0 && g_listCursor < n ? items[g_listCursor] : -2;
}
