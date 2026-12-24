#include "Disguises.h"

#include "Multiplayer.h"
#include "PuppetItems.h"   // INSTANCE_VISIBLE.
#include "net/snapshot.h"
#include "net/transport.h"   // NetNowMs.

#include "gizmod/Gizmod.h"

#include "ptle/EIStaticModel.h"
#include "ptle/ERModel.h"
#include "ptle/ERLevel.h"
#include "ptle/ERCharacter.h"
#include "ptle/EIHarry.h"
#include "ptle/types/types.h"
#include "ptle/containers/HashMap/HashMap.h"

#include "utils/func.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "disguises_data.h"


// --------------------------------------------------------------------------------
// The lists.
// --------------------------------------------------------------------------------

int NumDisguises( uint32_t level )
{
	int count = 0;
	for ( int i = 0; i < NUM_DISGUISES; i++ )
		if ( DISGUISES[i].level == level ) count++;
	return count;
}

const Disguise* GetDisguise( uint32_t level, int index )
{
	for ( int i = 0; i < NUM_DISGUISES; i++ ) {
		if ( DISGUISES[i].level != level ) continue;
		if ( index == 0 ) return &DISGUISES[i];
		index--;
	}
	return 0;
}


// --------------------------------------------------------------------------------
// Copies of the level's objects.
// --------------------------------------------------------------------------------

// A level's objects can't be added to it once it's loaded : a new one in its spatial
// tree is never drawn (Multiplayer findings.md, prop hunt research). So a disguise is a
// copy that's in no list of the level, drawn by hand from its player's render with
// the static model's own Render. That needs the level object's render fields
// (+0x140 .. +0x1DF) and render items of its own : Render fills one 0x38-byte item per
// item of each of the model's parts (parts at ERModel +0x14, count +0x18, 16 bytes
// each, item count at +4).
GET_METHOD( 0x620020, void, EIStaticModel_UpdateLighting, EIStaticModel* );
GET_METHOD( 0x620070, void, EIStaticModel_Render, EIStaticModel*, void*, void* );

static const uint32_t RENDER_FIELDS = 0x140, RENDER_FIELDS_SIZE = 0xA0, RENDER_ITEMS = 0x158, RENDER_ITEM_SIZE = 0x38;

// Each player's copy (ours last), made once and given another model as needed.
struct DisguiseCopy
{
	EIStaticModel* model;
	uint32_t       modelCRC;     // What it's a copy of now (0 : nothing).
	uint32_t       generation;   // g_generation when it was made : older, its level object may be gone.
	bool           found;        // The level had an object with that model.
	bool           passable;
	void*          items;        // Its render items (ours).
	Matrix4f       shape;        // The level object's rotation and scale.
};
static DisguiseCopy g_copies[MAX_PEERS + 1];
static uint32_t g_generation = 1;

#ifdef PTLE_MP_EMBEDTESTS
float g_testDisguiseScale = 0.0F;   // Debug tests : other players' disguises this many times bigger (0 : as listed).
#endif

void ForgetDisguiseCopies()
{
	g_generation++;   // Each copy looks for its level object again.
}

// A level object with that model and its render items made (one the game draws).
static EIStaticModel* FindLevelObject( uint32_t modelCRC )
{
	ERLevel* level = Gizmod::getLevel();
	if ( !level ) return 0;

	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EIStaticModel* m = type_cast<EIStaticModel>( (EInstance*) e->m_ptr );
		if ( m && m->m_modelCRC == modelCRC && m->m_modelResource && *(void**) ((uint8_t*) m + RENDER_ITEMS) )
			return m;
	}
	return 0;
}

static int CountRenderItems( const ERModel* model )
{
	const uint8_t* parts = *(const uint8_t* const*) ((const uint8_t*) model + 0x14);
	const int numParts = *(const int*) ((const uint8_t*) model + 0x18);
	int count = 0;
	for ( int i = 0; i < numParts; i++ )
		count += *(const int*) (parts + 16 * i + 4);
	return count;
}

// Some models are drawn away from their own origin (pieces placed as part of something
// bigger) : at the player's feet they would stand beside them, or out of sight. True when
// the model's middle is that far off : how far it is along the ground (w : its transform).
// Measured whichever way it's turned, so turning a prop never changes the answer.
static const float ASIDE_MIN = 0.5F;   // Times half the model's diagonal.

