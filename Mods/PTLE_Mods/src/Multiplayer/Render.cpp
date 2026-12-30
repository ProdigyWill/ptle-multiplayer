#include "Render.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Outfits.h"
#include "Input.h"
#include "MenuPages.h"
#include "AnimViewer.h"

#include "overlay.h"
#include "menu.h"
#include "ui.h"
#include "net/transport.h"
#include "util/MatrixUtils.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/PropHelp.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/DisguiseBrowser.h"
#include "levels/FlagDraw.h"
#include "levels/LevelHud.h"
#include "levels/MusicAreas.h"
#include "levels/LevelCamera.h"
#include "levels/LevelShots.h"
#include "tests.h"

#include "injector/injector.hpp"

#include "ptle/EIEvilHarryP.h"
#include "ptle/math/Vector3f.h"

#include <Windows.h>
#include <d3d9.h>
#include <intrin.h>

#include <time.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>


volatile LONG g_cropPending = 0;                 // A cropped grab, taken in Present.
char g_cropName[64];
RECT g_crop;

// --------------------------------------------------------------------------------
// Toasts.
// Messages shown at the bottom of the screen for a few seconds (e.g. "Bob joined").
// --------------------------------------------------------------------------------

static const int MAX_TOASTS = 4;
static const uint32_t TOAST_MS = 5000;
static struct { char text[96]; uint32_t time; } g_toasts[MAX_TOASTS];

// The newest goes on top; the oldest of MAX_TOASTS + 1 is dropped.
void Toast( const char* fmt, ... )
{
	for ( int i = MAX_TOASTS - 1; i > 0; i-- ) g_toasts[i] = g_toasts[i - 1];
	va_list args;
	va_start( args, fmt );
	vsnprintf_s( g_toasts[0].text, _TRUNCATE, fmt, args );
	va_end( args );
	g_toasts[0].time = NetNowMs();
}



// --------------------------------------------------------------------------------
// Name tags : where the top of a puppet's head lands on screen, from the camera
// matrices the game rendered it with. Drawn when the frame is presented.
// --------------------------------------------------------------------------------
static const float TAG_ABOVE_FEET = 5.6F;   // The top of Harry's head (measured on screenshots).
uint32_t g_presentCount = 1;

// The camera : the game builds its matrix each frame with a look-at (0x6EE560,
// called from 0x449B9A : eye, target, up), the camera's own world matrix (it looks
// down its -Z). Its projection is captured below (right-handed : w is minus the
// view depth; 50 degrees, 4:3, whatever the window's shape). The matrix at 0x926A40
// looks like one but isn't the main view's.
//
// Each camera mode builds it with its own call (about thirty : the usual one behind
// Harry, 0x449B9A, but also looking around and aiming in first person, and others),
// all into a camera's matrix at +0xE0. Only hooking the usual one left the camera
// as it was when another mode took over : aiming the TNT, another player's tag
// jumped onto Harry's head. All are hooked. Most build a camera of their own (the
// mode's), which the usual call then follows : the main camera is the one it
// writes, used whenever it was built this frame; otherwise the last camera built
// this frame. A frame where none was (a cutscene, its own camera) shows no tags.
typedef Matrix4f* (__thiscall *LookAtFunc)( Matrix4f*, Vector3f*, Vector3f*, Vector3f* );
static const uint32_t CAMERA_LOOKAT_CALL = 0x449B9A;
static const LookAtFunc CameraLookAt = (LookAtFunc) 0x6EE560;
Matrix4f g_cameraWorld;
bool g_haveCamera = false;
uint32_t g_cameraSite = 0;                  // The call that built it.
static Matrix4f* g_mainCamera = 0;          // What the usual call (0x449B9A) writes.
static uint32_t g_mainCameraFrame = 0;
int g_cameraSiteCount[NUM_CAMERA_LOOKAT_CALLS];

TagDiag g_tagDiag;
bool g_tagDiagOn = false;

// Every camera matrix the game builds (CAMERA_LOOKAT_CALLS). The main camera's wins
// in a frame it was built in; otherwise (cutscenes, other cameras) the last one built
// is the one name tags are placed with.
static Matrix4f* __fastcall CameraLookAt_Hook( Matrix4f* self, void*, Vector3f* eye, Vector3f* target, Vector3f* up )
{
	Matrix4f* m = CameraLookAt( self, eye, target, up );
	uint32_t site = (uint32_t) _ReturnAddress() - 5;
	for ( int i = 0; i < NUM_CAMERA_LOOKAT_CALLS; i++ ) {
		if ( CAMERA_LOOKAT_CALLS[i] != site ) continue;
		if ( g_cameraSiteCount[i]++ == 0 ) mp_log( "[MP] Camera built by 0x%.8X (camera matrix 0x%.8X), eye (%.1f, %.1f, %.1f) : first time.\n", site, self, eye->x, eye->y, eye->z );
		break;
	}
	if ( site == CAMERA_LOOKAT_CALL ) g_mainCamera = self;
	bool main = self == g_mainCamera;
	if ( main ) g_mainCameraFrame = g_presentCount;
	else if ( g_mainCameraFrame == g_presentCount ) return m;   // The main camera is this frame's.
	g_cameraWorld = *m;
	g_haveCamera = true;
	g_cameraSite = site;
	if ( g_tagDiagOn ) {
		if ( g_tagDiag.lookAtsThisFrame < 4 ) g_tagDiag.eyes[g_tagDiag.lookAtsThisFrame] = *eye;
		g_tagDiag.lookAtsThisFrame++;
		g_tagDiag.lookAts++;
	}
	return m;
}

// The perspective matrix, built at 0x6EE990 (called from 0x634B1C) : captured.
typedef Matrix4f* (__thiscall *PerspectiveFunc)( Matrix4f*, float, float, float, float );
static const uint32_t PERSPECTIVE_CALL = 0x634B1C;
static const PerspectiveFunc MakePerspective = (PerspectiveFunc) 0x6EE990;
static Matrix4f g_cameraProj;
static bool g_haveProj = false;

const Matrix4f* CameraProjection()
{
	return g_haveProj ? &g_cameraProj : 0;
}

