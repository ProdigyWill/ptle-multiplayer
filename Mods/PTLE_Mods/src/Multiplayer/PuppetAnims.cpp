#include "PuppetAnims.h"

#include "Puppets.h"
#include "Characters.h"
#include "Multiplayer.h"
#include "Network.h"
#include "AnimViewer.h"

#include "net/snapshot.h"
#include "util/MatrixUtils.h"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EBeastStateMachine.h"
#include "ptle/ERAnim.h"
#include "ptle/ERCharacter.h"
#include "utils/func.h"

#include <string.h>
#include <math.h>


// --------------------------------------------------------------------------------
// Animation clips. EAnimController (+0xB4 in every character) keeps its layers in a
// map at +0x2C keyed by layer index (lookup 0x6F3A50). A layer (0xA0 bytes) holds
// its clip instance at +0x78 (clip CRC at +0x0C) and its weight at +0x4C.
// 0x61CAD0( layer, clipCRC ) loads a clip into a layer (creating the layer).
// --------------------------------------------------------------------------------
GET_METHOD( 0x6F3A50, int,  AnimMap_Find,     void*, int, AnimLayer** );
GET_METHOD( 0x61CAD0, void, EAnimController_SetClip, EAnimController*, int, uint32_t );


Matrix4f* GetPose( EAnimController* animCtrl, int* bones )
{
	ERCharacter* skeleton = animCtrl->m_characterResource;
	*bones = skeleton ? skeleton->m_numBones : 0;
	return animCtrl->m_pose;
}

AnimLayer* GetAnimLayer( EICharacter* c, int key )
{
	AnimLayer* layer = 0;
	TreeMap* map = &c->m_animController.m_animMap;
	if ( !AnimMap_Find(map, key, &layer) ) return 0;
	return layer;
}

// Layer 217 holds a frozen pose (its clock never moves) that Harry blends from
// when he switches item animations; mirroring it froze the puppet mid pull-out.
static const int HOLD_POSE_LAYER = 217;

// The clip a character is mostly showing : its highest-weight layer.
uint32_t GetPlayingClip( EICharacter* c, int* outLayer, float* outWeight )
{
	uint32_t best = 0;
	float bestWeight = 0.01F;
	int bestLayer = -1;
	for ( int i = 0; i < MAX_LAYER_SCAN; i++ ) {
		if ( i == HOLD_POSE_LAYER ) continue;
		AnimLayer* layer = GetAnimLayer( c, i );
		if ( !layer ) continue;
		float w = layer->m_weight;
		uint32_t crc = GetLayerClipCRC( layer );
		if ( crc && w > bestWeight ) { best = crc; bestWeight = w; bestLayer = i; }
	}
	if ( outLayer ) *outLayer = bestLayer;
	if ( outWeight ) *outWeight = bestWeight;
	return best;
}


// Index of a state by its short name ("idle left" matches "evil harry.idle left").
int FindStateIndex( EIBeast* beast, const char* shortName )
{
	EBeastStateMachine* sm = beast->GetStateMachine();
	if ( !sm || !sm->m_states ) return -1;

	for ( int i = 0; i < (int) sm->m_numStates; i++ ) {
		const char* name = sm->m_states[i].m_name;
		const char* dot = name ? strchr(name, '.') : 0;

		if ( dot && strcmp(dot + 1, shortName) == 0 ) return i;
	}
	return -1;
}


// --------------------------------------------------------------------------------
// Locomotion : the puppet's animation and facing come from how its target moves
// (later : how the remote player moves). x/y is the ground plane, z is up.
// --------------------------------------------------------------------------------

bool  g_autoLocomotion = true;          // F6 switches to hand-forced states.
// The rest of the locomotion state is per puppet (Peer).
static const int AIRBORNE_MIN_TICKS = 6;   // Slopes and bumps blip for up to ~5 ticks.
static const float JUMP_RISE_SPEED  = 0.10F;   // Units per tick upward while off the ground.

static const float RUN_START_SPEED = 0.05F;  // Units per tick (hysteresis).
static const float RUN_STOP_SPEED  = 0.02F;
static const float SPRINT_STOP_SPEED  = 0.45F;
static const float TELEPORT_DIST   = 5.0F;   // Bigger jumps aren't movement.

// Angle of the model's forward axis in its own frame (0 = +X, pi/2 = +Y).
// +Y made it run backwards, so the model faces local -Y.
float g_forwardLocalAngle = -MP_PI / 2.0F;

