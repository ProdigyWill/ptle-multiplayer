#include "MusicAreas.h"

#include "LevelMusic.h"
#include "MenuPages.h"
#include "Render.h"

#include "overlay.h"
#include "ui.h"

#include <math.h>
#include <stdio.h>


// Each track has a color of its own : where one goes from a place to another of the same color, the music goes on.
static uint32_t TrackColor( uint32_t crc )
{
	static const uint32_t COLORS[] = { 0xFFF4B740, 0xFF6AB7FF, 0xFFFF6B5E, 0xFF6CD38B, 0xFFC58BFF, 0xFFFF8AC8, 0xFF5FE0D8, 0xFFD8E05F, 0xFFFFA24A, 0xFFA9B6C9 };
	const int track = FindMusicTrack( crc );
	return COLORS[(track < 0 ? 0 : track) % _countof( COLORS )];
}

static const char* TrackName( uint32_t crc )
{
	const int track = FindMusicTrack( crc );
	return track < 0 ? "nothing" : GetMusicTrack( track ).name;
}


// --------------------------------------------------------------------------------
// In the level.
// --------------------------------------------------------------------------------

struct Ways                // What a line needs to get onto the screen.
{
	ScreenView view;
	float      thick;
};

static void Line( const Ways& ways, const Vector3f& a, const Vector3f& b, float thick, uint32_t color )
{
	static const float NEAREST = 0.5F;

	float p[4], q[4];
	ToClip( ways.view, a, p );
	ToClip( ways.view, b, q );
	// The part of it in front of the camera and on the screen : where each of these isn't less than 0.
	float from = 0.0F, to = 1.0F;
	for ( int side = 0; side < 5; side++ ) {
		const auto inside = [side]( const float* c ) { return side == 4 ? c[3] - NEAREST : c[3] + (side % 2 ? c[side / 2] : -c[side / 2]); };
		const float in = inside( p ), out = inside( q );
		if ( in < 0.0F && out < 0.0F ) return;
		if ( in < 0.0F ) from = fmaxf( from, in / (in - out) );
		if ( out < 0.0F ) to  = fminf( to, in / (in - out) );
	}
	if ( from >= to ) return;
	float ends[2][2];
	for ( int end = 0; end < 2; end++ ) {
		const float t = end ? to : from, w = p[3] + (q[3] - p[3]) * t;
		ends[end][0] = ((p[0] + (q[0] - p[0]) * t) / w + 1.0F) * 0.5F * ways.view.width;
		ends[end][1] = (1.0F - (p[1] + (q[1] - p[1]) * t) / w) * 0.5F * ways.view.height;
	}
	OverlayLine( ends[0][0], ends[0][1], ends[1][0], ends[1][1], thick * ways.thick, color );
}

static float* Of( Vector3f& v ) { return &v.x; }

static void DrawEdges( const Ways& ways, const LevelBox& box, float thick, uint32_t color )
{
	for ( int along = 0; along < 3; along++ ) {
		const int one = (along + 1) % 3, two = (along + 2) % 3;
		for ( int k = 0; k < 4; k++ ) {
			Vector3f a, b;
			Of( a )[along] = box.low[along];
			Of( b )[along] = box.high[along];
			Of( a )[one] = Of( b )[one] = k & 1 ? box.high[one] : box.low[one];
			Of( a )[two] = Of( b )[two] = k & 2 ? box.high[two] : box.low[two];
			Line( ways, a, b, thick, color );
		}
	}
}