static bool SitsAside( const DisguiseCopy& c, float scale, const Matrix4f& w, float aside[2] )
{
	const AABB& b = c.model->m_modelResource->m_bounds;
	const float middle[3] = { (b.m_min.x + b.m_max.x) * 0.5F, (b.m_min.y + b.m_max.y) * 0.5F, (b.m_min.z + b.m_max.z) * 0.5F };
	const float half[3]   = { b.m_max.x - middle[0], b.m_max.y - middle[1], b.m_max.z - middle[2] };

	float size = 0.0F;
	for ( int i = 0; i < 3; i++ ) {
		const float* row = c.shape.data[i];
		size += half[i] * half[i] * (row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
	}
	size = scale * sqrtf( size );

	for ( int j = 0; j < 2; j++ )
		aside[j] = middle[0] * w.data[0][j] + middle[1] * w.data[1][j] + middle[2] * w.data[2][j];
	return sqrtf( aside[0] * aside[0] + aside[1] * aside[1] ) > ASIDE_MIN * size;
}

// The copy made a copy of a level object with that model (false : this level has none).
static bool MakeCopy( DisguiseCopy& c, uint32_t modelCRC )
{
	c.modelCRC   = modelCRC;
	c.generation = g_generation;
	c.found      = false;

	EIStaticModel* from = FindLevelObject( modelCRC );
	if ( !from ) {
		mp_log( "[PH] No object with model 0x%.8X in this level : that disguise isn't drawn.\n", modelCRC );
		return false;
	}
	if ( !c.model ) c.model = instantiate_object<EIStaticModel>();
	if ( !c.model ) return false;

	EIStaticModel* m = c.model;
	memcpy( (uint8_t*) m + RENDER_FIELDS, (uint8_t*) from + RENDER_FIELDS, RENDER_FIELDS_SIZE );
	m->m_modelCRC      = from->m_modelCRC;
	m->m_modelResource = from->m_modelResource;
	m->bool0 = from->bool0; m->bool1 = from->bool1; m->bool2 = from->bool2; m->bool3 = from->bool3;
	m->m_world = from->m_world;   // (Render queues its items in its world.)
	m->m_flags = from->m_flags | INSTANCE_VISIBLE;

	const int numItems = CountRenderItems( from->m_modelResource );
	free( c.items );
	c.items = malloc( numItems * RENDER_ITEM_SIZE + 16 );
	if ( !c.items ) return false;
	memcpy( c.items, *(void**) ((uint8_t*) from + RENDER_ITEMS), numItems * RENDER_ITEM_SIZE );
	*(void**) ((uint8_t*) m + RENDER_ITEMS) = c.items;

	// Its rotation and scale (a level object may be turned, tilted or made bigger).
	c.shape = from->m_worldTransform;
	c.shape.data[3][0] = c.shape.data[3][1] = c.shape.data[3][2] = 0.0F;

	c.found = true;
	float aside[2];
	const bool centred = SitsAside( c, 1.0F, c.shape, aside );
	mp_log( "[PH] Disguise copy of model 0x%.8X made (%d render items)%s.\n", modelCRC, numItems, centred ? ", centred" : "" );
	return true;
}

// The inverse of a transform made of a rotation, a scale and a translation.
static void Invert( const Matrix4f& m, Matrix4f& out )
{
	const float (*a)[4] = m.data;
	const float det = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1])
	                - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0])
	                + a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
	const float d = fabsf( det ) > 1e-12F ? 1.0F / det : 0.0F;
	float r[3][3];
	r[0][0] =  (a[1][1] * a[2][2] - a[1][2] * a[2][1]) * d;
	r[0][1] = -(a[0][1] * a[2][2] - a[0][2] * a[2][1]) * d;
	r[0][2] =  (a[0][1] * a[1][2] - a[0][2] * a[1][1]) * d;
	r[1][0] = -(a[1][0] * a[2][2] - a[1][2] * a[2][0]) * d;
	r[1][1] =  (a[0][0] * a[2][2] - a[0][2] * a[2][0]) * d;
	r[1][2] = -(a[0][0] * a[1][2] - a[0][2] * a[1][0]) * d;
	r[2][0] =  (a[1][0] * a[2][1] - a[1][1] * a[2][0]) * d;
	r[2][1] = -(a[0][0] * a[2][1] - a[0][1] * a[2][0]) * d;
	r[2][2] =  (a[0][0] * a[1][1] - a[0][1] * a[1][0]) * d;
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ ) out.data[i][j] = r[i][j];
		out.data[i][3] = 0.0F;
	}
	for ( int j = 0; j < 3; j++ )
		out.data[3][j] = -(a[3][0] * r[0][j] + a[3][1] * r[1][j] + a[3][2] * r[2][j]);
	out.data[3][3] = 1.0F;
}