// The projection the game renders with, kept for placing name tags.
static Matrix4f* __fastcall Perspective_Hook( Matrix4f* self, void*, float a, float b, float c, float d )
{
	Matrix4f* m = MakePerspective( self, a, b, c, d );
	g_cameraProj = *m;
	static int logged = 0;
	if ( logged < 2 ) {
		logged++;
		const float (*p)[4] = m->data;
		mp_log( "[MP] Perspective (%.3f, %.3f, %.3f, %.3f) : %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f\n", a, b, c, d,
			p[0][0], p[1][1], p[2][0], p[2][1], p[2][2], p[2][3], p[3][2], p[3][3] );
	}
	g_haveProj = true;
	return m;
}

// The renderer's own view (what it draws with) : set through 0x64A480 (a view
// matrix), 0x64A4C0 (a camera matrix) or 0x64A500 (a look-at), each keeping the
// view at +0xB0 and the camera's matrix at +0xF0.
Matrix4f g_rendCam;
uint32_t g_rendFrame = 0, g_rendSets = 0, g_rendSetsMax = 0;
static uint32_t g_rendSetsThisFrame = 0;
void* g_rendSelf = 0;
static Vector3f g_rendEyes[4];
int g_rendTwiceLogged = 0;
static void NoteRendererView( void* self )
{
	if ( g_rendFrame != g_presentCount ) { g_rendSetsThisFrame = 0; g_rendFrame = g_presentCount; }
	if ( g_rendSetsThisFrame < 4 ) g_rendEyes[g_rendSetsThisFrame] = *(Vector3f*) ((uint8_t*) self + 0xF0 + 0x30);
	g_rendSetsThisFrame++;
	if ( g_rendSetsThisFrame > g_rendSetsMax ) g_rendSetsMax = g_rendSetsThisFrame;
	g_rendSets++;
	g_rendSelf = self;
	g_rendCam = *(Matrix4f*) ((uint8_t*) self + 0xF0);
}
typedef void (__thiscall *RendSetMatrixFunc)( void*, Matrix4f* );
typedef void (__thiscall *RendLookAtFunc)( void*, Vector3f*, Vector3f*, Vector3f* );
// Another view of the level than the game's (true : set) : a custom level's shot, or the autotest's own.
static bool SetOtherView( void* self )
{
	Vector3f eye, target, up = { 0.0F, 0.0F, 1.0F };
	if ( !TestCamera( &eye, &target ) && !LevelShotCamera( &eye, &target ) ) return false;
	((RendLookAtFunc) 0x64A500)( self, &eye, &target, &up );
	NoteRendererView( self );
	return true;
}
static void __fastcall RendSetView_Hook( void* self, void*, Matrix4f* m )
{
	if ( SetOtherView( self ) ) return;
	Matrix4f camera, view;
	if ( MatInverseAffine( *m, &camera ) && KeepCameraIn( (Vector3f*) &camera.data[3][0] ) && MatInverseAffine( camera, &view ) ) m = &view;
	((RendSetMatrixFunc) 0x64A480)( self, m );
	NoteRendererView( self );
}
static void __fastcall RendSetCamera_Hook( void* self, void*, Matrix4f* m )
{
	if ( SetOtherView( self ) ) return;
	Matrix4f camera = *m;
	if ( KeepCameraIn( (Vector3f*) &camera.data[3][0] ) ) m = &camera;
	((RendSetMatrixFunc) 0x64A4C0)( self, m );
	NoteRendererView( self );
}
static void __fastcall RendLookAt_Hook( void* self, void*, Vector3f* e, Vector3f* t, Vector3f* u )
{
	if ( SetOtherView( self ) ) return;
	Vector3f eye = *e;
	if ( KeepCameraIn( &eye ) ) e = &eye;
	((RendLookAtFunc) 0x64A500)( self, e, t, u );
	NoteRendererView( self );
}

void HookCamera()
{
	{
		struct { uint32_t site, target; void* hook; } calls[] = {
			{ 0x634C2E, 0x64A480, &RendSetView_Hook }, { 0x634BFE, 0x64A4C0, &RendSetCamera_Hook }, { 0x634BD6, 0x64A500, &RendLookAt_Hook } };
		for ( auto& c : calls ) {
			if ( *(uint8_t*) c.site == 0xE8 && c.site + 5 + *(int32_t*) (c.site + 1) == c.target ) injector::MakeCALL( c.site, c.hook );
			else mp_log( "[MP] Renderer view call 0x%.8X isn't what we expect.\n", c.site );
		}
	}
	static const uint8_t PERSPECTIVE_ORIGINAL[5] = { 0xE8, 0x6F, 0x9E, 0x0B, 0x00 };   // call 0x6EE990.
	if ( memcmp( (void*) PERSPECTIVE_CALL, PERSPECTIVE_ORIGINAL, 5 ) == 0 ) injector::MakeCALL( PERSPECTIVE_CALL, &Perspective_Hook );
	else mp_log( "[MP] The perspective call isn't what we expect.\n" );

	int hooked = 0;
	for ( int i = 0; i < NUM_CAMERA_LOOKAT_CALLS; i++ ) {
		uint32_t site = CAMERA_LOOKAT_CALLS[i];
		if ( *(uint8_t*) site != 0xE8 || site + 5 + *(int32_t*) (site + 1) != (uint32_t) CameraLookAt ) {
			mp_log( "[MP] Camera call 0x%.8X isn't what we expect%s.\n", site, site == CAMERA_LOOKAT_CALL ? " (free camera on?)" : "" );
			continue;
		}
		injector::MakeCALL( site, &CameraLookAt_Hook );
		hooked++;
	}
	if ( !hooked ) mp_log( "[MP] No camera call hooked : no name tags.\n" );
}

int g_tagPasses[2] = { 0, 0 };          // Puppet draws elsewhere than to the screen, and to the screen (diagnostics).
#ifdef PTLE_MP_EMBEDTESTS
uint32_t g_puppetScreenFrame = 0;      // The last frame a puppet was drawn to the screen.
#endif

