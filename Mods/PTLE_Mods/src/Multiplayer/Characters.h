#pragma once

#include <stdint.h>
#include <stdio.h>

struct IDirect3DDevice9;
struct IDirect3DTexture9;

static const int CHARACTER_ID_SIZE = 32;

bool ReadSkin( const char* path, const uint8_t* id, uint8_t* data, int* size );
void SuggestSkinName( char (&name)[32], const char* player );
const char* SkinNameError( const char* name );
const char* LibraryError();
const char* InstallSkin( const uint8_t* data, int size, const uint8_t* id, const char* name );
void SkinMenu();
void DoSkinAction();   // What SkinMenu's last button asked for. Called holding the network's lock.
bool SharingCharacter();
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
void ChooseCharacter( const char* name );

#ifdef PTLE_MP_EMBEDTESTS
void ResetCharacterPasses();
void LogCharacterPasses( const char* level );
#endif
