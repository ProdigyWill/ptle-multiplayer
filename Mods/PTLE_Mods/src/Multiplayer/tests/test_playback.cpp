// The Auto playback delay (PTLE_MP_DELAYTEST=1) : first made-up arrivals given to a
// RemotePlayer (no network), then the puppet over a jittery connection
// (PTLE_MP_NETSIM, set by the suite) : Auto covers it, and the puppet rarely stops.
// Before those, poses no real game sends (CheckBadPoses).

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

static int g_playbackFailures = 0;

static void CheckPlayback( const char* what, bool ok )
{
	mp_log( "[AT] Delay : %s : %s\n", what, ok ? "ok" : "WRONG" );
	if ( !ok ) g_playbackFailures++;
}

// Made-up arrivals : a snapshot every 25 ms (their clock), read as it comes (ours),
// as the game does each tick. lateMs : the first one comes that much later, and the
// ones after it too (they were behind it), each the usual 25 ms after the one before.
static RemotePlayer g_fake;
static PlayerSnapshot g_fakeSnapshot;
static uint32_t g_fakeSequence, g_fakeSent, g_fakeNow;

static void FakeArrivals( uint32_t forMs, int lateMs = 0, bool timely = true )
{
	for ( uint32_t t = 0; t < forMs; t += 25 ) {
		g_fakeSent += 25;
		g_fakeNow += 25 + lateMs;
		lateMs = 0;
		g_fakeSnapshot.time = g_fakeSent;
		g_fake.Add( g_fakeSnapshot, ++g_fakeSequence, g_fakeNow, timely );
		g_fake.AutoDelayMs( g_fakeNow );
	}
}

static void CheckAutoDelayRules()
{
	g_fake.Reset();
	ZeroMemory( &g_fakeSnapshot, sizeof(g_fakeSnapshot) );
	g_fakeSequence = 0;
	g_fakeSent = 1000;
	g_fakeNow = 50000;

	FakeArrivals( 5000 );
	CheckPlayback( "before 10 s on time, still where it started (150 ms)", g_fake.AutoDelayMs( g_fakeNow ) == 150 );
	FakeArrivals( 40000 );
	CheckPlayback( "on time for 45 s : down to the shortest (80 ms)", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MIN_MS );

	FakeArrivals( 1000, 300 );
	int d = g_fake.AutoDelayMs( g_fakeNow );
	mp_log( "[AT] Delay : after one snapshot 300 ms late : %d ms.\n", d );
	CheckPlayback( "one snapshot 300 ms late : up at once (50 + 300 + 30)", d == 380 );
	FakeArrivals( 5000 );
	CheckPlayback( "5 s later, still up (it comes down after 10 s on time)", g_fake.AutoDelayMs( g_fakeNow ) == 380 );
	FakeArrivals( 6000 );
	d = g_fake.AutoDelayMs( g_fakeNow );
	mp_log( "[AT] Delay : 12 s after : %d ms.\n", d );
	CheckPlayback( "12 s after : coming down, slowly", d < 380 && d > AUTO_DELAY_MIN_MS );
	FakeArrivals( 20000 );
	CheckPlayback( "32 s after : the shortest again", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MIN_MS );

	// Their pause : nothing sent for 2 s, so nothing came (not late).
	g_fakeSent += 2000;
	g_fakeNow += 2000;
	FakeArrivals( 1000 );
	CheckPlayback( "they paused 2 s : no change", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MIN_MS );

	// Our stall : 1.5 s without reading, then all of it at once.
	g_fakeNow += 1500;
	FakeArrivals( 25, 0, false );
	FakeArrivals( 1000 );
	CheckPlayback( "we stalled 1.5 s : no change", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MIN_MS );

	// Our own pause, with nothing arriving meanwhile : the first one after it waited on
	// our side, not on the way.
	g_fake.Stalled();
	FakeArrivals( 1000, 2000 );
	CheckPlayback( "we paused 2 s, nothing came meanwhile : no change", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MIN_MS );

	// Very late : the delay stops at its longest (the puppet stops and jumps instead).
	FakeArrivals( 1000, 2000 );
	CheckPlayback( "one snapshot 2 s late : no further than the longest (500 ms)", g_fake.AutoDelayMs( g_fakeNow ) == AUTO_DELAY_MAX_MS );
}

