#include "Outfits.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Puppets.h"
#include "Render.h"

#include "net/snapshot.h"
#include "net/transport.h"
#include "tests.h"

#include "gizmod/Gizmod.h"
#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "utils/func.h"

#include <Windows.h>
#include <d3d9.h>

#include <string.h>
#include <math.h>


// --------------------------------------------------------------------------------
// Outfits.
// --------------------------------------------------------------------------------

static uint32_t g_forceHarryModel = 0;   // The model Harry gets instead of the level's, when a level loads (0 : the level's).
int g_myOutfit = OUTFIT_DEFAULT;         // The one chosen (Multiplayer.ini, [Appearance] Outfit, by name) : worn from the next level load.
int g_myWornOutfit = 0;          // The one Harry wears now : what the others are told.

uint8_t g_myColors[RETRO_PARTS][3];          // Multiplayer.ini, [Appearance] RetroHair... (RRGGBB).



// --------------------------------------------------------------------------------
// The Retro palette. Retro Harry's model is 15 pieces, all textured with one 32x32
// DXT1 texture of four flat squares : shirt (top left), trousers (top right), skin
// (bottom left), hair (bottom right). The game draws every Retro character's pieces
// one after the other with that texture set (DrawPrimitive, a vertex shader whose
// constants c44..c46 are the piece's first bone, in the world). So when a piece is
// about to be drawn with it, the character it belongs to is the one standing there,
// and that player's own palette is put in its place for the draw.
// --------------------------------------------------------------------------------
typedef HRESULT (__stdcall *SetTextureFunc)( IDirect3DDevice9*, DWORD, IDirect3DBaseTexture9* );
typedef HRESULT (__stdcall *DrawPrimFunc)( IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT );
static const int VTABLE_SLOT_SETTEXTURE = 65, VTABLE_SLOT_DRAWPRIMITIVE = 81;
static SetTextureFunc g_origSetTexture = 0;
static DrawPrimFunc g_origDrawPrim = 0;
static IDirect3DBaseTexture9* g_stage0 = 0;   // The texture the game has set.
static bool g_stage0Retro = false;            // It's the Retro palette.
int g_retroSwaps = 0;                         // Pieces drawn with a player's palette (for the autotest).

// Is this texture the game's Retro palette ? Asked for each texture set, so the
// answer is remembered : the palette itself, and the few other textures of its size
// and kind that had to be looked into. Forgotten when a level loads.
static IDirect3DBaseTexture9* g_retroPalette = 0;
static IDirect3DBaseTexture9* g_retroNot[8];
static int g_retroNotNext = 0;

void ForgetRetroTextures()
{
	g_retroPalette = 0;
	ZeroMemory( g_retroNot, sizeof(g_retroNot) );
	g_stage0 = 0;
	g_stage0Retro = false;
}

static bool IsRetroPalette( IDirect3DBaseTexture9* tex )
{
	if ( tex == g_retroPalette ) return true;
	for ( int i = 0; i < 8; i++ ) if ( g_retroNot[i] == tex ) return false;
	bool retro = false;
	D3DSURFACE_DESC desc;
	IDirect3DTexture9* t = (IDirect3DTexture9*) tex;
	if ( tex->GetType() != D3DRTYPE_TEXTURE || FAILED( t->GetLevelDesc( 0, &desc ) )
	  || desc.Width != 32 || desc.Height != 32 || desc.Format != D3DFMT_DXT1 ) return false;
	{
		// One DXT1 block (two colours, 16 two-bit choices) per square is enough to tell.
		static const uint32_t BLOCKS[4][2] = { { 0x46496E29, 0xFFFFFFFF }, { 0x02C002A0, 0xAAAAAAAA }, { 0xFD10FD0F, 0x00000000 }, { 0x8BA893C7, 0xFFFFFFFF } };
		D3DLOCKED_RECT lr;
		if ( SUCCEEDED( t->LockRect( 0, &lr, 0, D3DLOCK_READONLY ) ) ) {
			retro = true;
			for ( int q = 0; q < 4; q++ ) {
				const uint32_t* block = (const uint32_t*) ((const uint8_t*) lr.pBits + (q / 2) * 4 * lr.Pitch + (q % 2) * 4 * 8);
				if ( block[0] != BLOCKS[q][0] || block[1] != BLOCKS[q][1] ) retro = false;
			}
			t->UnlockRect( 0 );
		}
	}
	if ( retro ) {
		g_retroPalette = tex;
		mp_log( "[MP] The Retro palette is texture 0x%.8X.\n", (uint32_t) tex );
	}
	else {
		g_retroNot[g_retroNotNext] = tex;
		g_retroNotNext = (g_retroNotNext + 1) % 8;
	}
	return retro;
}

