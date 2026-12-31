#include "overlay.h"

#include <Windows.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

#include <algorithm>
#include <vector>


// --------------------------------------------------------------------------------
// The fonts. Each is drawn with GDI at the size it's shown at, glyph by glyph, into
// one texture : white, with the glyphs' coverage as alpha, so the vertex color tints
// it. Text is placed on whole pixels and sampled texel for texel : as sharp as
// Windows' own. The texture's top left corner is plain white, for the shapes.
// --------------------------------------------------------------------------------
static const int FIRST_CHAR = 32, LAST_CHAR = 126;
static const int NUM_ASCII = LAST_CHAR - FIRST_CHAR + 1;
static const wchar_t SYMBOLS[] = { 0x00B7, 0x2190, 0x2192, 0x2191, 0x2193, 0x2013, 0x2026 };   // OVERLAY_DOT ... and the ellipsis (0x86).
static const int NUM_SYMBOLS = sizeof(SYMBOLS) / sizeof(SYMBOLS[0]);
static const int NUM_GLYPHS = NUM_ASCII + NUM_SYMBOLS;
static const unsigned char FIRST_SYMBOL = 0x80;
static const char ELLIPSIS[] = "\x86";

static const int ATLAS_W = 1024;
static const int GLYPH_PAD = 2;      // Clear pixels round each glyph.
static const int ROLE_SIZE = 64;
static const int ROLE_SHEET = ROLE_SIZE * 2;
static int g_roleY = -1;   // The first row below the fonts, or no icons.
static const int WHITE_SIZE = 4;     // The plain white corner.

static const char HUGE_CHARS[] = "0123456789Go!stndrh";   // All a font this big has : the texture has no room for the rest.

// only : the characters it has (0 : all).
struct FontSpec { const char* face; int weight; const char* fallback; int fallbackWeight; float scale; const char* only; };
static const FontSpec FONT_SPECS[FONT_COUNT] = {
	{ "Segoe UI Semibold", FW_NORMAL, "Arial", FW_BOLD,   1.0F  },   // FONT_BODY
	{ "Segoe UI",          FW_BOLD,   "Arial", FW_BOLD,   1.0F  },   // FONT_BOLD
	{ "Segoe UI Semibold", FW_NORMAL, "Arial", FW_NORMAL, 0.8F  },   // FONT_SMALL
	{ "Segoe UI",          FW_BOLD,   "Arial", FW_BOLD,   1.4F  },   // FONT_TITLE
	{ "Segoe UI",          FW_BOLD,   "Arial", FW_BOLD,   4.0F, HUGE_CHARS },   // FONT_HUGE
};

struct Glyph
{
	float u0, v0, u1, v1;
	float left;      // Where the cell starts, from the pen (pixels; the padding and any overhang).
	float w, h;      // The cell, in pixels.
	float advance;
};

struct Face
{
	Glyph glyph[NUM_GLYPHS];
	float size;      // Pixels (the em).
	float line;      // A line's height.
	float capMid;    // From the line's top to the middle of the capitals (measured once drawn).
};

// The fonts belong to one device and one text height : another (the window was
// re-created, or resized) gets new ones.
static IDirect3DDevice9* g_fontDevice = 0;
static int g_fontHeight = 0;
static IDirect3DTexture9* g_atlas = 0;
static int g_atlasH = 0;
static bool g_fontFailed = false;
static Face g_faces[FONT_COUNT];
static int g_font = FONT_BODY;

struct Vertex
{
	float x, y, z, rhw;
	DWORD color;
	float u, v;
};
static const DWORD VERTEX_FVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

// This frame's drawing (OverlayBegin .. OverlayEnd) : triangles, in the order asked.
static IDirect3DDevice9* g_dev = 0;
static float g_screenW = 0.0F, g_screenH = 0.0F;
static float g_alpha = 1.0F;
static float g_whiteU = 0.0F, g_whiteV = 0.0F;
static std::vector<Vertex> g_verts;

static int GlyphIndex( unsigned char c )
{
	if ( c >= FIRST_CHAR && c <= LAST_CHAR ) return c - FIRST_CHAR;
	if ( c >= FIRST_SYMBOL && c < FIRST_SYMBOL + NUM_SYMBOLS ) return NUM_ASCII + (c - FIRST_SYMBOL);
	return '?' - FIRST_CHAR;
}

static wchar_t GlyphChar( int i )
{
	return i < NUM_ASCII ? (wchar_t) (FIRST_CHAR + i) : SYMBOLS[i - NUM_ASCII];
}

static bool HasGlyph( const FontSpec& spec, int i )
{
	return !spec.only || (i < NUM_ASCII && strchr( spec.only, FIRST_CHAR + i ));
}

// The face, at this size, or its fallback (Wine may not have Segoe UI).
static HFONT MakeFont( const FontSpec& spec, int px, HDC dc )
{
	HFONT font = CreateFontA( -px, 0, 0, 0, spec.weight, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, spec.face );
	if ( font ) {
		char name[64] = "";
		HGDIOBJ old = SelectObject( dc, font );
		GetTextFaceA( dc, sizeof(name), name );
		SelectObject( dc, old );
		if ( _stricmp( name, spec.face ) == 0 ) return font;
		DeleteObject( font );
	}
	return CreateFontA( -px, 0, 0, 0, spec.fallbackWeight, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_TT_PRECIS,
		CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS, spec.fallback );
}

static void ReleaseFonts()
{
	if ( g_atlas ) g_atlas->Release();
	g_atlas = 0;
}