void NoteNameTag( Peer* peer, EIEvilHarryP* p )
{
	Matrix4f view;
	if ( !g_haveCamera || !MatInverseAffine( g_cameraWorld, &view ) ) return;
	if ( !g_haveProj ) return;
	const float* proj = &g_cameraProj.data[0][0];
	IDirect3DDevice9* dev = *(IDirect3DDevice9**) RENDERER_DEVICE;
	D3DVIEWPORT9 vp;
	if ( !dev || FAILED( dev->GetViewport( &vp ) ) ) return;

	// Levels with water also draw him into a 512x512 texture, their reflection. Some
	// draw him once for the screen and once for it (the Great Tree, Butterfly Glade);
	// others once only, while the reflection's texture is the target, and the screen
	// shows that same draw (Jungle Canyon, Bittenbinder's Camp, Cavern Lake...). Only
	// accepting a draw to the screen left those without a tag, and the Great Tree's
	// flickering in the frames it skipped the screen's. The camera captured is the
	// main view's whatever the target (one look-at a frame, water levels too), so
	// the tag is placed with it on the screen's own image, whichever draw this is.
	IDirect3DSurface9* target = 0;
	IDirect3DSurface9* screen = 0;
	bool onScreen = SUCCEEDED( dev->GetRenderTarget( 0, &target ) ) && SUCCEEDED( dev->GetBackBuffer( 0, 0, D3DBACKBUFFER_TYPE_MONO, &screen ) ) && target == screen;
	D3DSURFACE_DESC screenDesc = { };
	bool haveScreen = screen && SUCCEEDED( screen->GetDesc( &screenDesc ) );
	if ( target ) target->Release();
	if ( screen ) screen->Release();
	if ( !onScreen ) {
		if ( !haveScreen ) return;
		vp.X = vp.Y = 0;
		vp.Width = screenDesc.Width;
		vp.Height = screenDesc.Height;
	}
	g_tagPasses[onScreen ? 1 : 0]++;
#ifdef PTLE_MP_EMBEDTESTS
	if ( onScreen ) g_puppetScreenFrame = g_presentCount;
#endif
	if ( g_tagDiagOn ) {
		D3DSURFACE_DESC d = { };
		IDirect3DSurface9* rt = 0;
		if ( SUCCEEDED( dev->GetRenderTarget( 0, &rt ) ) && rt ) { rt->GetDesc( &d ); rt->Release(); }
		if ( onScreen ) { g_tagDiag.drawsOnScreen++; g_tagDiag.screenW = d.Width; g_tagDiag.screenH = d.Height; }
		else { g_tagDiag.drawsElsewhere++; g_tagDiag.elseW = d.Width; g_tagDiag.elseH = d.Height; }
		if ( g_tagDiag.frames >= 30 && g_tagDiag.sampleLogged < 2 ) {
			g_tagDiag.sampleLogged++;
			const float* e = &g_cameraWorld.data[3][0];
			mp_log( "[AT] TAGS sample : draw to %s %ux%u, viewport %ux%u at (%u, %u); camera eye now (%.1f, %.1f, %.1f); %d look-at(s) this frame so far :\n",
				onScreen ? "screen" : "other target", d.Width, d.Height, vp.Width, vp.Height, vp.X, vp.Y, e[0], e[1], e[2], g_tagDiag.lookAtsThisFrame );
			for ( int i = 0; i < g_tagDiag.lookAtsThisFrame && i < 4; i++ )
				mp_log( "[AT]   look-at %d : eye (%.1f, %.1f, %.1f)\n", i, g_tagDiag.eyes[i].x, g_tagDiag.eyes[i].y, g_tagDiag.eyes[i].z );
		}
	}

	// Above his head : his transform is at his feet. (The highest bone isn't reliable :
	// some bones, not drawn, sit far above him in some poses.) Placed again each
	// frame it's shown (PlaceNameTag); this one is for the logs and tests.
	const Matrix4f& m = p->m_transformMatrix;
	float x = m.data[3][0], y = m.data[3][1], z = m.data[3][2] + TAG_ABOVE_FEET;

	float v[4], c[4];   // Row vector times view, times projection.
	for ( int j = 0; j < 4; j++ ) v[j] = x * view.data[0][j] + y * view.data[1][j] + z * view.data[2][j] + view.data[3][j];
	for ( int j = 0; j < 4; j++ ) c[j] = v[0] * proj[j] + v[1] * proj[4 + j] + v[2] * proj[8 + j] + v[3] * proj[12 + j];
	if ( c[3] < 0.1F ) { if ( g_tagDiagOn ) g_tagDiag.behind++; return; }   // Behind the camera.
	if ( g_tagDiagOn ) g_tagDiag.noted++;
	peer->puppet.tagX = vp.X + (c[0] / c[3] + 1.0F) * 0.5F * vp.Width;
	peer->puppet.tagY = vp.Y + (1.0F - c[1] / c[3]) * 0.5F * vp.Height;
	peer->puppet.tagDepth = c[3];
	peer->puppet.tagFrame = g_presentCount;

	static int logged = 0;
	if ( logged < 3 ) {
		logged++;
		mp_log( "[MP] Name tag : head (%.1f, %.1f, %.1f) at screen (%.0f, %.0f), depth %.1f, viewport %ux%u.\n",
			x, y, z, peer->puppet.tagX, peer->puppet.tagY, peer->puppet.tagDepth, vp.Width, vp.Height );
	}
}

bool g_showTags = true;           // Names above the other players.
int g_tagFadeFrom = 100, g_tagFadeTo = 200;
bool g_showList = false;          // The player list stays on screen while playing.