// The copy where the player stands : its own shape, scaled, then turned the way they
// face (base's rotation, its rows made unit length), its lowest point at their feet
// (base's position) plus the lift. A model that sits beside its origin is centred on them.
static void PlaceCopy( DisguiseCopy& c, const Disguise& disguise, const Matrix4f& base )
{
	float turn[3][3];
	for ( int i = 0; i < 3; i++ ) {
		const float* row = base.data[i];
		float l = sqrtf( row[0] * row[0] + row[1] * row[1] + row[2] * row[2] );
		if ( l < 1e-6F ) l = 1.0F;
		for ( int j = 0; j < 3; j++ ) turn[i][j] = row[j] / l;
	}

	Matrix4f& w = c.model->m_worldTransform;
	for ( int i = 0; i < 3; i++ ) {
		for ( int j = 0; j < 3; j++ )
			w.data[i][j] = disguise.scale * (c.shape.data[i][0] * turn[0][j] + c.shape.data[i][1] * turn[1][j] + c.shape.data[i][2] * turn[2][j]);
		w.data[i][3] = 0.0F;
	}
	w.data[3][0] = 0.0F;
	w.data[3][1] = 0.0F;
	w.data[3][2] = 0.0F;
	w.data[3][3] = 1.0F;

	// The model's corners, turned (where it sits around the player's feet).
	const AABB& b = c.model->m_modelResource->m_bounds;
	float lo[3] = { 1e30F, 1e30F, 1e30F }, hi[3] = { -1e30F, -1e30F, -1e30F };
	for ( int k = 0; k < 8; k++ ) {
		const float x = (k & 1) ? b.m_max.x : b.m_min.x;
		const float y = (k & 2) ? b.m_max.y : b.m_min.y;
		const float z = (k & 4) ? b.m_max.z : b.m_min.z;
		for ( int j = 0; j < 3; j++ ) {
			const float p = x * w.data[0][j] + y * w.data[1][j] + z * w.data[2][j];
			lo[j] = fminf( lo[j], p );
			hi[j] = fmaxf( hi[j], p );
		}
	}
	float at[3] = { base.data[3][0], base.data[3][1], base.data[3][2] - lo[2] + disguise.lift };
	float aside[2];
	if ( SitsAside( c, disguise.scale, w, aside ) ) {
		at[0] -= aside[0];
		at[1] -= aside[1];
	}
	for ( int j = 0; j < 3; j++ ) {
		w.data[3][j] = at[j];
		lo[j] += at[j];
		hi[j] += at[j];
	}
	Invert( w, c.model->m_inverseWorldTransform );

	// Its bounds : the corners where they are now.
	AABB& out = c.model->m_bounds;
	out.m_min.x = lo[0]; out.m_min.y = lo[1]; out.m_min.z = lo[2];
	out.m_max.x = hi[0]; out.m_max.y = hi[1]; out.m_max.z = hi[2];
}


// --------------------------------------------------------------------------------
// Following the body.
// --------------------------------------------------------------------------------

// On vines, ropes and ledges a disguise at Harry's transform didn't follow him (playtest) :
// there his animation carries his body away from the transform. So off the ground (or far
// from it) the disguise follows the body : the pelvis's offset from where it rests on the
// transform. Standing, walking or running, the pelvis's small sway is left
// out (a disguise that bobs gives itself away), and a new offset is eased into.
static const float FOLLOW_MIN_ON_GROUND = 2.0F;   // On the ground, a smaller offset is left out (a landing dips about 1.1).
static const float FOLLOW_EASE_MS = 80.0F;         // Easing into a new offset : about this long.
static const float FOLLOW_LOG_MIN = 0.5F;          // Our own following is logged from this far.

static struct { float offset[3]; uint32_t at; } g_follow[MAX_PEERS + 1];   // Each copy's, now.