// The bitmap lives in Multiplayer.asi. Read its rows directly so the icons
// keep their alpha, and share the fonts' texture and drawing order.
extern "C" IMAGE_DOS_HEADER __ImageBase;

static const uint32_t* RolePixels()
{
	HMODULE mod = (HMODULE) &__ImageBase;
	HRSRC res = FindResourceA( mod, "ROLE_ICONS", MAKEINTRESOURCEA(2) );   // RT_BITMAP.
	if ( !res || SizeofResource( mod, res ) < sizeof(BITMAPINFOHEADER) + ROLE_SHEET * ROLE_SHEET * 4 ) return 0;
	const BITMAPINFOHEADER* header = (const BITMAPINFOHEADER*) LockResource( LoadResource( mod, res ) );
	if ( !header || header->biSize != sizeof(BITMAPINFOHEADER) || header->biBitCount != 32 || header->biCompression != BI_RGB ) return 0;
	if ( header->biWidth != ROLE_SHEET || header->biHeight != ROLE_SHEET ) return 0;
	return (const uint32_t*) (header + 1);
}

// Measures every glyph of every font, places them in rows, draws them, and copies
// the result into the texture.
static bool CreateFonts( IDirect3DDevice9* dev, int textHeight )
{
	HDC dc = CreateCompatibleDC( 0 );
	if ( !dc ) return false;
	HFONT fonts[FONT_COUNT];
	int x = 0, y = WHITE_SIZE, rowH = 0;
	struct Placed { int x, y, left; } placed[FONT_COUNT][NUM_GLYPHS];

	for ( int f = 0; f < FONT_COUNT; f++ ) {
		const int px = (int) floorf( textHeight * FONT_SPECS[f].scale + 0.5F );
		fonts[f] = MakeFont( FONT_SPECS[f], px, dc );
		HGDIOBJ old = SelectObject( dc, fonts[f] );
		TEXTMETRICA tm;
		GetTextMetricsA( dc, &tm );
		Face& face = g_faces[f];
		face.size = (float) px;
		face.line = (float) tm.tmHeight;
		float cap = px * 0.7F;
		OUTLINETEXTMETRICA otm;
		otm.otmSize = sizeof(otm);
		if ( GetOutlineTextMetricsA( dc, sizeof(otm), &otm ) && otm.otmsCapEmHeight > 0 ) cap = (float) otm.otmsCapEmHeight;
		face.capMid = (float) tm.tmAscent - cap * 0.5F;

		x = 0; y += rowH; rowH = tm.tmHeight + 2 * GLYPH_PAD;   // Each font on rows of its own.
		for ( int i = 0; i < NUM_GLYPHS; i++ ) {
			face.glyph[i] = Glyph();
			if ( !HasGlyph( FONT_SPECS[f], i ) ) continue;
			wchar_t c = GlyphChar( i );
			SIZE size;
			GetTextExtentPoint32W( dc, &c, 1, &size );
			ABC abc = { 0, (UINT) size.cx, 0 };
			GetCharABCWidthsW( dc, c, c, &abc );
			int left = abc.abcA < 0 ? abc.abcA : 0;
			int right = abc.abcA + (int) abc.abcB > size.cx ? abc.abcA + (int) abc.abcB : size.cx;
			int w = right - left + 2 * GLYPH_PAD;
			if ( x + w > ATLAS_W ) { x = 0; y += rowH; }
			placed[f][i].x = x;
			placed[f][i].y = y;
			placed[f][i].left = left;
			Glyph& g = face.glyph[i];
			g.left = (float) (left - GLYPH_PAD);
			g.w = (float) w;
			g.h = (float) rowH;
			g.advance = (float) size.cx;
			x += w;
		}
		SelectObject( dc, old );
	}
	const int glyphRows = y + rowH;
	const uint32_t* roles = glyphRows + ROLE_SHEET <= 4096 ? RolePixels() : 0;
	const int used = glyphRows + (roles ? ROLE_SHEET : 0);
	int atlasH = 64;
	while ( atlasH < used ) atlasH *= 2;
	if ( atlasH > 4096 ) {
		for ( int f = 0; f < FONT_COUNT; f++ ) DeleteObject( fonts[f] );
		DeleteDC( dc );
		return false;
	}

	BITMAPINFO bi;
	ZeroMemory( &bi, sizeof(bi) );
	bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
	bi.bmiHeader.biWidth = ATLAS_W;
	bi.bmiHeader.biHeight = -atlasH;   // Top down.
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 32;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bits = 0;
	HBITMAP bmp = CreateDIBSection( dc, &bi, DIB_RGB_COLORS, &bits, 0, 0 );
	if ( !bmp ) {
		for ( int f = 0; f < FONT_COUNT; f++ ) DeleteObject( fonts[f] );
		DeleteDC( dc );
		return false;
	}
	HGDIOBJ oldBmp = SelectObject( dc, bmp );
	memset( bits, 0, ATLAS_W * atlasH * 4 );
	SetBkMode( dc, TRANSPARENT );
	SetTextColor( dc, RGB( 255, 255, 255 ) );
	for ( int f = 0; f < FONT_COUNT; f++ ) {
		HGDIOBJ old = SelectObject( dc, fonts[f] );
		for ( int i = 0; i < NUM_GLYPHS; i++ ) {
			if ( !HasGlyph( FONT_SPECS[f], i ) ) continue;
			wchar_t c = GlyphChar( i );
			const Placed& p = placed[f][i];
			TextOutW( dc, p.x + GLYPH_PAD - p.left, p.y + GLYPH_PAD, &c, 1 );
			Glyph& g = g_faces[f].glyph[i];
			g.u0 = (float) p.x / ATLAS_W;
			g.v0 = (float) p.y / atlasH;
			g.u1 = (float) (p.x + g.w) / ATLAS_W;
			g.v1 = (float) (p.y + g.h) / atlasH;
		}
		SelectObject( dc, old );
		DeleteObject( fonts[f] );
	}
	GdiFlush();

	// Where the capitals are, measured on the 'H' as drawn : the metrics GDI gives put
	// them a few pixels off (text sat above the middle of the shapes beside it).
	for ( int f = 0; f < FONT_COUNT; f++ ) {
		const int tall = (FONT_SPECS[f].only ? FONT_SPECS[f].only[0] : 'H') - FIRST_CHAR;   // (A digit is as tall.)
		const Placed& p = placed[f][tall];
		const Glyph& g = g_faces[f].glyph[tall];
		int top = -1, bottom = -1;
		for ( int row = p.y; row < p.y + (int) g.h && row < atlasH; row++ ) {
			const uint32_t* src = (const uint32_t*) bits + row * ATLAS_W;
			for ( int col = p.x; col < p.x + (int) g.w; col++ ) {
				if ( ((src[col] >> 8) & 0xFF) < 128 ) continue;
				if ( top < 0 ) top = row;
				bottom = row;
				break;
			}
		}
		if ( top >= 0 ) g_faces[f].capMid = (top + bottom + 1) * 0.5F - (p.y + GLYPH_PAD);
	}

	// Coverage to alpha, a little fuller (GDI's is thin on a dark background).
	uint8_t curve[256];
	for ( int i = 0; i < 256; i++ ) curve[i] = (uint8_t) floorf( 255.0F * powf( i / 255.0F, 0.8F ) + 0.5F );
	bool ok = false;
	IDirect3DTexture9* tex = 0;
	if ( SUCCEEDED( dev->CreateTexture( ATLAS_W, atlasH, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &tex, 0 ) ) ) {
		D3DLOCKED_RECT lr;
		if ( SUCCEEDED( tex->LockRect( 0, &lr, 0, 0 ) ) ) {
			for ( int row = 0; row < atlasH; row++ ) {
				const uint32_t* src = (const uint32_t*) bits + row * ATLAS_W;
				uint32_t* dst = (uint32_t*) ((uint8_t*) lr.pBits + row * lr.Pitch);
				for ( int col = 0; col < ATLAS_W; col++ ) {
					uint32_t a = curve[(src[col] >> 8) & 0xFF];   // Green : antialiased, not ClearType.
					if ( row < WHITE_SIZE && col < WHITE_SIZE ) a = 0xFF;
					dst[col] = (a << 24) | 0x00FFFFFF;
				}
			}
			g_roleY = roles ? glyphRows : -1;
			if ( roles ) {
				for ( int row = 0; row < ROLE_SHEET; row++ ) {
					const uint32_t* src = roles + (ROLE_SHEET - 1 - row) * ROLE_SHEET;   // BMP rows run bottom up.
					uint8_t* dst = (uint8_t*) lr.pBits + (g_roleY + row) * lr.Pitch;
					memcpy( dst, src, ROLE_SHEET * sizeof(uint32_t) );
				}
			}
			tex->UnlockRect( 0 );
			g_atlas = tex;
			g_atlasH = atlasH;
			g_whiteU = (WHITE_SIZE * 0.5F) / ATLAS_W;
			g_whiteV = (WHITE_SIZE * 0.5F) / atlasH;
			ok = true;
		}
		else tex->Release();
	}

	SelectObject( dc, oldBmp );
	DeleteObject( bmp );
	DeleteDC( dc );
	return ok;
}

