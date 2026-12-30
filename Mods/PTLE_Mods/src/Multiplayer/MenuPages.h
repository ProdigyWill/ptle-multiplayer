#pragma once

#include "Multiplayer.h"

#include "menu.h"


// The menu's pages (F1) : players, game modes, appearance, display, emotes and controls.


void EmotePreviewTick( EIHarry* harry );

// A player, as the player lists show them.
struct PlayerRow
{
	int id;
	char name[48];
	char where[64];      // "Here", "Hiding", an area's name.
	int delayMs;         // How far behind they're shown (0 : not known yet).
	bool me;
	char version[16];    // Their version, when it isn't ours (empty : the same).
};
static const int MAX_LIST_ROWS = MAX_PEERS;

// The players in the room, us first. Returns how many.
int BuildPlayerRows( PlayerRow* rows );
// The room in a few words ("Room \"jungle\"  3 players", "Not online"...), and the
// color of its dot. ping : the round trip (-1 : not known).
const char* RoomStatus( uint32_t* color, int* ping );
const char* KeyName( int dik );
	/// A controller button in a word or two ("L1 / LB", "Select", "Button 3").
void ButtonShortName( int button, char (&out)[40] );

extern Menu g_menu;

static inline bool IsMenuOpen() { return g_menu.IsOpen(); }

void DrawMenu( float sw, float sh, float h );
	/// The Controls page waits for a key or a button : the menu gets none.
bool MenuWaitsForBinding();
void SyncMenuOpen();
void SetMenuOpen( bool open );
	/// MODE_OFF, or the one to play (saved) : the one before ends.
void SetGameMode( int mode );


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern int g_ringSlot;   // Its slot the ring points at.
extern bool g_chooser;   // Choosing an emote for that slot.
extern char g_emoteSearch[32];
extern int g_emoteCategory;   // 0 : favourites, 1 : all, then EMOTE_CATEGORIES.
extern int g_listCursor, g_listScroll;
extern int g_previewWant;   // The chooser, each frame : EMOTES index, -1 : none (idle), -2 : no preview.

int VkToDik( int vk );

#endif
