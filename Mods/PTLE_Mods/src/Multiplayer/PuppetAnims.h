#pragma once

#include "Multiplayer.h"

#include "net/snapshot.h"

#include "ptle/ERAnim.h"
#include "ptle/EAnimController.h"


// Animation : reading a character's clips and pose, and the puppets' locomotion
// (which animation they play and which way they face) and pose copy.

static const int MAX_LAYER_SCAN = 256;

static const uint32_t* const RENDER_FRAME = (const uint32_t*) 0x91779C;   // Global frame counter.

static inline uint32_t GetLayerClipCRC( AnimLayer* layer ) { return layer->m_anim ? layer->m_anim->m_crc : 0; }

Matrix4f* GetPose( EAnimController* animCtrl, int* bones );
AnimLayer* GetAnimLayer( EICharacter* c, int key );
uint32_t GetPlayingClip( EICharacter* c, int* outLayer, float* outWeight );

	/// Index of a state by its short name ("idle left" matches "evil harry.idle left").
int FindStateIndex( EIBeast* beast, const char* shortName );

static const float MP_PI = 3.14159265F;
extern bool  g_autoLocomotion;   // F6 switches to hand-forced states.

// Harry's normal run measured about 0.36/tick (peaks near 0.44 on slopes).
static const float SPRINT_START_SPEED = 0.50F;

static const int MIRROR_LAYERS[2] = { 200, 201 };

// Angle of the model's forward axis in its own frame (0 = +X, pi/2 = +Y).
extern float g_forwardLocalAngle;

void InitLocomotion( EIEvilHarryP* p, EIHarry* harry, Peer* peer );
void UpdateLocomotion( EIEvilHarryP* p, Peer* peer );
void ApplyLocomotionAnim( EIEvilHarryP* p, Peer* peer );

	/// Puts Harry's pose from the snapshot on the puppet, right before it renders. "character" :
	/// the one it's dressed as (0 : none), whose bones the pose must have.
void ApplyPuppetPose( EIEvilHarryP* p, const PlayerSnapshot* t, uint32_t character );


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

void SetIdleAnimation( EIEvilHarryP* p, const char* stateName, Peer* peer );
void SetAirAnimation( EIEvilHarryP* p, const char* stateName, Peer* peer );

extern int g_puppetPoseCopies;   // For the autotest.

#endif
