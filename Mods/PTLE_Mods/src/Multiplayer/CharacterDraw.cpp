#include "Characters.h"
#include "SkinFile.h"

#include "Multiplayer.h"
#include "PuppetAnims.h"
#include "Network.h"
#include "Render.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"

#ifdef PTLE_MP_EMBEDTESTS
#include "tests/autotest.h"
#include "ptle/ERCharacter.h"
#endif

#include <math.h>
#include <share.h>
#include <stdio.h>
#include <stdlib.h>


namespace CharacterDraw
{
	using SkinFile::Point;
	using SkinFile::WeightedCorner;
	struct Vertex { Point position; DWORD color; float u, v; };

	// The scratch vertices can be reused after DrawPrimitiveUP. Each actor needs
	// its own rest mesh, texture and record of which frame it was drawn in.
	struct Model
	{
		WeightedCorner* skin;
		IDirect3DTexture9* atlas;
		int count;
		const char* loaded;
		uint32_t drawn;
	};

	static Model models[MAX_PEERS + 1];   // The last one is our Harry.
	static Vertex vertices[30000];

#ifdef PTLE_MP_EMBEDTESTS
	static D3DMATRIX g_lastProjection;   // What the last draw was given.

	struct Corner { Point rest; int bone; DWORD color; };

	static Corner corners[30000];

	static bool ReadMesh( FILE* file, ERCharacter* rig, int& count )
	{
		static Point positions[10000];
		int size = 0;
		int bone = -1;
		DWORD color = 0xFFFFFF;
		char line[1024];
		while ( fgets(line, sizeof(line), file) ) {
			if ( !strchr(line, '\n') && !feof(file) ) return false;
			line[strcspn(line, "\r\n")] = 0;
			if ( !line[0] || line[0] == '#' ) continue;
			if ( !strncmp(line, "v ", 2) ) {
				if ( size == _countof(positions) ) return false;
				Point& p = positions[size++];
				if ( sscanf_s(line + 2, "%f %f %f", &p.x, &p.y, &p.z) != 3 ) return false;
				if ( !(fabsf(p.x) <= 12 && fabsf(p.y) <= 12 && fabsf(p.z) <= 12) ) return false;
			}
			else if ( !strncmp(line, "g ", 2) ) {
				bone = -1;
				for ( int i = 0; i < rig->m_numBones; i++ ) {
					const char* name = rig->m_boneList[i].m_name;
					if ( name && !strcmp(name, line + 2) ) bone = i;
				}
				if ( bone < 0 ) return false;
			}
			else if ( !strncmp(line, "usemtl ", 7) ) {
				if ( strlen(line + 7) != 6 || strspn(line + 7, "0123456789abcdefABCDEF") != 6 ) return false;
				color = strtoul( line + 7, 0, 16 );
			}
			else if ( !strncmp(line, "f ", 2) ) {
				if ( bone < 0 ) return false;
				int n = 0;
				Point first = {}, previous = {};
				char* token = line + 2;
				while ( *token ) {
					char* end = 0;
					long index = strtol( token, &end, 10 );
					if ( index < 1 || index > size || (*end && *end != ' ') ) return false;
					Point p = positions[index - 1];
					if ( !n ) first = p;
					if ( n >= 2 ) {
						if ( count + 3 > _countof(corners) ) return false;
						corners[count++] = { first, bone, color };
						corners[count++] = { previous, bone, color };
						corners[count++] = { p, bone, color };
					}
					previous = p;
					n++;
					token = end + strspn( end, " " );
				}
				if ( n < 3 ) return false;
			}
			else return false;
		}
		return count && !ferror(file);
	}

#endif

