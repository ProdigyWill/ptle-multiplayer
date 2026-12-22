#include "ui.h"

#include "overlay.h"

#include <ctype.h>
#include <math.h>
#include <string.h>


uint32_t UiAlpha( uint32_t color, float alpha )
{
	if ( alpha >= 1.0F ) return color;
	if ( alpha <= 0.0F ) return color & 0x00FFFFFF;
	return (color & 0x00FFFFFF) | ((uint32_t) (((color >> 24) & 0xFF) * alpha + 0.5F) << 24);
}

uint32_t UiMix( uint32_t from, uint32_t to, float t )
{
	if ( t <= 0.0F ) return from;
	if ( t >= 1.0F ) return to;
	uint32_t out = 0;
	for ( int s = 0; s < 32; s += 8 ) {
		float a = (float) ((from >> s) & 0xFF), b = (float) ((to >> s) & 0xFF);
		out |= (uint32_t) (a + (b - a) * t + 0.5F) << s;
	}
	return out;
}

uint32_t PlayerColor( int id )
{
	static const uint32_t COLORS[8] = { 0xFFF4B740, 0xFF4FD1C5, 0xFFFF7A6B, 0xFFA78BFA, 0xFFA3E635, 0xFF60A5FA, 0xFFF472B6, 0xFFFB923C };
	return COLORS[((id % 8) + 8) % 8];
}

void UiPanel( float x, float y, float w, float h, float radius, bool hud )
{
	float blur = floorf( radius * (hud ? 0.8F : 1.6F) + 6.0F );
	if ( hud && blur > 24.0F ) blur = 24.0F;
	OverlayShadow( x, y + blur * 0.35F, w, h, radius, blur, hud ? 0x59000000 : UI_SHADOW );
	OverlayRoundRectGradient( x, y, w, h, radius, hud ? UI_HUD_TOP : UI_PANEL_TOP, hud ? UI_HUD_BOTTOM : UI_PANEL_BOTTOM );
	OverlayRoundRectOutline( x, y, w, h, radius, 1.0F, UI_EDGE );
}



// --------------------------------------------------------------------------------
// Keycaps and pills.
// --------------------------------------------------------------------------------

// The font is FONT_SMALL inside them; the caller's is put back.
struct SmallFont
{
	int was;
	SmallFont() : was( OverlayGetFont() ) { OverlaySetFont( FONT_SMALL ); }
	~SmallFont() { OverlaySetFont( was ); }
};

static float KeycapHeight() { return floorf( OverlayFontSize() * 1.55F ); }

float UiKeycapWidth( const char* key )
{
	SmallFont smallFont;
	float h = KeycapHeight(), w = OverlayTextWidth( key ) + floorf( OverlayFontSize() * 0.9F );
	return w > h ? floorf( w ) : h;
}

float UiKeycap( float x, float midY, const char* key, uint32_t color )
{
	float w = UiKeycapWidth( key );
	SmallFont smallFont;
	float h = KeycapHeight(), y = floorf( midY - h * 0.5F ), r = floorf( h * 0.28F );
	OverlayRoundRect( x, y + 2.0F, w, h, r, 0x59000000 );   // Its side, under it.
	OverlayRoundRectGradient( x, y, w, h, r, 0x33FFFFFF, 0x24FFFFFF );
	OverlayRoundRectOutline( x, y, w, h, r, 1.0F, 0x1AFFFFFF );
	OverlayTextMid( floorf( x + (w - OverlayTextWidth( key )) * 0.5F ), floorf( midY ), key, color );
	return w;
}

// Each "key : what" of a keys line, in turn.
static const char* NextKey( const char* s, char* key, size_t keySize, char* label, size_t labelSize )
{
	while ( *s == ' ' ) s++;
	if ( !*s ) return 0;
	const char* end = strstr( s, "    " );
	size_t n = end ? (size_t) (end - s) : strlen( s );
	char part[128];
	if ( n >= sizeof(part) ) n = sizeof(part) - 1;
	memcpy( part, s, n );
	part[n] = 0;
	char* sep = strstr( part, " : " );
	if ( sep ) {
		*sep = 0;
		strncpy_s( key, keySize, part, _TRUNCATE );
		strncpy_s( label, labelSize, sep + 3, _TRUNCATE );
	}
	else {
		key[0] = 0;
		strncpy_s( label, labelSize, part, _TRUNCATE );
	}
	return s + n;
}

static float Keys( float x, float midY, const char* keys, uint32_t labelColor, bool draw )
{
	SmallFont smallFont;
	const float size = OverlayFontSize(), start = x;
	char key[64], label[96];
	bool first = true;
	for ( const char* s = keys; (s = NextKey( s, key, sizeof(key), label, sizeof(label) )) != 0; ) {
		if ( !first ) x += floorf( size * 1.3F );
		first = false;
		if ( key[0] ) {
			x += draw ? UiKeycap( x, midY, key ) : UiKeycapWidth( key );
			x += floorf( size * 0.45F );
		}
		if ( draw ) OverlayTextMid( x, floorf( midY ), label, labelColor );
		x += OverlayTextWidth( label );
	}
	return x - start;
}

