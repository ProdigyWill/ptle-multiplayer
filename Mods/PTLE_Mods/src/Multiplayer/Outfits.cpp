#include "Outfits.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Puppets.h"

#include "net/snapshot.h"
#include "net/transport.h"
#include "tests.h"

#include "gizmod/Gizmod.h"
#include "gizmod/character/Bittenbinder.h"
#include "gizmod/character/Leech.h"
#include "gizmod/character/Micay.h"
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
			if ( !p.beast || PeerInLimbo(&p) || p.shownOutfit != RETRO_OUTFIT ) continue;
			who = p.beast;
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
	p->m_characterCRC = OUTFITS[outfit].character ? OUTFITS[0].model : model;   // Another character : still animated as Harry.
	EICharacter_SetModel( p, model );
	LoadOutfitCharacter( outfit );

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




// --------------------------------------------------------------------------------
// Characters. Leech, Bittenbinder and Micay have skeletons of their own (61 to 65
// bones; Harry's has 76). Dave's PlayAsAnyone maps Harry's pose onto them (in shared,
// gizmod/character) : whoever wears one of them (our Harry, or a puppet) is posed that
// way, and drawn with that skeleton (only while it renders : the game animates Harry's).
//
// Our snapshots then hold that character's pose, with its bones only. A puppet copies
// a pose only if it has the bones of the outfit the puppet shows : otherwise it plays
// its own clip (mapped the same way). So no puppet shows Harry's pose on Leech's
// skeleton or the other way round, while the outfit news (about once a second) catches
// up with a change, and older versions of the mod show such a player as Harry, with
// his own clip, rather than twisted.
//
// Their shadows are drawn with their own mesh (see ShadowCaster_Hook).
// --------------------------------------------------------------------------------
static const CharacterInfo* const CHARACTERS[NUM_CHARACTERS] = { 0, new CharacterLeech(), new CharacterBittenbinder(), new CharacterMicay() };
static ERCharacter* g_characterSkeletons[NUM_CHARACTERS];   // Loaded when first worn.
static bool g_characterHooks = false;
static int g_harryPoseCharacter = CHARACTER_NONE;   // The character our Harry's last pose was mapped onto.
int g_characterPoses = 0, g_characterRenders = 0;   // For the autotest.

int OutfitOfModel( uint32_t model )
{
	for ( int i = 1; i < NUM_OUTFITS; i++ )
		if ( OUTFITS[i].model == model ) return i;
	return 0;
}

// The character an outfit is, if it can be shown as one (CHARACTER_NONE : Harry's skeleton).
static int ReadyCharacter( int outfit )
{
	if ( outfit < 0 || outfit >= NUM_OUTFITS || !g_characterHooks ) return CHARACTER_NONE;
	int c = OUTFITS[outfit].character;
	return g_characterSkeletons[c] ? c : CHARACTER_NONE;
}

void LoadOutfitCharacter( int outfit )
{
	if ( outfit < 0 || outfit >= NUM_OUTFITS ) return;
	int c = OUTFITS[outfit].character;
	if ( c == CHARACTER_NONE || g_characterSkeletons[c] ) return;
	g_characterSkeletons[c] = CHARACTERS[c]->loadCharacter();
	mp_log( "[MP] %s's skeleton : %s.\n", OUTFITS[outfit].name, g_characterSkeletons[c] ? "loaded" : "NOT FOUND" );
}

int OutfitPoseBones( int outfit, int harryBones )
{
	int c = ReadyCharacter( outfit );
	return c == CHARACTER_NONE ? harryBones : CHARACTERS[c]->m_numBones;
}

int HarryPoseBones( int harryBones )
{
	return g_harryPoseCharacter == CHARACTER_NONE ? harryBones : CHARACTERS[g_harryPoseCharacter]->m_numBones;
}

// EAnimController::ComputeFinalPose( root, frame ) : blends the clips (for the bones of
// the skeleton it has), then poses it (ComputeModelPose) ; once a frame.
GET_METHOD( 0x61A970, void, EAnimController_ComputeFinalPose, EAnimController*, Matrix4f*, uint32_t );
static const uint32_t* const RENDER_FRAME = (const uint32_t*) 0x91779C;   // Global frame counter.