	static bool ReadSkin( FILE* file, IDirect3DDevice9* dev, Model& model )
	{
		uint32_t size = 0;
		if ( fread(&size, sizeof(size), 1, file) != 1 ) return false;
		if ( !SkinFile::ValidCount(size) ) return false;
		model.skin = (WeightedCorner*) malloc( size * sizeof(WeightedCorner) );
		if ( !model.skin ) return false;
		if ( fread(model.skin, sizeof(WeightedCorner), size, file) != size ) return false;
		int blended = 0;
		for ( uint32_t i = 0; i < size; i++ ) {
			int influences = SkinFile::Influences( model.skin[i] );
			if ( !influences ) return false;
			if ( influences > 1 ) blended++;
		}

		// Managed textures survive a reset during a level change.
		IDirect3DTexture9* texture = 0;
		if ( FAILED(dev->CreateTexture(512, 512, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture, 0)) ) return false;
		D3DLOCKED_RECT lock;
		if ( FAILED(texture->LockRect(0, &lock, 0, 0)) ) {
			texture->Release();
			return false;
		}
		int row = 0;
		for ( ; row < 512; row++ ) {
			uint8_t* dest = (uint8_t*) lock.pBits + row * lock.Pitch;
			if ( fread(dest, 4, 512, file) != 512 ) break;
		}
		if ( FAILED(texture->UnlockRect(0)) || row != 512 || fgetc(file) != EOF || ferror(file) ) {
			texture->Release();
			return false;
		}
		model.atlas = texture;
		model.count = size;
		mp_log( "[MP] Character : 512x512 atlas, %d blended corners.\n", blended );
		return true;
	}

	static void Select( int slot, const char* path, IDirect3DDevice9* dev )
	{
		Model& model = models[slot];
#ifdef PTLE_MP_EMBEDTESTS
		static char test[MAX_PATH];
		static const DWORD length = GetEnvironmentVariableA( "PTLE_MP_MODELTEST", test, MAX_PATH );
		// The water survey shows it on the puppet too.
		bool shown = slot == MAX_PEERS || (g_survey && g_peers[slot].puppet.beast);
		if ( shown && g_autotest && length && length < MAX_PATH ) path = test;
		if ( g_autotestDone ) path = 0;
#endif
		if ( model.loaded == path ) return;
		if ( model.atlas ) model.atlas->Release();
		free( model.skin );
		model = {};
		model.loaded = path;
		if ( !path ) return;

		FILE* file = _fsopen( path, "rb", _SH_DENYWR );
		if ( file ) {
			bool valid = CheckCharacterFile( file, path );
#ifdef PTLE_MP_EMBEDTESTS
			if ( path == test ) valid = true;
#endif
			char magic[4];
			if ( valid && fread(magic, 1, 4, file) == 4 && !memcmp(magic, "SKN1", 4) ) {
				if ( !ReadSkin(file, dev, model) ) {
					free( model.skin );
					model.skin = 0;
				}
			}
#ifdef PTLE_MP_EMBEDTESTS
			else if ( path == test ) {
				rewind( file );
				EIHarry* harry = Gizmod::getHarry();
				if ( harry && !ReadMesh(file, harry->m_animController.m_characterResource, model.count) ) model.count = 0;
			}
#endif
			fclose( file );
		}
		mp_log( "[MP] Character slot %d : %d triangles loaded.\n", slot, model.count / 3 );
	}

	// The actor a slot draws : a player's puppet, or our Harry in the last slot.
	static EICharacter* Actor( int slot )
	{
		// Harry still runs through the fade. Only the puppets leave immediately.
		if ( slot == MAX_PEERS ) return Gizmod::getHarry();
		if ( g_levelLeaving ) return 0;
		const Peer& peer = g_peers[slot];
		return PeerInLimbo(&peer) ? 0 : peer.puppet.beast;
	}

	static const int POSE_BONES = 76;

