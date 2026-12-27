#include "Outfits.h"
#include "Characters.h"

#include "Multiplayer.h"
#include "levels/FlagDraw.h"
#include "Network.h"
#include "Puppets.h"
#include "PuppetAnims.h"
#include "Render.h"

#include "net/snapshot.h"
#include "net/transport.h"
#include "tests.h"

#include "gizmod/Gizmod.h"
#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/ERCharacter.h"
#include "utils/func.h"

#include <Windows.h>
#include <d3d9.h>

#include <string.h>
#include <math.h>


// --------------------------------------------------------------------------------
// Outfits.
// --------------------------------------------------------------------------------

static uint32_t g_forceHarryModel = 0;   // The model Harry gets instead of the level's, when a level loads (0 : the level's).
int g_myOutfit = OUTFIT_DEFAULT;         // The one chosen (Multiplayer.ini, [Appearance] Outfit, by name).
int g_myWornOutfit = 0;          // The one Harry wears now : what the others are told.
static bool g_outfitChanged = false;     // Chosen in the menu : Harry puts it on at his next tick.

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
typedef HRESULT (__stdcall *DrawIndexedFunc)( IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT );
static const int VTABLE_SLOT_SETTEXTURE = 65, VTABLE_SLOT_DRAWPRIMITIVE = 81, VTABLE_SLOT_DRAWINDEXED = 82;
static SetTextureFunc g_origSetTexture = 0;
static DrawPrimFunc g_origDrawPrim = 0;
static DrawIndexedFunc g_origDrawIndexed = 0;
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
// their colours up when they stood close together. Usually the pose has that very
// matrix; but on some long frames (a hitch) the pose has already moved on a little
// from what is drawn, so the character whose bones are nearest wins, if one is near
// enough. Without that, Harry was drawn in the game's colours for that frame : he
// flashed when the game stuttered. A piece whose bone still isn't found goes to the
// previous piece's owner : a character's 15 pieces are drawn in a row.
static int g_retroOwner = -1;   // The slot of g_retroTex (-1 : nobody yet since the palette was set).
static const uint8_t (*g_retroOwnerColors)[3] = 0;
int g_retroMatched = 0, g_retroUnmatched = 0;          // For the autotest.

static const float BONE_SAME = 0.01F;   // A bone this close is the one drawn.
static const float BONE_NEAR = 0.5F;    // The pose may have moved this far from what is drawn (seen up to 0.25, on a hitch).

// How far the nearest of this character's bones is from the drawn one (the largest
// of the x, y, z differences).
static float BoneDistance( EICharacter* c, const float bone[3][4] )
{
	float nearest = 1e30F;
	int bones = 0;
	const Matrix4f* pose = GetPose( &c->m_animController, &bones );
	if ( !pose || bones <= 0 || bones > MAX_CHAR_BONES ) return nearest;
	for ( int i = 0; i < bones; i++ ) {
		const float* t = pose[i].data[3];
		float d = fabsf(t[0] - bone[0][3]);
		if ( fabsf(t[1] - bone[1][3]) > d ) d = fabsf(t[1] - bone[1][3]);
		if ( fabsf(t[2] - bone[2][3]) > d ) d = fabsf(t[2] - bone[2][3]);
		if ( d < nearest ) nearest = d;
	}
	return nearest;
}