// A character model's mesh is drawn in chunks, each with a palette of up to 4 bones
// (its vertices weighted between them). Each chunk is a command list : opcode 0x0C
// (2 dwords) names a palette entry, the bone's matrix slot (0x91AA40 + 64 x bone,
// where the pose is uploaded); opcode 0x28 (12 dwords) draws the chunk; 0x12 (2
// dwords) comes between. The lists hang off the model's parts (model +0x14 : 16-byte
// entries, items and their count), whose items (0x24 bytes) hold the geometry at +4
// (its list at +0x1C) and the chunk count at +0xC.
// Two of Bittenbinder's face chunks weight some vertices to his pelvis. His own
// animations never move his head far from his hips; Harry's do, and those vertices
// then stretched down to them (a dark spike out of his collar, or his face). A chunk
// that also uses the head gets the head in place of the pelvis. (Looked at on each
// render wearing it : the models are loaded again with each level. Once done there's
// nothing left to change.)
static const uint32_t POSE_CONSTANTS = 0x91AA40;   // The pose's matrix slots, 64 bytes a bone.

static int FindBone( const ERCharacter* sk, const char* name )
{
	for ( int i = 0; i < sk->m_numBones; i++ )
		if ( sk->m_boneList[i].m_name && strcmp( sk->m_boneList[i].m_name, name ) == 0 ) return i;
	return -1;
}

static void FixHeadChunks( void* model, const ERCharacter* sk, const char* who )
{
	const int head = FindBone( sk, "Bip01 Head" ), pelvis = FindBone( sk, "Bip01 Pelvis" );
	if ( head < 0 || pelvis < 0 ) return;
	const uint32_t headSlot = POSE_CONSTANTS + head * 64, pelvisSlot = POSE_CONSTANTS + pelvis * 64;

	int changed = 0;
	const uint32_t* parts = FIELD( model, const uint32_t*, 0x14 );
	const int numParts = FIELD( model, int, 0x18 );
	for ( int pi = 0; parts && pi < numParts; pi++ ) {
		uint32_t* items = (uint32_t*) parts[pi * 4];
		const int numItems = (int) parts[pi * 4 + 1];
		for ( int it = 0; items && it < numItems; it++ ) {
			const uint32_t* item = &items[it * 9];
			const uint32_t* geometry = (const uint32_t*) item[1];
			if ( !geometry ) continue;
			uint32_t* cmd = (uint32_t*) geometry[0x1C / 4];
			const int numChunks = (int) item[3];
			uint32_t* palette[4]; int n = 0;
			for ( int chunks = 0, guard = 0; cmd && chunks < numChunks && guard < 100000; guard++ ) {
				const uint8_t op = (uint8_t) *cmd;
				if ( op == 0x0C ) { if ( n < 4 ) palette[n++] = cmd + 1; cmd += 2; }
				else if ( op == 0x12 ) cmd += 2;
				else if ( op == 0x28 ) {
					bool usesHead = false;
					for ( int k = 0; k < n; k++ ) usesHead |= *palette[k] == headSlot;
					for ( int k = 0; usesHead && k < n; k++ )
						if ( *palette[k] == pelvisSlot ) { *palette[k] = headSlot; changed++; }
					n = 0; chunks++; cmd += 12;
				}
				else break;   // Not what we know : leave the rest alone.
			}
		}
	}
	if ( changed ) mp_log( "[MP] %s : %d face chunk bone(s) moved from the pelvis to the head.\n", who, changed );
}

ERCharacter* WearOutfitSkeleton( EICharacter* c, int outfit )
{
	int character = ReadyCharacter( outfit );
	if ( character == CHARACTER_NONE ) return 0;

	// Posed first, with Harry's skeleton, so that all his bones are blended (the
	// render's own call, wearing the character's, then has nothing to do). (EICharacter's
	// render 0x60FA40 makes that call on this+0xB4, with this+0x160.)
	static_assert( offsetof(EICharacter, m_animController) == 0xB4 && offsetof(EICharacter, m_transformMatrix) == 0x160, "EICharacter's layout" );
	EAnimController_ComputeFinalPose( &c->m_animController, &c->m_transformMatrix, *RENDER_FRAME );

	if ( c->m_model ) FixHeadChunks( c->m_model, g_characterSkeletons[character], OUTFITS[outfit].name );

	ERCharacter* own = c->m_animController.m_characterResource;
	c->m_animController.m_characterResource = g_characterSkeletons[character];
	g_characterRenders++;
	return own;
}


