#include "Characters.h"

#include "Multiplayer.h"
#include "PuppetAnims.h"
#include "Network.h"
#include "Render.h"

#include "gizmod/Gizmod.h"
#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "util/MatrixUtils.h"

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
	struct Point { float x, y, z; };
	struct Vertex { Point position; DWORD color; float u, v; };

	// SKN1 records match the little-endian layout written by scout.py.
	struct WeightedCorner
	{
		Point rest;
		float u, v;
		uint8_t bones[4];
		float weights[4];
	};
	static_assert( sizeof(WeightedCorner) == 40, "Unexpected skin layout" );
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
		if ( !size || size > 30000 || size % 3 ) return false;
		model.skin = (WeightedCorner*) malloc( size * sizeof(WeightedCorner) );
		if ( !model.skin ) return false;
		if ( fread(model.skin, sizeof(WeightedCorner), size, file) != size ) return false;
		int blended = 0;
		for ( uint32_t i = 0; i < size; i++ ) {
			const WeightedCorner& c = model.skin[i];
			if ( !(fabsf(c.rest.x) <= 12 && fabsf(c.rest.y) <= 12 && fabsf(c.rest.z) <= 12) ) return false;
			if ( !(c.u >= 0 && c.u <= 1 && c.v >= 0 && c.v <= 1) ) return false;
			float sum = 0;
			int influences = 0;
			for ( int j = 0; j < 4; j++ ) {
				if ( c.bones[j] >= 76 || !(c.weights[j] >= 0 && c.weights[j] <= 1) ) return false;
				sum += c.weights[j];
				if ( c.weights[j] > 0 ) influences++;
			}
			if ( fabsf(sum - 1) > 0.0001F ) return false;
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
		if ( slot == MAX_PEERS && g_autotest && length && length < MAX_PATH ) path = test;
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

	// Keep the scene depth buffer. Restore the stream and shaders before the
	// game draws the next item, even when the replacement draw fails.
	static bool Draw( const Model& model, IDirect3DDevice9* dev, const Matrix4f* pose, const Matrix4f& view, const Matrix4f& projection )
	{
		BuildMesh( model, pose );
		IDirect3DTexture9* atlas = model.atlas;
		int count = model.count;
		IDirect3DStateBlock9* saved = 0;
		if ( FAILED(dev->CreateStateBlock(D3DSBT_ALL, &saved)) ) return false;
		D3DMATRIX world = {};
		world._11 = world._22 = world._33 = world._44 = 1;
		dev->SetTransform( D3DTS_WORLD, &world );
		dev->SetTransform( D3DTS_VIEW, (const D3DMATRIX*) &view );
		dev->SetTransform( D3DTS_PROJECTION, (const D3DMATRIX*) &projection );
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
	if ( !pose || bones != 76 ) return 0;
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

bool DrawCharacter( IDirect3DDevice9* dev )
{
	if ( !CharacterDraw::Prepare(dev) || !g_haveCamera || !CameraProjection() ) return false;
	D3DVIEWPORT9 vp;
	if ( FAILED(dev->GetViewport(&vp)) || vp.Width < 640 ) return false;
	float rows[3][4];
	if ( FAILED(dev->GetVertexShaderConstantF(44, &rows[0][0], 3)) ) return false;

	int owner = -1;
	const Matrix4f* pose = 0;
	for ( int i = 0; i <= MAX_PEERS; i++ ) {
		EICharacter* actor;
		if ( i == MAX_PEERS ) actor = Gizmod::getHarry();
		else {
			const Peer& peer = g_peers[i];
			if ( PeerInLimbo(&peer) ) continue;
			actor = peer.puppet.beast;
		}
		if ( !actor ) continue;
		const Matrix4f* match = MatchingPose( actor, rows );
		if ( !match ) continue;
		// Two identical poses : leave this draw alone instead of stealing a body.
		if ( owner >= 0 || !CharacterDraw::models[i].count ) return false;
		owner = i;
		pose = match;
	}
	if ( owner < 0 ) return false;

	IDirect3DVertexBuffer9* buffer = 0;
	UINT offset = 0, stride = 0;
	if ( FAILED(dev->GetStreamSource(0, &buffer, &offset, &stride)) || !buffer ) return false;
	buffer->Release();
	if ( stride != 48 && stride != 64 ) return false;

	CharacterDraw::Model& model = CharacterDraw::models[owner];
	if ( model.drawn == g_presentCount ) return true;
	Matrix4f view;
	if ( !MatInverseAffine(g_cameraWorld, &view) ) return false;
	if ( !CharacterDraw::Draw(model, dev, pose, view, *CameraProjection()) ) return false;
#ifdef PTLE_MP_EMBEDTESTS
	if ( owner == MAX_PEERS ) CharacterDraw::FilmMovement();
#endif
	model.drawn = g_presentCount;
	return true;
}
