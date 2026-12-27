#pragma once


struct IDirect3DDevice9;


// What the music tool shows (LevelMusic.h) : the level's places as boxes of light, in the color of
// what plays there, and a list of them all. Drawn with the overlay (Render.cpp's DrawOverlay).

	/// Is there anything ?
bool MusicAreasShown();

void DrawMusicAreas( IDirect3DDevice9* dev, float sw, float sh, float h );
