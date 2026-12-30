#pragma once

#include <stdint.h>
#include <stdio.h>

struct IDirect3DDevice9;
struct IDirect3DTexture9;

static const int CHARACTER_ID_SIZE = 32;
static const int MAX_SKIN_NAME = 31;   // Without .skin.

bool ReadSkin( const char* path, const uint8_t* id, uint8_t* data, int* size );
	/// What a skin's name may have (letters, numbers, spaces, - and _), out of any bytes.
void CleanSkinName( const char* in, int length, char (&out)[MAX_SKIN_NAME + 1] );
	/// A free name for a download : what its owner calls it (theirs), else "From <player>".
void SuggestSkinName( char (&name)[MAX_SKIN_NAME + 1], const char* theirs, const char* player );
const char* SkinNameError( const char* name );
const char* LibraryError();
const char* InstallSkin( const uint8_t* data, int size, const uint8_t* id, const char* name );
void SkinMenu();
void DoSkinAction();   // What SkinMenu's last button asked for. Called holding the network's lock.
bool SharingCharacter();
	/// The name of the skin we share, or 0 : not the one chosen, which may have just changed.
const char* SharedSkinName();
void ResetSharing();
void ForgetTransfer( int player );
void ReceiveSkin( int me, int player, uint32_t serial, const uint8_t* data, int size, uint32_t now );
void UpdateTransfers( int me, uint32_t now );

const uint8_t* CharacterId();
const char* FindCharacter( const uint8_t* id );
bool CheckCharacterFile( FILE* file, const char* path );

void FindCharacters( const char* config, bool autotest, const char* instance );
void CharacterMenu();
bool CharacterLoadFailed();
bool DrawCharacter( IDirect3DDevice9* dev );
bool SetModelTexture( IDirect3DDevice9* dev, IDirect3DTexture9* texture );

const char* CharacterPath();
const char* CharacterName();
const char* CharacterNameAt( const char* path );   // path : CharacterPath's, as it was given.
void ChooseCharacter( const char* name );

#ifdef PTLE_MP_EMBEDTESTS
bool TestCopySkin( const char* name );   // The one worn, saved again under another name.
void ResetCharacterPasses();
void LogCharacterPasses( const char* level );
#endif
