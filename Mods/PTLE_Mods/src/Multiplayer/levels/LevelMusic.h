#pragma once

#include "LevelFile.h"

#include "ptle/math/Vector3f.h"

#include <stdint.h>

#include <string>
#include <vector>


class EIHarry;


// The music of a custom level, and the tool for whoever makes one : it shows in the level
// where which music plays, and another track can be tried in each place. What's chosen is kept
// in config\Multiplayer\Music choices.ini. The level's file isn't changed : it would be another
// level for everyone else.
//
// Note : the game ticks on one thread and draws on another. The tool's own copy of the level's
// places is behind a lock, and any thread may use what's here.

enum MusicTool
{
	MUSIC_TOOL_OFF,        // The level's own music.
	MUSIC_TOOL_CHOICES,    // What was chosen plays, and nothing's shown.
	MUSIC_TOOL_SHOWN,      // The same, with the places, and keys to choose.
	NUM_MUSIC_TOOLS,
};

struct MusicArea
{
	LevelBox    box;
	bool        anywhere;        // It has none : the level's own music, wherever there's nothing else.
	bool        there;           // Some are only there once something has happened.
	std::string name;
	uint32_t    own, chosen;     // Tracks. Chosen 0 : none.

	uint32_t Plays() const { return chosen ? chosen : own; }
};

struct MusicView
{
	std::vector<MusicArea> areas;
	int      here;               // Which one he's in.
	Vector3f harry;
	uint32_t playing;            // What the game plays now (it changes a moment after him).
};

	/// Is there anything to show ? Only in builds of a version that isn't out yet (MP_VERSION has
	/// a - in it), in a level that brings its own music.
bool MusicToolOffered();

MusicTool GetMusicTool();
void SetMusicTool( MusicTool tool );

	/// The places as they are now. False : the tool is off, or there are none.
bool GetMusicView( MusicView& view );

	/// The game's tracks, music first, then what's only heard in its cutscenes. The names are the
	/// game's own (data\audiostr.arc).
struct MusicTrack { uint32_t crc; const char* name; const char* heardIn; };
int NumMusicTracks();
const MusicTrack& GetMusicTrack( int index );
int FindMusicTrack( uint32_t crc );      // -1 : it isn't one.

	/// The next track (1) or the one before (-1) for where he is, or one of them by its number; and the
	/// level's own again.
void StepMusic( int step );
void ChooseMusic( int track );
void ForgetMusicChoice();

	/// A key was pressed while playing : [ ] and Backspace, while the places are shown.
void MusicToolKey( int vk );

	/// Every tick : what's to play where he is. mood : which of the level's he's in (-1 : none).
uint32_t MusicHere( const CustomLevel& level, EIHarry* harry, int mood );

	/// Another level loads.
void ForgetMusicAreas();

	/// Once, at the start : where the choices are kept. (An autotest has its own, made afresh.)
void SetMusicChoicesFile( const char* config, bool autotest );