bool OverlayBegin( IDirect3DDevice9* dev, float textHeight )
{
	if ( !dev ) return false;
	int height = (int) floorf( textHeight + 0.5F );
	if ( dev != g_fontDevice || height != g_fontHeight ) {
		ReleaseFonts();
		g_fontDevice = dev;
		g_fontHeight = height;
		g_fontFailed = !CreateFonts( dev, height );
	}
	if ( g_fontFailed ) return false;
	D3DVIEWPORT9 vp;
	if ( FAILED( dev->GetViewport( &vp ) ) ) return false;
	g_screenW = (float) vp.Width;
	g_screenH = (float) vp.Height;
	g_dev = dev;
	g_font = FONT_BODY;
	g_alpha = 1.0F;
	OverlaySetClip();
	g_verts.clear();
	return true;
}

void OverlayScreenSize( float* w, float* h )
{
	*w = g_screenW;
	*h = g_screenH;
}

void OverlaySetFont( int font ) { if ( font >= 0 && font < FONT_COUNT ) g_font = font; }
int OverlayGetFont() { return g_font; }
void OverlaySetAlpha( float alpha ) { g_alpha = alpha < 0.0F ? 0.0F : alpha > 1.0F ? 1.0F : alpha; }
float OverlayFontSize() { return g_faces[g_font].size; }
float OverlayLineHeight() { return g_faces[g_font].line; }

float OverlayTextWidth( const char* text )
{
	const Face& face = g_faces[g_font];
	float w = 0.0F;
	for ( const unsigned char* p = (const unsigned char*) text; *p; p++ ) w += face.glyph[GlyphIndex( *p )].advance;
	return w;
}

