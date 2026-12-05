#include "net/remote.h"
#include "net/affine.h"
#include "net/protocol.h"

#include <math.h>


static const double SNAP_DRIFT_MS = 250.0;   // Further off than this : jump to the right time.
static const double DRIFT_PULL = 1.0 / 32.0; // Else : close this part of the gap each update.
static const uint32_t MAX_BLEND_GAP_MS = 250; // Snapshots further apart (lost packets) : no blend.
static const float TELEPORT_DISTANCE = 20.0F; // Moved further between two snapshots : no blend.

// The "Auto" playback delay (AutoDelayMs). A snapshot is late when it comes later after
// the one before than it was sent after it (a pause or a level load on their side
// delays both : not late). The delay is the latest any came in the last few seconds,
// plus AUTO_BASE_MS (a snapshot's interval and a lost one) and a margin. Kept short :
// every ms of it is a ms the puppet is shown behind (hide and seek's chases).
static const int AUTO_BASE_MS = 50;
static const int AUTO_MARGIN_MS = 30;
static const int AUTO_START_MS = 150;           // Before any is measured.
static const uint32_t AUTO_CALM_MS = 10000;     // On time this long : it may come down...
static const int AUTO_DOWN_PER_S = 50;          // ...this many ms a second.

static void BlendMatrix( const Matrix4f& a, const Matrix4f& b, float f, Matrix4f* out )
{
	if ( IsSaneMatrix( a ) && IsSaneMatrix( b ) ) BlendAffine( a, b, f, out );
	else *out = f < 0.5F ? a : b;
}

// A bone's matrix is a skinning matrix : it takes a vertex from where the model was
// built to where the bone carries it, so its translation depends on its rotation
// (the bone turns about its joint, not about the origin). Blending the two
// separately (BlendAffine) moved bones off their joints whenever a limb turned
// fast between two snapshots, the more so the further the bone is from the model's
// origin : hands, feet and the backpack stretched away and snapped back, worst when
// a snapshot was lost. Blending the matrix as a whole keeps every joint in one
// piece : a point shared by two bones lands at the same place through either.
static void BlendBone( const Matrix4f& a, const Matrix4f& b, float f, Matrix4f* out )
{
	if ( !IsSaneMatrix( a ) || !IsSaneMatrix( b ) ) { *out = f < 0.5F ? a : b; return; }
	for ( int i = 0; i < 4; i++ )
		for ( int j = 0; j < 4; j++ ) out->data[i][j] = a.data[i][j] + (b.data[i][j] - a.data[i][j]) * f;
}

static float BlendAngle( float a, float b, float f )   // Radians, the shorter way round.
{
	const float PI = 3.14159265F;
	float d = fmodf( b - a, 2.0F * PI );
	if ( d > PI ) d -= 2.0F * PI;
	if ( d < -PI ) d += 2.0F * PI;
	return a + d * f;
}

// a, with its continuous values moved fraction f of the way to b. What can't be
// blended (the animation clip, the item in hand) is a's.
static void BlendSnapshots( const PlayerSnapshot& a, const PlayerSnapshot& b, float f, PlayerSnapshot* out )
{
	*out = a;
	out->time = a.time + (uint32_t) ((float) (b.time - a.time) * f + 0.5F);
	BlendMatrix( a.transform, b.transform, f, &out->transform );
	for ( int j = 0; j < 3; j++ ) {
		out->position.data[j] = a.position.data[j] + (b.position.data[j] - a.position.data[j]) * f;
		out->rotationEuler.data[j] = BlendAngle( a.rotationEuler.data[j], b.rotationEuler.data[j], f );
	}
	out->lift = a.lift + (b.lift - a.lift) * f;
	if ( a.clipCRC == b.clipCRC ) out->clipWeight = a.clipWeight + (b.clipWeight - a.clipWeight) * f;
	if ( a.bones == b.bones ) {
		for ( int i = 0; i < a.bones; i++ ) BlendBone( a.pose[i], b.pose[i], f, &out->pose[i] );
	}
	BlendMatrix( a.handR, b.handR, f, &out->handR );
	BlendMatrix( a.handL, b.handL, f, &out->handL );
	bool sameItem = a.drawnSlot == b.drawnSlot && a.itemState == b.itemState && a.heldItem == b.heldItem;
	if ( sameItem && a.drawnSlot >= 0 ) BlendMatrix( a.itemLocal, b.itemLocal, f, &out->itemLocal );
	if ( sameItem && a.itemBones == b.itemBones ) {
		for ( int i = 0; i < a.itemBones; i++ ) BlendBone( a.itemPose[i], b.itemPose[i], f, &out->itemPose[i] );
	}
}