// A player's palette : the same four squares in their colours. One per player
// (the last is ours), made and repainted as needed.
static struct { IDirect3DTexture9* tex; uint8_t colors[RETRO_PARTS][3]; } g_retroTex[MAX_PEERS + 1];

static IDirect3DTexture9* RetroTexture( IDirect3DDevice9* dev, int slot, const uint8_t colors[RETRO_PARTS][3] )
{
	bool paint = false;
	if ( !g_retroTex[slot].tex ) {
		if ( FAILED( dev->CreateTexture( 32, 32, 1, 0, D3DFMT_X8R8G8B8, D3DPOOL_MANAGED, &g_retroTex[slot].tex, 0 ) ) ) return 0;
		paint = true;
	}
	if ( paint || memcmp( g_retroTex[slot].colors, colors, sizeof(g_retroTex[slot].colors) ) != 0 ) {
		static const int SQUARE[2][2] = { { RETRO_SHIRT, RETRO_TROUSERS }, { RETRO_SKIN, RETRO_HAIR } };   // [row][column].
		D3DLOCKED_RECT lr;
		if ( FAILED( g_retroTex[slot].tex->LockRect( 0, &lr, 0, 0 ) ) ) return 0;
		for ( int y = 0; y < 32; y++ ) {
			uint32_t* row = (uint32_t*) ((uint8_t*) lr.pBits + y * lr.Pitch);
			for ( int x = 0; x < 32; x++ ) {
				const uint8_t* c = colors[SQUARE[y / 16][x / 16]];
				row[x] = 0xFF000000 | (c[0] << 16) | (c[1] << 8) | c[2];
			}
		}
		g_retroTex[slot].tex->UnlockRect( 0 );
		memcpy( g_retroTex[slot].colors, colors, sizeof(g_retroTex[slot].colors) );
	}
	return g_retroTex[slot].tex;
}

// Whose piece is about to be drawn : the palette of the Retro character it belongs
// to (0 : the game's own, they kept its colours). The piece's first bone (constants
// c44..c46) is one of its character's bone matrices, so the character is the one
// whose pose has that matrix : no guessing from where players stand, which mixed
// their colours up when they stood close together.
//
// Usually the pose has that very matrix. But on a long frame (a stutter) the pose has
// already moved on from what is drawn, and the piece used to be drawn in the game's
// colours : Retro Harry flashed. Some players (Proton and DXVK) saw it a lot. So if
// nobody's pose has the matrix exactly, the piece goes to the previous piece's owner
// (a character's 15 pieces are drawn in a row), unless someone else's bones are
// clearly nearer. "Near" counts the bone's rotation as well as its place : two
// players standing close together are rarely in the same pose, and a stutter moves a
// bone more than it turns it. Only someone within BONE_NEAR gets it, though : a puppet
// being replaced is still drawn for a moment, Retro, but isn't ours to count any more
// (seen 5 away); its pieces keep the game's colours rather than take someone else's.
// The pieces that matched no pose exactly are logged now and then ([MP] Retro).
static int g_retroOwner = -1;   // The slot of g_retroTex (-1 : nobody yet since the palette was set).
static const uint8_t (*g_retroOwnerColors)[3] = 0;
int g_retroMatched = 0, g_retroUnmatched = 0;          // Pieces whose bone matched a pose exactly, or not (the autotest).