	// Resolve the choices once per frame, outside the per-piece matching loop.
	static bool Prepare( IDirect3DDevice9* dev )
	{
		static uint32_t frame = 0;
		static bool any = false;
		if ( frame == g_presentCount ) return any;
		frame = g_presentCount;
		Select( MAX_PEERS, CharacterPath(), dev );
		any = models[MAX_PEERS].count > 0;
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			const PlayerInfo& player = g_players[i];
			const Peer& peer = g_peers[i];
			bool here = player.present && peer.puppet.beast && !PeerInLimbo(&peer);
			Select( i, here ? player.characterPath : 0, dev );
			if ( models[i].count ) any = true;
		}
		return any;
	}

	static Point Skin( Point p, const Matrix4f& pose )
	{
		const float (*m)[4] = pose.data;
		return {
			p.x * m[0][0] + p.y * m[1][0] + p.z * m[2][0] + m[3][0],
			p.x * m[0][1] + p.y * m[1][1] + p.z * m[2][1] + m[3][1],
			p.x * m[0][2] + p.y * m[1][2] + p.z * m[2][2] + m[3][2]
		};
	}

	// The game already includes the inverse bind transform in each world-space matrix.
	static void BuildMesh( const Model& model, const Matrix4f* pose )
	{
		const WeightedCorner* skin = model.skin;
		int count = model.count;
		for ( int i = 0; i < count; i += 3 ) {
			Point p[3];
			for ( int j = 0; j < 3; j++ ) {
#ifdef PTLE_MP_EMBEDTESTS
				if ( !model.atlas ) {
					const Corner& c = corners[i + j];
					p[j] = Skin( c.rest, pose[c.bone] );
					continue;
				}
#endif
				const WeightedCorner& c = skin[i + j];
				p[j] = {};
				for ( int k = 0; k < 4; k++ ) {
					float weight = c.weights[k];
					if ( !weight ) continue;
					Point q = Skin( c.rest, pose[c.bones[k]] );
					p[j].x += weight * q.x;
					p[j].y += weight * q.y;
					p[j].z += weight * q.z;
				}
			}
			Point a = { p[1].x - p[0].x, p[1].y - p[0].y, p[1].z - p[0].z };
			Point b = { p[2].x - p[0].x, p[2].y - p[0].y, p[2].z - p[0].z };
			float x = a.y * b.z - a.z * b.y;
			float y = a.z * b.x - a.x * b.z;
			float z = a.x * b.y - a.y * b.x;
			float light = 0.77F + 0.20F * (0.4F * x + 0.2F * y + z) / sqrtf( x * x + y * y + z * z + 1e-12F );
			DWORD rgb = 0xFFFFFF;
#ifdef PTLE_MP_EMBEDTESTS
			if ( !model.atlas ) rgb = corners[i].color;
#endif
			DWORD shaded = D3DCOLOR_XRGB( int((rgb >> 16) * light), int(((rgb >> 8) & 255) * light), int((rgb & 255) * light) );
			for ( int j = 0; j < 3; j++ ) vertices[i + j] = { p[j], shaded, skin ? skin[i + j].u : 0, skin ? skin[i + j].v : 0 };
		}
	}

#ifdef PTLE_MP_EMBEDTESTS
	// Short, opt-in sequences from the movement test. Capture the game's
	// back buffer only, using the same path as the animation survey.
	static void FilmMovement()
	{
		static const bool film = GetEnvironmentVariableA( "PTLE_MP_MODELFILM", 0, 0 ) > 1;
		if ( !film || g_cropPending || g_fullPart != 1 ) return;
		bool walk = g_phase == 1 && g_step >= 1 && g_step <= 4;
		bool jump = g_phase == 5 && g_step == 1;
		if ( !walk && !jump ) return;
		static int frames[5] = {};
		int clip = jump ? 4 : g_step - 1;
		DWORD elapsed = GetTickCount() - g_phaseStart;
		if ( elapsed >= 1900 || elapsed * 24 < 1000u * frames[clip] ) return;
		g_crop = { 320, 304, 960, 1008 };
		sprintf_s( g_cropName, "scout_%d_%03d", clip, frames[clip]++ );
		InterlockedExchange( &g_cropPending, 1 );
	}

