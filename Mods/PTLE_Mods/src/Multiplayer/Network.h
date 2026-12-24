#pragma once

#include "Multiplayer.h"


// Networking : the other players (peers), their info, and the snapshots sent and received.


static const int MAX_VERSION = 15;
extern char g_myVersion[MAX_VERSION + 1];   // Sent to the others (tests : PTLE_MP_FAKEVERSION, another one).
extern char g_myName[MAX_NAME + 1];
extern int g_myNameLen;
extern char g_roomName[64];
extern char g_serverName[128];   // The relay, "host:port" (empty : not online).
extern uint32_t g_lastInfoSent;
extern uint32_t g_lastNetUpdate;
extern bool g_levelLeaving;
extern volatile DWORD g_harryTickAt;   // GetTickCount at Harry's last tick.
extern uint32_t g_tickLevel;   // The level's CRC at Harry's last tick (the one shown).

uint32_t ShownLevel();

extern PlayerSnapshot g_local;   // Static storage keeps Matrix4f 16-byte aligned.
extern bool g_haveLocal;

Peer* MainPeer();
int CleanName( const char* in, int length, char* out );
const char* LevelName( uint32_t crc );
Peer* FindPeerFromBeast( const EIEvilHarryP* beast );
void InitPeers();

// The playback delay's choices (ms). 0 : Auto, each player's own, as their connection
// needs it (RemotePlayer::AutoDelayMs).
static const int DELAY_CHOICES[] = { 0, 133, 250, 500, 1000, 1500, 3000 };
static const char* const DELAY_NAMES[] = { "Auto", "133 ms", "250 ms", "500 ms", "1 s", "1.5 s", "3 s" };
static const int DELAY_AUTO = 0;   // Its index.
extern int g_delayIndex;   // Auto (Multiplayer.ini : Delay).
extern bool g_networked;   // Through a server (not the loopback).

struct NetStats
{
	uint32_t sent, sentBytes, maxBytes, tooBig, badPackets, otherPlayers;
	float maxPackingError;
};

PlayerSnapshot* LatestSnapshot();
void ResetHistory();
	/// Joins a room : leaves the one we're in (if any), forgets its players, and
	/// connects to server as name (server empty : not online, the puppet replays us).
	/// echo : the server sends our own moves back too (testing alone).
void JoinRoom( const char* server, const char* room, const char* name, bool echo );
	/// The same, done by the next network update instead of now (the menu, on the drawing
	/// thread). Asked again before then : only the last one counts.
void AskToJoin( const char* server, const char* room, const char* name, bool echo );
	/// AskToJoin's room isn't joined yet.
bool JoinAsked();
	/// The last JoinRoom asked the server for our own moves back too.
bool JoinedWithEcho();
	/// Takes in what arrived, picks what the puppets show, and sends what's due. Each Harry
	/// tick, on the game's thread.
void NetUpdate();
void SendInfoSoon();   // Our PACKET_INFO at the next NetUpdate, not in up to a second (a change the others should see now).
	/// The drawing thread's turn, each frame : does what the skin page asked for, and updates
	/// while Harry doesn't tick (a load, a pause). Never waits : if the game's thread is using
	/// the network, this turn is skipped.
void NetUpdateFromDrawing();
void PushLocalSnapshot( EIHarry* harry );
const PlayerSnapshot* GetPuppetTarget( const Peer* peer );


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern NetStats g_netStats;

void LogNetStats();

#endif
