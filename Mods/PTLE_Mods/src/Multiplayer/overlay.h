#pragma once

// Text and shapes drawn on top of the game's frame, right before it's presented
// (the menu, name tags, the player list...). The fonts are drawn once with GDI into
// a texture alongside the role icons. Shapes are screen-space triangles,
// their edges smoothed over a pixel. Everything is drawn in the order it was asked
// for. The game's Direct3D state is saved and put back around the drawing.

#include <d3d9.h>
#include <stdint.h>
#include <stddef.h>


// The fonts, their sizes relative to the text height given to OverlayBegin.
enum OverlayFont
{
	FONT_BODY,    // Rows, names (semibold).
	FONT_BOLD,    // Labels that stand out.
	FONT_SMALL,   // Descriptions, captions (0.8 of the text height).
	FONT_TITLE,   // A page's title (1.4).
	FONT_HUGE,    // A race's countdown and places (4). Only HUGE_CHARS (overlay.cpp).
	FONT_COUNT,
};

// A few symbols, in strings like any other character ("Room" OVERLAY_DOT "3 players").
#define OVERLAY_DOT   "\x80"   // A middle dot.
#define OVERLAY_LEFT  "\x81"   // Arrows.
#define OVERLAY_RIGHT "\x82"
#define OVERLAY_UP    "\x83"
#define OVERLAY_DOWN  "\x84"
#define OVERLAY_DASH  "\x85"   // An en dash.
#define OVERLAY_ELLIPSIS "\x86"

// Starts drawing on this frame (false : nothing can be drawn, skip the rest).
// textHeight : pixels, FONT_BODY's size. The current font is FONT_BODY.
bool OverlayBegin( IDirect3DDevice9* dev, float textHeight );

// The font the next text is measured and drawn in.
void OverlaySetFont( int font );
int OverlayGetFont();

// Every color drawn from now on has its alpha multiplied by this (1 : as given).
void OverlaySetAlpha( float alpha );

// Nothing is drawn above top or below bottom from now on (no arguments : anywhere again).
void OverlaySetClip( float top = 0.0F, float bottom = 0.0F );

// Width of a text in pixels, in the current font.
float OverlayTextWidth( const char* text );
// The current font's size (pixels), and the height of a line of it.
float OverlayFontSize();
float OverlayLineHeight();

// text, cut short with "..." to fit maxW pixels (in the current font).
void OverlayFitText( const char* text, float maxW, char* out, size_t size );

// ARGB colors. OverlayText : y is the top of the line, the text gets a soft shadow.
// OverlayTextMid : y is the middle of the capitals (for centring text on a row), no
// shadow (for text on a panel).
void OverlayText( float x, float y, const char* text, uint32_t color );
void OverlayTextMid( float x, float y, const char* text, uint32_t color );

// The four cells in RoleIcons.bmp, in reading order.
enum OverlayRole { ROLE_ICON_SEEKER, ROLE_ICON_HUNTER, ROLE_ICON_HIDER, ROLE_ICON_PROP };

	/// Draw the role at x, y. False if the bitmap is missing (show the role name).
bool OverlayRoleIcon( OverlayRole role, float x, float y, float size );

// Shapes, their edges smoothed. radius : of the corners (0 : square; half the
// height : a pill or a circle).
void OverlayRect( float x, float y, float w, float h, uint32_t color );
void OverlayRoundRect( float x, float y, float w, float h, float radius, uint32_t color );
void OverlayRoundRectGradient( float x, float y, float w, float h, float radius, uint32_t top, uint32_t bottom );
void OverlayRoundRectOutline( float x, float y, float w, float h, float radius, float thickness, uint32_t color );
void OverlayCircle( float cx, float cy, float radius, uint32_t color );
void OverlayCircleOutline( float cx, float cy, float radius, float thickness, uint32_t color );
void OverlayLine( float x0, float y0, float x1, float y1, float thickness, uint32_t color );
void OverlayTriangle( float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color );
// A soft shadow under a box : darkest under it, fading out over blur pixels.
void OverlayShadow( float x, float y, float w, float h, float radius, float blur, uint32_t color );
// A ring's piece, angles in radians from the top, clockwise.
void OverlaySector( float cx, float cy, float r0, float r1, float a0, float a1, uint32_t color );

// What's drawn after a mark can be put behind what was drawn before it : for a box
// whose size is known only once what's in it is drawn. Draw the contents, then the
// box, then OverlayMoveBehind( mark, where the box began ).
size_t OverlayMark();
void OverlayMoveBehind( size_t mark, size_t from );

// Draws what was queued and restores the game's state.
void OverlayEnd();

// The viewport's size (valid between Begin and End).
void OverlayScreenSize( float* w, float* h );