// EAnimController::ComputeModelPose (its vtable's slot) : mapped onto the skeleton of
// the character worn, for our Harry and the puppets.
typedef void (__thiscall *ComputeModelPoseFunc)( EAnimController* self, Matrix4f* root );
static const uint32_t COMPUTE_MODEL_POSE_SLOT = 0x8A5888;
static const uint32_t COMPUTE_MODEL_POSE = 0x61B860;
static ComputeModelPoseFunc g_origComputeModelPose = 0;

// Harry's pose retargeted onto a character's skeleton, in model space. The game
// first poses Harry (his own skeleton) : each pose matrix is a bone's skinning
// matrix, rest pose to posed, for row vectors (translation in the last row). Each
// character bone then turns as the Harry bone it maps to turns from its rest pose,
// about the character's own joint : the pelvis (and the root bones) where Harry's
// would take a point there, every other joint at its parent's, plus the rest
// offset between them, turned as the parent turns. Unmapped bones turn with their
// parent.
// (The pose's input, the Transform buffer, holds each bone's local rotation, not an
// offset from its rest pose : copying Harry's onto bones resting otherwise, as
// PlayAsAnyone does, bends them wrong : Micay leaned back as she started crouching.)
static void RetargetHarryPose( EAnimController* anim, Matrix4f* root, int c )
{
	if ( anim->m_characterResource == g_characterSkeletons[c] ) {   // Not Harry's skeleton (not expected : see WearOutfitSkeleton).
		CHARACTERS[c]->computeHarryPose( anim, root, g_characterSkeletons[c] );
		return;
	}
	g_origComputeModelPose( anim, root );   // Harry's pose.

	const ERCharacter* sk = g_characterSkeletons[c];
	const int* map = CHARACTERS[c]->m_bonesMap;
	const int n = sk->m_numBones < NUM_HARRY_BONES ? sk->m_numBones : NUM_HARRY_BONES;
	static Matrix4f harry[NUM_HARRY_BONES];
	memcpy( harry, anim->m_pose, sizeof(harry) );

	static float rot[NUM_HARRY_BONES][9], pos[NUM_HARRY_BONES][3];
	for ( int i = 0; i < n; i++ ) {
		const CharacterBoneInfo& b = sk->m_boneList[i];
		const float rest[3] = { b.m_translation.x, b.m_translation.y, b.m_translation.z };
		const int h = map[i];
		const int parent = b.m_parentBoneIndex >= 0 && b.m_parentBoneIndex < i ? b.m_parentBoneIndex : -1;

		// The turn.
		if ( h >= 0 && h < NUM_HARRY_BONES ) {
			const float* m = &harry[h].data[0][0];
			for ( int r = 0; r < 3; r++ ) for ( int k = 0; k < 3; k++ ) rot[i][r * 3 + k] = m[r * 4 + k];
		}
		else if ( parent >= 0 ) memcpy( rot[i], rot[parent], sizeof(rot[i]) );
		else { static const float ID[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }; memcpy( rot[i], ID, sizeof(ID) ); }

		// The joint.
		if ( parent < 0 || (h >= 0 && h <= 2) ) {   // The root bones and the pelvis : where Harry's takes it.
			const float* m = &harry[h >= 0 ? h : 0].data[0][0];
			for ( int k = 0; k < 3; k++ ) pos[i][k] = rest[0] * m[k] + rest[1] * m[4 + k] + rest[2] * m[8 + k] + m[12 + k];
		}
		else {
			const CharacterBoneInfo& pb = sk->m_boneList[parent];
			const float d[3] = { rest[0] - pb.m_translation.x, rest[1] - pb.m_translation.y, rest[2] - pb.m_translation.z };
			const float* pr = rot[parent];
			for ( int k = 0; k < 3; k++ ) pos[i][k] = pos[parent][k] + d[0] * pr[k] + d[1] * pr[3 + k] + d[2] * pr[6 + k];
		}

		// Skinning matrix : rest point p goes to p R + (joint - rest R).
		float* out = &anim->m_pose[i].data[0][0];
		for ( int r = 0; r < 3; r++ ) {
			for ( int k = 0; k < 3; k++ ) out[r * 4 + k] = rot[i][r * 3 + k];
			out[r * 4 + 3] = 0.0F;
		}
		for ( int k = 0; k < 3; k++ ) out[12 + k] = pos[i][k] - (rest[0] * rot[i][k] + rest[1] * rot[i][3 + k] + rest[2] * rot[i][6 + k]);
		out[15] = 1.0F;
	}
	// The rest of the array keeps Harry's bones, for whatever reads them by his numbering.
}

