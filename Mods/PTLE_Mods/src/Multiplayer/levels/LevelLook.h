#pragma once


class EIHarry;
struct CustomLevel;


// How a custom level looks and sounds, as far as it isn't its ground and pieces : its sky, its
// fog, how far one sees, its music (LevelFile.h : sky, far, dome, fog, mood, music).

	/// Once Harry is in it, and then every tick. (atOnce : he was put somewhere else.)
void LevelLookTick( const CustomLevel& level, EIHarry* harry, bool atOnce );

	/// The game's own look again. (As another level loads.)
void EndLevelLook();

	/// Once, at the start.
void InstallLookHooks();