#endif

	// The view and projection the game is drawing with, together : its skin shaders have
	// them in c32..c35, one column of the matrix in each. Note : the captured cameras
	// (Render.h) aren't always this frame's. The look-at one isn't while another camera
	// takes over (a cutscene, aiming), and both can be off in the frame of a cut : the
	// skin was drawn where that camera would have seen it.
	static const UINT VIEW_PROJECTION_REGISTER = 32;

	static bool ReadViewProjection( IDirect3DDevice9* dev, D3DMATRIX* out )
	{
		float columns[4][4];
		if ( FAILED(dev->GetVertexShaderConstantF(VIEW_PROJECTION_REGISTER, &columns[0][0], 4)) ) return false;
		for ( int r = 0; r < 4; r++ )
			for ( int c = 0; c < 4; c++ )
				out->m[r][c] = columns[c][r];
		return true;
	}

	// Keep the scene depth buffer. Restore the stream and shaders before the
	// game draws the next item, even when the replacement draw fails.
	static bool Draw( const Model& model, IDirect3DDevice9* dev, const Matrix4f* pose, const D3DMATRIX& viewProjection )
	{
		BuildMesh( model, pose );
		IDirect3DTexture9* atlas = model.atlas;
		int count = model.count;
		IDirect3DStateBlock9* saved = 0;
		if ( FAILED(dev->CreateStateBlock(D3DSBT_ALL, &saved)) ) return false;
		D3DMATRIX identity = {};
		identity._11 = identity._22 = identity._33 = identity._44 = 1;
		dev->SetTransform( D3DTS_WORLD, &identity );   // The mesh is built in the world.
		dev->SetTransform( D3DTS_VIEW, &identity );
		dev->SetTransform( D3DTS_PROJECTION, &viewProjection );
#ifdef PTLE_MP_EMBEDTESTS
		g_lastProjection = viewProjection;
#endif
		dev->SetVertexShader( 0 );
		dev->SetPixelShader( 0 );
		dev->SetFVF( D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1 );
		dev->SetRenderState( D3DRS_LIGHTING, FALSE );
		dev->SetRenderState( D3DRS_FOGENABLE, FALSE );
		dev->SetRenderState( D3DRS_CULLMODE, D3DCULL_NONE );
		dev->SetRenderState( D3DRS_ZENABLE, D3DZB_TRUE );
		dev->SetRenderState( D3DRS_ZWRITEENABLE, TRUE );
		dev->SetRenderState( D3DRS_ZFUNC, D3DCMP_LESSEQUAL );
		dev->SetRenderState( D3DRS_ALPHATESTENABLE, FALSE );
		dev->SetRenderState( D3DRS_ALPHABLENDENABLE, FALSE );
		if ( atlas ) {
			if ( !SetModelTexture(dev, atlas) ) {
				saved->Apply();
				saved->Release();
				return false;
			}
			dev->SetSamplerState( 0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR );
			dev->SetSamplerState( 0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR );
			dev->SetTextureStageState( 0, D3DTSS_TEXCOORDINDEX, 0 );
			dev->SetTextureStageState( 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE );
			dev->SetTextureStageState( 0, D3DTSS_COLORARG2, D3DTA_TEXTURE );
		}
		dev->SetTextureStageState( 0, D3DTSS_COLOROP, atlas ? D3DTOP_MODULATE : D3DTOP_SELECTARG1 );
		dev->SetTextureStageState( 0, D3DTSS_COLORARG1, D3DTA_DIFFUSE );
		dev->SetTextureStageState( 0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 );
		dev->SetTextureStageState( 0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE );
		dev->SetTextureStageState( 1, D3DTSS_COLOROP, D3DTOP_DISABLE );
		HRESULT hr = dev->DrawPrimitiveUP( D3DPT_TRIANGLELIST, count / 3, vertices, sizeof(Vertex) );
		saved->Apply();
		saved->Release();
#ifdef PTLE_MP_EMBEDTESTS
		static int logged = 0;
		if ( logged++ < 3 ) mp_log( "[MP] Character : %d triangles drawn, hr %08X.\n", count / 3, hr );
#endif
		return SUCCEEDED(hr);
	}
}

#ifdef PTLE_MP_EMBEDTESTS
bool TestLocalSkinDrawn()
{
	return CharacterDraw::models[MAX_PEERS].drawn == g_presentCount;
}

// The skin view test : our skin's draws, those not where the game's own shader puts
// them, and the pieces of the outfit under it that were left to the game.
static SkinViews g_views;

SkinViews TestSkinViews()
{
	SkinViews seen = g_views;
	g_views = {};
	return seen;
}

// The view and projection our last draw was given, against the ones in the game's registers.
static void NoteSkinView( IDirect3DDevice9* dev )
{
	D3DMATRIX game;
	if ( !CharacterDraw::ReadViewProjection(dev, &game) ) return;
	g_views.draws++;
	const D3DMATRIX& ours = CharacterDraw::g_lastProjection;
	float worst = 0.0F;
	for ( int r = 0; r < 4; r++ )
		for ( int c = 0; c < 4; c++ )
			worst = fmaxf( worst, fabsf(ours.m[r][c] - game.m[r][c]) );
	if ( worst > 0.02F ) g_views.off++;
	g_views.worst = fmaxf( g_views.worst, worst );
}

int TestCharacterTriangles()
{
	return CharacterDraw::models[MAX_PEERS].count / 3;
}

