#pragma once

// The settings : config\Multiplayer\Multiplayer.ini in the game folder (written with
// defaults the first time; mods\Multiplayer.ini, where it used to be, is still read
// if that's the only one), section
// [Network] : Server (relay server "host:port", see server/relay.py), Room, Name,
// Echo (1 : the server sends our own moves back, to test alone), Delay. Environment
// variables PTLE_MP_SERVER, PTLE_MP_ROOM, PTLE_MP_NAME, PTLE_MP_ECHO override them.
// With no server, a loopback transport echoes our own packets back, so the puppet
// replays the local player through the network code; PTLE_MP_NETSIM="latency,
// jitter,loss" (ms, ms, fraction) simulates a bad connection on it.
// The other sections ([Gamemodes], [Keys], [Appearance], [Display], the emote wheels)
// are the F1 menu's : read into the globals of the code they belong to, saved by
// SaveSettings (Multiplayer.h) when they change.


// The public relay, as the released Multiplayer.ini has it (the menu's "use the
// default server").
static const char DEFAULT_SERVER[] = "15.204.239.19:27777";

// How to connect, at the start (the menu's Connection page can join another room).
struct NetConfig
{
	char server[128];
	char room[64];
	char name[64];
	bool echo;
	int delayMs;   // Playback delay, 0 : Auto.
};

	/// Finds the settings file (making it the first time) and reads all of it : the
	/// connection into c, everything else into its globals.
void ReadSettingsFile( NetConfig* c );
	/// The server, room and name, for the next start ([Network] in Multiplayer.ini).
void SaveConnection( const char* server, const char* room, const char* name );

	/// The emote wheel's controller button in the settings file ini, an older version's
	/// included. listButton, swapButton : the player list's and the role swap's.
int ReadWheelButton( const char* ini, int listButton, int swapButton );