void RemotePlayer::Reset()
{
	for ( int i = 0; i < SIZE; i++ ) m_slots[i].valid = false;
	m_any = false;
	m_firstSequence = m_newestSequence = m_newestTime = m_shownSequence = 0;
	m_clockStarted = false;
	m_playTime = 0.0;
	m_lastNow = 0;
	received = late = reordered = blended = held = 0;
	m_lateFrom = false;
	m_lateFromTime = m_lateFromArrival = 0;
	for ( int i = 0; i < LATE_SECONDS; i++ ) {
		m_worstLate[i] = 0;
		m_lateSecond[i] = 0;
	}
	m_autoDelay = AUTO_START_MS;
	m_autoCalmSince = 0;
	m_autoLastNow = 0;
}

void RemotePlayer::Stalled()
{
	m_lateFrom = false;
}

void RemotePlayer::Add( const PlayerSnapshot& s, uint32_t sequence, uint32_t nowMs, bool timely )
{
	// How late it came (only the newest : an older one coming late changes nothing shown).
	if ( !m_any || (int32_t) (sequence - m_newestSequence) > 0 ) {
		if ( !timely ) m_lateFrom = false;   // Read late by us : measure from the next one.
		else {
			if ( m_lateFrom ) {
				int lateMs = (int) (int32_t) ((nowMs - m_lateFromArrival) - (s.time - m_lateFromTime));
				if ( lateMs > AUTO_DELAY_MAX_MS ) lateMs = AUTO_DELAY_MAX_MS;
				int k = (int) ((nowMs / 1000) % LATE_SECONDS);
				if ( m_lateSecond[k] != nowMs / 1000 ) {   // A new second in this slot.
					m_lateSecond[k] = nowMs / 1000;
					m_worstLate[k] = 0;
				}
				if ( lateMs > m_worstLate[k] ) m_worstLate[k] = lateMs;
			}
			m_lateFrom = true;
			m_lateFromTime = s.time;
			m_lateFromArrival = nowMs;
		}
	}

	if ( m_any ) {
		if ( m_clockStarted && (int32_t) (sequence - m_shownSequence) <= 0 ) { late++; return; }
		if ( (int32_t) (sequence - m_newestSequence) < 0 ) reordered++;
	}
	Slot& slot = m_slots[sequence % SIZE];
	if ( slot.valid && slot.sequence == sequence ) return;   // Duplicate.
	slot.valid = true;
	slot.sequence = sequence;
	slot.snapshot = s;
	received++;

	if ( !m_any ) {
		m_any = true;
		m_firstSequence = m_newestSequence = sequence;
		m_newestTime = s.time;
	}
	else if ( (int32_t) (sequence - m_newestSequence) > 0 ) {
		m_newestSequence = sequence;
		m_newestTime = s.time;
	}
}

