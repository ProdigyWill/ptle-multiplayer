#include "FlagDraw.h"

#include "LevelShots.h"
#include "Multiplayer.h"
#include "PieceMarks.h"
#include "PuppetAnims.h"
#include "Render.h"

#include <math.h>
#include <string.h>

#include <vector>


struct FlagVertex
{
	float x, y, z;
	DWORD color;
};

static SRWLOCK g_shownLock = SRWLOCK_INIT;
static std::vector<ShownFlag> g_shown;      // Written by the game's thread, read by the drawing one.
static std::vector<FlagVertex> g_vertices;  // The drawing thread's only.

static const float POLE_HEIGHT = 11.0F, POLE_WIDTH = 0.22F, BALL_SIZE = 0.5F;
static const float CLOTH_LENGTH = 5.0F, CLOTH_HEIGHT = 3.2F;
static const int   CLOTH_COLUMNS = 8, CLOTH_ROWS = 4;
static const float RISE_SECONDS = 0.6F;

static const DWORD GOLD = 0xFFFFC83C, POLE = 0xFFD8D8E0, RED = 0xFFE03028, GREEN = 0xFF38C850, WHITE = 0xFFF0F0F0, BLACK = 0xFF181818;


// --------------------------------------------------------------------------------
// The shapes.
// --------------------------------------------------------------------------------

static DWORD Shade( DWORD color, float light )
{
	return D3DCOLOR_XRGB( (int) (((color >> 16) & 255) * light), (int) (((color >> 8) & 255) * light), (int) ((color & 255) * light) );
}

static void AddQuad( const Vector3f& a, const Vector3f& b, const Vector3f& c, const Vector3f& d, DWORD color )
{
	const Vector3f* corners[6] = { &a, &b, &c, &a, &c, &d };
	for ( const Vector3f* p : corners ) {
		FlagVertex v = { p->x, p->y, p->z, color };
		g_vertices.push_back( v );
	}
}

// A round post (its radius at the bottom and at the top).
static void AddPost( float x, float y, float bottom, float top, float bottomRadius, float topRadius, DWORD color )
{
	const int SIDES = 8;
	for ( int i = 0; i < SIDES; i++ ) {
		const float a = i * 2.0F * MP_PI / SIDES, b = (i + 1) * 2.0F * MP_PI / SIDES;
		Vector3f p[4];
		p[0].x = x + cosf( a ) * bottomRadius; p[0].y = y + sinf( a ) * bottomRadius; p[0].z = bottom;
		p[1].x = x + cosf( b ) * bottomRadius; p[1].y = y + sinf( b ) * bottomRadius; p[1].z = bottom;
		p[2].x = x + cosf( b ) * topRadius;    p[2].y = y + sinf( b ) * topRadius;    p[2].z = top;
		p[3].x = x + cosf( a ) * topRadius;    p[3].y = y + sinf( a ) * topRadius;    p[3].z = top;
		AddQuad( p[0], p[1], p[2], p[3], Shade( color, 0.75F + 0.25F * cosf( a - 0.8F ) ) );
	}
}

// The cloth waves more towards its end, which is narrower on a checkpoint's (a pennant).
static Vector3f ClothPoint( const LevelFlag& flag, bool finish, float along, float down, float top, float seconds )
{
	const float angle = flag.turn * MP_PI / 180.0F;
	const float wave  = sinf( along * 6.0F - seconds * 5.0F ) * 0.45F * along;
	const float edge  = finish ? down : 0.5F + (down - 0.5F) * (1.0F - along * 0.85F);
	const float out   = POLE_WIDTH + along * CLOTH_LENGTH;
	Vector3f p;
	p.x = flag.position[0] + cosf( angle ) * out - sinf( angle ) * wave;
	p.y = flag.position[1] + sinf( angle ) * out + cosf( angle ) * wave;
	p.z = top - edge * CLOTH_HEIGHT;
	return p;
}