// The skeleton's pelvis (its bones are named like 3ds Max's biped : "Bip01 Pelvis"), or -1.
static int PelvisBone( const ERCharacter* skeleton )
{
	static const ERCharacter* known = 0;
	static int pelvis = -1;
	if ( skeleton == known ) return pelvis;

	known = skeleton;
	pelvis = -1;
	for ( int i = 0; skeleton && i < skeleton->m_numBones && pelvis < 0; i++ ) {
		const char* name = skeleton->m_boneList[i].m_name;
		if ( name && strstr( name, "Pelvis" ) ) pelvis = i;
	}
	mp_log( "[PH] Disguises follow bone %d (%s).\n", pelvis, pelvis >= 0 ? skeleton->m_boneList[pelvis].m_name : "none" );
	return pelvis;
}

// Where the body is, from the transform (in its own axes, before it turns them) : out.
// False : no pose to tell.
static bool BodyOffset( const PlayerSnapshot& body, float out[3] )
{
	EIHarry* harry = Gizmod::getHarry();   // (Puppets have his skeleton.)
	const ERCharacter* skeleton = harry ? harry->m_animController.m_characterResource : 0;
	const int pelvis = PelvisBone( skeleton );
	if ( pelvis < 0 || pelvis >= body.bones ) return false;

	// Its joint where it rests (model space), then where the pose carries it.
	const Vector3f& r = skeleton->m_boneList[pelvis].m_translation;
	const float rest[3] = { r.x, r.y, r.z };
	const float (*m)[4] = body.pose[pelvis].data;
	for ( int j = 0; j < 3; j++ )
		out[j] = rest[0] * m[0][j] + rest[1] * m[1][j] + rest[2] * m[2][j] + m[3][j] - rest[j];
	return true;
}

// base moved by the body's offset (eased into), for the copy in slot.
static void FollowBody( int slot, const Matrix4f& base, const PlayerSnapshot* body, Matrix4f& out )
{
	float want[3] = { 0.0F, 0.0F, 0.0F };
	if ( body && BodyOffset( *body, want ) ) {
		const float away = sqrtf( want[0] * want[0] + want[1] * want[1] + want[2] * want[2] );
		if ( body->onGround && away < FOLLOW_MIN_ON_GROUND ) want[0] = want[1] = want[2] = 0.0F;
	}

	// Ours : logged as it starts or stops following (for reports from vines and ledges).
	if ( slot == MAX_PEERS ) {
		static bool following = false;
		const bool f = want[0] != 0.0F || want[1] != 0.0F || want[2] != 0.0F;
		const float d = sqrtf( want[0] * want[0] + want[1] * want[1] + want[2] * want[2] );
		if ( f != following && (!f || d > FOLLOW_LOG_MIN) ) {
			following = f;
			const EIHarry* harry = Gizmod::getHarry();
			const EState* state = harry ? harry->m_currentState : 0;
			mp_log( "[PH] Disguise %s the body (%.2f, %.2f, %.2f; state %s, %s).\n", f ? "follows" : "back on", want[0], want[1], want[2],
				state && state->m_name ? state->m_name : "?", body && body->onGround ? "ground" : "air" );
		}
	}

	float* now = g_follow[slot].offset;
	const uint32_t t = NetNowMs(), since = t - g_follow[slot].at;
	const float f = since > 1000 ? 1.0F : 1.0F - expf( -(float) since / FOLLOW_EASE_MS );   // (Not drawn for a while : at once.)
	g_follow[slot].at = t;
	for ( int j = 0; j < 3; j++ ) now[j] += (want[j] - now[j]) * f;

	out = base;
	for ( int j = 0; j < 3; j++ )
		out.data[3][j] += now[0] * base.data[0][j] + now[1] * base.data[1][j] + now[2] * base.data[2][j];
}

// --------------------------------------------------------------------------------
// Turned and moved by its player.
// --------------------------------------------------------------------------------

static const float PLACE_EASE_MS = 80.0F;   // The others hear about a turn every 100 ms : eased, it looks smooth.

// Each copy's, now. turn : from the way the player faces.
static struct { float yaw, turn, x, y, z; uint32_t at; } g_placed[MAX_PEERS + 1];