static const float BONE_SAME    = 0.01F;   // A bone this close is the one drawn.
static const float BONE_NEAR    = 2.0F;    // The pose may have moved this far from what is drawn (a stutter : seen up to 0.25 here).
static const float BONE_TURN    = 2.0F;    // How much a turned bone counts : a rotation difference of 1 is as far as 2 units away.
static const float OTHER_NEARER = 0.5F;    // Someone else gets the piece if they're this much nearer than the previous piece's owner (as a fraction).
static const DWORD RETRO_LOG_MS = 5000;    // The log : at most this often.

// How far the nearest of this character's bones is from the drawn one : the largest
// of the x, y, z differences, plus the largest difference in its rotation (weighted).
// The constants hold the matrix transposed : bone[row][col] is the pose's [col][row].
static float BoneDistance( EICharacter* c, const float bone[3][4] )
{
	float nearest = 1e30F;
	int bones = 0;
	const Matrix4f* pose = GetPose( &c->m_animController, &bones );
	if ( !pose || bones <= 0 || bones > MAX_CHAR_BONES ) return nearest;
	for ( int i = 0; i < bones; i++ ) {
		float place = 0.0F, turn = 0.0F;
		for ( int r = 0; r < 3; r++ ) {
			const float dp = fabsf( pose[i].data[3][r] - bone[r][3] );
			if ( dp > place ) place = dp;
			for ( int k = 0; k < 3; k++ ) {
				const float dt = fabsf( pose[i].data[k][r] - bone[r][k] );
				if ( dt > turn ) turn = dt;
			}
		}
		const float d = place + BONE_TURN * turn;
		if ( d < nearest ) nearest = d;
	}
	return nearest;
}

// The log's counts since its last line, and the frames' lengths (from the presented frames).
static struct {
	uint32_t pieces, inexact, unowned;   // Pieces drawn; matched no pose exactly; of those, nobody within BONE_NEAR.
	float farthest;                      // The farthest an inexact piece's owner was (within BONE_NEAR).
	float longestFrameMs;                // The longest frame with an inexact piece.
	int characters;                      // Retro characters here, at the last inexact piece.
	DWORD since;
} g_retroLog;

static float RetroFrameMs()
{
	static uint32_t lastPresent = 0;
	static LARGE_INTEGER lastAt = { 0, }, freq = { 0, };
	static float frameMs = 0.0F;
	if ( g_presentCount != lastPresent ) {
		LARGE_INTEGER now;
		QueryPerformanceCounter( &now );
		if ( !freq.QuadPart ) QueryPerformanceFrequency( &freq );
		// Only from one frame to the next : a gap with no Retro piece drawn isn't a frame.
		frameMs = g_presentCount == lastPresent + 1 && lastAt.QuadPart ? (float) ((now.QuadPart - lastAt.QuadPart) * 1000.0 / freq.QuadPart) : 0.0F;
		lastPresent = g_presentCount;
		lastAt = now;
	}
	return frameMs;
}

static void LogRetroMisses()
{
	const DWORD now = GetTickCount();
	if ( !g_retroLog.since ) g_retroLog.since = now;
	if ( now - g_retroLog.since < RETRO_LOG_MS ) return;

	if ( g_retroLog.inexact ) {
		mp_log( "[MP] Retro : in %u s, %u of %u pieces matched no pose exactly (given to someone up to %.2f away; %u left in the game's colours, nobody within %.1f); longest frame then %.0f ms; %d Retro characters here.\n",
			(now - g_retroLog.since) / 1000, g_retroLog.inexact, g_retroLog.pieces, g_retroLog.farthest, g_retroLog.unowned, BONE_NEAR, g_retroLog.longestFrameMs, g_retroLog.characters );
	}
	ZeroMemory( &g_retroLog, sizeof(g_retroLog) );
	g_retroLog.since = now;
}

