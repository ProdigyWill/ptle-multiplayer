#pragma once

#include <stdint.h>


class EIHarry;

struct CustomLevel;
struct LevelFlag;


// Playing a custom level (LevelFile.h : what one is, LevelObjects.h : how the game is made
// to load it).
//
// Note : all of it is for the game's own thread (Harry's tick). The menu runs on the one
// that draws : it asks with AskForLevel, and the next tick does it.

enum LevelRequest
{
	LEVEL_NOTHING,
	LEVEL_START,     // The file. If nobody is in that level yet, the room is invited to it.
	LEVEL_JOIN,      // The file, because others are in it : no invitation.
	LEVEL_RESTART,
	LEVEL_LEAVE,
	LEVEL_RACE,      // Everyone in it back to the start, for a race (LevelRace.h).
};

	/// From any thread (path : the file, for LEVEL_START and LEVEL_JOIN).
void AskForLevel( LevelRequest request, const char* path = "" );

	/// Reads the level file and goes there. False : the log says what's wrong with it, or
	/// Harry can't go now (no game started yet, dying).
bool StartCustomLevel( const char* path, bool invite = false );

	/// Back to its start, the flags as they were at first.
void RestartCustomLevel();

	/// Back to the level he came from (custom levels have no doors).
void LeaveCustomLevel();

	/// The custom level Harry is in or on his way to, or 0.
const CustomLevel* PlayingLevel();

	/// The level Harry is in, for the other players. crc : what the game says. In a custom
	/// level it's that level's own number (LevelKey) : the game's is the one it's built on.
	/// 0 : on his way to one.
uint32_t LevelForTheOthers( uint32_t crc );

	/// He has been to its finish.
bool LevelFinished();

	/// The game is about to make a level's objects (again : Harry comes back to life in it).
	/// The custom level to put in it, or 0 : one of the game's own, which ends ours.
const CustomLevel* CustomLevelLoading( bool again );

	/// The game is about to load a level's file, before its objects : the custom level it's for, or 0.
const CustomLevel* CustomLevelAboutToLoad();

	/// Every Harry tick : the start, the checkpoints, falls and the finish.
void CustomLevelTick( EIHarry* harry );

	/// Stands him there, facing that way.
void PutHarry( EIHarry* harry, const LevelFlag& at );

	/// Puts the camera behind him there, looking his way, at once.
void PlaceCamera( const LevelFlag& at );