// at (the player's transform) turned and moved as placement says, for the copy in slot.
static void ApplyPlacement( int slot, const PropPlacement& placement, Matrix4f& at )
{
	auto& now = g_placed[slot];
	const uint32_t t = NetNowMs(), since = t - now.at;
	const float f = since > 1000 ? 1.0F : 1.0F - expf( -(float) since / PLACE_EASE_MS );   // (Not drawn for a while : at once.)
	now.at = t;

	// Turned, it's eased into as an angle in the level, whichever way the player faces.
	// Let go, the angle left from the player's own is eased out.
	const float facing = FacingOf( at );
	if ( placement.turned ) {
		now.yaw  = WrapAngle( now.yaw + WrapAngle( placement.yaw - now.yaw ) * f );
		now.turn = WrapAngle( now.yaw - facing );
	}
	else {
		now.turn *= 1.0F - f;
		now.yaw   = WrapAngle( facing + now.turn );
	}
	now.x += (placement.x - now.x) * f;
	now.y += (placement.y - now.y) * f;
	now.z += (placement.z - now.z) * f;

	const float c = cosf( now.turn ), s = sinf( now.turn );
	for ( int i = 0; i < 3; i++ ) {
		const float x = at.data[i][0], y = at.data[i][1];
		at.data[i][0] = x * c - y * s;
		at.data[i][1] = x * s + y * c;
	}
	at.data[3][0] += now.x;
	at.data[3][1] += now.y;
	at.data[3][2] += now.z;
}

EIStaticModel* PlacedDisguise( int slot, const Disguise& disguise, bool& passable )
{
	if ( slot < 0 || slot > MAX_PEERS ) return 0;
	const DisguiseCopy& c = g_copies[slot];
	passable = c.passable;
	return c.found && c.generation == g_generation && c.modelCRC == disguise.model ? c.model : 0;
}

EIStaticModel* PlaceDisguise( int slot, const Disguise& disguise, const Matrix4f& base, const PlayerSnapshot* body, const PropPlacement& placement )
{
	if ( slot < 0 || slot > MAX_PEERS ) return 0;

	DisguiseCopy& c = g_copies[slot];
	if ( c.modelCRC != disguise.model || c.generation != g_generation )
		MakeCopy( c, disguise.model );
	if ( !c.found ) return 0;

	Matrix4f at;
	FollowBody( slot, base, body, at );
	ApplyPlacement( slot, placement, at );
#ifdef PTLE_MP_EMBEDTESTS
	if ( g_testDisguiseScale > 0.0F && slot < MAX_PEERS ) {
		Disguise bigger = disguise;
		bigger.scale *= g_testDisguiseScale;
		PlaceCopy( c, bigger, at );
	}
	else
#endif
	PlaceCopy( c, disguise, at );
	c.passable = disguise.passable;
	return c.model;
}

bool InsideDisguise( int slot, const float camera[3] )
{
	static const float MARGIN = 1.0F;   // Units : the picture starts a little ahead of the camera.
	if ( slot < 0 || slot > MAX_PEERS ) return false;
	const DisguiseCopy& c = g_copies[slot];
	if ( !c.found || c.generation != g_generation || c.passable ) return false;   // (Plants are easy to see through.)

	// In the model's own axes, where its box fits it whichever way it's turned.
	const Matrix4f& in = c.model->m_inverseWorldTransform;
	const AABB& b = c.model->m_modelResource->m_bounds;
	for ( int j = 0; j < 3; j++ ) {
		const float at = camera[0] * in.data[0][j] + camera[1] * in.data[1][j] + camera[2] * in.data[2][j] + in.data[3][j];
		const float* row = c.model->m_worldTransform.data[j];
		const float margin = MARGIN / fmaxf( sqrtf( row[0] * row[0] + row[1] * row[1] + row[2] * row[2] ), 1e-6F );
		if ( at < b.m_min.data[j] - margin || at > b.m_max.data[j] + margin ) return false;
	}
	return true;
}

// The level object came with lighting for its old position. A copy isn't in the
// level's update list, so sample the light at its new centre before Render queues it.
static void LightDisguise( EIStaticModel* model )
{
	if ( !model->bool0 ) return;   // Render doesn't use lighting for this model.

	const AABB& bounds = model->m_bounds;
	Vector3f& point = *(Vector3f*) ((uint8_t*) model + 0x148);
	point.x = (bounds.m_min.x + bounds.m_max.x) * 0.5F;
	point.y = (bounds.m_min.y + bounds.m_max.y) * 0.5F;
	point.z = (bounds.m_min.z + bounds.m_max.z) * 0.5F;
	EIStaticModel_UpdateLighting( model );
}

bool DrawDisguise( int slot, const Disguise& disguise, const Matrix4f& base, const PlayerSnapshot* body, const PropPlacement& placement, void* context, void* arg )
{
	EIStaticModel* model = PlaceDisguise( slot, disguise, base, body, placement );
	if ( !model ) return false;
	LightDisguise( model );
	EIStaticModel_Render( model, context, arg );
	return true;
}