static IDirect3DTexture9* RetroTextureHere( IDirect3DDevice9* dev )
{
	float bone[3][4];   // Rows : the translation is each row's w.
	if ( FAILED( dev->GetVertexShaderConstantF( 44, &bone[0][0], 3 ) ) ) return 0;
	int me = g_transport ? g_transport->PlayerId() : -1;
	bool found = false;
	float nearest = BONE_NEAR;   // The nearest character so far, if no bone is the same.
	int nearestOwner = -1;
	const uint8_t (*nearestColors)[3] = 0;
	for ( int i = -1; i < MAX_PEERS && !found; i++ ) {   // -1 : our own Harry.
		EICharacter* who;
		const uint8_t (*c)[3];
		if ( i < 0 ) {
			EIHarry* harry = Gizmod::getHarry();
			if ( !harry || g_myWornOutfit != RETRO_OUTFIT ) continue;
			who = harry;
			c = g_myColors;
		}
		else {
			const Peer& p = g_peers[i];
			if ( !p.puppet.beast || PeerInLimbo(&p) || p.puppet.shownOutfit != RETRO_OUTFIT ) continue;
			who = p.puppet.beast;
			c = (i == me || !g_networked || !g_players[i].present) ? g_myColors : g_players[i].colors;
		}
		float d = BoneDistance( who, bone );
		if ( d < BONE_SAME ) {
			g_retroOwner = i < 0 ? MAX_PEERS : i;
			g_retroOwnerColors = c;
			found = true;
		}
		else if ( d < nearest ) {
			nearest = d;
			nearestOwner = i < 0 ? MAX_PEERS : i;
			nearestColors = c;
		}
	}
	if ( !found && nearestOwner >= 0 ) {
		g_retroOwner = nearestOwner;
		g_retroOwnerColors = nearestColors;
		found = true;
	}
	if ( found ) g_retroMatched++; else g_retroUnmatched++;
	if ( g_retroOwner < 0 || memcmp( g_retroOwnerColors, RETRO_DEFAULT, sizeof(RETRO_DEFAULT) ) == 0 ) return 0;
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

// The character texture is temporary. Keep the Retro hook's record of the game's texture.
bool SetModelTexture( IDirect3DDevice9* dev, IDirect3DTexture9* texture )
{
	return SUCCEEDED( g_origSetTexture(dev, 0, texture) );
}

// The load event clears the local snapshot before the last few frames of the old world.
static bool DrawsWorld()
{
	return g_levelLeaving ? g_rendFrame == g_presentCount : g_haveLocal;
}

// The ground and walls. Only the flags need them : characters and the HUD come through DrawPrim_Hook, and
// in a frame without Harry (the camera against a wall) that's the HUD alone.
static HRESULT __stdcall DrawIndexed_Hook( IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, INT base, UINT least, UINT count, UINT start, UINT prims )
{
	if ( DrawsWorld() ) DrawFlags( dev );
	return g_origDrawIndexed( dev, type, base, least, count, start, prims );
}

static HRESULT __stdcall DrawPrim_Hook( IDirect3DDevice9* dev, D3DPRIMITIVETYPE type, UINT start, UINT prims )
{
	const bool inWorld = DrawsWorld();
	if ( inWorld ) DrawFlags( dev );
	if ( inWorld && DrawCharacter(dev) ) return D3D_OK;
	IDirect3DTexture9* own = g_stage0Retro ? RetroTextureHere( dev ) : 0;
	if ( !own ) return g_origDrawPrim( dev, type, start, prims );
	g_origSetTexture( dev, 0, own );
	HRESULT hr = g_origDrawPrim( dev, type, start, prims );
	g_origSetTexture( dev, 0, g_stage0 );
	g_retroSwaps++;
	return hr;
}

// The device's SetTexture, DrawPrimitive and DrawIndexedPrimitive (see HookPresent).
void HookRetroPalette( void** vtable )
{
	g_origSetTexture = (SetTextureFunc) vtable[VTABLE_SLOT_SETTEXTURE];
	injector::WriteMemory( &vtable[VTABLE_SLOT_SETTEXTURE], &SetTexture_Hook, true );
	g_origDrawPrim = (DrawPrimFunc) vtable[VTABLE_SLOT_DRAWPRIMITIVE];
	injector::WriteMemory( &vtable[VTABLE_SLOT_DRAWPRIMITIVE], &DrawPrim_Hook, true );
	g_origDrawIndexed = (DrawIndexedFunc) vtable[VTABLE_SLOT_DRAWINDEXED];
	injector::WriteMemory( &vtable[VTABLE_SLOT_DRAWINDEXED], &DrawIndexed_Hook, true );
}



// --------------------------------------------------------------------------------
// Skeletons. A character's skeleton (ERCharacter, in the characters archive) is its
// anim controller's m_characterResource. Harry's, Nicole's and Native's have the same
// 76 bones (names, parents), but not the same rest pose : Nicole's model on Harry's or
// Native's skeleton had her eyes where theirs are. The game's own SetCharacter
// (0x60F3D0, 0x618620) also clears the anim layers and the pose buffers, and doing
// that in the middle of a level corrupted the heap (Harry's code keeps pointers into
// them) : only the skeleton changes here, when it has as many bones.
// --------------------------------------------------------------------------------
GET_METHOD( 0x621120, ERCharacter*, LoadCharacterAsset, void*, uint32_t, void*, void* );
GET_METHOD( 0x6180B0, void, ReleaseResource, EResource* );

// LoadAsset, called so that the registers a caller expects kept (EBX, ESI, EDI, EBP)
// really are. Note : other mods hook it, and a hook made with an older
// MAKE_THISCALL_WRAPPER (Gizmod 0.3.0's builds) changes EDI (see CallHarryTick in main.cpp).
static __declspec(naked) ERCharacter* __stdcall CallLoadCharacter( uint32_t crc )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		push 0
		push 0
		push dword ptr [esp + 28]
		mov  ecx, 0x91EB78   // The characters archive.
		call dword ptr LoadCharacterAsset
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  4
	}
}