// Writes a 24-bit bottom-up image to logs\shots\<name>.bmp.
static void WriteBmp( const char* name, int w, int h, const void* bits )
{
	char path[MAX_PATH];
	sprintf_s( path, "%s\\shots", g_logDir );
	CreateDirectoryA( path, 0 );
	sprintf_s( path, "%s\\shots\\%s.bmp", g_logDir, name );

	BITMAPINFOHEADER ih; ZeroMemory( &ih, sizeof(ih) );
	ih.biSize = sizeof(BITMAPINFOHEADER);
	ih.biWidth = w;
	ih.biHeight = h;   // Bottom-up, as BMP files expect.
	ih.biPlanes = 1;
	ih.biBitCount = 24;
	ih.biCompression = BI_RGB;
	DWORD imageSize = (((w * 3) + 3) & ~3) * h;
	BITMAPFILEHEADER fh; ZeroMemory( &fh, sizeof(fh) );
	fh.bfType = 0x4D42;
	fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
	fh.bfSize = fh.bfOffBits + imageSize;

	FILE* f = 0;
	if ( fopen_s( &f, path, "wb" ) == 0 && f ) {
		fwrite( &fh, sizeof(fh), 1, f );
		fwrite( &ih, sizeof(ih), 1, f );
		fwrite( bits, imageSize, 1, f );
		fclose( f );
		mp_log( "[AT] Screenshot : shots\\%s.bmp\n", name );
	}
}

// Foreground : grabs the game window's client area from the screen.
void GrabScreen( const char* name )
{
	HWND wnd = *HWND_GAME_WINDOW;
	RECT rc;
	GetClientRect( wnd, &rc );
	POINT origin = { 0, 0 };
	ClientToScreen( wnd, &origin );
	int w = rc.right - rc.left, h = rc.bottom - rc.top;
	if ( w <= 0 || h <= 0 ) return;

	HDC screen = GetDC( 0 );
	HDC mem = CreateCompatibleDC( screen );
	BITMAPINFO bi; ZeroMemory( &bi, sizeof(bi) );
	bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bi.bmiHeader.biWidth = w;
	bi.bmiHeader.biHeight = h;
	bi.bmiHeader.biPlanes = 1;
	bi.bmiHeader.biBitCount = 24;
	bi.bmiHeader.biCompression = BI_RGB;
	void* bits = 0;
	HBITMAP dib = CreateDIBSection( screen, &bi, DIB_RGB_COLORS, &bits, 0, 0 );
	HGDIOBJ old = SelectObject( mem, dib );
	BitBlt( mem, 0, 0, w, h, screen, origin.x, origin.y, SRCCOPY | CAPTUREBLT );
	GdiFlush();
	WriteBmp( name, w, h, bits );
	SelectObject( mem, old );
	DeleteObject( dib );
	DeleteDC( mem );
	ReleaseDC( 0, screen );
}

// Background : the window may be covered (and its Direct3D 9 output isn't in what
// Windows can capture of it), so the frame is copied from the back buffer right
// before the game presents it. The renderer is a static object at 0x926790 with
// its IDirect3DDevice9 at +0x74 (filled by CreateDevice at 0x697FB2).
static const int VTABLE_SLOT_PRESENT = 17;   // IDirect3DDevice9::Present.
PresentFunc g_origPresent = 0;
volatile LONG g_grabRequested = 0;
char g_grabName[64];
HANDLE g_grabDone = 0;

// Saves the frame being presented as a screenshot (the tests'; logs\shots), cropped
// to crop if there's one.
static void GrabBackBuffer( IDirect3DDevice9* dev, const char* name, const RECT* crop )
{
	IDirect3DSurface9* back = 0;
	IDirect3DSurface9* resolved = 0;
	IDirect3DSurface9* copy = 0;
	if ( FAILED( dev->GetBackBuffer( 0, 0, D3DBACKBUFFER_TYPE_MONO, &back ) ) ) { mp_log( "[AT] Screenshot : no back buffer.\n" ); return; }
	D3DSURFACE_DESC d;
	back->GetDesc( &d );
	IDirect3DSurface9* source = back;
	if ( d.MultiSampleType != D3DMULTISAMPLE_NONE
	  && SUCCEEDED( dev->CreateRenderTarget( d.Width, d.Height, d.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, 0 ) )
	  && SUCCEEDED( dev->StretchRect( back, 0, resolved, 0, D3DTEXF_NONE ) ) ) {
		source = resolved;
	}
	D3DLOCKED_RECT lr;
	if ( SUCCEEDED( dev->CreateOffscreenPlainSurface( d.Width, d.Height, d.Format, D3DPOOL_SYSTEMMEM, &copy, 0 ) )
	  && SUCCEEDED( dev->GetRenderTargetData( source, copy ) )
	  && SUCCEEDED( copy->LockRect( &lr, 0, D3DLOCK_READONLY ) ) ) {
		int x0 = 0, y0 = 0, w = d.Width, h = d.Height;
		if ( crop ) {   // Clamped to the frame.
			x0 = max( 0, (int) crop->left ); y0 = max( 0, (int) crop->top );
			w = min( (int) d.Width, (int) crop->right ) - x0; h = min( (int) d.Height, (int) crop->bottom ) - y0;
			if ( w <= 0 || h <= 0 ) { x0 = y0 = 0; w = d.Width; h = d.Height; }
		}
		int bpp = (d.Format == D3DFMT_X8R8G8B8 || d.Format == D3DFMT_A8R8G8B8) ? 4 : 2;
		int stride = ((w * 3) + 3) & ~3;
		uint8_t* bits = (uint8_t*) calloc( stride, h );
		for ( int y = 0; bits && y < h; y++ ) {
			const uint8_t* src = (const uint8_t*) lr.pBits + (y0 + y) * lr.Pitch + x0 * bpp;
			uint8_t* dst = bits + (h - 1 - y) * stride;
			for ( int x = 0; x < w; x++, dst += 3 ) {
				if ( d.Format == D3DFMT_X8R8G8B8 || d.Format == D3DFMT_A8R8G8B8 ) {
					dst[0] = src[x * 4]; dst[1] = src[x * 4 + 1]; dst[2] = src[x * 4 + 2];
				}
				else {   // 16-bit : R5G6B5, or X1R5G5B5.
					uint16_t v = ((const uint16_t*) src)[x];
					bool g6 = d.Format == D3DFMT_R5G6B5;
					dst[0] = (uint8_t) ((v & 0x1F) << 3);
					dst[1] = (uint8_t) (g6 ? ((v >> 5) & 0x3F) << 2 : ((v >> 5) & 0x1F) << 3);
					dst[2] = (uint8_t) (g6 ? ((v >> 11) & 0x1F) << 3 : ((v >> 10) & 0x1F) << 3);
				}
			}
		}
		if ( bits ) WriteBmp( name, w, h, bits );
		free( bits );
		copy->UnlockRect();
	}
	else {
		mp_log( "[AT] Screenshot : couldn't read the back buffer (format %d).\n", d.Format );
	}
	if ( copy ) copy->Release();
	if ( resolved ) resolved->Release();
	back->Release();
}