float UiKeys( float x, float midY, const char* keys, uint32_t labelColor ) { return Keys( x, midY, keys, labelColor, true ); }
float UiKeysWidth( const char* keys ) { return Keys( 0.0F, 0.0F, keys, 0, false ); }

float UiPillWidth( const char* text )
{
	SmallFont smallFont;
	return floorf( OverlayTextWidth( text ) + OverlayFontSize() * 1.1F );
}

float UiPill( float x, float midY, const char* text, uint32_t fill, uint32_t textColor )
{
	float w = UiPillWidth( text );
	SmallFont smallFont;
	float h = floorf( OverlayFontSize() * 1.5F ), y = floorf( midY - h * 0.5F );
	OverlayRoundRect( x, y, w, h, h * 0.5F, fill );
	OverlayTextMid( floorf( x + (w - OverlayTextWidth( text )) * 0.5F ), floorf( midY ), text, textColor );
	return w;
}

void UiAvatar( float cx, float cy, float radius, int id, const char* name )
{
	uint32_t color = PlayerColor( id );
	OverlayCircle( cx, cy, radius, color );
	OverlayCircleOutline( cx, cy, radius, 1.0F, 0x33000000 );
	char letter[2] = { name && name[0] ? (char) toupper( (unsigned char) name[0] ) : '?', 0 };
	int was = OverlayGetFont();
	OverlaySetFont( radius < OverlayFontSize() * 0.75F ? FONT_SMALL : FONT_BOLD );
	OverlayTextMid( floorf( cx - OverlayTextWidth( letter ) * 0.5F + 0.5F ), floorf( cy + 0.5F ), letter, 0xE6141414 );
	OverlaySetFont( was );
}



// --------------------------------------------------------------------------------
// Icons, from simple shapes, size pixels across.
// --------------------------------------------------------------------------------
void UiPadlock( float cx, float cy, float size )
{
	const float r = floorf( size * 0.24F );
	OverlayCircleOutline( cx, cy - r, r, ceilf( size * 0.11F ), UI_ACCENT );
	OverlayRoundRect( cx - size * 0.40F, cy - size * 0.10F, size * 0.80F, size * 0.60F, size * 0.10F, UI_ACCENT );
	OverlayCircle( cx, cy + size * 0.17F, size * 0.09F, UI_ON_ACCENT );
	OverlayRect( cx - size * 0.05F, cy + size * 0.17F, size * 0.10F, size * 0.19F, UI_ON_ACCENT );
}

void UiCompass( float cx, float cy, float size )
{
	OverlayCircleOutline( cx, cy, size * 0.48F, ceilf( size * 0.10F ), UI_ACCENT );
	OverlayTriangle( cx, cy - size * 0.30F, cx + size * 0.15F, cy + size * 0.02F, cx - size * 0.15F, cy + size * 0.02F, UI_ACCENT );
	OverlayTriangle( cx + size * 0.15F, cy + size * 0.02F, cx, cy + size * 0.30F, cx - size * 0.15F, cy + size * 0.02F, UI_TEXT_DIM );
}

void UiChevron( float cx, float cy, float size, int direction, float thickness, uint32_t color )
{
	float a = size * 0.25F, b = size * 0.5F;
	switch ( direction ) {
	case 0: OverlayLine( cx + a, cy - b, cx - a, cy, thickness, color ); OverlayLine( cx - a, cy, cx + a, cy + b, thickness, color ); break;
	case 1: OverlayLine( cx - a, cy - b, cx + a, cy, thickness, color ); OverlayLine( cx + a, cy, cx - a, cy + b, thickness, color ); break;
	case 2: OverlayLine( cx - b, cy + a, cx, cy - a, thickness, color ); OverlayLine( cx, cy - a, cx + b, cy + a, thickness, color ); break;
	default: OverlayLine( cx - b, cy - a, cx, cy + a, thickness, color ); OverlayLine( cx, cy + a, cx + b, cy - a, thickness, color ); break;
	}
}

// A person : head and shoulders.
static void Person( float cx, float cy, float s, uint32_t color )
{
	OverlayCircle( cx, cy - s * 0.2F, s * 0.19F, color );
	OverlayRoundRect( cx - s * 0.3F, cy + s * 0.06F, s * 0.6F, s * 0.36F, s * 0.18F, color );
}