void OverlayFitText( const char* text, float maxW, char* out, size_t size )
{
	strncpy_s( out, size, text, _TRUNCATE );
	if ( OverlayTextWidth( out ) <= maxW ) return;
	size_t n = strlen( out );
	while ( n > 0 ) {
		out[--n] = 0;
		while ( n > 0 && out[n - 1] == ' ' ) out[--n] = 0;   // "Camp..." rather than "Camp ...".
		char trial[256];
		sprintf_s( trial, "%s%s", out, ELLIPSIS );
		if ( OverlayTextWidth( trial ) <= maxW ) { strncpy_s( out, size, trial, _TRUNCATE ); return; }
	}
	out[0] = 0;   // Not even the ellipsis fits.
}

static DWORD Tint( uint32_t color, float alpha = 1.0F )
{
	float a = ((color >> 24) & 0xFF) * g_alpha * alpha;
	return (color & 0x00FFFFFF) | ((uint32_t) (a + 0.5F) << 24);
}

static uint32_t Lerp( uint32_t a, uint32_t b, float t );

// What's cut off (OverlaySetClip) : each triangle as it's drawn, so that moving them about
// (OverlayMoveBehind) still works.
static float g_clipTop = 0.0F, g_clipBottom = 0.0F;

void OverlaySetClip( float top, float bottom )
{
	g_clipTop    = top;
	g_clipBottom = bottom;
}

// The part of a shape (count corners) on one side of a line across the screen. Returns its corners.
static int CutAt( const Vertex* in, int count, float line, bool below, Vertex* out )
{
	int n = 0;
	for ( int i = 0; i < count; i++ ) {
		const Vertex& a = in[i];
		const Vertex& b = in[(i + 1) % count];
		const bool aIn = below ? a.y >= line : a.y <= line;
		const bool bIn = below ? b.y >= line : b.y <= line;
		if ( aIn ) out[n++] = a;
		if ( aIn == bIn ) continue;

		const float t = (line - a.y) / (b.y - a.y);
		Vertex& v = out[n++];
		v       = a;
		v.x     = a.x + (b.x - a.x) * t;
		v.y     = line;
		v.u     = a.u + (b.u - a.u) * t;
		v.v     = a.v + (b.v - a.v) * t;
		v.color = Lerp( a.color, b.color, t );
	}
	return n;
}

// Cuts the triangle just added.
static void ClipTriangle()
{
	Vertex tri[3], half[4], cut[5];
	const size_t first = g_verts.size() - 3;
	bool inside = true;
	for ( int i = 0; i < 3; i++ ) {
		tri[i] = g_verts[first + i];
		inside &= tri[i].y >= g_clipTop && tri[i].y <= g_clipBottom;
	}
	if ( inside ) return;

	g_verts.resize( first );
	int count = CutAt( tri, 3, g_clipTop, true, half );
	count = CutAt( half, count, g_clipBottom, false, cut );
	for ( int i = 2; i < count; i++ ) {
		g_verts.push_back( cut[0] );
		g_verts.push_back( cut[i - 1] );
		g_verts.push_back( cut[i] );
	}
}

static void Vert( float x, float y, DWORD color, float u, float v )
{
	Vertex vx = { x - 0.5F, y - 0.5F, 0.0F, 1.0F, color, u, v };   // Texels onto pixels.
	g_verts.push_back( vx );
	if ( g_clipBottom > g_clipTop && g_verts.size() % 3 == 0 ) ClipTriangle();
}

static void Tri( float x0, float y0, DWORD c0, float x1, float y1, DWORD c1, float x2, float y2, DWORD c2 )
{
	Vert( x0, y0, c0, g_whiteU, g_whiteV );
	Vert( x1, y1, c1, g_whiteU, g_whiteV );
	Vert( x2, y2, c2, g_whiteU, g_whiteV );
}

// Two triangles for a rectangle, with texture coordinates.
static void Quad( float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD color )
{
	Vert( x0, y0, color, u0, v0 ); Vert( x1, y0, color, u1, v0 ); Vert( x1, y1, color, u1, v1 );
	Vert( x0, y0, color, u0, v0 ); Vert( x1, y1, color, u1, v1 ); Vert( x0, y1, color, u0, v1 );
}

bool OverlayRoleIcon( OverlayRole role, float x, float y, float size )
{
	if ( g_roleY < 0 ) return false;
	const float u = (float) ((role % 2) * ROLE_SIZE) / ATLAS_W;
	const float v = (float) (g_roleY + (role / 2) * ROLE_SIZE) / g_atlasH;
	Quad( x, y, x + size, y + size, u, v, u + (float) ROLE_SIZE / ATLAS_W, v + (float) ROLE_SIZE / g_atlasH, Tint( 0xFFFFFFFF ) );
	return true;
}

// One quad per character, from its glyph, the pen on whole pixels.
static void TextPass( float x, float y, const char* text, DWORD color )
{
	const Face& face = g_faces[g_font];
	x = floorf( x + 0.5F );
	y = floorf( y + 0.5F );
	for ( const unsigned char* p = (const unsigned char*) text; *p; p++ ) {
		const Glyph& g = face.glyph[GlyphIndex( *p )];
		if ( *p != ' ' ) {
			float gx = x + g.left, gy = y - GLYPH_PAD;
			Quad( gx, gy, gx + g.w, gy + g.h, g.u0, g.v0, g.u1, g.v1, color );
		}
		x += g.advance;
	}
}

void OverlayText( float x, float y, const char* text, uint32_t color )
{
	float s = floorf( g_faces[g_font].size / 18.0F + 0.5F );   // The shadow's offset.
	if ( s < 1.0F ) s = 1.0F;
	TextPass( x + s, y + s, text, Tint( 0x000000 | (color & 0xFF000000), 0.6F ) );
	TextPass( x, y, text, Tint( color ) );
}