static void ResetLocomotion( Peer* peer )
{
	Puppet& puppet = peer->puppet;
	puppet.velX = puppet.velY = puppet.moveSpeed = 0.0F;
	puppet.moving = false;
	puppet.sprinting = false;
	puppet.peakSpeed = 0.0F;
	puppet.airborne = false;
	puppet.airTicks = 0;
	puppet.haveLastTarget = false;
}

void UpdateLocomotion( EIEvilHarryP* p, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	Vector3f pos;
	if ( !GetPuppetTargetPosition(&pos, peer) ) return;

	if ( puppet.haveLastTarget ) {
		float dx = pos.x - puppet.lastTarget.x;
		float dy = pos.y - puppet.lastTarget.y;
		if ( dx * dx + dy * dy > TELEPORT_DIST * TELEPORT_DIST ) dx = dy = 0.0F;

		puppet.velX = puppet.velX * 0.75F + dx * 0.25F;
		puppet.velY = puppet.velY * 0.75F + dy * 0.25F;
		puppet.moveSpeed = sqrtf( puppet.velX * puppet.velX + puppet.velY * puppet.velY );
		if ( puppet.moveSpeed > 0.01F ) puppet.heading = atan2f( puppet.velY, puppet.velX );
	}
	// Face where Harry faces, not where he travels : he turns on the spot, walks
	// backwards a step, and in a raft paddles one side and turns freely. His
	// transform's row 1 points opposite to where he faces (see InitLocomotion).
	if ( const PlayerSnapshot* f = GetPuppetTarget(peer) ) {
		float fx = -f->transform.data[1][0], fy = -f->transform.data[1][1];
		if ( fx * fx + fy * fy > 0.01F ) puppet.heading = atan2f( fy, fx );
	}
	puppet.lastTarget = pos;
	puppet.haveLastTarget = true;

	bool wasMoving = puppet.moving;
	if ( puppet.moving && puppet.moveSpeed < RUN_STOP_SPEED ) puppet.moving = false;
	else if ( !puppet.moving && puppet.moveSpeed > RUN_START_SPEED ) puppet.moving = true;
	if ( puppet.moving != wasMoving ) {
		if ( puppet.moving ) {
			mp_log( "[MP] Puppet %d starts moving (speed %.3f/tick, heading %.0f deg).\n", peer->id, puppet.moveSpeed,puppet.heading * 180.0F / MP_PI );
			puppet.peakSpeed = 0.0F;
		}
		else {
			mp_log( "[MP] Puppet %d stops (top speed %.3f/tick).\n", peer->id, puppet.peakSpeed );
		}
	}
	if ( puppet.moving && puppet.moveSpeed > puppet.peakSpeed ) puppet.peakSpeed = puppet.moveSpeed;

	// Airborne : the replayed player has been off the ground for a few ticks
	// (ignores one-tick blips on bumps and slopes). Landing is immediate.
	const PlayerSnapshot* t = GetPuppetTarget( peer );
	bool wasAirborne = puppet.airborne;
	puppet.airTicks = (t && !t->onGround) ? puppet.airTicks + 1 : 0;
	// A real jump rises fast from its first tick (~0.25/tick) : switch at once then,
	// instead of waiting AIRBORNE_MIN_TICKS (which lands near the top of the jump).
	float dz = pos.z - puppet.prevZ;
	puppet.prevZ = pos.z;
	if ( puppet.airTicks == 0 ) puppet.airborne = false;
	else if ( puppet.airTicks >= AIRBORNE_MIN_TICKS || dz > JUMP_RISE_SPEED ) puppet.airborne = true;
	if ( puppet.airborne != wasAirborne ) {
		if ( puppet.airborne ) {
			puppet.airStartZ = pos.z;
			mp_log( "[MP] Puppet leaves the ground (z %.2f).\n", pos.z );
		}
		else {
			mp_log( "[MP] Puppet lands (z %.2f, %.2f from take-off).\n", pos.z, pos.z - puppet.airStartZ );
		}
	}

	bool wasSprinting = puppet.sprinting;
	if ( !puppet.moving || (puppet.sprinting && puppet.moveSpeed < SPRINT_STOP_SPEED) ) puppet.sprinting = false;
	else if ( !puppet.sprinting && puppet.moveSpeed > SPRINT_START_SPEED ) puppet.sprinting = true;
	if ( puppet.sprinting != wasSprinting && puppet.moving ) {
		mp_log( "[MP] Puppet %s (speed %.3f/tick).\n", puppet.sprinting ? "sprints" : "back to running", puppet.moveSpeed );
	}

	// The state machine always stays in a calm idle state : forcing boss-fight
	// states like "runner" crashes (they expect setup we don't do). Running is
	// done by switching animation layers instead (ApplyLocomotionAnim).
	if ( g_autoLocomotion ) {
		puppet.forcedState = puppet.idleState;
	}
}