const PlayerSnapshot* RemotePlayer::Update( uint32_t nowMs, int delayMs )
{
	if ( !m_any ) return 0;

	double target = (double) (uint32_t) (m_newestTime - (uint32_t) delayMs);
	if ( !m_clockStarted ) {
		m_clockStarted = true;
		m_playTime = target;
	}
	else {
		double was = m_playTime;
		m_playTime += (double) (int32_t) (nowMs - m_lastNow);
		double drift = target - m_playTime;
		// Behind : jump ahead. Ahead (by up to the delay) only means nothing newer came :
		// see below; only further than that (their clock went back) jumps back.
		if ( drift > SNAP_DRIFT_MS || drift < -(SNAP_DRIFT_MS + delayMs) ) m_playTime = target;
		else {
			// Pulled towards the target, but never back : held on the newest snapshot,
			// two updates close together let the pull win, and they twitched back a few ms.
			m_playTime += drift * DRIFT_PULL;
			if ( m_playTime < was ) m_playTime = was;
		}
	}
	// Nothing newer (their game is paused, or packets are late) : stay on the newest
	// one. Running on past it, the clock fell more than SNAP_DRIFT_MS ahead of the
	// target and jumped back by the delay : their last quarter second, again and again.
	if ( (int32_t) ((uint32_t) (int64_t) m_playTime - m_newestTime) > 0 ) m_playTime = (double) m_newestTime;
	m_lastNow = nowMs;

	// The newest snapshot recorded at or before the playback time, and the first
	// one after it.
	uint32_t play = (uint32_t) (int64_t) m_playTime;
	const Slot* best = 0;
	const Slot* next = 0;
	for ( int i = 0; i < SIZE; i++ ) {
		const Slot& s = m_slots[i];
		if ( !s.valid || (int32_t) (m_newestSequence - s.sequence) >= SIZE ) continue;
		if ( (int32_t) (s.snapshot.time - play) > 0 ) {
			if ( !next || (int32_t) (s.snapshot.time - next->snapshot.time) < 0 ) next = &s;
			continue;
		}
		if ( !best || (int32_t) (s.sequence - best->sequence) > 0 ) best = &s;
	}
	if ( !best ) return 0;
	m_shownSequence = best->sequence;

	const PlayerSnapshot& a = best->snapshot;
	if ( !next ) { held++; return &a; }
	const PlayerSnapshot& b = next->snapshot;
	uint32_t gap = b.time - a.time;
	float dx = b.position.x - a.position.x, dy = b.position.y - a.position.y, dz = b.position.z - a.position.z;
	if ( gap == 0 || gap > MAX_BLEND_GAP_MS || a.level != b.level
		|| dx * dx + dy * dy + dz * dz > TELEPORT_DISTANCE * TELEPORT_DISTANCE ) {
		return &a;
	}
	float f = (float) ((m_playTime - (double) a.time) / (double) gap);
	if ( f < 0.0F ) f = 0.0F;
	if ( f > 1.0F ) f = 1.0F;
	BlendSnapshots( a, b, f, &m_blend );
	blended++;
	return &m_blend;
}

int RemotePlayer::AutoDelayMs( uint32_t nowMs )
{
	// The latest a snapshot came in the last LATE_SECONDS seconds.
	int worst = 0;
	for ( int i = 0; i < LATE_SECONDS; i++ ) {
		if ( nowMs / 1000 - m_lateSecond[i] < (uint32_t) LATE_SECONDS && m_worstLate[i] > worst ) worst = m_worstLate[i];
	}
	int need = AUTO_BASE_MS + worst + AUTO_MARGIN_MS;
	if ( need < AUTO_DELAY_MIN_MS ) need = AUTO_DELAY_MIN_MS;
	if ( need > AUTO_DELAY_MAX_MS ) need = AUTO_DELAY_MAX_MS;

	// (Signed : our clock wraps, and a step back mustn't look like a long wait.)
	const int32_t elapsed = m_autoLastNow ? (int32_t) (nowMs - m_autoLastNow) : 0;
	m_autoLastNow = nowMs;
	if ( !m_autoCalmSince ) m_autoCalmSince = nowMs;

	if ( need > m_autoDelay ) {   // Up at once (the puppet pauses a moment, rather than stop and start again).
		m_autoDelay = need;
		m_autoCalmSince = nowMs;
	}
	else if ( (int32_t) (nowMs - m_autoCalmSince) >= (int32_t) AUTO_CALM_MS && elapsed > 0 ) {   // Down slowly : the puppet catches up smoothly.
		m_autoDelay -= elapsed * AUTO_DOWN_PER_S / 1000.0;
		if ( m_autoDelay < need ) m_autoDelay = need;
	}
	return (int) (m_autoDelay + 0.5);
}

uint32_t RemotePlayer::Lost() const
{
	if ( !m_any ) return 0;
	uint32_t expected = m_newestSequence - m_firstSequence + 1;
	return expected > received ? expected - received : 0;
}