void OverlayTextMid( float x, float y, const char* text, uint32_t color )
{
	TextPass( x, y - g_faces[g_font].capMid, text, Tint( color ) );
}



// --------------------------------------------------------------------------------
// Shapes. A convex outline is filled solid inside, and its edge fades out over a
// pixel (half in, half out) : smooth edges without multisampling.
// --------------------------------------------------------------------------------
struct Pt { float x, y; };
static const int MAX_OUTLINE = 256;

static uint32_t Lerp( uint32_t a, uint32_t b, float t )
{
	if ( t <= 0.0F ) return a;
	if ( t >= 1.0F ) return b;
	uint32_t out = 0;
	for ( int s = 0; s < 32; s += 8 ) {
		float ca = (float) ((a >> s) & 0xFF), cb = (float) ((b >> s) & 0xFF);
		out |= (uint32_t) (ca + (cb - ca) * t + 0.5F) << s;
	}
	return out;
}

// The color at a height : a gradient from top (at y0) to bottom (at y1).
struct Paint
{
	uint32_t top, bottom;
	float y0, y1;
	DWORD At( float y, float alpha = 1.0F ) const
	{
		uint32_t c = y1 > y0 ? Lerp( top, bottom, (y - y0) / (y1 - y0) ) : top;
		return Tint( c, alpha );
	}
};

// Each point's outward direction, as long as an edge's offset needs (a mitre).
static void Normals( const Pt* p, int n, Pt* out )
{
	float area = 0.0F;
	for ( int i = 0; i < n; i++ ) area += p[i].x * p[(i + 1) % n].y - p[(i + 1) % n].x * p[i].y;
	float sign = area >= 0.0F ? 1.0F : -1.0F;
	for ( int i = 0; i < n; i++ ) {
		const Pt& a = p[(i + n - 1) % n], & b = p[i], & c = p[(i + 1) % n];
		float ex0 = b.x - a.x, ey0 = b.y - a.y, ex1 = c.x - b.x, ey1 = c.y - b.y;
		float l0 = sqrtf( ex0 * ex0 + ey0 * ey0 ), l1 = sqrtf( ex1 * ex1 + ey1 * ey1 );
		if ( l0 < 1e-4F ) l0 = 1e-4F;
		if ( l1 < 1e-4F ) l1 = 1e-4F;
		float nx0 = sign * ey0 / l0, ny0 = -sign * ex0 / l0, nx1 = sign * ey1 / l1, ny1 = -sign * ex1 / l1;
		float mx = nx0 + nx1, my = ny0 + ny1;
		float d = 1.0F + nx0 * nx1 + ny0 * ny1;
		if ( d < 0.25F ) d = 0.25F;   // Sharp corners : not too far out.
		out[i].x = mx / d;
		out[i].y = my / d;
	}
}

// The band between the outline pushed out by d0 and by d1, colored c0 to c1 (alpha).
static void Band( const Pt* p, const Pt* nrm, int n, float d0, float d1, const Paint& paint, float a0, float a1 )
{
	for ( int i = 0; i < n; i++ ) {
		int j = (i + 1) % n;
		float x0 = p[i].x + nrm[i].x * d0, y0 = p[i].y + nrm[i].y * d0;
		float x1 = p[i].x + nrm[i].x * d1, y1 = p[i].y + nrm[i].y * d1;
		float x2 = p[j].x + nrm[j].x * d1, y2 = p[j].y + nrm[j].y * d1;
		float x3 = p[j].x + nrm[j].x * d0, y3 = p[j].y + nrm[j].y * d0;
		DWORD c0 = paint.At( y0, a0 ), c1 = paint.At( y1, a1 ), c2 = paint.At( y2, a1 ), c3 = paint.At( y3, a0 );
		Tri( x0, y0, c0, x1, y1, c1, x2, y2, c2 );
		Tri( x0, y0, c0, x2, y2, c2, x3, y3, c3 );
	}
}

// The outline without points that repeat the one before (a pill's corners meet) : an
// edge of no length has no direction, and its neighbours' edges would stick out.
static int Dedupe( Pt* p, int n )
{
	int out = 0;
	for ( int i = 0; i < n; i++ ) {
		if ( out > 0 && fabsf( p[i].x - p[out - 1].x ) < 0.01F && fabsf( p[i].y - p[out - 1].y ) < 0.01F ) continue;
		p[out++] = p[i];
	}
	while ( out > 1 && fabsf( p[out - 1].x - p[0].x ) < 0.01F && fabsf( p[out - 1].y - p[0].y ) < 0.01F ) out--;
	return out;
}

// A convex outline filled : solid up to half the feather inside it, clear half outside.
static void FillConvex( const Pt* p, int n, float feather, const Paint& paint )
{
	if ( n < 3 ) return;
	Pt nrm[MAX_OUTLINE];
	Normals( p, n, nrm );
	float cx = 0.0F, cy = 0.0F;
	for ( int i = 0; i < n; i++ ) { cx += p[i].x; cy += p[i].y; }
	cx /= n; cy /= n;
	const float in = -feather * 0.5F;
	DWORD cc = paint.At( cy );
	for ( int i = 0; i < n; i++ ) {
		int j = (i + 1) % n;
		float x0 = p[i].x + nrm[i].x * in, y0 = p[i].y + nrm[i].y * in;
		float x1 = p[j].x + nrm[j].x * in, y1 = p[j].y + nrm[j].y * in;
		Tri( cx, cy, cc, x0, y0, paint.At( y0 ), x1, y1, paint.At( y1 ) );
	}
	Band( p, nrm, n, in, feather * 0.5F, paint, 1.0F, 0.0F );
}

