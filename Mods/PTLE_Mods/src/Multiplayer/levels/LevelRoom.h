#pragma once

#include "LevelFile.h"

#include <stdint.h>


// The room's custom levels : who is in which one, and the invitations to join them.
//
// Each player says what they're in with a packet of type PACKET_LEVEL (net/protocol.h),
// which the relay passes on to everyone else in the room. Versions from before it ignore it.
// After the header, u8 what it is (LevelPacket), then for :
//
//	LEVEL_STATE     u32 file CRC (0 : in none), u32 size, u8 flags (1 : there), u32 invitation, u16 clock rank,
//	                u8 who started the race, u64 its start, u32 finished after (ms), then two texts
//	                (u8 length, characters) : the level's name, its author. Once a second, and at once when
//	                something in it changes.
//	LEVEL_REQUEST, LEVEL_DATA           the level's file : LevelShare.cpp
//	LEVEL_CLOCK_ASK, LEVEL_CLOCK_ANSWER the level's clock : LevelClock.cpp
//
// Note : the network is read on the game's thread, or on the one that draws while the game
// loads or is paused; the menu asks from the one that draws. So everything here (and in the
// files above) copies in and out under a lock.

enum LevelPacket : uint8_t { LEVEL_STATE = 1, LEVEL_REQUEST, LEVEL_DATA, LEVEL_CLOCK_ASK, LEVEL_CLOCK_ANSWER };

struct RaceNews
{
	uint8_t  starter;      // Who pressed Race. With the start, it tells one race from another.
	uint64_t startsAt;     // On the level's clock (LevelClock.h); 0 : in no race.
	uint32_t finishedIn;   // ms after the start; 0 : not yet.
};

struct LevelState
{
	uint32_t hash;         // Its file's (CustomLevel::hash); 0 : in none.
	uint32_t size;         // Its file's too.
	bool     there;        // Not only on the way.
	uint32_t invitation;   // They picked it with nobody in it, and invite the room : a number of its own. 0 : no.
	uint16_t clockRank;    // How long they've been in it, next to the others (LevelClock.cpp); 0 : not known yet.
	RaceNews race;
	char     name[MAX_LEVEL_NAME + 1], author[MAX_LEVEL_AUTHOR + 1];
};

	/// We're on our way to a level (invite : tell the others they can join), there, or in none.
void EnterLevel( const CustomLevel& level, bool invite );
void ArrivedInLevel();
void LeftLevel();

void SetMyClockRank( uint16_t rank );
void SetMyRace( const RaceNews& race );

	/// What we say, and what another player does. False : in none (or not in the room).
bool MyLevelState( LevelState& out );
bool PlayerLevelState( int player, LevelState& out );

	/// The other players in this level or on their way there. Returns how many; ids may be 0.
int PlayersInLevel( uint32_t hash, int ids[] );

	/// The number a custom level goes by where the others expect one of the game's levels
	/// (snapshots, PACKET_INFO), so its players and those in the level it's built on don't
	/// see each other. Never one of the game's own.
uint32_t LevelKey( uint32_t hash );

	/// The name of the level with that key, if someone in the room (or we) said it. 0 : no.
const char* CustomLevelName( uint32_t key );

struct Invitation
{
	int player;
	LevelState level;
	uint32_t age;   // ms.
};

	/// The last one, while its player is still in the level and we aren't.
bool LevelInvitation( Invitation& out );


// For Network.cpp.

void ReceiveLevelPacket( int me, int player, const uint8_t* data, int length, uint32_t now );
void UpdateLevelRoom( int me, uint32_t now );
void ForgetLevelPlayer( int player );
void ResetLevelRoom();

	/// For the files that share the packet : sends one of ours.
void SendLevelPacket( LevelPacket what, const void* data, int length );