static IDirect3DTexture9* RetroTextureHere( IDirect3DDevice9* dev )
{
	float bone[3][4];   // Rows : the translation is each row's w.
	if ( FAILED( dev->GetVertexShaderConstantF( 44, &bone[0][0], 3 ) ) ) return 0;
	const float frameMs = RetroFrameMs();
	int me = g_transport ? g_transport->PlayerId() : -1;

	// The Retro characters here, and how near each one's bones are.
	struct { int slot; const uint8_t (*colors)[3]; float d; } who[MAX_PEERS + 1];
	int n = 0;
	for ( int i = -1; i < MAX_PEERS; i++ ) {   // -1 : our own Harry.
		EICharacter* c;
		const uint8_t (*colors)[3];
		if ( i < 0 ) {
			EIHarry* harry = Gizmod::getHarry();
			if ( !harry || g_myWornOutfit != RETRO_OUTFIT ) continue;
			c = harry;
			colors = g_myColors;
		}
		else {
			const Peer& p = g_peers[i];
			if ( !p.beast || PeerInLimbo(&p) || p.shownOutfit != RETRO_OUTFIT ) continue;
			c = p.beast;
			colors = (i == me || !g_networked || !g_players[i].present) ? g_myColors : g_players[i].colors;
		}
		who[n].slot   = i < 0 ? MAX_PEERS : i;
		who[n].colors = colors;
		who[n].d      = BoneDistance( c, bone );
		n++;
	}
	if ( !n ) return 0;   // Nobody we know of is Retro : the game's colours.

	int nearest = 0, previous = -1;
	for ( int k = 0; k < n; k++ ) {
		if ( who[k].d < who[nearest].d ) nearest = k;
		if ( who[k].slot == g_retroOwner && who[k].d < BONE_NEAR ) previous = k;
	}
	const bool exact = who[nearest].d < BONE_SAME;
	int owner = who[nearest].d < BONE_NEAR ? nearest : -1;
	if ( !exact && previous >= 0 && !(who[nearest].d < who[previous].d * OTHER_NEARER) ) owner = previous;

	g_retroLog.pieces++;
	if ( exact ) g_retroMatched++;
	else {
		g_retroUnmatched++;
		g_retroLog.inexact++;
		if ( owner < 0 ) g_retroLog.unowned++;
		else if ( who[owner].d > g_retroLog.farthest ) g_retroLog.farthest = who[owner].d;
		if ( frameMs > g_retroLog.longestFrameMs ) g_retroLog.longestFrameMs = frameMs;
		g_retroLog.characters = n;
	}
	LogRetroMisses();

	if ( owner < 0 ) {   // Not one of ours : the game's colours, and the next piece starts afresh.
		g_retroOwner = -1;
		return 0;
	}
	g_retroOwner = who[owner].slot;
	g_retroOwnerColors = who[owner].colors;
	if ( memcmp( g_retroOwnerColors, RETRO_DEFAULT, sizeof(RETRO_DEFAULT) ) == 0 ) return 0;
	return RetroTexture( dev, g_retroOwner, g_retroOwnerColors );
}

static HRESULT __stdcall SetTexture_Hook( IDirect3DDevice9* dev, DWORD stage, IDirect3DBaseTexture9* tex )
{
	if ( stage == 0 ) {
		g_stage0 = tex;
		g_stage0Retro = tex && IsRetroPalette( tex );
		g_retroOwner = -1;
	}
	return g_origSetTexture( dev, stage, tex );
}