// A rounded rectangle's outline (radius clamped to fit), clockwise from the top left.
static int RoundRectOutline( float x, float y, float w, float h, float r, Pt* out )
{
	float most = (w < h ? w : h) * 0.5F;
	if ( r > most ) r = most;
	if ( r < 0.5F ) {
		Pt corners[4] = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } };
		memcpy( out, corners, sizeof(corners) );
		return 4;
	}
	int seg = (int) (r * 0.7F) + 3;   // Per corner : finer for bigger ones.
	if ( seg > MAX_OUTLINE / 4 - 1 ) seg = MAX_OUTLINE / 4 - 1;
	const float PI = 3.14159265F;
	const float cxs[4] = { x + r, x + w - r, x + w - r, x + r }, cys[4] = { y + r, y + r, y + h - r, y + h - r };
	int n = 0;
	for ( int c = 0; c < 4; c++ ) {
		float start = PI + c * PI * 0.5F;   // Top left : from the left, round to the top.
		for ( int k = 0; k <= seg; k++ ) {
			float a = start + (PI * 0.5F) * k / seg;
			out[n].x = cxs[c] + cosf( a ) * r;
			out[n].y = cys[c] + sinf( a ) * r;
			n++;
		}
	}
	return Dedupe( out, n );
}

void OverlayRect( float x, float y, float w, float h, uint32_t color )
{
	Quad( x, y, x + w, y + h, g_whiteU, g_whiteV, g_whiteU, g_whiteV, Tint( color ) );
}

void OverlayRoundRectGradient( float x, float y, float w, float h, float radius, uint32_t top, uint32_t bottom )
{
	if ( w <= 0.0F || h <= 0.0F ) return;
	Pt p[MAX_OUTLINE];
	int n = RoundRectOutline( x, y, w, h, radius, p );
	Paint paint = { top, bottom, y, y + h };
	FillConvex( p, n, 1.0F, paint );
}

void OverlayRoundRect( float x, float y, float w, float h, float radius, uint32_t color )
{
	OverlayRoundRectGradient( x, y, w, h, radius, color, color );
}

void OverlayRoundRectOutline( float x, float y, float w, float h, float radius, float thickness, uint32_t color )
{
	if ( w <= 0.0F || h <= 0.0F ) return;
	float alpha = 1.0F;
	if ( thickness < 1.0F ) { alpha = thickness; thickness = 1.0F; }
	Pt p[MAX_OUTLINE], nrm[MAX_OUTLINE];
	int n = RoundRectOutline( x, y, w, h, radius, p );   // The line's middle on the box's edge, half in.
	Normals( p, n, nrm );
	Paint paint = { color, color, 0.0F, 0.0F };
	float t = thickness;
	Band( p, nrm, n, -t - 0.5F, -t + 0.5F, paint, 0.0F, alpha );
	if ( t > 1.0F ) Band( p, nrm, n, -t + 0.5F, -0.5F, paint, alpha, alpha );
	Band( p, nrm, n, -0.5F, 0.5F, paint, alpha, 0.0F );
}

void OverlayCircle( float cx, float cy, float radius, uint32_t color )
{
	OverlayRoundRect( cx - radius, cy - radius, radius * 2.0F, radius * 2.0F, radius, color );
}

void OverlayCircleOutline( float cx, float cy, float radius, float thickness, uint32_t color )
{
	OverlayRoundRectOutline( cx - radius, cy - radius, radius * 2.0F, radius * 2.0F, radius, thickness, color );
}

void OverlayLine( float x0, float y0, float x1, float y1, float thickness, uint32_t color )
{
	float dx = x1 - x0, dy = y1 - y0, l = sqrtf( dx * dx + dy * dy );
	if ( l < 1e-3F ) return;
	float alpha = 1.0F;
	if ( thickness < 1.0F ) { alpha = thickness; thickness = 1.0F; }
	float nx = -dy / l * thickness * 0.5F, ny = dx / l * thickness * 0.5F;
	float ex = dx / l * 0.5F, ey = dy / l * 0.5F;   // Square ends, half a pixel out.
	Pt p[4] = { { x0 + nx - ex, y0 + ny - ey }, { x1 + nx + ex, y1 + ny + ey }, { x1 - nx + ex, y1 - ny + ey }, { x0 - nx - ex, y0 - ny - ey } };
	uint32_t c = alpha < 1.0F ? (color & 0x00FFFFFF) | ((uint32_t) (((color >> 24) & 0xFF) * alpha) << 24) : color;
	Paint paint = { c, c, 0.0F, 0.0F };
	FillConvex( p, 4, 1.0F, paint );
}

void OverlayTriangle( float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color )
{
	Pt p[3] = { { x0, y0 }, { x1, y1 }, { x2, y2 } };
	Paint paint = { color, color, 0.0F, 0.0F };
	FillConvex( p, 3, 1.0F, paint );
}

void OverlayShadow( float x, float y, float w, float h, float radius, float blur, uint32_t color )
{
	if ( blur < 1.0F ) blur = 1.0F;
	// The outline half the blur out from the box : solid half the blur in from that,
	// clear half out. The fade can't be wider than the box, or it would fold over.
	const float s = blur * 0.5F, w2 = w + 2.0F * s, h2 = h + 2.0F * s;
	float feather = blur * 2.0F, most = (w2 < h2 ? w2 : h2) * 0.95F;
	if ( feather > most ) feather = most;
	Pt p[MAX_OUTLINE];
	int n = RoundRectOutline( x - s, y - s, w2, h2, radius + s, p );
	Paint paint = { color, color, 0.0F, 0.0F };
	FillConvex( p, n, feather, paint );
}

