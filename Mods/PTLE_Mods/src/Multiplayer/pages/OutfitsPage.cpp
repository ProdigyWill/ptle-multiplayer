#include "pages/Pages.h"

#include "Multiplayer.h"
#include "Network.h"
#include "MenuPages.h"
#include "Outfits.h"

#include <Windows.h>

#include <string.h>


static const char MENU_OUTFIT_DESC[] =
	"What you look like, to you and to the others. Default : jungle or snowy clothes, as the area has them. "
	"Harry : always the jungle clothes.";

// The outfit, and Retro Harry's colors when he's the one.
void OutfitsPage()
{
	static const int ORDER[NUM_OUTFITS + 1] = { OUTFIT_DEFAULT, 0, SNOWY_OUTFIT, 1, 2, RETRO_OUTFIT };   // Default, Harry, Snowy Harry, Nicole, Native, Retro Harry.
	static const char* names[NUM_OUTFITS + 1];
	int choice = 0;
	for ( int i = 0; i <= NUM_OUTFITS; i++ ) {
		names[i] = ORDER[i] < 0 ? "Default" : OUTFITS[ORDER[i]].name;
		if ( ORDER[i] == g_myOutfit ) choice = i;
	}
	if ( g_menu.Choice("Outfit", &choice, names, NUM_OUTFITS + 1, MENU_OUTFIT_DESC) ) {
		ChangeMyOutfit( ORDER[choice] );
		SaveSettings();
	}
	if ( g_myOutfit == OUTFIT_DEFAULT && g_myWornOutfit == SNOWY_OUTFIT ) g_menu.Info( "", "Snowy clothes, in this area", Menu::DIM );
	if ( g_myOutfit == RETRO_OUTFIT ) {
		// A row of ready colours per part (the first is the game's own), and sliders for any other.
		static const uint8_t READY[][3] = { { 220, 50, 40 }, { 240, 140, 30 }, { 240, 215, 60 }, { 60, 190, 220 }, { 50, 100, 220 },
			{ 150, 80, 200 }, { 240, 120, 180 }, { 245, 245, 245 }, { 130, 130, 130 }, { 30, 30, 30 } };
		static const int NUM_READY = sizeof(READY) / sizeof(READY[0]);
		static int editing = RETRO_SHIRT;
		bool changed = false;
		g_menu.Section( "Retro Harry's colors" );
		for ( int part = 0; part < RETRO_PARTS; part++ ) {
			uint32_t swatches[NUM_READY + 1];
			int index = -1;
			for ( int i = 0; i <= NUM_READY; i++ ) {
				const uint8_t* c = i == 0 ? RETRO_DEFAULT[part] : READY[i - 1];
				swatches[i] = (c[0] << 16) | (c[1] << 8) | c[2];
				if ( memcmp( c, g_myColors[part], 3 ) == 0 ) index = i;
			}
			if ( g_menu.Swatches( RETRO_PART_NAMES[part], &index, swatches, NUM_READY + 1,
				"Left / Right or a click : pick a color (the first is the game's own). Everyone sees it straight away." ) && index >= 0 ) {
				memcpy( g_myColors[part], index == 0 ? RETRO_DEFAULT[part] : READY[index - 1], 3 );
				editing = part;
				changed = true;
			}
		}
		g_menu.Choice( "Mix a color for", &editing, RETRO_PART_NAMES, RETRO_PARTS, "Which part the color and the sliders below change." );
		changed |= g_menu.Colour( "Color", g_myColors[editing],
			"Enter : type a hex code (#DC3228) or red, green, blue (220, 50, 40). Ctrl + V pastes one, Ctrl + C copies this one." );

		static const char* const CHANNELS[3] = { "Red", "Green", "Blue" };
		for ( int ch = 0; ch < 3; ch++ ) {
			int v = g_myColors[editing][ch];
			if ( g_menu.Slider(CHANNELS[ch], &v, 0, 255, 5, "Left / Right, or click and drag.") ) {
				g_myColors[editing][ch] = (uint8_t) v;
				changed = true;
			}
		}
		if ( g_menu.Action("Reset colors to default", "Retro Harry's own colors, for all four parts.", true) ) {
			memcpy( g_myColors, RETRO_DEFAULT, sizeof(g_myColors) );
			changed = true;
		}
		if ( changed ) {
			g_lastInfoSent = 0;   // The others hear about it now.
			SaveSettings();
		}
	}
}
