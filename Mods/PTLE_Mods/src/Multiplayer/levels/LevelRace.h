#pragma once

#include <stdint.h>


class EIHarry;
struct CustomLevel;


// Racing through a custom level. Anyone in it can start a race : everyone there is put at
// the start, held through 3, 2, 1 and let go at the same moment (LevelClock.h). There's no
// time shown, only who came in where.
//
// A race is who started it and when (RaceNews, in what each player says about their level),
// repeated by all who are in it. Of two started at once, the later one counts for everyone.

	/// Asked for in the menu : starts one. (Game's thread, as RaceTick.) False : not now.
bool StartRace();

	/// Every Harry tick in a custom level. True : a race begins, put him at the start.
bool RaceTick( EIHarry* harry );

	/// The countdown runs : the game gets no keys or buttons. (Any thread.)
bool HeldAtStart();

	/// He's at the finish.
void FinishRace();

	/// Another level, another room, or he left it.
void LeaveRace();

	/// Where he stands : beside the others, as far as there's ground.
void RaceStartPlace( const CustomLevel& level, EIHarry* harry, float position[3] );


// What to show, from any thread.

static const int MAX_RACERS = 8;

struct RaceView
{
	bool on;            // We're in one.
	uint64_t startsAt;  // Tells one from the next.
	int  toStart;       // ms (negative : it began that long ago).
	int  myPlace;       // 0 : we haven't finished, or it isn't known yet (a faster one heard of late changes it)...
	uint32_t placedAt;  // ...and since when it is (GetTickCount).
	int  running;       // How many haven't finished.
	int  finished;
	char order[MAX_RACERS][32];   // Who has, the first first.
};
void GetRace( RaceView& out );

	/// "1st", "2nd"...
const char* PlaceName( int place );
