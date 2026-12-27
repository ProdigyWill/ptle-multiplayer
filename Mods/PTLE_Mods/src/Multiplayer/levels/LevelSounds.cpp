#include "LevelSounds.h"

#include "CustomLevels.h"
#include "LevelFile.h"
#include "LevelObjects.h"
#include "Multiplayer.h"

#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/ESfxManager.h"

#include <Windows.h>


// The game's names for them, in sounds.arc. (Its olympicwin sounds are words, not music.)
static const uint32_t SOUNDS[] = {
	0x02C41B12,    // shaman_buy : something bought, 2 seconds.
	0xCC04DC71,    // treasure_grabbed_sting : an idol picked up, one of three.
	0x1E86B3CC,    // jingle : 7 seconds, with a last chord.
};

static ESfxManager** const SFX = (ESfxManager**) 0x90F0C4;
static void* const SOUND_RESOURCES = (void*) 0x920F48;    // (An EResourceManager.)
static void* const GET_RESOURCE    = (void*) 0x621120;    // Loads it, if it isn't. Once more in use.
static void* const RELEASE         = (void*) 0x6180B0;
static void* const PLAY_SOUND      = (void*) 0x473480;    // Somewhere in the level. Does nothing for a sound that isn't loaded.
static void* const PLAY_AS_IT_IS   = (void*) 0x4733C0;    // Nowhere : as loud as it was made, wherever the camera is.

static void* g_loaded[_countof( SOUNDS )];

// Any of the game's functions that takes up to four things. The registers a caller expects kept
// really are (see CallHarryTick in main.cpp).
static __declspec(naked) void* __stdcall CallGame( void* function, void* self, int count, const void* const* arguments )
{
	__asm {
		push ebp
		mov  ebp, esp
		push ebx
		push esi
		push edi
		mov  ecx, [ebp + 16]
		mov  edx, [ebp + 20]
	next:
		test ecx, ecx
		jz   done
		dec  ecx
		push dword ptr [edx + ecx * 4]
		jmp  next
	done:
		mov  ecx, [ebp + 12]
		call dword ptr [ebp + 8]
		pop  edi
		pop  esi
		pop  ebx
		pop  ebp
		ret  16
	}
}

void LoadLevelSounds()
{
	for ( int i = 0; i < _countof( SOUNDS ); i++ ) {
		const void* const what[] = { (void*) SOUNDS[i], 0, 0 };
		if ( !g_loaded[i] ) g_loaded[i] = CallGame( GET_RESOURCE, SOUND_RESOURCES, 3, what );
	}
}

void ReleaseLevelSounds()
{
	for ( void*& sound : g_loaded ) {
		if ( sound ) CallGame( RELEASE, sound, 0, 0 );
		sound = 0;
	}
}

void PlayLevelSound( EIHarry* harry, LevelSound sound )
{
	static const float ITS_OWN_RANGE = -1.0F;

	if ( !*SFX ) return;
	const void* const what[] = { (void*) SOUNDS[sound], &harry->m_position, *(void* const*) &ITS_OWN_RANGE, harry };
	void* playing = 0;
	if ( sound == SOUND_TREASURE ) {
		// It's only heard for 60 around him : where the camera is, a fifth of it was left. And one time in 256 the
		// game picks none of its three.
		for ( int tries = 0; tries < 3 && !playing; tries++ ) playing = CallGame( PLAY_AS_IT_IS, *SFX, 1, what );
	}
	else playing = CallGame( PLAY_SOUND, *SFX, 4, what );
	mp_log( "[LV] Sound %d%s.\n", sound, playing ? "" : " can't be heard" );
}


// --------------------------------------------------------------------------------
// What falls all the time, and lands : each one's sound as it does (0x55BA10, called when something
// thrown hits something). Under many throwers they're one long noise, so only one now and then is heard.
// (The hits on his shield are other sounds, that come with his animation.)
// --------------------------------------------------------------------------------

static const uint32_t IMPACT_SOUND_CALL = 0x55BC7A;
static const uint32_t COCONUT_LANDS     = 0x252D0DF6;

static void* __fastcall ImpactSoundHook( void* sounds, void*, uint32_t sound, const Vector3f* at, float howFar, void* whose )
{
	static const uint32_t REST_MS[] = { 700, 450, 900, 600 };     // (Not like a clock.)
	static uint32_t playedAt = 0, count = 0;

	const CustomLevel* level = PlayingLevel();
	if ( level && !level->throwers.empty() && sound == COCONUT_LANDS ) {
		if ( GetTickCount() - playedAt < REST_MS[count % _countof( REST_MS )] ) return 0;    // (As for one that's too far off.)
		playedAt = GetTickCount();
		count++;
	}
	return ((void* (__thiscall*)( void*, uint32_t, const Vector3f*, float, void* )) PLAY_SOUND)( sounds, sound, at, howFar, whose );
}

void InstallSoundHooks()
{
	if ( IsCallTo( IMPACT_SOUND_CALL, PLAY_SOUND ) ) injector::MakeCALL( IMPACT_SOUND_CALL, &ImpactSoundHook );
}
