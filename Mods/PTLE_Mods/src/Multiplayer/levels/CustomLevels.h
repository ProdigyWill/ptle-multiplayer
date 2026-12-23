#pragma once

#include <stdint.h>


class EIHarry;
struct IDirect3DDevice9;

struct CustomLevel;
struct LevelFlag;


// Playing a custom level (LevelFile.h : what one is, LevelObjects.h : how the game is made
// to load it).

	/// Reads the level file and goes there. False : the log says what's wrong with it, or
	/// Harry can't go now (no game started yet, dying).
bool StartCustomLevel( const char* path );

	/// Back to its start, the flags as they were at first.
void RestartCustomLevel();

	/// Back to the level he came from (custom levels have no doors).
void LeaveCustomLevel();

	/// The custom level Harry is in or on his way to, or 0.
const CustomLevel* PlayingLevel();

	/// He has been to its finish.
bool LevelFinished();

	/// The game is about to make a level's objects (again : Harry comes back to life in it).
	/// The custom level to put in it, or 0 : one of the game's own, which ends ours.
const CustomLevel* CustomLevelLoading( bool again );

	/// Every Harry tick : the start, the checkpoints, falls and the finish.
void CustomLevelTick( EIHarry* harry );

	/// Stands him there, facing that way.
void PutHarry( EIHarry* harry, const LevelFlag& at );

	/// Before each thing the game draws in the world : the flags, once a frame.
void DrawLevelFlags( IDirect3DDevice9* dev );