static void DrawOverlay( IDirect3DDevice9* dev );

// Each frame, just before it's shown : the network keeps going while Harry doesn't tick,
// the overlay is drawn on the frame, and screenshots asked for are taken.
static HRESULT __stdcall Present_Hook( IDirect3DDevice9* dev, const RECT* src, const RECT* dst, HWND wnd, const RGNDATA* dirty )
{
	// Loading, menus, pause : Harry doesn't tick, but the room still hears from us
	// (and we from it).
	NetUpdateFromDrawing();
#ifdef PTLE_MP_EMBEDTESTS
	if ( g_zoneTest ) TestZoneFrame();
#endif
	FlagsFrameEnds( dev );
	DrawOverlay( dev );
	g_presentCount++;
	if ( g_tagDiagOn ) {
		g_tagDiag.frames++;
		if ( g_tagDiag.lookAtsThisFrame > g_tagDiag.maxLookAts ) g_tagDiag.maxLookAts = g_tagDiag.lookAtsThisFrame;
		g_tagDiag.lookAtsThisFrame = 0;
		if ( g_rendFrame + 1 == g_presentCount && g_rendSetsThisFrame >= 2 && g_rendTwiceLogged < 6 ) {
			g_rendTwiceLogged++;
			mp_log( "[AT] TAGS renderer view set %u times in a frame :", g_rendSetsThisFrame );
			for ( uint32_t i = 0; i < g_rendSetsThisFrame && i < 4; i++ ) mp_log( " (%.1f, %.1f, %.1f)", g_rendEyes[i].x, g_rendEyes[i].y, g_rendEyes[i].z );
			mp_log( "; look-at camera (%.1f, %.1f, %.1f).\n", g_cameraWorld.data[3][0], g_cameraWorld.data[3][1], g_cameraWorld.data[3][2] );
		}
	}
	if ( g_cropPending ) {
		GrabBackBuffer( dev, g_cropName, &g_crop );
		InterlockedExchange( &g_cropPending, 0 );
	}
	if ( g_grabRequested ) {
		GrabBackBuffer( dev, g_grabName, 0 );
		InterlockedExchange( &g_grabRequested, 0 );
		SetEvent( g_grabDone );
	}
	return g_origPresent( dev, src, dst, wnd, dirty );
}

// Hooks the device's Present once it exists.
bool HookPresent()
{
	if ( g_origPresent ) return true;
	IDirect3DDevice9* dev = *(IDirect3DDevice9**) RENDERER_DEVICE;
	HMODULE d3d9 = GetModuleHandleA( "d3d9.dll" );
	if ( !dev || !d3d9 ) return false;
	// Windows' d3d9.dll gives each device its own copy of the vtable (heap memory),
	// so the check is on Present itself : it must be code in a loaded module.
	void** vtable = *(void***) dev;
	MEMORY_BASIC_INFORMATION mbi;
	if ( !VirtualQuery( vtable, &mbi, sizeof(mbi) ) || mbi.State != MEM_COMMIT
	  || !VirtualQuery( vtable[VTABLE_SLOT_PRESENT], &mbi, sizeof(mbi) ) || mbi.Type != MEM_IMAGE ) {
		mp_log( "[AT] The renderer's device (0x%.8X) doesn't look like a Direct3D 9 device.\n", (uint32_t) dev );
		return false;
	}
	char module[MAX_PATH] = "?";
	GetModuleFileNameA( (HMODULE) mbi.AllocationBase, module, MAX_PATH );
	mp_log( "[AT] Direct3D device 0x%.8X, Present in %s.\n", (uint32_t) dev, module );
	g_grabDone = CreateEventA( 0, FALSE, FALSE, 0 );
	g_origPresent = (PresentFunc) vtable[VTABLE_SLOT_PRESENT];
	injector::WriteMemory( &vtable[VTABLE_SLOT_PRESENT], &Present_Hook, true );
	HookRetroPalette( vtable );
	mp_log( "[AT] Screenshots come from the Direct3D back buffer.\n" );
	return true;
}

bool GetScreenView( IDirect3DDevice9* dev, ScreenView& out )
{
	// The view the renderer drew this frame with (the last it was given : any
	// reflection comes first), whichever camera mode built it. Choosing among the
	// cameras' own look-ats instead left the tag behind when aiming the TNT, and
	// jumping about while the camera swung into it.
	if ( !g_haveProj || g_presentCount - g_rendFrame > 1 || !MatInverseAffine(g_rendCam, &out.view) ) return false;

	IDirect3DSurface9* screen = 0;
	D3DSURFACE_DESC d = { };
	const bool ok = SUCCEEDED( dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &screen) ) && screen && SUCCEEDED( screen->GetDesc(&d) );
	if ( screen ) screen->Release();
	out.width  = (float) d.Width;
	out.height = (float) d.Height;
	return ok;
}

void ToClip( const ScreenView& view, const Vector3f& at, float clip[4] )
{
	const float* proj = &g_cameraProj.data[0][0];
	float v[4];
	for ( int j = 0; j < 4; j++ ) v[j] = at.x * view.view.data[0][j] + at.y * view.view.data[1][j] + at.z * view.view.data[2][j] + view.view.data[3][j];
	for ( int j = 0; j < 4; j++ ) clip[j] = v[0] * proj[j] + v[1] * proj[4 + j] + v[2] * proj[8 + j] + v[3] * proj[12 + j];
}

// Where a puppet's tag goes on the screen now : the camera of this frame, the
// puppet where it is. The game doesn't draw a puppet in every frame where it's seen
// through a wall (St. Claire's camp at night : one frame in two or three) : a tag
// only shown on frames it was drawn flickered there. It stays up for a few frames
// after the last draw, placed again each frame. False : not shown.
static const uint32_t TAG_GRACE_FRAMES = 12;

