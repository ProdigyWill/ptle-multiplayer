#pragma once


// The menu's Custom levels page (F1) : the level files found, start one, leave it.

	/// The folder they're in (config\Multiplayer\Levels); called once, at the start.
void SetLevelsFolder( const char* config, bool autotest );

void LevelsPage();

	/// The page isn't shown : its files are read again the next time it is.
void LevelsPageClosed();