static HRESULT __stdcall DrawPrim_Hook( IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, UINT start, UINT prims )
{
	IDirect3DTexture9* own = g_stage0Retro ? RetroTextureHere( dev ) : 0;
	if ( !own ) return g_origDrawPrim( dev, type, start, prims );
	g_origSetTexture( dev, 0, own );
	HRESULT hr = g_origDrawPrim( dev, type, start, prims );
	g_origSetTexture( dev, 0, g_stage0 );
	g_retroSwaps++;
	return hr;
}

// The device's SetTexture and DrawPrimitive (see HookPresent).
void HookRetroPalette( void** vtable )
{
	g_origSetTexture = (SetTextureFunc) vtable[VTABLE_SLOT_SETTEXTURE];
	injector::WriteMemory( &vtable[VTABLE_SLOT_SETTEXTURE], &SetTexture_Hook, true );
	g_origDrawPrim = (DrawPrimFunc) vtable[VTABLE_SLOT_DRAWPRIMITIVE];
	injector::WriteMemory( &vtable[VTABLE_SLOT_DRAWPRIMITIVE], &DrawPrim_Hook, true );
}



// The puppet wears its player's outfit (ours, when it replays us).
GET_METHOD( 0x60F770, void, EICharacter_SetModel, EICharacter*, uint32_t );
void ApplyPuppetOutfit( EIEvilHarryP* p, Peer* peer )
{
	int me = g_transport ? g_transport->PlayerId() : -1;
	bool ours = peer->id == me || !g_networked;   // It replays us (echo, the loopback).
	int testOutfit = TestPuppetOutfit();
	if ( !ours && !g_players[peer->id].present && testOutfit < 0 ) return;   // They left : as it is.

	int outfit = ours ? g_myWornOutfit : g_players[peer->id].outfit;
	if ( testOutfit >= 0 )
		outfit = testOutfit;
	if ( outfit == peer->shownOutfit ) return;

	uint32_t model = OUTFITS[outfit].model;
	p->m_modelCRC = model;
	p->m_characterCRC = model;
	EICharacter_SetModel( p, model );

	mp_log( "[MP] Player %d's puppet wears the %s outfit.\n", peer->id, OUTFITS[outfit].name );
	peer->shownOutfit = outfit;
}

// Our outfit : the game's cheat flag for it (and none of the others). Harry changes
// when the next level loads.
void ApplyMyOutfit()
{
	for ( int i = 1; i < NUM_OUTFITS; i++ )
		if ( OUTFITS[i].cheatFlag )
			*(uint8_t*) OUTFITS[i].cheatFlag = (i == g_myOutfit) ? 1 : 0;

	g_forceHarryModel = g_myOutfit < 0 || OUTFITS[g_myOutfit].cheatFlag ? 0 : OUTFITS[g_myOutfit].model;   // Harry : the jungle one, even in the snow.
}



// Without a cheat, Harry's model is the level's (0x4ADC1E : mov [ecx+0x130], eax, the
// CRC from the level's data). Ours instead, when one is chosen that has no cheat.
static const uint32_t HARRY_MODEL_STORE = 0x4ADC1E;

static __declspec(naked) void HarryModel_Hook()
{
	__asm {
		cmp dword ptr [g_forceHarryModel], 0
		je keep
		mov eax, dword ptr [g_forceHarryModel]
	keep:
		mov dword ptr [ecx + 0x130], eax
		ret
	}
}

void InstallHarryModelHook()
{
	static const uint8_t MODEL_ORIGINAL[6] = { 0x89, 0x81, 0x30, 0x01, 0x00, 0x00 };   // mov [ecx+0x130], eax.
	if ( memcmp( (void*) HARRY_MODEL_STORE, MODEL_ORIGINAL, 6 ) == 0 ) {
		injector::MakeCALL( HARRY_MODEL_STORE, &HarryModel_Hook );
		injector::MakeNOP( HARRY_MODEL_STORE + 5, 1 );
	}
	else mp_log( "[MP] Harry's model isn't stored where we expect : no Snowy Harry outfit for us.\n" );
}