bool PlaceNameTag( const Peer& peer, IDirect3DDevice9* dev, float* x, float* y, float* depth )
{
	EIEvilHarryP* p = peer.puppet.beast;
	if ( !p || !peer.puppet.tagFrame || g_presentCount - peer.puppet.tagFrame > TAG_GRACE_FRAMES || g_levelLeaving ) return false;

	ScreenView view;
	if ( !GetScreenView( dev, view ) ) return false;

	const Matrix4f& m = p->m_transformMatrix;
	const Vector3f over = { m.data[3][0], m.data[3][1], m.data[3][2] + TAG_ABOVE_FEET };
	float c[4];
	ToClip( view, over, c );
	if ( c[3] < 0.1F ) return false;   // Behind the camera.

	*x = (c[0] / c[3] + 1.0F) * 0.5F * view.width;
	*y = (1.0F - c[1] / c[3]) * 0.5F * view.height;
	*depth = c[3];
	return true;
}

// --------------------------------------------------------------------------------
// The overlay : name tags over the other players, the player list (F1, Display), and
// "joined" / "left" messages.
// --------------------------------------------------------------------------------

// The other players' names, over their heads (as the game drew them this frame),
// fading out with the camera distance : a dot of their color and their name, in a
// pill pointing down at them.
static void DrawNameTags( IDirect3DDevice9* dev, float h )
{
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const Peer& p = g_peers[i];

		float tagX, tagY, tagDepth;
		if ( !g_showTags || g_menu.IsOpen() || EmoteWheelShown() || HiddenFromMe(p.id) || !PlaceNameTag(p, dev, &tagX, &tagY, &tagDepth) ) continue;

		const float from = (float) g_tagFadeFrom, to = (float) g_tagFadeTo;
		const float alpha = to > from ? 1.0F - (tagDepth - from) / (to - from) : (tagDepth < from ? 1.0F : 0.0F);
		if ( alpha <= 0.0F ) continue;

		OverlaySetAlpha( alpha );
		OverlaySetFont( FONT_BOLD );
		const char* name = PlayerName( p.id );
		const float dot = floorf( h * 0.22F ), gap = floorf( h * 0.45F ), ph = floorf( h * 1.5F );
		const float w = floorf( OverlayTextWidth( name ) + dot * 2.0F + gap + h * 1.1F );
		const float x = floorf( tagX - w * 0.5F ), mid = floorf( tagY - h * 1.35F ), y = mid - ph * 0.5F;
		OverlayRoundRect( x, y, w, ph, ph * 0.5F, 0xB8101412 );
		OverlayTriangle( tagX - h * 0.3F, y + ph - 1.0F, tagX + h * 0.3F, y + ph - 1.0F, tagX, y + ph + h * 0.3F, 0xB8101412 );
		OverlayCircle( x + h * 0.55F + dot, mid, dot, PlayerColor( p.id ) );
		OverlayTextMid( x + h * 0.55F + dot * 2.0F + gap, mid, name, UI_TEXT );
	}
	OverlaySetAlpha( 1.0F );
	OverlaySetFont( FONT_BODY );
}

// The player list, top right (F1, Display) : the room, then each player with their
// avatar, and where they are. Returns where it ends (0 : not shown).
static float DrawPlayerList( float sw, float h )
{
	if ( !g_showList || g_menu.IsOpen() ) return 0.0F;

	PlayerRow rows[MAX_LIST_ROWS];
	const int count = BuildPlayerRows( rows );
	uint32_t statusColor;
	int ping;
	const char* status = RoomStatus( &statusColor, &ping );

	const float pad = floorf( h * 0.8F ), rowH = floorf( h * 1.75F ), headH = floorf( h * 2.2F ), footH = floorf( h * 1.9F );
	const float radius = floorf( h * 0.55F ), gap = floorf( h * 1.2F );

	// As wide as the longest row needs, up to 40% of the screen : long names and areas
	// are cut short ("..."), the areas first.
	OverlaySetFont( FONT_BOLD );
	float widest = OverlayTextWidth( status ) + h * 3.0F;
	for ( int i = 0; i < count; i++ ) {
		OverlaySetFont( FONT_BODY );
		float a = OverlayTextWidth( rows[i].name );
		OverlaySetFont( FONT_SMALL );
		float b = OverlayTextWidth( rows[i].where );
		if ( radius * 2.0F + h * 0.6F + a + gap + b > widest ) widest = radius * 2.0F + h * 0.6F + a + gap + b;
	}
	float most = floorf( sw * 0.4F );
	float w = ceilf( widest + 2.0F * pad ) + 1.0F;   // (A pixel short, the longest row was cut.)
	if ( w > most ) w = most;
	if ( w < h * 14.0F ) w = floorf( h * 14.0F );
	const float ph = headH + count * rowH + footH + (count ? pad * 0.4F : 0.0F);
	const float x = floorf( sw - w - h ), y = floorf( h );
	UiPanel( x, y, w, ph, floorf( h * 0.6F ), true );

	// The room, its dot, and the ping.
	float mid = floorf( y + headH * 0.5F );
	OverlayCircle( x + pad + 4.0F, mid, 4.0F, statusColor );
	OverlaySetFont( FONT_BOLD );
	char text[96];
	const float signalW = ping >= 0 ? floorf( h * 1.0F ) : 0.0F;
	OverlayFitText( status, w - 2.0F * pad - h * 0.8F - signalW - h * 0.4F, text, sizeof(text) );
	OverlayTextMid( x + pad + h * 0.8F, mid, text, UI_TEXT );
	if ( ping >= 0 ) {
		int bars = ping < 80 ? 4 : ping < 150 ? 3 : ping < 250 ? 2 : 1;
		UiSignal( x + w - pad - signalW, floorf( mid + h * 0.45F ), floorf( h * 0.9F ), bars, bars >= 3 ? UI_GOOD : bars == 2 ? UI_WARN : UI_BAD );
	}
	OverlayRect( x + pad * 0.5F, y + headH, w - pad, 1.0F, UI_HAIRLINE );

	// The players.
	for ( int i = 0; i < count; i++ ) {
		const PlayerRow& r = rows[i];
		mid = floorf( y + headH + pad * 0.2F + (i + 0.5F) * rowH );
		UiAvatar( x + pad + radius, mid, radius, r.id, r.name );
		const float nx = x + pad + radius * 2.0F + h * 0.6F, right = x + w - pad;
		OverlaySetFont( FONT_SMALL );
		char where[64];
		// (Half the row at least, and what a short name leaves.)
		OverlaySetFont( FONT_BODY );
		const float whereMax = fmaxf( (right - nx) * 0.5F, right - nx - gap - OverlayTextWidth( r.name ) );
		OverlaySetFont( FONT_SMALL );
		OverlayFitText( r.where, whereMax, where, sizeof(where) );
		const float ww = OverlayTextWidth( where );
		OverlayTextMid( right - ww, mid, where, strcmp( r.where, "Here" ) == 0 ? UI_GOOD : UI_TEXT_DIM );
		OverlaySetFont( FONT_BODY );
		char name[64];
		OverlayFitText( r.name, right - ww - gap - nx, name, sizeof(name) );
		OverlayTextMid( nx, mid, name, r.version[0] ? UI_WARN : UI_TEXT );
	}

	// How to open the menu.
	mid = floorf( y + ph - footH * 0.5F );
	OverlayRect( x + pad * 0.5F, y + ph - footH, w - pad, 1.0F, UI_HAIRLINE );
	UiKeys( x + pad, mid, "F1 : menu", UI_TEXT_FAINT );
	OverlaySetFont( FONT_BODY );
	return y + ph;
}