// Beast animation layers (from the beast's own PlayAnim, 0x41A820). The animation
// controller holds one layer per state-machine state (layer = EBeastState +0x38,
// set to the state's index), then the "locomotion" layers from the beast's
// quickdata at [+0x52C] : +0 move (CRC at +0x494), +1 idle (CRC at +0x498),
// +2 turn left, +3 turn right. [+0x530] is the layer currently playing.
GET_METHOD( 0x61D0D0, void, EAnimController_FadeTo,  EAnimController*, int, float );
GET_METHOD( 0x61D8A0, void, EAnimController_Restart, EAnimController*, int );

static int GetStateAnimLayer( EIBeast* p, int state )
{
	EBeastStateMachine* sm = p->GetStateMachine();
	if ( !sm || !sm->m_states || state < 0 || state >= (int) sm->m_numStates ) return -1;
	return sm->m_states[state].m_animID;
}

// Crossfades to an animation layer, like the beast's PlayAnim does.
static void PlayAnimLayer( EIEvilHarryP* p, int layer )
{
	EAnimController* ctrl = &p->m_animController;
	int current = p->m_animIndex;
	if ( layer < 0 || layer == current ) return;

	if ( current >= 0 ) EAnimController_FadeTo( ctrl, current, 0.0F );
	EAnimController_Restart( ctrl, layer );
	EAnimController_FadeTo( ctrl, layer, 1.0F );
	p->m_animIndex = layer;
}

// Mirroring : the puppet plays the replayed player's own clip (Harry's jump, climb,
// etc. : Evil Harry's state clips have no ordinary jump). Two spare layers take
// turns so the old clip can fade out while the new one fades in.
static bool g_mirrorClips = true;

static bool ApplyMirroredClip( EIEvilHarryP* p, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	const PlayerSnapshot* t = GetPuppetTarget( peer );
	uint32_t forced = ForcedClip( peer );
	uint32_t clip = forced ? forced : (t ? t->clipCRC : 0);
	if ( !g_mirrorClips || !clip ) return false;

	int current = p->m_animIndex;
	if ( clip == puppet.mirrorClip && current == MIRROR_LAYERS[puppet.mirrorSlot] ) return true;

	EAnimController* ctrl = &p->m_animController;
	int next = (current == MIRROR_LAYERS[puppet.mirrorSlot]) ? 1 - puppet.mirrorSlot : puppet.mirrorSlot;
	EAnimController_SetClip( ctrl, MIRROR_LAYERS[next], clip );
	PlayAnimLayer( p, MIRROR_LAYERS[next] );
	puppet.mirrorSlot = next;
	puppet.mirrorClip = clip;
	return true;
}

void ApplyLocomotionAnim( EIEvilHarryP* p, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	static int overridden = 0;
	if ( ApplyMirroredClip(p, peer) ) return;

	int wanted = puppet.idleLayer;
	if ( puppet.airborne && puppet.airLayer >= 0 ) wanted = puppet.airLayer;
	else if ( puppet.moving ) wanted = (puppet.sprinting && puppet.sprintLayer >= 0) ? puppet.sprintLayer : puppet.runLayer;
	int current = p->m_animIndex;
	if ( wanted < 0 || wanted == current ) return;

	// The idle state may re-play its own animation; count it to spot fights.
	if ( (current == puppet.idleLayer || current == puppet.runLayer || current == puppet.sprintLayer || current == puppet.airLayer) == false ) {
		if ( ++overridden <= 5 ) mp_log( "[MP] Puppet anim layer was %d, playing %d.\n", current, wanted );
	}
	PlayAnimLayer( p, wanted );
}

static void SetRunAnimation( EIEvilHarryP* p, const char* stateName, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	if ( !stateName ) {
		int base = p->m_locoBase;
		puppet.runLayer = p->m_animMoveCRC ? base : -1;
		mp_log( "[MP] Run animation : quickdata move anim, layer %d.\n", puppet.runLayer );
	}
	else {
		puppet.runLayer = GetStateAnimLayer( p, FindStateIndex(p, stateName) );
		mp_log( "[MP] Run animation : \"%s\" state's anim, layer %d.\n", stateName, puppet.runLayer );
	}
}