// The character's CRC, and its skeleton if it has the same bones (it always has, for
// the outfits). Returns false if the skeleton stayed.
static bool WearCharacter( EICharacter* who, uint32_t character )
{
	who->m_characterCRC = character;
	EAnimController* anim = &who->m_animController;
	ERCharacter* old = anim->m_characterResource;
	if ( old && old->m_crc == character ) return true;
	ERCharacter* skeleton = CallLoadCharacter( character );
	if ( !skeleton ) return false;
	if ( old && skeleton->m_numBones != old->m_numBones ) {
		ReleaseResource( skeleton );
		mp_log( "[MP] Character 0x%.8X : %d bones, not %d : the skeleton stays.\n", character, skeleton->m_numBones, old->m_numBones );
		return false;
	}
	anim->m_characterResource = skeleton;
	if ( old ) ReleaseResource( old );
	return true;
}

// The level's own Harry, as the game gives him when no cheat is on (0x4ADBF5) : the
// level's player info is [[0x91702C] + 4], its model at +0x18, its character at +0x14.
static const uint8_t* LevelPlayerInfo()
{
	const uint8_t* levels = *(const uint8_t**) 0x91702C;
	return levels ? *(const uint8_t**) (levels + 4) : 0;
}

// The character an outfit goes with, as the game picks it at a level load : a cheat
// outfit is both its model and character, ours keep the level's. 0 : no level.
static uint32_t OutfitCharacter( int outfit )
{
	if ( outfit >= 0 && OUTFITS[outfit].cheatFlag ) return OUTFITS[outfit].model;
	const uint8_t* level = LevelPlayerInfo();
	return level ? *(const uint32_t*) (level + 0x14) : 0;
}


// The puppet wears its player's outfit (ours, when it replays us), on its skeleton.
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
	if ( outfit == peer->puppet.shownOutfit ) return;

	uint32_t model     = OUTFITS[outfit].model;
	uint32_t character = OutfitCharacter( outfit );
	p->m_modelCRC = model;
	if ( character ) WearCharacter( p, character );
	EICharacter_SetModel( p, model );

	mp_log( "[MP] Player %d's puppet wears the %s outfit.\n", peer->id, OUTFITS[outfit].name );
	peer->puppet.shownOutfit = outfit;
}

// Our outfit : the game's cheat flag for it (and none of the others), for the next
// time a level loads Harry. ChangeMyOutfit puts it on him now too.
void ApplyMyOutfit()
{
	for ( int i = 1; i < NUM_OUTFITS; i++ )
		if ( OUTFITS[i].cheatFlag )
			*(uint8_t*) OUTFITS[i].cheatFlag = (i == g_myOutfit) ? 1 : 0;

	g_forceHarryModel = g_myOutfit < 0 || OUTFITS[g_myOutfit].cheatFlag ? 0 : OUTFITS[g_myOutfit].model;   // Harry : the jungle one, even in the snow.
}

void ChangeMyOutfit( int outfit )
{
	g_myOutfit = outfit;
	ApplyMyOutfit();
	g_outfitChanged = true;
}

// Note : the first level loaded from the main menu has no load event (onLoadLevel), and
// the game clears its cheats as it starts : Harry came without a cheat outfit (Nicole,
// Native, Retro Harry) until the next level. Whatever the load gave him, the chosen
// outfit goes on at his first tick there (nothing changes if he wears it already).
void CheckMyOutfit()
{
	g_outfitChanged = true;
}

// EICharacter::SetModel, called so that the registers a caller expects kept (EBX, ESI,
// EDI, EBP) really are. Note : it loads the model (0x621120), which other mods hook, and
// a hook made with an older MAKE_THISCALL_WRAPPER (Gizmod 0.3.0's builds) changes EDI
// (see CallHarryTick in main.cpp).
static __declspec(naked) void __stdcall CallSetModel( EICharacter* character, uint32_t model )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		mov  ecx, [esp + 20]
		push dword ptr [esp + 24]
		call dword ptr EICharacter_SetModel
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  8
	}
}

// The chosen outfit, now : the model and character the game would have given Harry
// for it when the level loaded (a cheat outfit is both its model; ours keep the
// level's character) with its skeleton, and EICharacter::SetModel, as for the puppets. Note : SetModel
// stores the model's CRC itself, and does nothing if it's the one already stored.
void WearMyOutfit( EIHarry* harry )
{
	if ( !g_outfitChanged ) return;
	g_outfitChanged = false;

	const uint8_t* level = LevelPlayerInfo();
	if ( !level ) return;   // No level : the next one that loads puts it on.
	uint32_t model     = *(const uint32_t*) (level + 0x18);
	uint32_t character = *(const uint32_t*) (level + 0x14);
	if ( g_myOutfit >= 0 ) {
		model = OUTFITS[g_myOutfit].model;
		if ( OUTFITS[g_myOutfit].cheatFlag ) character = model;
	}
	if ( model == harry->m_modelCRC && character == harry->m_characterCRC ) return;

	WearCharacter( harry, character );
	CallSetModel( harry, model );
	mp_log( "[MP] Harry puts on the %s outfit now (model 0x%.8X).\n", g_myOutfit < 0 ? "Default" : OUTFITS[g_myOutfit].name, model );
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