// Messages ("joined", "left"...) : bottom middle, the newest lowest; each rises and
// fades in, then fades out over its last second.
static void DrawToasts( uint32_t now, float sw, float sh, float h )
{
	float bottom = floorf( sh - h * 2.5F );
	OverlaySetFont( FONT_BODY );
	for ( int i = 0; i < MAX_TOASTS; i++ ) {
		if ( !g_toasts[i].text[0] || now - g_toasts[i].time >= TOAST_MS ) continue;
		const uint32_t age = now - g_toasts[i].time;
		float alpha = (TOAST_MS - age) / 1000.0F;   // Fades out over the last second.
		float in = age / 180.0F;
		if ( in > 1.0F ) in = 1.0F;
		if ( alpha > in ) alpha = in;
		const float rise = (1.0F - in) * (1.0F - in) * h * 0.8F;
		const float ph = floorf( h * 1.9F ), dot = floorf( h * 0.2F );
		const float w = floorf( OverlayTextWidth( g_toasts[i].text ) + h * 2.2F );
		const float x = floorf( (sw - w) * 0.5F ), y = floorf( bottom - ph + rise );
		OverlaySetAlpha( alpha );
		UiPanel( x, y, w, ph, ph * 0.5F, true );
		OverlayCircle( x + h * 0.75F, y + ph * 0.5F, dot, UI_ACCENT );
		OverlayTextMid( x + h * 1.3F, floorf( y + ph * 0.5F ), g_toasts[i].text, UI_TEXT );
		bottom -= ph + floorf( h * 0.45F );
	}
	OverlaySetAlpha( 1.0F );
}

// Under the health bar. Keep the timer beside the role when a prop changes
// disguises : only the right end of the panel grows or shrinks.
static void DrawHideAndSeekBox( float sw, float sh, float h )
{
	if ( !PlayingRoles() || g_menu.IsOpen() ) return;

	const bool hiding = g_hsMyRole == ROLE_HIDER;
	const bool hunt   = PlayingPropHunt();
	const OverlayRole role = hunt ? (hiding ? ROLE_ICON_PROP : ROLE_ICON_HUNTER) : (hiding ? ROLE_ICON_HIDER : ROLE_ICON_SEEKER);
	const Disguise* disguise = role == ROLE_ICON_PROP ? PhMyDisguise() : 0;
	const bool locked = role == ROLE_ICON_PROP && g_phLocked;

	// Align with the outer end of the health bar, including its gold tip.
	const float x    = floorf( sw * (22.0F / 640.0F) );
	const float y    = floorf( sh * 0.14F );
	const float size = floorf( h * 2.4F );
	const float mid  = y + floorf( size * 0.5F );
	const float gap  = floorf( h * 0.55F );
	const float half = floorf( h * 0.92F );

	const size_t mark = OverlayMark();
	float tx = x + size + floorf( h * 0.22F );
	// The bullseye is 5 pixels below the middle of its 64-pixel cell because of the dart.
	float lift = 0.0F;
	if ( role == ROLE_ICON_HUNTER ) lift = floorf( size * (5.0F / 64.0F) + 0.5F );
	if ( role == ROLE_ICON_SEEKER ) lift = floorf( size * 0.05F + 0.5F );
	if ( !OverlayRoleIcon( role, x, y - lift, size ) ) {
		static const char* const names[] = { "SEEKER", "HUNTER", "HIDER", "PROP" };
		tx = x + gap;
		tx += UiPill( tx, mid, names[role], hiding ? UI_ACCENT : UI_INFO, UI_ON_ACCENT ) + gap;
	}

	char hidden[16];
	FormatHideTime( g_hsMyHideMs, hidden, sizeof(hidden) );
	OverlaySetFont( FONT_BOLD );
	OverlayTextMid( tx, mid, hidden, UI_TEXT );
	tx += OverlayTextWidth( hidden );
	OverlaySetFont( FONT_BODY );

	if ( disguise || locked ) {
		tx += gap;
		OverlayRect( tx, mid - gap, 1.0F, gap * 2.0F, UI_FIELD_STRONG );
		tx += gap;
		if ( disguise ) {
			char name[64];
			const float right = g_showList ? sw - fmaxf( sw * 0.4F, h * 14.0F ) - h * 2 : sw - x;
			OverlayFitText( disguise->name, right - tx - gap * 1.5F - (locked ? h * 1.3F : 0.0F), name, sizeof(name) );
			OverlayTextMid( tx, mid, name, UI_TEXT_DIM );
			tx += OverlayTextWidth( name );
			if ( locked && name[0] ) tx += floorf( h * 0.4F );
		}
		if ( locked ) {
			UiPadlock( tx + h * 0.45F, mid, h * 0.9F );
			tx += h * 0.9F;
		}
	}

	const size_t panel = OverlayMark();
	UiPanel( x, mid - half, tx - x + floorf( h * 0.75F ), half * 2, half, true );
	OverlayMoveBehind( mark, panel );
	if ( role == ROLE_ICON_PROP ) DrawPropHelp( x, mid + half + gap, h );
}