// Where he's near one of its sides it's a fence, fainter the farther off : that's where the music changes.
static void DrawSides( const Ways& ways, const LevelBox& box, const Vector3f& harry, uint32_t color )
{
	static const float NEAR_ENOUGH = 45.0F, REACH = 32.0F, APART = 8.0F;

	Vector3f middle = harry;
	for ( int side = 0; side < 6; side++ ) {
		const int across = side / 2, one = (across + 1) % 3, two = (across + 2) % 3;
		const float plane = side % 2 ? box.high[across] : box.low[across], off = fabsf( Of( middle )[across] - plane );
		if ( off > NEAR_ENOUGH ) continue;
		float from[2], to[2];
		const int flat[2] = { one, two };
		for ( int k = 0; k < 2; k++ ) {
			from[k] = fmaxf( box.low[flat[k]], Of( middle )[flat[k]] - REACH );
			to[k]   = fminf( box.high[flat[k]], Of( middle )[flat[k]] + REACH );
		}
		if ( from[0] >= to[0] || from[1] >= to[1] ) continue;
		const uint32_t faint = UiAlpha( color, 0.45F * (1.0F - off / NEAR_ENOUGH) );
		for ( int k = 0; k < 2; k++ ) {
			for ( float at = ceilf( from[k] / APART ) * APART; at <= to[k]; at += APART ) {
				Vector3f a, b;
				Of( a )[across] = Of( b )[across] = plane;
				Of( a )[flat[k]] = Of( b )[flat[k]] = at;
				Of( a )[flat[1 - k]] = from[1 - k];
				Of( b )[flat[1 - k]] = to[1 - k];
				Line( ways, a, b, 0.6F, faint );
			}
		}
	}
}

// How far he is from it (0 : in it), and its place that's nearest to him.
static float DistanceTo( const LevelBox& box, const Vector3f& harry, Vector3f* nearest )
{
	Vector3f from = harry;
	float sum = 0.0F;
	for ( int k = 0; k < 3; k++ ) {
		const float at = fmaxf( box.low[k], fminf( box.high[k], Of( from )[k] ) );
		sum += (Of( from )[k] - at) * (Of( from )[k] - at);
		Of( *nearest )[k] = at;
	}
	return sqrtf( sum );
}

static void DrawName( const Ways& ways, const MusicArea& area, Vector3f at, float h )
{
	static const float EYE_HEIGHT = 4.0F;
	float c[4];
	at.z = fminf( at.z + EYE_HEIGHT, area.box.high[2] );
	ToClip( ways.view, at, c );
	if ( c[3] < 1.0F || fabsf( c[0] ) > c[3] || fabsf( c[1] ) > c[3] ) return;
	const float x = (c[0] / c[3] + 1.0F) * 0.5F * ways.view.width, y = (1.0F - c[1] / c[3]) * 0.5F * ways.view.height;
	char text[160];
	sprintf_s( text, "%s : %s", area.name.c_str(), TrackName( area.Plays() ) );
	OverlaySetFont( FONT_SMALL );
	const float w = floorf( OverlayTextWidth( text ) + h * 1.6F ), ph = floorf( h * 1.4F ), left = floorf( x - w * 0.5F ), mid = floorf( y );
	OverlayRoundRect( left, mid - ph * 0.5F, w, ph, ph * 0.5F, 0xC8101412 );
	OverlayCircle( left + h * 0.6F, mid, h * 0.22F, TrackColor( area.Plays() ) );
	OverlayTextMid( left + h * 1.1F, mid, text, UI_TEXT );
}

static void DrawBoxes( const Ways& ways, const MusicView& view, float h )
{
	static const float SHOWN_FROM = 90.0F;

	for ( int turn = 0; turn < 2; turn++ ) {          // (The names over all the lines.)
		for ( int i = 0; i < (int) view.areas.size(); i++ ) {
			const MusicArea& area = view.areas[i];
			Vector3f nearest;
			if ( area.anywhere || !area.there ) continue;
			const float off = DistanceTo( area.box, view.harry, &nearest );
			if ( off > SHOWN_FROM ) continue;
			const bool here = i == view.here;
			const uint32_t color = TrackColor( area.Plays() );
			if ( turn == 0 ) {
				DrawEdges( ways, area.box, here ? 2.6F : 1.4F, UiAlpha( color, here ? 0.95F : 0.7F ) );
				DrawSides( ways, area.box, view.harry, color );
			}
			else if ( off > 0.0F ) DrawName( ways, area, nearest, h );
		}
	}
}