static void AddFlag( const LevelFlag& flag, bool finish, uint32_t grabbedAt )
{
	const uint32_t now = GetTickCount();
	const float seconds = (now % 1000000) / 1000.0F;
	float up = 0.0F;
	if ( grabbedAt ) up = min( 1.0F, (int) (now - grabbedAt) / (RISE_SECONDS * 1000.0F) );   // (Signed : it may be set 1 ms ahead.)
	if ( finish ) up = 1.0F;

	const float x = flag.position[0], y = flag.position[1], z = flag.position[2];
	AddPost( x, y, z, z + POLE_HEIGHT, POLE_WIDTH, POLE_WIDTH, POLE );
	AddPost( x, y, z + POLE_HEIGHT, z + POLE_HEIGHT + BALL_SIZE, POLE_WIDTH, BALL_SIZE, GOLD );
	AddPost( x, y, z + POLE_HEIGHT + BALL_SIZE, z + POLE_HEIGHT + 2.0F * BALL_SIZE, BALL_SIZE, 0.0F, GOLD );

	const float lowest = z + POLE_HEIGHT * 0.55F, highest = z + POLE_HEIGHT - 0.3F;
	const float top = lowest + (highest - lowest) * up;
	for ( int c = 0; c < CLOTH_COLUMNS; c++ ) {
		const float a = (float) c / CLOTH_COLUMNS, b = (float) (c + 1) / CLOTH_COLUMNS;
		const float light = 0.85F + 0.15F * cosf( a * 6.0F - seconds * 5.0F );
		for ( int r = 0; r < CLOTH_ROWS; r++ ) {
			const float d = (float) r / CLOTH_ROWS, e = (float) (r + 1) / CLOTH_ROWS;
			DWORD color = grabbedAt ? GREEN : RED;
			if ( finish ) color = (c / 2 + r / 1) % 2 ? BLACK : WHITE;
			AddQuad( ClothPoint( flag, finish, a, d, top, seconds ), ClothPoint( flag, finish, b, d, top, seconds ),
				ClothPoint( flag, finish, b, e, top, seconds ), ClothPoint( flag, finish, a, e, top, seconds ), Shade( color, light ) );
		}
	}
}

// A bar from one place to another : two flat ones crossed, so it's seen from everywhere.
static void AddBar( const Vector3f& a, const Vector3f& b, float from, float to, float width, DWORD color )
{
	if ( to <= from ) return;
	const float along[3] = { b.x - a.x, b.y - a.y, b.z - a.z };
	const float length = sqrtf( along[0] * along[0] + along[1] * along[1] + along[2] * along[2] );
	if ( length < 0.01F ) return;
	// Two directions across it.
	const float up[3] = { fabsf( along[2] ) > 0.7F * length ? 1.0F : 0.0F, 0.0F, fabsf( along[2] ) > 0.7F * length ? 0.0F : 1.0F };
	float across[2][3];
	for ( int k = 0; k < 3; k++ ) across[0][k] = along[(k + 1) % 3] * up[(k + 2) % 3] - along[(k + 2) % 3] * up[(k + 1) % 3];
	for ( int k = 0; k < 3; k++ ) across[1][k] = (along[(k + 1) % 3] * across[0][(k + 2) % 3] - along[(k + 2) % 3] * across[0][(k + 1) % 3]) / length;
	const float size = sqrtf( across[0][0] * across[0][0] + across[0][1] * across[0][1] + across[0][2] * across[0][2] );
	for ( const auto& c : across ) {
		const float half = width / 2.0F / size;
		Vector3f p[4];
		for ( int i = 0; i < 4; i++ ) {
			const float at = (i == 0 || i == 3) ? from : to, side = i < 2 ? half : -half;
			p[i].x = a.x + along[0] * at + c[0] * side;
			p[i].y = a.y + along[1] * at + c[1] * side;
			p[i].z = a.z + along[2] * at + c[2] * side;
		}
		AddQuad( p[0], p[1], p[2], p[3], color );
	}
}

static void AddMark( const PieceMark& mark )
{
	static const float WIDTH = 0.16F, LIT_WIDTH = 0.34F;
	static const DWORD DIM = 0xFF7C8CA0, LIT = 0xFFFFD25A;

	for ( int i = 0; i < 8; i++ )
		for ( int axis = 1; axis < 8; axis <<= 1 ) {
			if ( i & axis ) continue;
			const Vector3f& a = mark.corners[i], & b = mark.corners[i | axis];
			const float lit = mark.away / 2.0F;
			AddBar( a, b, lit, 1.0F - lit, WIDTH, DIM );
			AddBar( a, b, 0.0F, lit, LIT_WIDTH, LIT );
			AddBar( a, b, 1.0F - lit, 1.0F, LIT_WIDTH, LIT );
		}
}