void OverlaySector( float cx, float cy, float r0, float r1, float a0, float a1, uint32_t color )
{
	if ( r1 <= r0 || a1 <= a0 ) return;
	const int N = (int) ((a1 - a0) * r1 / 6.0F) + 4;   // About 6 pixels a step round the outside.
	DWORD solid = Tint( color ), clear = Tint( color, 0.0F );
	// The solid part : half a pixel in from every edge; then the edges, fading out.
	float in0 = r0 > 0.0F ? r0 + 0.5F : 0.0F, in1 = r1 - 0.5F;
	float side0 = a0 + 0.5F / (in1 > 1.0F ? in1 : 1.0F), side1 = a1 - 0.5F / (in1 > 1.0F ? in1 : 1.0F);
	for ( int k = 0; k < N; k++ ) {
		float b0 = side0 + (side1 - side0) * k / N, b1 = side0 + (side1 - side0) * (k + 1) / N;
		float s0 = sinf( b0 ), c0 = cosf( b0 ), s1 = sinf( b1 ), c1 = cosf( b1 );
		Tri( cx + s0 * in0, cy - c0 * in0, solid, cx + s0 * in1, cy - c0 * in1, solid, cx + s1 * in1, cy - c1 * in1, solid );
		Tri( cx + s0 * in0, cy - c0 * in0, solid, cx + s1 * in1, cy - c1 * in1, solid, cx + s1 * in0, cy - c1 * in0, solid );
		// The outside edge, and the inside one.
		Tri( cx + s0 * in1, cy - c0 * in1, solid, cx + s0 * (r1 + 0.5F), cy - c0 * (r1 + 0.5F), clear, cx + s1 * (r1 + 0.5F), cy - c1 * (r1 + 0.5F), clear );
		Tri( cx + s0 * in1, cy - c0 * in1, solid, cx + s1 * (r1 + 0.5F), cy - c1 * (r1 + 0.5F), clear, cx + s1 * in1, cy - c1 * in1, solid );
		if ( r0 > 0.0F ) {
			Tri( cx + s0 * in0, cy - c0 * in0, solid, cx + s0 * (r0 - 0.5F), cy - c0 * (r0 - 0.5F), clear, cx + s1 * (r0 - 0.5F), cy - c1 * (r0 - 0.5F), clear );
			Tri( cx + s0 * in0, cy - c0 * in0, solid, cx + s1 * (r0 - 0.5F), cy - c1 * (r0 - 0.5F), clear, cx + s1 * in0, cy - c1 * in0, solid );
		}
	}
	// The two straight sides.
	for ( int side = 0; side < 2; side++ ) {
		float a = side ? side1 : side0, out = side ? 1.0F : -1.0F;
		float s = sinf( a ), c = cosf( a ), ox = c * out, oy = s * out;   // Across the side, outwards.
		float xa = cx + s * in0, ya = cy - c * in0, xb = cx + s * in1, yb = cy - c * in1;
		Tri( xa, ya, solid, xb, yb, solid, xb + ox, yb + oy, clear );
		Tri( xa, ya, solid, xb + ox, yb + oy, clear, xa + ox, ya + oy, clear );
	}
}

size_t OverlayMark()
{
	return g_verts.size();
}

void OverlayMoveBehind( size_t mark, size_t from )
{
	if ( mark >= from || from > g_verts.size() ) return;
	std::rotate( g_verts.begin() + mark, g_verts.begin() + from, g_verts.end() );
}



// --------------------------------------------------------------------------------
// Drawing the frame's triangles.
// --------------------------------------------------------------------------------

// The game's state, put back after drawing.
static const D3DRENDERSTATETYPE SAVED_RS[] = {
	D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_BLENDOP,
	D3DRS_ALPHATESTENABLE, D3DRS_CULLMODE, D3DRS_LIGHTING, D3DRS_FOGENABLE, D3DRS_STENCILENABLE,
	D3DRS_SCISSORTESTENABLE, D3DRS_COLORWRITEENABLE, D3DRS_FILLMODE, D3DRS_SEPARATEALPHABLENDENABLE,
	D3DRS_SRGBWRITEENABLE, D3DRS_SHADEMODE, D3DRS_CLIPPING,
};
static const D3DTEXTURESTAGESTATETYPE SAVED_TSS[] = {
	D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2,
	D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS,
};
static const D3DSAMPLERSTATETYPE SAVED_SS[] = {
	D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_MIPFILTER, D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV,
};
static const int N_RS = sizeof(SAVED_RS) / sizeof(SAVED_RS[0]);
static const int N_TSS = sizeof(SAVED_TSS) / sizeof(SAVED_TSS[0]);
static const int N_SS = sizeof(SAVED_SS) / sizeof(SAVED_SS[0]);
static const UINT MAX_BATCH = 20000;   // Triangles a draw call.