// --------------------------------------------------------------------------------
// The list of them all, at the left.
// --------------------------------------------------------------------------------

static void DrawList( const MusicView& view, float sh, float h )
{
	static const char KEYS[] = "[ ] : another track    Backspace : the level's own";
	const float pad = floorf( h * 0.7F ), rowH = floorf( h * 1.2F ), headH = floorf( h * 1.9F ), gap = floorf( h );
	const MusicArea& here = view.areas[view.here];
	const uint32_t plays  = here.Plays();
	const int track = FindMusicTrack( plays );

	char head[160], heard[160] = "";
	sprintf_s( head, view.playing == plays ? "Playing : %s" : "Changing to : %s", TrackName( plays ) );
	if ( track >= 0 && GetMusicTrack( track ).heardIn[0] ) sprintf_s( heard, "Track %d of %d, from %s", track + 1, NumMusicTracks(), GetMusicTrack( track ).heardIn );
	else sprintf_s( heard, "Track %d of %d", track + 1, NumMusicTracks() );

	OverlaySetFont( FONT_BOLD );
	float widest = OverlayTextWidth( head ), names = 0.0F;
	OverlaySetFont( FONT_SMALL );
	widest = fmaxf( fmaxf( widest, OverlayTextWidth( heard ) ), UiKeysWidth( KEYS ) );
	for ( const MusicArea& area : view.areas ) names = fmaxf( names, OverlayTextWidth( area.name.c_str() ) );
	for ( const MusicArea& area : view.areas ) widest = fmaxf( widest, h + names + gap + OverlayTextWidth( TrackName( area.Plays() ) ) );

	const float w = floorf( widest + 2.0F * pad ), ph = floorf( headH + rowH + (float) view.areas.size() * rowH + headH + pad * 0.6F );
	const float x = floorf( h ), y = floorf( sh * 0.17F );
	UiPanel( x, y, w, ph, floorf( h * 0.6F ), true );
	OverlaySetFont( FONT_BOLD );
	OverlayTextMid( x + pad, floorf( y + headH * 0.55F ), head, TrackColor( plays ) );
	OverlaySetFont( FONT_SMALL );
	OverlayTextMid( x + pad, floorf( y + headH + rowH * 0.2F ), heard, UI_TEXT_DIM );

	for ( size_t i = 0; i < view.areas.size(); i++ ) {
		const MusicArea& area = view.areas[i];
		const float mid = floorf( y + headH + rowH + (i + 0.5F) * rowH );
		const bool isHere = (int) i == view.here;
		if ( isHere ) OverlayRoundRect( x + pad * 0.4F, mid - rowH * 0.5F, w - pad * 0.8F, rowH, h * 0.3F, UI_ACCENT_SOFT );
		OverlayCircle( x + pad + h * 0.25F, mid, h * 0.22F, TrackColor( area.Plays() ) );
		OverlayTextMid( x + pad + h, mid, area.name.c_str(), isHere ? UI_TEXT : area.there ? UI_TEXT_DIM : UI_TEXT_FAINT );
		OverlayTextMid( x + pad + h + names + gap, mid, TrackName( area.Plays() ), area.chosen ? UI_ACCENT : isHere ? UI_TEXT : UI_TEXT_DIM );
	}
	UiKeys( x + pad, floorf( y + ph - headH * 0.55F ), KEYS, UI_TEXT_DIM );
	OverlaySetFont( FONT_BODY );
}


bool MusicAreasShown()
{
	return GetMusicTool() == MUSIC_TOOL_SHOWN && MusicToolOffered() && !g_menu.IsOpen();
}

void DrawMusicAreas( IDirect3DDevice9* dev, float sw, float sh, float h )
{
	MusicView view;
	if ( !MusicAreasShown() || !GetMusicView( view ) ) return;
	Ways ways;
	ways.thick = fmaxf( 1.0F, sw / 1280.0F );
	if ( GetScreenView( dev, ways.view ) ) DrawBoxes( ways, view, h );
	DrawList( view, sh, h );
}
