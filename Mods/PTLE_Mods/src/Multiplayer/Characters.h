#pragma once

struct IDirect3DDevice9;
struct IDirect3DTexture9;

void FindCharacters( const char* config, bool autotest );
void CharacterMenu();
bool CharacterLoadFailed();
bool DrawCharacter( IDirect3DDevice9* dev );
bool SetModelTexture( IDirect3DDevice9* dev, IDirect3DTexture9* texture );

const char* CharacterPath();
const char* CharacterName();
void ChooseCharacter( const char* name );
