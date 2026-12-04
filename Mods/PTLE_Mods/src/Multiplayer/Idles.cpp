#include "Idles.h"

#include "Multiplayer.h"

#include "injector/injector.hpp"

#include <string.h>


// --------------------------------------------------------------------------------
// Harry's idle variations : standing still about 20 seconds, Harry plays one of
// five at random (idledance, idlestartle, idlescratch, idlebit, idledance2; his
// states 1 to 7 are the variations), then he's back to idle. Not with the
// Multiplayer mod : he keeps his plain idle. Emotes play their clips themselves,
// and puppets are Evil Harries (another state machine), so neither is touched.
//
// Idle's logic (0x4D1DA0) : entering idle, the time to get bored is set (Harry
// +0x3D4 = 20 + up to 2 seconds); once his time in the state (+0x3D0) gets there,
// a variation is picked at random (weights at 0x8EDF54, states at 0x8EDF3C) and he
// goes into it. That test's jump (jne, when not bored yet) becomes a plain jmp to
// the same place, so the game always carries on as if he weren't bored yet.
// --------------------------------------------------------------------------------


static const uint32_t IDLE_BORED_TEST = 0x4D1F19;   // jne 0x4D1FFB : not bored yet.

void InstallNoIdleVariations()
{
	static const uint8_t ORIGINAL[6] = { 0x0F, 0x85, 0xDC, 0x00, 0x00, 0x00 };   // jne 0x4D1FFB.
	static const uint8_t PATCHED[6]  = { 0xE9, 0xDD, 0x00, 0x00, 0x00, 0x90 };   // jmp 0x4D1FFB, nop.

	if ( memcmp( (void*) IDLE_BORED_TEST, ORIGINAL, sizeof(ORIGINAL) ) != 0 ) {
		mp_log( "[MP] Harry's idle code isn't what we expect : he keeps his idle variations.\n" );
		return;
	}
	injector::WriteMemoryRaw( IDLE_BORED_TEST, PATCHED, sizeof(PATCHED), true );
}