void UiIcon( int icon, float cx, float cy, float s, uint32_t color )
{
	const float line = s / 11.0F < 1.5F ? 1.5F : s / 11.0F;
	switch ( icon ) {
	case ICON_PLAYERS:   // (Its shapes reach further down than up : raised to be centred.)
		Person( cx + s * 0.17F, cy - s * 0.055F, s * 0.85F, UiAlpha( color, 0.55F ) );
		Person( cx - s * 0.12F, cy - s * 0.015F, s, color );
		break;
	case ICON_MODES: {   // A flag.
		float x = cx - s * 0.3F;
		OverlayLine( x, cy - s * 0.42F, x, cy + s * 0.45F, line, color );
		OverlayTriangle( x, cy - s * 0.42F, x + s * 0.62F, cy - s * 0.2F, x, cy + s * 0.02F, color );
		break;
	}
	case ICON_APPEARANCE: {   // A T-shirt.
		float top = cy - s * 0.36F;
		OverlayRoundRect( cx - s * 0.22F, top, s * 0.44F, s * 0.76F, s * 0.06F, color );
		OverlayTriangle( cx - s * 0.22F, top, cx - s * 0.48F, top + s * 0.2F, cx - s * 0.22F, top + s * 0.34F, color );
		OverlayTriangle( cx - s * 0.48F, top + s * 0.2F, cx - s * 0.36F, top + s * 0.38F, cx - s * 0.22F, top + s * 0.34F, color );
		OverlayTriangle( cx + s * 0.22F, top, cx + s * 0.48F, top + s * 0.2F, cx + s * 0.22F, top + s * 0.34F, color );
		OverlayTriangle( cx + s * 0.48F, top + s * 0.2F, cx + s * 0.36F, top + s * 0.38F, cx + s * 0.22F, top + s * 0.34F, color );
		break;
	}
	case ICON_DISPLAY:   // A screen.
		OverlayRoundRectOutline( cx - s * 0.45F, cy - s * 0.4F, s * 0.9F, s * 0.6F, s * 0.08F, line, color );
		OverlayLine( cx, cy + s * 0.2F, cx, cy + s * 0.36F, line, color );
		OverlayLine( cx - s * 0.22F, cy + s * 0.38F, cx + s * 0.22F, cy + s * 0.38F, line, color );
		break;
	case ICON_EMOTES: {   // A smile.
		OverlayCircleOutline( cx, cy, s * 0.44F, line, color );
		OverlayCircle( cx - s * 0.15F, cy - s * 0.1F, s * 0.06F, color );
		OverlayCircle( cx + s * 0.15F, cy - s * 0.1F, s * 0.06F, color );
		const int N = 6;
		for ( int k = 0; k < N; k++ ) {
			float a0 = 0.6F + 1.94F * k / N, a1 = 0.6F + 1.94F * (k + 1) / N, r = s * 0.24F;
			OverlayLine( cx + cosf( a0 ) * r, cy + s * 0.02F + sinf( a0 ) * r, cx + cosf( a1 ) * r, cy + s * 0.02F + sinf( a1 ) * r, line, color );
		}
		break;
	}
	case ICON_CONTROLS: {   // A controller.
		OverlayRoundRectOutline( cx - s * 0.48F, cy - s * 0.26F, s * 0.96F, s * 0.54F, s * 0.26F, line, color );
		float dx = cx - s * 0.22F;
		OverlayLine( dx - s * 0.11F, cy, dx + s * 0.11F, cy, line, color );
		OverlayLine( dx, cy - s * 0.11F, dx, cy + s * 0.11F, line, color );
		OverlayCircle( cx + s * 0.2F, cy - s * 0.05F, s * 0.055F, color );
		OverlayCircle( cx + s * 0.3F, cy + s * 0.07F, s * 0.055F, color );
		break;
	}
	case ICON_CONNECTION: {   // A globe.
		const float r = s * 0.44F;
		OverlayCircleOutline( cx, cy, r, line, color );
		const int N = 12;
		for ( int k = 0; k < N; k++ ) {   // A meridian : an ellipse, half as wide.
			float a0 = 6.2831853F * k / N, a1 = 6.2831853F * (k + 1) / N;
			OverlayLine( cx + cosf( a0 ) * r * 0.45F, cy + sinf( a0 ) * r, cx + cosf( a1 ) * r * 0.45F, cy + sinf( a1 ) * r, line, color );
		}
		OverlayLine( cx - r, cy, cx + r, cy, line, color );
		break;
	}
	case ICON_INFO:
		OverlayCircleOutline( cx, cy, s * 0.45F, line, color );
		OverlayCircle( cx, cy - s * 0.2F, s * 0.065F, color );
		OverlayLine( cx, cy - s * 0.04F, cx, cy + s * 0.24F, line * 1.1F, color );
		break;
	}
}

void UiSignal( float x, float bottom, float height, int bars, uint32_t color )
{
	float w = floorf( height * 0.2F ), gap = floorf( height * 0.12F );
	if ( w < 2.0F ) w = 2.0F;
	if ( gap < 1.0F ) gap = 1.0F;
	for ( int i = 0; i < 4; i++ ) {
		float h = floorf( height * (0.4F + 0.2F * i) );
		OverlayRoundRect( x + i * (w + gap), bottom - h, w, h, w * 0.4F, i < bars ? color : 0x33FFFFFF );
	}
}
