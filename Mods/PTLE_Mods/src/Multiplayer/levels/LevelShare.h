#pragma once

#include "LevelFile.h"
#include "Multiplayer.h"

#include <stdint.h>


// Getting a custom level from the player who's in it, and giving ours to whoever asks.
// Only the level we're in is given, and only its text : no file name is ever sent.

	/// Joins the players in a level : goes there if we have it, gets it from them first if
	/// not. (Menu.)
void JoinLevel( uint32_t hash );

struct LevelDownload
{
	bool on;
	int  percent;
	char name[MAX_LEVEL_NAME + 1];
	char error[128];   // Why the last one failed; empty : it didn't.
};
void GetLevelDownload( LevelDownload& out );
void CancelLevelDownload();
void ForgetDownloadError();

	/// The level to give (0 : none).
void OfferLevel( const CustomLevel* level );


// For LevelRoom.cpp.

void ReceiveLevelRequest( int me, int player, const uint8_t* data, int length );
void ReceiveLevelData( int player, const uint8_t* data, int length, uint32_t now );
void UpdateLevelShare( uint32_t now );
void ResetLevelShare();


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

static const int LEVEL_CHUNK = 1280;
	/// Asks for a level as JoinLevel does, from a player who isn't there : the test hands over the data itself.
void TestDownload( const char* name, uint32_t hash, uint32_t size );
extern volatile long g_testSpoilChunks;   // This many of the next chunks we give have a wrong byte.

#endif
