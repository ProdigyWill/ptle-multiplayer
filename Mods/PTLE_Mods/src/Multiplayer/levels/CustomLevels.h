#pragma once

#include <stdint.h>


class EIHarry;
struct IDirect3DDevice9;

struct CustomLevel;
struct LevelFlag;


// Playing a custom level (LevelFile.h : what one is, LevelObjects.h : how the game is made
// to load it).

	/// Reads the level file and goes there. False : the log says what's wrong with it.
bool StartCustomLevel( const char* path );

	/// The custom level Harry is in or on his way to, or 0.
const CustomLevel* PlayingLevel();

	/// The game is loading a level : a different one ends the custom level.
void CustomLevelLoading( uint32_t level );

	/// Every Harry tick : the start, the checkpoints, falls and the finish.
void CustomLevelTick( EIHarry* harry );

	/// Stands him there, facing that way.
void PutHarry( EIHarry* harry, const LevelFlag& at );

	/// Before each thing the game draws in the world : the flags, once a frame.
void DrawLevelFlags( IDirect3DDevice9* dev );
