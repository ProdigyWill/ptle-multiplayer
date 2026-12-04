#include "Characters.h"

#include "Multiplayer.h"

#include "../PlayAsAnyone/PlayAsAnyoneApi.h"

#include "ptle/EICharacter.h"

#include <Windows.h>


// --------------------------------------------------------------------------------
// PlayAsAnyone. Gizmod 0.3 has no way for mods to find each other, so it's looked up
// by its file name once every mod is loaded. Without it (or with one that doesn't
// serve our version of its API), there are no characters : players wearing one are
// shown as Harry, as by an older version of the mod.
// --------------------------------------------------------------------------------
static const PlayAsAnyoneApi* g_paa = 0;
uint32_t g_myWornCharacter = 0;   // The one Harry wears now : what the others are told.

void FindPlayAsAnyone()
{
	static bool looked = false;
	if ( looked ) return;
	looked = true;

	HMODULE module = GetModuleHandleA( "PlayAsAnyone.asi" );
	GetPlayAsAnyoneApiFunc get = module ? (GetPlayAsAnyoneApiFunc) GetProcAddress( module, PLAYASANYONE_API_EXPORT ) : 0;
	g_paa = get ? get( PLAYASANYONE_API_VERSION ) : 0;
	if ( g_paa && g_paa->size < (int) sizeof(PlayAsAnyoneApi) ) g_paa = 0;   // (Can't be, for version 1.)

	if ( g_paa ) mp_log( "[MP] PlayAsAnyone found (API version %d, %d characters).\n", g_paa->version, g_paa->CharacterCount() );
	else if ( module ) mp_log( "[MP] PlayAsAnyone is installed, but doesn't serve version %d of its API : no characters.\n", PLAYASANYONE_API_VERSION );
	else mp_log( "[MP] No PlayAsAnyone : no characters.\n" );
}

bool HavePlayAsAnyone()
{
	return g_paa != 0;
}

int CharacterCount()
{
	return g_paa ? g_paa->CharacterCount() : 0;
}

uint32_t CharacterAt( int index )
{
	const PaaCharacter* c = g_paa ? g_paa->GetCharacter( index ) : 0;
	return c ? c->modelCRC : 0;
}

const char* CharacterName( uint32_t model )
{
	const PaaCharacter* c = (g_paa && model) ? g_paa->FindCharacter( model ) : 0;
	return c ? c->name : 0;
}

int CharacterBones( uint32_t model )
{
	const PaaCharacter* c = (g_paa && model) ? g_paa->FindCharacter( model ) : 0;
	return c ? c->numBones : 0;
}

uint32_t ChosenCharacter()
{
	return g_paa ? g_paa->HarryCharacter() : 0;
}

void ChooseCharacter( uint32_t model )
{
	if ( g_paa && model != g_paa->HarryCharacter() ) {
		bool ok = g_paa->SetHarryCharacter( model );
		mp_log( "[MP] Character chosen : %s%s.\n", model ? CharacterName( model ) : "none (Harry)", ok ? "" : " (REFUSED)" );
	}
}

uint32_t WornCharacter( EICharacter* c )
{
	return (c && CharacterBones( c->m_modelCRC )) ? c->m_modelCRC : 0;
}

bool DressCharacter( EICharacter* who, uint32_t model )
{
	return g_paa ? g_paa->DressCharacter( who, model ) : model == 0;
}

void BeginCharacterRender( EICharacter* who )
{
	if ( g_paa ) g_paa->BeginRender( who );
}

void EndCharacterRender( EICharacter* who )
{
	if ( g_paa ) g_paa->EndRender( who );
}
