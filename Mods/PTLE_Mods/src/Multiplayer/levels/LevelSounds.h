#pragma once


class EIHarry;


// The sounds a custom level makes itself : the game's own, whatever level it's built on.

enum LevelSound { SOUND_FLAG, SOUND_TREASURE, SOUND_FINISH };

	/// As a custom level begins : has the game load them, and keep them until it's left.
void LoadLevelSounds();
void ReleaseLevelSounds();

	/// From where Harry is.
void PlayLevelSound( EIHarry* harry, LevelSound sound );

	/// Fewer of them where a level's throwers never stop.
void InstallSoundHooks();