// Standing animation. 0 = the beast's quickdata idle (locomotion layer +1); the
// "idle left/right" states' animation is the wall-climbing idle (pickaxes out).
void SetIdleAnimation( EIEvilHarryP* p, const char* stateName, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	if ( !stateName ) {
		int base = p->m_locoBase;
		puppet.idleLayer = p->m_animIdleCRC ? base + 1 : -1;
		mp_log( "[MP] Idle animation : quickdata idle anim, layer %d.\n", puppet.idleLayer );
	}
	else {
		puppet.idleLayer = GetStateAnimLayer( p, FindStateIndex(p, stateName) );
		mp_log( "[MP] Idle animation : \"%s\" state's anim, layer %d.\n", stateName, puppet.idleLayer );
	}
}

void SetAirAnimation( EIEvilHarryP* p, const char* stateName, Peer* peer )
{
	peer->puppet.airLayer = GetStateAnimLayer( p, FindStateIndex(p, stateName) );
	mp_log( "[MP] Air animation : \"%s\" state's anim, layer %d.\n", stateName, peer->puppet.airLayer );
}

void InitLocomotion( EIEvilHarryP* p, EIHarry* harry, Peer* peer )
{
	Puppet& puppet = peer->puppet;
	ResetLocomotion( peer );
	g_autoLocomotion = true;
	puppet.mirrorClip = 0;
	puppet.mirrorSlot = 0;
	puppet.idleState = FindStateIndex( p, "idle left" );
	puppet.idleLayer = GetStateAnimLayer( p, puppet.idleState );

	mp_log( "[MP] Beast anims : move CRC 0x%.8X, idle CRC 0x%.8X, locomotion base layer %d, current layer %d, idle layer %d, runner layer %d.\n",
		p->m_animMoveCRC, p->m_animIdleCRC, p->m_locoBase, p->m_animIndex,
		puppet.idleLayer, GetStateAnimLayer(p, FindStateIndex(p, "runner")) );

	SetIdleAnimation( p, 0, peer );
	if ( puppet.idleLayer < 0 ) puppet.idleLayer = GetStateAnimLayer( p, puppet.idleState );

	// The quickdata move animation if the beast has one (Evil Harry doesn't), else
	// the "chase player" state's : the most natural upright run of the candidates
	// ("runner" is hunched, "superrun" is a dive).
	SetRunAnimation( p, 0, peer );
	if ( puppet.runLayer < 0 ) SetRunAnimation( p, "chase player", peer );

	// Above sprint speed : the "superrun to spot to ice pick" state's clip.
	puppet.sprintLayer = GetStateAnimLayer( p, FindStateIndex( p, "superrun to spot to ice pick" ) );
	mp_log( "[MP] Sprint animation : layer %d (above %.2f/tick).\n", puppet.sprintLayer, SPRINT_START_SPEED );

	// In the air (jumping, falling) : the "falling" state's clip.
	SetAirAnimation( p, "falling", peer );

	// Face where Harry faces. Walking showed his rigid body's row 1 (local +Y)
	// points where he moves; m_transformMatrix is turned 180 degrees from that.
	const Matrix4f& m = harry->m_rigidBodyMatrix;
	puppet.heading = atan2f( m.data[1][1], m.data[1][0] );
	mp_log( "[MP] Locomotion : idle state %d, heading %.0f deg.\n", puppet.idleState, puppet.heading * 180.0F / MP_PI );
}


// --------------------------------------------------------------------------------
// The pose copy.
// --------------------------------------------------------------------------------

// The puppet shows Harry's pose from the snapshot : his bones relative to his
// transform, placed on the puppet's. Both share one skeleton (76 bones), so this
// copies everything his clips blend together (taking items out, moving them with
// the item keys, etc.), which mirroring his main clip alone can't. Done right
// before the puppet renders, and marked posed for this frame so the game doesn't
// pose it over them. (The mirrored clip still runs underneath.)
// Dressed as a character, the pose is that character's (see Characters.h) : copied only
// if it has its bones, so no puppet shows Harry's pose on Leech's skeleton or the other
// way round while the news of a change comes.
int g_puppetPoseCopies = 0;          // For the autotest.

void ApplyPuppetPose( EIEvilHarryP* p, const PlayerSnapshot* t, uint32_t character )
{
	EAnimController* animCtrl = &p->m_animController;
	int bones = 0;
	Matrix4f* pose = GetPose( animCtrl, &bones );
	if ( character ) bones = CharacterBones( character );
	if ( !pose || !t->bones || bones != t->bones ) return;
	MatsMul( t->pose, bones, p->m_transformMatrix, pose );
	animCtrl->m_frameStamp = *RENDER_FRAME;
	g_puppetPoseCopies++;
}