// --------------------------------------------------------------------------------
// Drawing them.
// --------------------------------------------------------------------------------

// The screen itself, not the shadows, the water or the menu's little pictures.
static bool DrawsOnScreen( IDirect3DDevice9* dev )
{
	IDirect3DSurface9* target = 0;
	IDirect3DSurface9* screen = 0;
	dev->GetRenderTarget( 0, &target );
	dev->GetBackBuffer( 0, 0, D3DBACKBUFFER_TYPE_MONO, &screen );
	const bool same = target && target == screen;
	if ( target ) target->Release();
	if ( screen ) screen->Release();
	return same;
}

static const UINT VIEW_PROJECTION = 32;      // Where the game's shaders keep the camera.

// What the last thing of the frame before was drawn with, if that wasn't the flags' camera : the HUD's, mostly.
static float g_drawnWith[4][4], g_leftOver[4][4];

void FlagsFrameEnds( IDirect3DDevice9* dev )
{
	const bool known = SUCCEEDED( dev->GetVertexShaderConstantF( VIEW_PROJECTION, g_leftOver[0], 4 ) );
	if ( !known || memcmp( g_leftOver, g_drawnWith, sizeof(g_leftOver) ) == 0 ) memset( g_leftOver, 0, sizeof(g_leftOver) );
}

// How far before the camera these rows are of its near plane is : where it stands, the first two and the last are 0.
static double NearPlane( const float rows[4][4] )
{
	const float* x = rows[0], * y = rows[1], * z = rows[2], * w = rows[3];
	const auto minor = [&]( int i, int j ) { return (double) y[i] * w[j] - (double) y[j] * w[i]; };
	const double all = x[0] * minor( 1, 2 ) - x[1] * minor( 0, 2 ) + x[2] * minor( 0, 1 );
	if ( all == 0.0 ) return 0.0;
	double near_ = z[3];
	for ( int i = 0; i < 3; i++ ) {
		double m[3][3];
		for ( int j = 0; j < 3; j++ ) {
			m[0][j] = j == i ? -x[3] : x[j];
			m[1][j] = j == i ? -y[3] : y[j];
			m[2][j] = j == i ? -w[3] : w[j];
		}
		const double eye = (m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0])) / all;
		near_ += z[i] * eye;
	}
	return -near_;
}

// The camera the game draws this very thing with : its shaders keep the view times the
// projection in c32 to c35 (transposed). Our own copies of the camera (Render.h) are written
// by the game's thread, often a frame early or late : the flags blinked with those.
static bool DrawCamera( IDirect3DDevice9* dev, D3DMATRIX* camera )
{
	float rows[4][4];
	if ( FAILED( dev->GetVertexShaderConstantF( VIEW_PROJECTION, rows[0], 4 ) ) ) return false;

	// The last row is where the camera looks, one long. (Not so for something flat.)
	const float* w = rows[3];
	if ( fabsf( w[0] * w[0] + w[1] * w[1] + w[2] * w[2] - 1.0F ) > 0.01F ) return false;

	// Nor is it the one a custom level's own sky is drawn with (LevelLook.cpp) : its near plane is a thousandth
	// of the level's away, which is 1, or 0.04 at its nearest. With that the flags were as far off as the sky : they weren't seen at all,
	// but for a green sheet in the sky now and then.
	static const double SKYS_NEAR = 0.01;
	if ( NearPlane( rows ) < SKYS_NEAR ) return false;

	// The frame's first thing may still have what's left over from the frame before : the flags stood
	// small in the middle of the screen, over everything, whenever Harry wasn't drawn first. (Left over
	// and right, if nothing moved. And one that's far from ours is right when the view has just jumped.)
	static const float FAR_OFF = 8.0F;
	const float* eye = g_rendCam.data[3];
	bool isFar = false;
	for ( const auto& row : { rows[0], rows[1], rows[3] } )
		isFar |= fabsf( row[0] * eye[0] + row[1] * eye[1] + row[2] * eye[2] + row[3] ) > FAR_OFF;
	if ( isFar && memcmp( rows, g_leftOver, sizeof(rows) ) == 0 ) return false;
	memcpy( g_drawnWith, rows, sizeof(rows) );
	for ( int i = 0; i < 4; i++ )
		for ( int j = 0; j < 4; j++ ) camera->m[i][j] = rows[j][i];
	return true;
}

