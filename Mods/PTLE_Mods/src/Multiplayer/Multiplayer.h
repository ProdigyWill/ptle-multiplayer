#pragma once

#include "net/remote.h"
#include "net/protocol.h"

#include <Windows.h>


#ifdef _DEBUG
#	define PTLE_MP_EMBEDTESTS   // The autotests (tests.h).
#	define PTLE_MP_DEVTOOLS     // Tools for working on the mod : the animation viewer (F10).
#endif


class EAnimController;
class EIBeast;
class EICharacter;
class EIEvilHarryP;
class EIHarry;
class EItemBase;
class ERLevel;
class Matrix4f;
class Menu;

struct AnimLayer;
struct IDirect3DDevice9;
struct ItemStruct;

struct PlayerSnapshot;
class Transport;


extern Transport* g_transport;


// Peers.

#include "Puppets.h"

static const int MAX_PEERS = 8;
struct Peer
{
	int id;
	bool heard;                        // Snapshots are coming in from them.
	uint32_t lastHeard;
	uint32_t lastLevel;                // Their last snapshot's level.
	bool keptPaused;                   // Silent, but paused : kept where they are.
	uint32_t pausedSeen;               // When they last said they were paused (kept a moment after : their
	// presence saying they go on can come before their first snapshot).
	RemotePlayer remote;
	const PlayerSnapshot* target;      // What their puppet shows this tick (see NetUpdate).
	int delayMs;                       // How far behind they're shown (the playback delay; Auto : their own).

	Puppet puppet;                     // Their puppet (Puppets.h).
};
extern Peer g_peers[MAX_PEERS];

static inline bool PeerInLimbo( const Peer* p ) { return p->puppet.limboTicks >= 0; }


// Player info.

#include "Outfits.h"
#include "gamemodes/PropHunt/Placement.h"

struct PlayerInfo
{
	bool present;
	char name[MAX_NAME + 1];
	uint32_t level;
	uint32_t lastInfo;
	uint8_t outfit;
	bool hasCharacter, sharing;
	uint8_t characterId[32];
	char skinName[32];           // What they call the skin they share (cleaned; empty : none, or not said).
	const char* characterPath;   // A match in our own startup list, or 0 for the regular outfit.
	uint8_t colors[RETRO_PARTS][3];
	char version[16];    // Their mod's (MP_VERSION); empty : a build from before versions.
	uint8_t mode;        // Their game mode (MODE_OFF, MODE_HIDE_AND_SEEK, ...).
	uint8_t role;        // Hide and seek and prop hunt : ROLE_SEEKER, ROLE_HIDER.
	uint32_t hideMs;     // Their total hide time.
	uint8_t disguise;    // Prop hunt : their disguise, its number in their level's list (NO_DISGUISE : none).
	bool locked;         // Prop hunt : locked in place.
	PropPlacement placement;   // Prop hunt : their disguise turned or moved from where they are.
	bool paused;         // Their game is paused (the Esc menu, F1) : their puppet stays, still.
};
extern PlayerInfo g_players[MAX_PEERS];

static inline const char* PlayerName( int id ) { return (id >= 0 && id < MAX_PEERS) ? g_players[id].name : "<INVALID_PLAYER_ID>"; }


// Emotes.

#include "Emotes.h"

extern EmoteState g_emoteState;
extern EmoteWheel g_emoteWheels[MAX_WHEELS];


// API.

void mp_log( const char* fmt, ... );

bool GetDataDir( char* path );

void Toast( const char* fmt, ... );

bool GameHasFocus();


// main.cpp's.

static const uint32_t VTABLE_SLOT_TICK   = 0x2C;     // EInstance::Tick().
static const uint32_t VTABLE_SLOT_RENDER = 0x34;     // EInstance::Render( context, arg ).
extern char g_logDir[MAX_PATH];

// Game modes (F1 -> Gamemodes; Multiplayer.ini, [Gamemodes] Mode). Off : just
// see each other. Note : the values are sent in PACKET_INFO, so new modes go last.
enum { MODE_OFF, MODE_HIDE_AND_SEEK, MODE_PROP_HUNT, NUM_MODES };

static const char* const MODE_NAMES[NUM_MODES] = { "Off", "Hide and seek", "Prop hunt" };
extern int g_gameMode;

void SaveSettings();   // The menu's settings, into the settings file (Settings.cpp).

typedef VOID (WINAPI *ExitProcessFunc)( UINT );


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern ExitProcessFunc g_origExitProcess;

void LeaveRoom();

#endif
