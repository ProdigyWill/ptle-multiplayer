#pragma once

#include "Multiplayer.h"

#include <stdint.h>


// One clock for everyone in a custom level. Its moving pieces go by it, so they're at the
// same place for everyone, and a race starts at the same moment.
//
// The players' computers don't agree on the time (a second apart isn't rare). So each in a
// level follows the clock of whoever has been in it longest : they ask what it says, a few
// times, and believe the answer that came back quickest.

	/// ms on it, from any thread. On our own (or offline) : our computer's time.
uint64_t LevelClockMs();

	/// It has been set by the others in our level, or is the one they go by.
bool LevelClockAgreed();


// For LevelRoom.cpp.

void ReceiveClockAsk( int me, int player, const uint8_t* data, int length );
void ReceiveClockAnswer( int me, int player, const uint8_t* data, int length );
void UpdateLevelClock( int me, uint32_t now );
void ResetLevelClock();


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/) : PTLE_MP_CLOCKSHIFT=<ms>, this game's clock is that far off.
extern int g_testClockShift;
#endif
