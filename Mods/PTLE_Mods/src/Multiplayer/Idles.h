#pragma once

#include <stdint.h>


// Harry's state machine (EIHarry, see Idles.cpp).
static const uint32_t HARRY_STATE      = 0x3DC;   // short : his state (0 : idle, 1 to 7 : its variations).
static const uint32_t HARRY_STATE_TIME = 0x3D0;   // float : seconds in it.
static const uint32_t HARRY_IDLE_BORED = 0x3D4;   // float : idle this long, he plays a variation.

static const int HARRY_STATE_IDLE = 0;
static const int HARRY_LAST_IDLE_VARIATION = 7;   // 1 to 7 : idlezen to idletired.


	/// The game never picks one of Harry's idle variations (a dance, scratching his
	/// butt...) after he's stood still a while : he keeps his plain idle.
void InstallNoIdleVariations();