int TestRemoteTriangles( int slot )
{
	const CharacterDraw::Model& model = CharacterDraw::models[slot];
	return g_presentCount - model.drawn <= 3 ? model.count / 3 : 0;
}
#endif

bool CharacterLoadFailed()
{
	const CharacterDraw::Model& model = CharacterDraw::models[MAX_PEERS];
	return model.loaded && model.loaded == CharacterPath() && !model.count;
}

// No pose pointer survives this call. Compare the full first palette matrix,
// including rotation, to distinguish two players standing in the same place.
static const Matrix4f* MatchingPose( EICharacter* actor, const float rows[3][4] )
{
	int bones = 0;
	Matrix4f* pose = GetPose( &actor->m_animController, &bones );
	if ( !pose || bones != CharacterDraw::POSE_BONES ) return 0;
	for ( int i = 0; i < bones; i++ ) {
		const float* t = pose[i].data[3];
		if ( !(fabsf(t[0] - rows[0][3]) < 0.01F) ) continue;
		if ( !(fabsf(t[1] - rows[1][3]) < 0.01F) ) continue;
		if ( !(fabsf(t[2] - rows[2][3]) < 0.01F) ) continue;
		bool match = true;
		for ( int r = 0; r < 3; r++ ) {
			for ( int c = 0; c < 3; c++ ) {
				if ( !(fabsf(pose[i].data[c][r] - rows[r][c]) < 0.001F) ) match = false;
			}
		}
		if ( match ) return pose;
	}
	return 0;
}

// Some body pieces are drawn with a pose a tick or two old, so the exact test above
// misses them : the stock hair and backpack flickered through, in levels with water
// most of all. Standing still that's 0.002 to 0.02 units off, but running, a piece
// was seen 3.5 units from where Harry is now.
// Each outfit is some 70 vertex buffers, one per piece. Those of pieces that did
// match exactly are remembered, per level : a piece from one of them belongs to
// the actor with the bone nearest its first palette matrix, if close enough.
static const int   BODY_TABLE_SIZE = 2048;   // A power of two. Room for every outfit of 8 players.
static const int   BODY_TABLE_FULL = 1536;
static const float NEAR_BONE       = 6.0F;   // Units.

static void* g_bodyBuffers[BODY_TABLE_SIZE];   // Compared only, never used.
static int   g_bodyBufferCount = 0;
static uint32_t g_bodyLevel = 0;

#ifdef PTLE_MP_EMBEDTESTS
static int g_nearMatches = 0;   // Pieces only the near bone claimed (the water survey).
#endif

static int BodySlot( void* buffer )
{
	uint32_t i = ((uint32_t) (uintptr_t) buffer >> 5) & (BODY_TABLE_SIZE - 1);
	while ( g_bodyBuffers[i] && g_bodyBuffers[i] != buffer ) i = (i + 1) & (BODY_TABLE_SIZE - 1);
	return (int) i;
}

static bool KnownBodyBuffer( void* buffer )
{
	return g_bodyBuffers[BodySlot(buffer)] == buffer;
}

static void RememberBodyBuffer( void* buffer )
{
	int slot = BodySlot( buffer );
	if ( g_bodyBuffers[slot] || g_bodyBufferCount >= BODY_TABLE_FULL ) return;
	g_bodyBuffers[slot] = buffer;
	g_bodyBufferCount++;
}

static void ForgetBodyBuffers()
{
	memset( g_bodyBuffers, 0, sizeof(g_bodyBuffers) );
	g_bodyBufferCount = 0;
}

static int NearestBody( void* buffer, const float rows[3][4] )
{
	if ( !KnownBodyBuffer(buffer) ) return -1;
	int nearest = -1;
	float best = NEAR_BONE * NEAR_BONE;
	for ( int slot = 0; slot <= MAX_PEERS; slot++ ) {
		EICharacter* actor = CharacterDraw::Actor( slot );
		if ( !actor ) continue;
		int bones = 0;
		const Matrix4f* pose = GetPose( &actor->m_animController, &bones );
		if ( !pose || bones != CharacterDraw::POSE_BONES ) continue;
		for ( int i = 0; i < bones; i++ ) {
			const float* t = pose[i].data[3];
			float x = t[0] - rows[0][3], y = t[1] - rows[1][3], z = t[2] - rows[2][3];
			float d = x * x + y * y + z * z;
			if ( d < best ) best = d, nearest = slot;
		}
	}
	return nearest;
}