// Note : this runs inside Present, after the game's frame is done, so it draws in a
// scene of its own. Direct3D keeps its state from one frame to the next, and the game
// may count on what it set : whatever this changes is put back exactly.
void OverlayEnd()
{
	IDirect3DDevice9* dev = g_dev;
	g_dev = 0;
	if ( !dev || g_verts.empty() ) return;

	// Save the game's state.
	DWORD rs[N_RS], tss0[N_TSS], tss1Color, tss1Alpha, ss[N_SS];
	for ( int i = 0; i < N_RS; i++ ) dev->GetRenderState( SAVED_RS[i], &rs[i] );
	for ( int i = 0; i < N_TSS; i++ ) dev->GetTextureStageState( 0, SAVED_TSS[i], &tss0[i] );
	dev->GetTextureStageState( 1, D3DTSS_COLOROP, &tss1Color );
	dev->GetTextureStageState( 1, D3DTSS_ALPHAOP, &tss1Alpha );
	for ( int i = 0; i < N_SS; i++ ) dev->GetSamplerState( 0, SAVED_SS[i], &ss[i] );
	DWORD fvf = 0;
	dev->GetFVF( &fvf );
	IDirect3DVertexDeclaration9* decl = 0;
	dev->GetVertexDeclaration( &decl );
	IDirect3DVertexShader9* vs = 0;
	dev->GetVertexShader( &vs );
	IDirect3DPixelShader9* ps = 0;
	dev->GetPixelShader( &ps );
	IDirect3DBaseTexture9* tex = 0;
	dev->GetTexture( 0, &tex );
	IDirect3DVertexBuffer9* stream = 0;
	UINT streamOffset = 0, streamStride = 0;
	dev->GetStreamSource( 0, &stream, &streamOffset, &streamStride );

	// Draw : screen-space vertices, alpha blended, no depth, no fog or lighting. The
	// vertex color times the texture : glyphs, or the plain white corner for shapes.
	if ( SUCCEEDED( dev->BeginScene() ) ) {
		dev->SetVertexShader( 0 );
		dev->SetPixelShader( 0 );
		dev->SetFVF( VERTEX_FVF );
		dev->SetRenderState( D3DRS_ZENABLE, D3DZB_FALSE );
		dev->SetRenderState( D3DRS_ZWRITEENABLE, FALSE );
		dev->SetRenderState( D3DRS_ALPHABLENDENABLE, TRUE );
		dev->SetRenderState( D3DRS_SRCBLEND, D3DBLEND_SRCALPHA );
		dev->SetRenderState( D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA );
		dev->SetRenderState( D3DRS_BLENDOP, D3DBLENDOP_ADD );
		dev->SetRenderState( D3DRS_ALPHATESTENABLE, FALSE );
		dev->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE );
		dev->SetRenderState( D3DRS_LIGHTING, FALSE );
		dev->SetRenderState( D3DRS_FOGENABLE, FALSE );
		dev->SetRenderState( D3DRS_STENCILENABLE, FALSE );
		dev->SetRenderState( D3DRS_SCISSORTESTENABLE, FALSE );
		dev->SetRenderState( D3DRS_COLORWRITEENABLE, 0xF );
		dev->SetRenderState( D3DRS_FILLMODE, D3DFILL_SOLID );
		dev->SetRenderState( D3DRS_SEPARATEALPHABLENDENABLE, FALSE );
		dev->SetRenderState( D3DRS_SRGBWRITEENABLE, FALSE );
		dev->SetRenderState( D3DRS_SHADEMODE, D3DSHADE_GOURAUD );
		dev->SetRenderState( D3DRS_CLIPPING, TRUE );
		dev->SetTextureStageState( 0, D3DTSS_TEXCOORDINDEX, 0 );
		dev->SetTextureStageState( 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE );
		dev->SetTextureStageState( 1, D3DTSS_COLOROP, D3DTOP_DISABLE );
		dev->SetTextureStageState( 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE );
		dev->SetSamplerState( 0, D3DSAMP_MINFILTER, D3DTEXF_POINT );   // Texel for pixel.
		dev->SetSamplerState( 0, D3DSAMP_MAGFILTER, D3DTEXF_POINT );
		dev->SetSamplerState( 0, D3DSAMP_MIPFILTER, D3DTEXF_NONE );
		dev->SetSamplerState( 0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP );
		dev->SetSamplerState( 0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP );
		dev->SetTexture( 0, g_atlas );
		dev->SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_MODULATE );
		dev->SetTextureStageState( 0, D3DTSS_COLORARG1, D3DTA_TEXTURE );
		dev->SetTextureStageState( 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE );
		dev->SetTextureStageState( 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE );
		dev->SetTextureStageState( 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE );
		dev->SetTextureStageState( 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE );
		const UINT triangles = (UINT) g_verts.size() / 3;
		for ( UINT first = 0; first < triangles; first += MAX_BATCH ) {
			UINT count = triangles - first < MAX_BATCH ? triangles - first : MAX_BATCH;
			dev->DrawPrimitiveUP( D3DPT_TRIANGLELIST, count, &g_verts[first * 3], sizeof(Vertex) );
		}
		dev->EndScene();
	}

	// Put the game's state back (the Get calls added references : released here).
	for ( int i = 0; i < N_RS; i++ ) dev->SetRenderState( SAVED_RS[i], rs[i] );
	for ( int i = 0; i < N_TSS; i++ ) dev->SetTextureStageState( 0, SAVED_TSS[i], tss0[i] );
	dev->SetTextureStageState( 1, D3DTSS_COLOROP, tss1Color );
	dev->SetTextureStageState( 1, D3DTSS_ALPHAOP, tss1Alpha );
	for ( int i = 0; i < N_SS; i++ ) dev->SetSamplerState( 0, SAVED_SS[i], ss[i] );
	dev->SetTexture( 0, tex );
	if ( tex ) tex->Release();
	dev->SetPixelShader( ps );
	if ( ps ) ps->Release();
	dev->SetVertexShader( vs );
	if ( vs ) vs->Release();
	if ( decl ) { dev->SetVertexDeclaration( decl ); decl->Release(); }
	else dev->SetFVF( fvf );
	dev->SetStreamSource( 0, stream, streamOffset, streamStride );
	if ( stream ) stream->Release();
}
