#pragma once

// The look of everything the mod draws over the game : its colors, and the pieces
// the menu and the HUD share (panels, keycaps, pills, the players' avatars, icons).
// Drawn with the overlay, between OverlayBegin and OverlayEnd.

#include <stdint.h>


// Colors (ARGB). Dark panels with a green tint, warm white text, and one accent :
// the amber of the game's own HUD.
static const uint32_t UI_PANEL_TOP    = 0xF41B211E;
static const uint32_t UI_PANEL_BOTTOM = 0xF4111513;
static const uint32_t UI_HUD_TOP      = 0xD91B211E;   // The panels over the game while playing : see-through a little.
static const uint32_t UI_HUD_BOTTOM   = 0xD9111513;
static const uint32_t UI_EDGE         = 0x1FFFFFFF;   // A panel's outline.
static const uint32_t UI_SIDEBAR      = 0x2E000000;
static const uint32_t UI_CARD         = 0x0CFFFFFF;   // Rows grouped together.
static const uint32_t UI_CARD_EDGE    = 0x0FFFFFFF;
static const uint32_t UI_HAIRLINE     = 0x12FFFFFF;
static const uint32_t UI_FIELD        = 0x17FFFFFF;   // Under a value that can change (a field, a stepper's arrows).
static const uint32_t UI_FIELD_STRONG = 0x2EFFFFFF;
static const uint32_t UI_TEXT         = 0xFFF3F0E8;
static const uint32_t UI_TEXT_DIM     = 0xFFA4ABA3;
static const uint32_t UI_TEXT_FAINT   = 0xFF6D756E;
static const uint32_t UI_ACCENT       = 0xFFF4B740;
static const uint32_t UI_ACCENT_SOFT  = 0x24F4B740;   // A selected row.
static const uint32_t UI_ON_ACCENT    = 0xFF241A06;   // Text on the accent.
static const uint32_t UI_GOOD         = 0xFF6CD38B;
static const uint32_t UI_WARN         = 0xFFFFA24A;
static const uint32_t UI_BAD          = 0xFFFF6B5E;
static const uint32_t UI_INFO         = 0xFF6AB7FF;
static const uint32_t UI_SHADOW       = 0x8C000000;
static const uint32_t UI_BACKDROP     = 0x66000000;   // Over the game, behind the menu.

// The icons the menu's pages have.
enum UiIcon
{
	ICON_NONE,
	ICON_PLAYERS,
	ICON_MODES,
	ICON_APPEARANCE,
	ICON_DISPLAY,
	ICON_EMOTES,
	ICON_CONTROLS,
	ICON_CONNECTION,
	ICON_INFO,
};

// color, its alpha multiplied by alpha.
uint32_t UiAlpha( uint32_t color, float alpha );
// color, a part of the way (t) to another.
uint32_t UiMix( uint32_t from, uint32_t to, float t );

// Each player's own color : their avatar, their name tag's dot.
uint32_t PlayerColor( int id );

// A panel : its shadow, its gradient and its outline. hud : over the game while playing.
void UiPanel( float x, float y, float w, float h, float radius, bool hud );

// A key's name in a little key (FONT_SMALL), its left at x, its middle at midY;
// returns its width (UiKeycapWidth : without drawing it).
float UiKeycap( float x, float midY, const char* key, uint32_t color = UI_TEXT );
float UiKeycapWidth( const char* key );
// Keys and what they do : "Esc : close    Tab : next page" (each "key : what", four
// spaces between them), the keys as keycaps. Returns the width (UiKeysWidth : without
// drawing it).
float UiKeys( float x, float midY, const char* keys, uint32_t labelColor );
float UiKeysWidth( const char* keys );

// A little rounded label (FONT_SMALL), its left at x; returns its width.
float UiPill( float x, float midY, const char* text, uint32_t fill, uint32_t textColor );
float UiPillWidth( const char* text );

// A player's avatar : a circle in their color with their name's first letter.
void UiAvatar( float cx, float cy, float radius, int id, const char* name );

// An icon, size pixels across, centred on cx, cy.
void UiIcon( int icon, float cx, float cy, float size, uint32_t color );

	/// A closed padlock, centred on cx, cy.
void UiPadlock( float cx, float cy, float size );
	/// A compass, its needle up (a prop that keeps its facing), centred on cx, cy.
void UiCompass( float cx, float cy, float size );

// A chevron pointing left (0), right (1), up (2) or down (3).
void UiChevron( float cx, float cy, float size, int direction, float thickness, uint32_t color );

// A connection's strength : four bars, lit up to bars (0 - 4), their bottom at y.
void UiSignal( float x, float bottom, float height, int bars, uint32_t color );