// The animation viewer (F10, developer builds), bottom left : the clip and its notes.
static void DrawAnimViewer( float sh, float h )
{
	if ( !g_animViewer || g_animIndex >= g_animNoteCount ) return;

	const AnimNote& n = g_animNotes[g_animIndex];
	int stars = 0, place = 0;
	for ( int i = 0; i < g_animNoteCount; i++ ) {
		if ( g_animNotes[i].star ) { stars++; if ( i <= g_animIndex ) place++; }
	}
	char line[3][256];
	uint32_t colors[3] = { n.star ? UI_ACCENT : UI_TEXT, UI_TEXT, UI_TEXT_DIM };
	if ( g_animStarredOnly && stars )
		sprintf_s( line[0], "%sAnimation #%03d   (starred %d of %d)   0x%.8X   %s", n.star ? "* " : "", n.num, place, stars, n.crc, n.source );
	else
		sprintf_s( line[0], "%sAnimation #%03d   (%d of %d)   0x%.8X   %s", n.star ? "* " : "", n.num, g_animIndex + 1, g_animNoteCount, n.crc, n.source );
	if ( n.note[0] ) sprintf_s( line[1], "%s", n.note );
	else sprintf_s( line[1], "(no notes yet : %%LOCALAPPDATA%%\\PTLE Multiplayer\\anim-notes.txt)" );
	colors[1] = n.note[0] ? UI_TEXT : UI_TEXT_DIM;
	sprintf_s( line[2], "[ ] : previous / next (Shift : 10)   \\ : replay   F11 : star   ' : %s   F10 : close",
		g_animStarredOnly ? "all clips" : "starred only" );
	OverlaySetFont( FONT_BODY );
	const float pad = floorf( h * 0.8F ), lineH = floorf( h * 1.4F );
	float w = 0.0F;
	for ( int r = 0; r < 3; r++ ) { float a = OverlayTextWidth( line[r] ); if ( a > w ) w = a; }
	const float bw = w + 2.0F * pad, bh = 3 * lineH + 2.0F * pad * 0.7F;
	const float bx = h, by = floorf( sh - bh - h );
	UiPanel( bx, by, bw, bh, floorf( h * 0.6F ), true );
	for ( int r = 0; r < 3; r++ ) OverlayTextMid( bx + pad, floorf( by + pad * 0.7F + (r + 0.5F) * lineH ), line[r], colors[r] );
}

// The disguise browser (F9, developer builds), bottom left : the model Harry wears.
static void DrawDisguiseBrowser( float sh, float h )
{
	char line[2][256];
	if ( !DisguiseBrowserText( line[0], line[1], sizeof(line[0]) ) ) return;

	OverlaySetFont( FONT_BODY );
	const float pad = floorf( h * 0.8F ), lineH = floorf( h * 1.4F );
	const float w = fmaxf( OverlayTextWidth( line[0] ), OverlayTextWidth( line[1] ) );
	const float bw = w + 2.0F * pad, bh = 2 * lineH + 2.0F * pad * 0.7F;
	const float bx = h, by = floorf( sh - bh - h );
	UiPanel( bx, by, bw, bh, floorf( h * 0.6F ), true );
	OverlayTextMid( bx + pad, floorf( by + pad * 0.7F + lineH * 0.5F ), line[0], UI_TEXT );
	OverlayTextMid( bx + pad, floorf( by + pad * 0.7F + lineH * 1.5F ), line[1], UI_TEXT_DIM );
}

// Each frame : everything the mod draws over the game (nothing when there's nothing to show).
static void DrawOverlay( IDirect3DDevice9* dev )
{
	if ( TestAnimSurveyOn() ) return;   // Clean frames.

	uint32_t now = NetNowMs();
	if ( InterlockedExchange(&g_reqMenu, 0) ) SetMenuOpen( !g_menu.IsOpen() );
	bool any = g_showList || g_animViewer || g_menu.IsOpen() || PlayingRoles() || EmoteWheelShown() || BrowsedDisguise() || LevelHudShown() || MusicAreasShown();
	for ( int i = 0; i < MAX_PEERS && !any; i++ ) any = g_peers[i].puppet.beast && g_peers[i].puppet.tagFrame && g_presentCount - g_peers[i].puppet.tagFrame <= TAG_GRACE_FRAMES;
	for ( int i = 0; i < MAX_TOASTS && !any; i++ ) any = g_toasts[i].text[0] && now - g_toasts[i].time < TOAST_MS;
	if ( !any ) return;

	D3DVIEWPORT9 vp;
	if ( FAILED(dev->GetViewport(&vp)) ) return;
	float h = vp.Height / 38.0F;
	if ( h < 14.0F ) h = 14.0F;
	if ( !OverlayBegin(dev, h) ) return;
	float sw, sh;
	OverlayScreenSize( &sw, &sh );
	DrawMusicAreas( dev, sw, sh, h );
	DrawNameTags( dev, h );
	const float listEnd = DrawPlayerList( sw, h );
	DrawHideAndSeekBox( sw, sh, h );
	if ( EmoteWheelShown() && !g_menu.IsOpen() )
		DrawWheel( sw, sh, h );
	DrawAnimViewer( sh, h );
	DrawDisguiseBrowser( sh, h );

	if ( g_menu.IsOpen() ) {
		DrawMenu( sw, sh, h );
		SyncMenuOpen();   // Esc closed it.
	}
	DrawLevelHud( sw, sh, h, listEnd );
	DrawToasts( now, sw, sh, h );   // Over the menu : some come from it ("Wheel reset").

	OverlayEnd();
}