#ifdef PTLE_MP_EMBEDTESTS
// Where the replaced characters' draws go, for the water survey : the target,
// its size, and what the replacement did with each.
struct CharacterPasses
{
	int screen, other, drawn, repeated, frames, framesShown, unmatched;
	UINT otherW, otherH;
	uint32_t lastFrame;
	bool shown;
};
static CharacterPasses g_passes[2];   // Our Harry, then the puppets.

void ResetCharacterPasses()
{
	g_passes[0] = {};
	g_passes[1] = {};
	g_nearMatches = 0;
}

void LogLeftDraws( const char* level );

void LogCharacterPasses( const char* level )
{
	for ( int i = 0; i < 2; i++ ) {
		const CharacterPasses& p = g_passes[i];
		mp_log( "[AT] CHARACTER %s, %s : matched to the screen %d times, elsewhere %d (%ux%u); drawn %d, repeats %d; shown on the screen in %d of %d frames (%d with the stock body drawn there).\n",
			level, i ? "puppets" : "Harry", p.screen, p.other, p.otherW, p.otherH, p.drawn, p.repeated, p.framesShown, p.frames, p.unmatched );
	}
	mp_log( "[AT] CHARACTER %s : %d pieces claimed by the nearest bone only.\n", level, g_nearMatches );
	LogLeftDraws( level );
}

static void NotePass( IDirect3DDevice9* dev, int owner, const char* outcome )
{
	if ( owner < 0 ) return;
	CharacterPasses& p = g_passes[owner == MAX_PEERS ? 0 : 1];
	if ( p.lastFrame != g_presentCount ) {
		if ( p.lastFrame && p.shown ) p.framesShown++;
		if ( p.lastFrame && !p.shown && owner != MAX_PEERS && g_puppetScreenFrame == p.lastFrame ) p.unmatched++;
		if ( p.lastFrame ) p.frames++;
		p.lastFrame = g_presentCount;
		p.shown = false;
	}
	IDirect3DSurface9* target = 0;
	IDirect3DSurface9* screen = 0;
	bool onScreen = SUCCEEDED( dev->GetRenderTarget(0, &target) ) && SUCCEEDED( dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &screen) ) && target == screen;
	if ( !onScreen && target ) {
		D3DSURFACE_DESC d = {};
		target->GetDesc( &d );
		p.otherW = d.Width;
		p.otherH = d.Height;
	}
	if ( target ) target->Release();
	if ( screen ) screen->Release();
	if ( onScreen ) p.screen++; else p.other++;
	if ( outcome[0] == 'd' ) p.drawn++;
	if ( outcome[0] == 'r' ) p.repeated++;
	if ( onScreen && outcome[0] == 'd' ) p.shown = true;
}
#endif

static bool ReplaceDraw( IDirect3DDevice9* dev )
{
	if ( !CharacterDraw::Prepare(dev) ) return false;
	D3DVIEWPORT9 vp;
	if ( FAILED(dev->GetViewport(&vp)) || vp.Width < 640 ) return false;
	float rows[3][4];
	if ( FAILED(dev->GetVertexShaderConstantF(44, &rows[0][0], 3)) ) return false;

	IDirect3DVertexBuffer9* buffer = 0;
	UINT offset = 0, stride = 0;
	if ( FAILED(dev->GetStreamSource(0, &buffer, &offset, &stride)) || !buffer ) return false;
	buffer->Release();
	if ( stride != 48 && stride != 64 ) return false;

	// The game announces the destination while it still draws the old level.
	uint32_t level = g_tickLevel;
	if ( level != g_bodyLevel ) {
		g_bodyLevel = level;
		ForgetBodyBuffers();
	}

	int owner = -1;
	for ( int i = 0; i <= MAX_PEERS; i++ ) {
		EICharacter* actor = CharacterDraw::Actor( i );
		if ( !actor || !MatchingPose(actor, rows) ) continue;
		// Two identical poses : leave this draw alone instead of stealing a body.
		if ( owner >= 0 ) return false;
		owner = i;
	}
	if ( owner >= 0 ) RememberBodyBuffer( buffer );
	else {
		owner = NearestBody( buffer, rows );
#ifdef PTLE_MP_EMBEDTESTS
		if ( owner >= 0 && CharacterDraw::models[owner].count ) g_nearMatches++;
#endif
	}
	if ( owner < 0 || !CharacterDraw::models[owner].count ) return false;
	int bones = 0;
	const Matrix4f* pose = GetPose( &CharacterDraw::Actor(owner)->m_animController, &bones );
	if ( !pose ) return false;

	CharacterDraw::Model& model = CharacterDraw::models[owner];
#ifdef PTLE_MP_EMBEDTESTS
	NotePass( dev, owner, model.drawn == g_presentCount ? "repeat" : "drawn" );
#endif
	if ( model.drawn == g_presentCount ) return true;
	D3DMATRIX viewProjection;
	if ( !CharacterDraw::ReadViewProjection(dev, &viewProjection) ) return false;
	if ( !CharacterDraw::Draw(model, dev, pose, viewProjection) ) return false;
#ifdef PTLE_MP_EMBEDTESTS
	if ( owner == MAX_PEERS ) NoteSkinView( dev );
	if ( owner == MAX_PEERS ) CharacterDraw::FilmMovement();
#endif
	model.drawn = g_presentCount;
	return true;
}

