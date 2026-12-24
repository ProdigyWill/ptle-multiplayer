#pragma once


	/// Has the game load a custom level's own place (LevelPlace.h) instead of the ground and
	/// walls of the level it's built on.
void InstallPlaceHooks();

	/// The view a custom level asks for : its sky's color and how far one sees. (Game thread, once
	/// Harry is in it.)
struct CustomLevel;
void ApplyLevelLook( const CustomLevel& level );

	/// The game's own again. (As another level loads.)
void EndLevelLook();
