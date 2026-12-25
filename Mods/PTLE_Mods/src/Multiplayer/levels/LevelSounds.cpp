#include "LevelSounds.h"

#include "Multiplayer.h"

#include "ptle/EIHarry.h"
#include "ptle/ESfxManager.h"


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
static void* const PLAY_SOUND      = (void*) 0x473480;    // Does nothing for a sound that isn't loaded.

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
	static const float AS_LOUD_AS_IT_IS = -1.0F;

	if ( !*SFX ) return;
	const void* const what[] = { (void*) SOUNDS[sound], &harry->m_position, *(void* const*) &AS_LOUD_AS_IT_IS, harry };
	void* playing = CallGame( PLAY_SOUND, *SFX, 4, what );
	mp_log( "[LV] Sound %d%s.\n", sound, playing ? "" : " can't be heard" );
}
