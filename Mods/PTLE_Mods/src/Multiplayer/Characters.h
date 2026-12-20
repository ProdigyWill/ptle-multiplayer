#pragma once

#include <stdint.h>
#include <stdio.h>

struct IDirect3DDevice9;
struct IDirect3DTexture9;

static const int CHARACTER_ID_SIZE = 32;

const uint8_t* CharacterId();
const char* FindCharacter( const uint8_t* id );
bool CheckCharacterFile( FILE* file, const char* path );

void FindCharacters( const char* config, bool autotest );
void CharacterMenu();
bool CharacterLoadFailed();
bool DrawCharacter( IDirect3DDevice9* dev );
bool SetModelTexture( IDirect3DDevice9* dev, IDirect3DTexture9* texture );

const char* CharacterPath();
const char* CharacterName();
void ChooseCharacter( const char* name );