static void DrawVertices( IDirect3DDevice9* dev, const D3DMATRIX& camera )
{
	IDirect3DStateBlock9* saved = 0;
	if ( FAILED( dev->CreateStateBlock( D3DSBT_ALL, &saved ) ) ) return;

	D3DMATRIX none = { };
	none._11 = none._22 = none._33 = none._44 = 1.0F;
	dev->SetTransform( D3DTS_WORLD, &none );
	dev->SetTransform( D3DTS_VIEW, &none );
	dev->SetTransform( D3DTS_PROJECTION, &camera );
	dev->SetVertexShader( 0 );
	dev->SetPixelShader( 0 );
	dev->SetFVF( D3DFVF_XYZ | D3DFVF_DIFFUSE );
	dev->SetRenderState( D3DRS_LIGHTING, FALSE );
	dev->SetRenderState( D3DRS_FOGENABLE, FALSE );
	dev->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE );
	dev->SetRenderState( D3DRS_ZFUNC, D3DCMP_LESSEQUAL );
	dev->SetRenderState( D3DRS_ALPHATESTENABLE, FALSE );
	dev->SetRenderState( D3DRS_ALPHABLENDENABLE, FALSE );
	dev->SetTextureStageState( 0, D3DTSS_COLOROP, D3DTOP_SELECTARG1 );
	dev->SetTextureStageState( 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE );
	dev->SetTextureStageState( 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 );
	dev->SetTextureStageState( 0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE );
	dev->SetTextureStageState( 1, D3DTSS_COLOROP, D3DTOP_DISABLE );
	dev->DrawPrimitiveUP( D3DPT_TRIANGLELIST, (UINT) g_vertices.size() / 3, &g_vertices[0], sizeof(FlagVertex) );
	saved->Apply();
	saved->Release();
}

void ShowFlags( const std::vector<ShownFlag>& flags )
{
	AcquireSRWLockExclusive( &g_shownLock );
	g_shown = flags;
	ReleaseSRWLockExclusive( &g_shownLock );
}

#ifdef PTLE_MP_EMBEDTESTS
volatile LONG g_flagFrames = 0, g_flagFramesMissed = 0, g_flagFramesWrong = 0;

// Whether that's the camera the level itself is seen with : its near plane is that of the projection the game made last.
static bool IsLevelsCamera( const D3DMATRIX& camera )
{
	const Matrix4f* level = CameraProjection();
	if ( !level ) return true;
	float rows[4][4];
	for ( int i = 0; i < 4; i++ )
		for ( int j = 0; j < 4; j++ ) rows[i][j] = camera.m[j][i];
	const double its = -level->data[3][2], here = NearPlane( rows );
	return fabs( here - its ) < its * 0.3;
}
#endif

void DrawFlags( IDirect3DDevice9* dev )
{
	static uint32_t drawnFrame = 0;
	if ( drawnFrame == g_presentCount ) return;
	if ( LevelShotShown() ) return;    // (They'd be seen through its walls, and it isn't about them.)

	// What the game draws first (the sky) leaves the depth alone.
	DWORD depth = 0, write = 0;
	dev->GetRenderState( D3DRS_ZENABLE, &depth );
	dev->GetRenderState( D3DRS_ZWRITEENABLE, &write );
	D3DMATRIX camera;
	if ( !depth || !write || !DrawCamera( dev, &camera ) || !DrawsOnScreen( dev ) ) return;

	g_vertices.clear();
	AcquireSRWLockShared( &g_shownLock );
	for ( const ShownFlag& shown : g_shown ) AddFlag( shown.flag, shown.finish, shown.grabbedAt );
	ReleaseSRWLockShared( &g_shownLock );
	for ( const PieceMark& mark : MarksShown() ) AddMark( mark );
#ifdef PTLE_MP_EMBEDTESTS
	static bool before = false;
	if ( before && !g_vertices.empty() ) g_flagFramesMissed += g_presentCount - drawnFrame - 1;
	before = !g_vertices.empty();
	if ( before ) g_flagFrames++;
	if ( before && !IsLevelsCamera( camera ) ) g_flagFramesWrong++;
#endif
	drawnFrame = g_presentCount;
	if ( !g_vertices.empty() ) DrawVertices( dev, camera );
}