// Poses as a changed game could send them : what comes out can be used as it is.
static bool SendPose( const PlayerSnapshot& pose, PlayerSnapshot* out )
{
	uint8_t packet[MAX_PACKET];
	const int length = EncodeSnapshot( pose, 1, 1, packet, sizeof(packet) );
	return length > 0 && DecodeSnapshot( packet, length, out );
}

static void CheckBadPoses()
{
	static PlayerSnapshot good, bad, out;   // (Static : big, and 16-byte aligned.)
	ZeroMemory( &good, sizeof(good) );
	for ( int i = 0; i < 4; i++ ) good.transform.data[i][i] = good.itemLocal.data[i][i] = 1.0F;
	good.drawnSlot = NUM_ITEM_SLOTS - 1;
	CheckPlayback( "a good pose comes through, with its item", SendPose( good, &out ) && out.drawnSlot == NUM_ITEM_SLOTS - 1 );

	static const int SLOTS[] = { NUM_ITEM_SLOTS, 127, -2, -128 };
	for ( int slot : SLOTS ) {
		bad = good;
		bad.drawnSlot = slot;
		bad.itemBones = 1;
		CheckPlayback( "an item slot there isn't : shown without an item", SendPose( bad, &out ) && out.drawnSlot == -1 && !out.itemBones );
	}
	const float nan = sqrtf( -1.0F ), values[] = { nan, HUGE_VALF, -1.0e9F };
	for ( float value : values ) {
		bad = good; bad.itemLocal.data[3][1] = value;
		CheckPlayback( "an item nowhere : shown without it", SendPose( bad, &out ) && out.drawnSlot == -1 );
		bad = good; bad.transform.data[3][2] = value;
		CheckPlayback( "a matrix nowhere : refused", !SendPose( bad, &out ) );
		bad = good; bad.transform.data[1][1] = value;
		CheckPlayback( "a matrix that isn't one : refused", !SendPose( bad, &out ) );
		bad = good; bad.position.x = value;
		CheckPlayback( "a position nowhere : refused", !SendPose( bad, &out ) );
		bad = good; bad.rotationEuler.z = value;
		CheckPlayback( "an angle that isn't one : refused", !SendPose( bad, &out ) );
		bad = good; bad.lift = value;
		CheckPlayback( "a height that isn't one : refused", !SendPose( bad, &out ) );
	}
}

void StepPlayback( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	case 1400: {
		static uint32_t heldAt = 0, blendedAt = 0;
		DWORD t = now - phaseStart;
		Peer* p = MainPeer();
		if ( step == 0 ) {
			CheckBadPoses();
			CheckAutoDelayRules();
			step = 1;
		}
		else if ( step == 1 && t >= 5000 ) {   // Auto has seen the jitter for a while : walk.
			heldAt = p->remote.held;
			blendedAt = p->remote.blended;
			mp_log( "[AT] Delay : walking, the puppet %d ms behind.\n", p->delayMs );
			InterlockedExchange( &g_holdMs, 10000 ); InterlockedExchange( &g_holdKey, 'W' );
			step = 2; phaseStart = now;
		}
		else if ( step == 2 && t >= 10000 ) {
			uint32_t held = p->remote.held - heldAt, blended = p->remote.blended - blendedAt;
			float stopped = held + blended ? 100.0F * held / (held + blended) : 100.0F;
			mp_log( "[AT] Delay : over 10 s of walking, %u frames blended, %u held (%.1f%%); delay %d ms.\n", blended, held, stopped, p->delayMs );
			CheckPlayback( "Auto went up for the jitter (300 ms at most here), no further than the longest", p->delayMs >= 200 && p->delayMs <= AUTO_DELAY_MAX_MS );
			CheckPlayback( "the puppet rarely stops (under 3% of frames)", stopped < 3.0F );
			RequestSnapshot( "delay_walked" );
			step = 3; phaseStart = now;
		}
		else if ( step == 3 && t >= 1000 ) InterlockedExchange( &g_autotestDone, g_playbackFailures ? 2 : 1 );
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
