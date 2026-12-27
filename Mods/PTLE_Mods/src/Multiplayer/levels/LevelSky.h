#pragma once


struct CustomLevel;


// The sky of a level that's a place of its own (LevelFile.h : dome) : one or more of its models,
// round the camera, some of which move : clouds that sway, stars that twinkle, one that falls.

	/// Is that one of the place's models a sky ? (Those are made small, PlaceLoad.cpp.)
bool IsSky( const CustomLevel& level, int model );

	/// As the level begins : the game draws them from then on. backgrounds : the game's, which has them.
void AddSkies( const CustomLevel& level, void* backgrounds );

	/// Once, at the start. False : it isn't the game we know.
bool InstallSkyHook();