// The character the anim controller's owner wears (our Harry, or a puppet) : CHARACTER_NONE if none.
static int CharacterOf( EAnimController* anim )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( harry && anim == &harry->m_animController ) return ReadyCharacter( OutfitOfModel(harry->m_modelCRC) );
	for ( int i = 0; i < MAX_PEERS; i++ )
		if ( g_peers[i].beast && anim == &g_peers[i].beast->m_animController ) return ReadyCharacter( g_peers[i].shownOutfit );
	return CHARACTER_NONE;
}

static void __stdcall _ComputeModelPose_Hook( EAnimController* self, Matrix4f* root )
{
	int c = CharacterOf( self );
	EIHarry* harry = Gizmod::getHarry();
	if ( harry && self == &harry->m_animController ) g_harryPoseCharacter = c;
	if ( c == CHARACTER_NONE ) {
		g_origComputeModelPose( self, root );
		return;
	}
	RetargetHarryPose( self, root, c );
	g_characterPoses++;
}
MAKE_THISCALL_WRAPPER( ComputeModelPose_Hook, _ComputeModelPose_Hook );

// Shadows : the shadow renderer (0x57FB50) draws each caster into a texture, with a
// model of its own (+0x258 : Harry's, whatever the outfit) skinned with the caster's
// pose (0x61E150 at 0x57FE33). A character's pose is no fit for Harry's mesh : the
// character's own is drawn instead.
static const uint32_t SHADOW_CASTER_DRAW = 0x57FE33;
GET_METHOD( 0x61E150, void, EAnimController_DrawSkinned, EAnimController*, void*, void*, Matrix4f*, uint32_t );

static void __stdcall _ShadowCaster_Hook( EAnimController* anim, void* context, void* model, Matrix4f* root, uint32_t flags )
{
	static_assert( offsetof(EICharacter, m_model) == 0x1B4, "EICharacter's layout" );
	EICharacter* owner = (EICharacter*) ((uint8_t*) anim - offsetof(EICharacter, m_animController));
	if ( CharacterOf(anim) != CHARACTER_NONE && owner->m_model ) model = owner->m_model;
	EAnimController_DrawSkinned( anim, context, model, root, flags );
}
MAKE_THISCALL_WRAPPER( ShadowCaster_Hook, _ShadowCaster_Hook );

// Harry's render : with the skeleton of the character he wears.
typedef void (__thiscall *RenderFunc)( void* self, void* context, void* arg );
static RenderFunc g_origHarryRender = 0;

static void __stdcall _EIHarry_Render_Hook( EIHarry* self, void* context, void* arg )
{
	ERCharacter* own = WearOutfitSkeleton( self, OutfitOfModel(self->m_modelCRC) );
	g_origHarryRender( self, context, arg );
	if ( own ) self->m_animController.m_characterResource = own;
}
MAKE_THISCALL_WRAPPER( EIHarry_Render_Hook, _EIHarry_Render_Hook );

// Installed at Harry's first tick, once every mod has installed its own hooks : ours
// call theirs for everybody else.
void InstallCharacterHooks()
{
	if ( g_characterHooks ) return;

	const uint32_t harryRender = EIHarry::VTABLE + VTABLE_SLOT_RENDER;
	g_origComputeModelPose = injector::ReadMemory<ComputeModelPoseFunc>( COMPUTE_MODEL_POSE_SLOT );
	g_origHarryRender = injector::ReadMemory<RenderFunc>( harryRender );
	if ( (uint32_t) g_origComputeModelPose != COMPUTE_MODEL_POSE )
		mp_log( "[MP] Another mod poses characters too (PlayAsAnyone ?) : its disguise shows on our Harry, but the others see him twisted.\n" );

	injector::WriteMemory( COMPUTE_MODEL_POSE_SLOT, &ComputeModelPose_Hook );
	injector::WriteMemory( harryRender, &EIHarry_Render_Hook );
	injector::MakeCALL( SHADOW_CASTER_DRAW, &ShadowCaster_Hook );
	g_characterHooks = true;
}