#ifdef PTLE_MP_EMBEDTESTS
// Draws left to the game near our Harry (within 1.5 units of a bone), by stride,
// whether their buffer is a known body one, and how near : what still shows through.
static int g_leftNear[3][2][3];   // Stride 48, 64, other ; unknown, known buffer ; < 0.3, < 0.6, < 1.5.

static void NoteLeftDraw( IDirect3DDevice9* dev )
{
	EIHarry* harry = Gizmod::getHarry();
	if ( !harry || !CharacterDraw::models[MAX_PEERS].count || !g_tagDiagOn ) return;
	D3DVIEWPORT9 vp;
	float rows[3][4];
	if ( FAILED(dev->GetViewport(&vp)) || vp.Width < 640 || FAILED(dev->GetVertexShaderConstantF(44, &rows[0][0], 3)) ) return;
	IDirect3DVertexBuffer9* buffer = 0;
	UINT offset = 0, stride = 0;
	if ( FAILED(dev->GetStreamSource(0, &buffer, &offset, &stride)) || !buffer ) return;
	buffer->Release();
	int bones = 0;
	const Matrix4f* pose = GetPose( &harry->m_animController, &bones );
	if ( !pose ) return;
	float best = 1e9F;
	for ( int i = 0; i < bones; i++ ) {
		const float* t = pose[i].data[3];
		float x = t[0] - rows[0][3], y = t[1] - rows[1][3], z = t[2] - rows[2][3];
		if ( x * x + y * y + z * z < best ) best = x * x + y * y + z * z;
	}
	bool known = KnownBodyBuffer( buffer );
	// Wider than NEAR_BONE, to see the pieces it misses.
	if ( known && best < 12.0F * 12.0F && ++g_views.stock <= 5 ) {
		mp_log( "[AT] A piece of the outfit left, %.2f from Harry (frame %u, stride %u).\n", sqrtf(best), g_presentCount, stride );
	}
	if ( best >= 1.5F * 1.5F ) return;
	int kind = stride == 48 ? 0 : stride == 64 ? 1 : 2;
	int band = best < 0.09F ? 0 : best < 0.36F ? 1 : 2;
	g_leftNear[kind][known][band]++;
}

void LogLeftDraws( const char* level )
{
	int (&n)[3][2][3] = g_leftNear;
	mp_log( "[AT] LEFT %s : stride 48 unknown %d/%d/%d known %d/%d/%d ; 64 unknown %d/%d/%d known %d/%d/%d ; other %d/%d/%d known %d/%d/%d.\n", level,
		n[0][0][0], n[0][0][1], n[0][0][2], n[0][1][0], n[0][1][1], n[0][1][2],
		n[1][0][0], n[1][0][1], n[1][0][2], n[1][1][0], n[1][1][1], n[1][1][2],
		n[2][0][0], n[2][0][1], n[2][0][2], n[2][1][0], n[2][1][1], n[2][1][2] );
	memset( g_leftNear, 0, sizeof(g_leftNear) );
}
#endif

bool DrawCharacter( IDirect3DDevice9* dev )
{
	if ( ReplaceDraw(dev) ) return true;
#ifdef PTLE_MP_EMBEDTESTS
	NoteLeftDraw( dev );
#endif
	return false;
}
