// The full test (no PTLE_MP_*TEST) : Harry walks, rolls, bumps into the puppet, jumps, takes out items; the puppet replays it.
// PTLE_MP_FULLPART=1 : only the moves; 2 : only the items (the suite runs the two parts at once).

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

// Runs every Harry tick on the game thread while in autotest mode.
// Gives Harry the raft, pickaxes, torch and TNT (like CheatLab's "give stuff").
static void GiveTestItems( EIHarry* harry )
{
	EInventory* inv = harry->m_inventory;
	if ( !inv ) return;
	inv->m_hotbar[0] = GetItemObject( InventoryItem::RAFT );       // Up.
	inv->m_hotbar[1] = GetItemObject( InventoryItem::PICKAXES );   // Right.
	inv->m_hotbar[2] = GetItemObject( InventoryItem::TORCH );      // Down.
	inv->m_hotbar[3] = GetItemObject( InventoryItem::TNT );        // Left.
	for ( int i = 0; i < 8; i++ ) ITEM_TABLE[i].m_unlocked = 1;
	mp_log( "[AT] Gave raft, pickaxes, torch, TNT.\n" );
}

static int g_itemFailures = 0;
static const LONG WALK_KEYS[] = { 'W', 'A', 'S', 'D' };   // Arrow keys don't move Harry.
static const char* const WALK_KEY_NAMES[] = { "w", "a", "s", "d" };
static const int NUM_WALK_KEYS = 4;
static const LONG WALK_HOLD_MS = 1500;
static const char* const AIR_CANDIDATES[] = { "falling", "off screen drop", "knocked back" };
static const int  JUMP_CLIP[]    = { 0, 1, 2, 0 };
static const bool JUMP_RUNNING[] = { false, false, false, true };
static const int  NUM_JUMPS = 4;
static bool jumped = false;
static const float CIRCLE_SPEEDS[] = { 0.30F, 0.65F };   // Run, then sprint (units per tick).
static const int NUM_CIRCLE_SPEEDS = 2;
static const char* const IDLE_CANDIDATES[] = { 0, "rest left", "rest right", "i win", "gloat hit", "admire hit" };
static const int NUM_IDLE_CANDIDATES = 6;   // Phase 4 (idle tour) is no longer scheduled.
static const float CIRCLE_RADIUS = 8.0F;
static float circleAngle = 0.0F;
static DWORD lastWalkLog = 0;
static Vector3f lastHarryPos;
static LONG lastHarryTicks = 0;


void StepFull( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	int&   phase      = g_phase;
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	bool&  snapped    = g_snapped;

	switch ( phase )
	{
	case 1:   // Walk Harry with the keyboard; the puppet replays it ~1s later.
		if ( now - phaseStart >= 500 && !snapped && step == 0 ) {
			RequestSnapshot( "02_after_spawn" );
			snapped = true;
		}
		if ( now - phaseStart >= 1000 && step == 0 ) {
			step = 1; phaseStart = now; snapped = false;
			InterlockedExchange( &g_holdMs, WALK_HOLD_MS );
			InterlockedExchange( &g_holdKey, WALK_KEYS[0] );
			mp_log( "[AT] Walk 0 : holding %s.\n", WALK_KEY_NAMES[0] );
		}
		else if ( step > 0 ) {
			int k = step - 1;
			if ( now - lastWalkLog >= 100 ) {
				// Harry's speed and direction vs his matrices : calibrates the forward axis.
				float dx = harry->m_position.x - lastHarryPos.x, dy = harry->m_position.y - lastHarryPos.y;
				float ticks = (float) (g_harryTicks - lastHarryTicks);
				if ( ticks > 0 && dx * dx + dy * dy > 0.0001F ) {
					const Matrix4f& m = harry->m_transformMatrix;
					const Matrix4f& rb = harry->m_rigidBodyMatrix;
					mp_log( "[AT] walk %s : speed %.3f/tick, move %.0f deg, transform row0 %.0f row1 %.0f, rigidbody row0 %.0f row1 %.0f, euler (%.2f, %.2f, %.2f)\n",
						WALK_KEY_NAMES[k], sqrtf( dx * dx + dy * dy ) / ticks, atan2f( dy, dx ) * 180.0F / MP_PI,
						atan2f( m.data[0][1], m.data[0][0] ) * 180.0F / MP_PI, atan2f( m.data[1][1], m.data[1][0] ) * 180.0F / MP_PI,
						atan2f( rb.data[0][1], rb.data[0][0] ) * 180.0F / MP_PI, atan2f( rb.data[1][1], rb.data[1][0] ) * 180.0F / MP_PI,
						harry->m_rotationEuler.x, harry->m_rotationEuler.y, harry->m_rotationEuler.z );
				}
				lastHarryPos = harry->m_position; lastHarryTicks = g_harryTicks; lastWalkLog = now;
			}
			if ( !snapped && now - phaseStart >= 1300 ) {
				char name[32];
				sprintf_s( name, "03_walk_%d_%s", k, WALK_KEY_NAMES[k] );
				RequestSnapshot( name );   // Harry stopping, puppet still running behind.
				snapped = true;
			}
			if ( now - phaseStart >= 3500 ) {
				if ( step < NUM_WALK_KEYS ) {
					InterlockedExchange( &g_holdMs, WALK_HOLD_MS );
					InterlockedExchange( &g_holdKey, WALK_KEYS[step] );
					mp_log( "[AT] Walk %d : holding %s.\n", step, WALK_KEY_NAMES[step] );
					step++; phaseStart = now; snapped = false;
				}
				else {
					phase = 5; phaseStart = now; step = 0; snapped = false;
				}
			}
		}
		break;

	case 5:   // Jumps : standing jumps with each air-clip candidate, then a running jump.
	{
		// Harry's own ground flag, to check m_onGround is real.
		static bool harryWasOnGround = true;
		if ( harry->m_onGround != harryWasOnGround ) {
			mp_log( "[AT] Harry %s (z %.2f).\n", harry->m_onGround ? "is on the ground" : "is in the air", harry->m_position.z );
			harryWasOnGround = harry->m_onGround;
		}

		if ( step == 0 || now - phaseStart >= 4000 ) {
			if ( step >= NUM_JUMPS ) {
				SetAirAnimation( MainPeer()->puppet.beast, AIR_CANDIDATES[0], MainPeer() );
				phase = g_fullPart == 1 ? 3 : 8; phaseStart = now; step = 0; snapped = false;   // The items next, unless they're another game's part.
				break;
			}
			SetAirAnimation( MainPeer()->puppet.beast, AIR_CANDIDATES[JUMP_CLIP[step]], MainPeer() );
			if ( JUMP_RUNNING[step] ) {
				InterlockedExchange( &g_holdMs, 2000 );
				InterlockedExchange( &g_holdKey, 'W' );
			}
			mp_log( "[AT] Jump %d : %s jump, air clip \"%s\".\n", step, JUMP_RUNNING[step] ? "running" : "standing", AIR_CANDIDATES[JUMP_CLIP[step]] );
			step++; phaseStart = now; snapped = false; jumped = false;
		}
		if ( !jumped && now - phaseStart >= (DWORD) (JUMP_RUNNING[step - 1] ? 500 : 0) ) {
			InterlockedExchange( &g_tapKey, VK_NUMPAD2 );   // Jump (registry binding k0_8 = scan code 80, numpad 2).
			jumped = true;
		}
		// The puppet replays ~1s behind : catch it mid-air.
		int ms = (int) (now - phaseStart) - (JUMP_RUNNING[step - 1] ? 500 : 0);
		if ( (!snapped && ms >= 1300) || (snapped && ms >= 1600 && ms < 1660) ) {
			char name[40];
			sprintf_s( name, "06_jump_%d_%c", step - 1, snapped ? 'b' : 'a' );
			RequestSnapshot( name );
			snapped = true;
		}
		break;
	}

	case 2:   // Circle the puppet around Harry : one lap at run speed, one at sprint speed.
		if ( step == 0 || now - phaseStart >= 4500 ) {
			if ( step >= NUM_CIRCLE_SPEEDS ) {
				g_puppetOffset.x = 6.0F; g_puppetOffset.y = 0.0F;
				mp_log( "[AT] Circle done, puppet stands still again.\n" );
				phase = 1; phaseStart = now; step = 0; snapped = false;
				break;
			}
			mp_log( "[AT] Circle %d at %.2f/tick (%s expected).\n", step, CIRCLE_SPEEDS[step],
				CIRCLE_SPEEDS[step] > SPRINT_START_SPEED ? "sprint" : "run" );
			step++; phaseStart = now; snapped = false;
		}
		circleAngle += CIRCLE_SPEEDS[step - 1] / CIRCLE_RADIUS;
		g_puppetOffset.x = CIRCLE_RADIUS * cosf( circleAngle );
		g_puppetOffset.y = CIRCLE_RADIUS * sinf( circleAngle );
		if ( (!snapped && now - phaseStart >= 2000) || (snapped && now - phaseStart >= 4000 && now - phaseStart < 4000 + 60) ) {
			char name[40];
			sprintf_s( name, "04_circle_%d_%c", step - 1, snapped ? 'b' : 'a' );
			RequestSnapshot( name );
			snapped = true;
		}
		break;

	case 4:   // Standing still beside Harry : show each idle candidate.
		if ( step == 0 || now - phaseStart >= 3000 ) {
			if ( step >= NUM_IDLE_CANDIDATES ) {
				SetIdleAnimation( MainPeer()->puppet.beast, 0, MainPeer() );
				phase = 1; phaseStart = now; step = 0; snapped = false;
				break;
			}
			mp_log( "[AT] Idle %d : %s.\n", step, IDLE_CANDIDATES[step] ? IDLE_CANDIDATES[step] : "quickdata idle anim" );
			SetIdleAnimation( MainPeer()->puppet.beast, IDLE_CANDIDATES[step], MainPeer() );
			step++; phaseStart = now; snapped = false;
		}
		else if ( !snapped && now - phaseStart >= 2500 ) {
			char name[40];
			sprintf_s( name, "05_idle_%d", step - 1 );
			RequestSnapshot( name );
			snapped = true;
		}
		break;

	case 8:   // Items : hold numpad 5 and tap an arrow to take an item out or put it away.
	{
		// Evil Harry should hold, and move, what Harry did a second earlier. The wheel
		// starts as raft (up), pickaxes (right), torch (down), TNT (left); the other
		// items go on the up slot (like picking them in the wheel menu), then an empty
		// slot (the menu's hand). "move" steps hold an arrow alone : it moves the item
		// in hand (torch aside, shield over the head, mask on, drink).
		static const int KEEP = -2, EMPTY = -1;
		static const DWORD STEP_MS = 3000, SLOW_STEP_MS = 4500;   // Putting an item away : its animation comes late (the raft's and the sling's most).
		static const struct { LONG key; bool move; int upItem; int expect; const char* name; DWORD ms; } STEPS[] = {
			{ 0,        false, KEEP,                    -1,                      "empty handed",  STEP_MS },
			{ VK_RIGHT, false, KEEP,                    InventoryItem::PICKAXES, "pickaxes out",  STEP_MS },
			{ VK_RIGHT, false, KEEP,                    -1,                      "pickaxes away", SLOW_STEP_MS },
			{ VK_DOWN,  false, KEEP,                    InventoryItem::TORCH,    "torch out",     STEP_MS },
			{ VK_LEFT,  true,  KEEP,                    InventoryItem::TORCH,    "torch moved",   STEP_MS },
			{ VK_DOWN,  false, KEEP,                    -1,                      "torch away",    SLOW_STEP_MS },
			{ VK_UP,    false, KEEP,                    InventoryItem::RAFT,     "raft out",      STEP_MS },
			{ VK_UP,    false, KEEP,                    -1,                      "raft away",     SLOW_STEP_MS },
			{ VK_LEFT,  false, KEEP,                    InventoryItem::TNT,      "TNT out",       STEP_MS },
			{ VK_LEFT,  false, KEEP,                    -1,                      "TNT away",      SLOW_STEP_MS },
			{ VK_UP,    false, InventoryItem::SLING,    InventoryItem::SLING,    "sling out",     STEP_MS },
			{ VK_UP,    false, KEEP,                    -1,                      "sling away",    SLOW_STEP_MS },
			{ VK_UP,    false, InventoryItem::SHIELD,   InventoryItem::SHIELD,   "shield out",    STEP_MS },
			{ VK_UP,    true,  KEEP,                    InventoryItem::SHIELD,   "shield raised", STEP_MS },
			{ VK_UP,    false, KEEP,                    -1,                      "shield away",   SLOW_STEP_MS },
			{ VK_UP,    false, InventoryItem::GAS_MASK, InventoryItem::GAS_MASK, "gas mask out",  STEP_MS },
			{ VK_UP,    true,  KEEP,                    InventoryItem::GAS_MASK, "gas mask on",   STEP_MS },
			{ VK_UP,    false, KEEP,                    -1,                      "gas mask away", SLOW_STEP_MS },
			{ VK_UP,    false, InventoryItem::CANTEEN,  InventoryItem::CANTEEN,  "canteen out",   STEP_MS },
			{ VK_UP,    true,  KEEP,                    InventoryItem::CANTEEN,  "canteen drink", STEP_MS },
			{ VK_UP,    false, KEEP,                    -1,                      "canteen away",  SLOW_STEP_MS },
			{ VK_UP,    false, EMPTY,                   -1,                      "empty slot",    STEP_MS },
		};
		static const int NUM = sizeof(STEPS) / sizeof(STEPS[0]);
		static int drawsAtStart = 0, posesAtStart = 0, aloneAtStart = 0;
		DWORD t = now - phaseStart;
		const DWORD len = step > 0 ? STEPS[step - 1].ms : 0;   // This step's length : the checks are timed from its end.
		if ( step == 0 || t >= len ) {
			if ( step >= NUM ) { g_puppetOffset.x = 6.0F; phase = 3; phaseStart = now; step = 0; break; }
			if ( step == 0 ) {
				GiveTestItems( harry );
				g_puppetOffset.x = -6.0F;   // On Harry's right-hand side, which holds the items.
			}
			if ( STEPS[step].upItem != KEEP ) harry->m_inventory->m_hotbar[0] = STEPS[step].upItem == EMPTY ? 0 : GetItemObject( STEPS[step].upItem );
			if ( STEPS[step].key && STEPS[step].move ) {
				InterlockedExchange( &g_holdMs, STEPS[step].ms - 1000 );   // Held past the check, so the puppet still shows it.
				InterlockedExchange( &g_holdKey, STEPS[step].key );
			}
			else if ( STEPS[step].key ) {
				InterlockedExchange( &g_holdMs2, 700 );
				InterlockedExchange( &g_holdKey2, VK_NUMPAD5 );   // Toggle item, held...
			}
			step++; phaseStart = now; snapped = false;
			aloneAtStart = g_copyDrawsAlone;
		}
		else if ( t >= 250 && t < 300 && STEPS[step - 1].key && !STEPS[step - 1].move ) {
			InterlockedExchange( &g_tapKey, STEPS[step - 1].key );   // ...while the arrow is tapped.
		}
		else if ( t >= 1300 && t < 1400 && !snapped && step >= 2 && STEPS[step - 1].expect < 0 && STEPS[step - 2].expect >= 0
			&& STEPS[step - 1].upItem == KEEP ) {
			// Harry has put it away; Evil Harry, a second behind, still holds it.
			char name[48];
			sprintf_s( name, "09_item_%02d_%s_lag", step - 1, STEPS[step - 1].name );
			for ( char* c = name; *c; c++ ) if ( *c == ' ' ) *c = '_';
			RequestSnapshot( name );
			snapped = true;
		}
		else if ( t >= len - 1500 && t < len - 1400 ) {   // After the delayed put-away animation (the raft takes longest).
			snapped = false;
			drawsAtStart = g_puppetItemDraws;
			posesAtStart = g_puppetPoseCopies;
		}
		else if ( !snapped && t >= len - 500 ) {   // Past the replay delay.
			int i = step - 1;
			int held = GetHeldItem( harry );
			EInstance* m0 = MainPeer()->puppet.beast ? MainPeer()->puppet.beast->m_pickaxeModel0 : 0;
			EInstance* m1 = MainPeer()->puppet.beast ? MainPeer()->puppet.beast->m_pickaxeModel1 : 0;
			const bool shown = (m0 && (m0->m_flags & INSTANCE_VISIBLE)) || (m1 && (m1->m_flags & INSTANCE_VISIBLE));
			int draws = g_puppetItemDraws - drawsAtStart;   // Puppet copies drawn over the last 0.9 s.
			int poses = g_puppetPoseCopies - posesAtStart;
			int want = STEPS[i].expect;
			// Put away : the copy outlives Harry's item.
			int prev = i > 0 ? STEPS[i - 1].expect : -1;
			bool putAway = want < 0 && prev >= 0 && STEPS[i].upItem == KEEP;
			int alone = g_copyDrawsAlone - aloneAtStart;
			bool ok = held == want && !shown && (want >= 0 ? draws > 30 : draws == 0) && poses > 30 && (!putAway || alone > 5);
			if ( !ok ) g_itemFailures++;
			mp_log( "[AT] Item step %d (%s) : Harry holds item %d (expected %d), Evil Harry's own pickaxes %s, copy drawn %d times (%d after Harry's was away), pose copied %d times : %s\n",
				i, STEPS[i].name, held, want, shown ? "shown" : "hidden", draws, alone, poses, ok ? "ok" : "WRONG" );
			char name[40];
			sprintf_s( name, "09_item_%02d_%s", i, STEPS[i].name );
			for ( char* c = name; *c; c++ ) if ( *c == ' ' ) *c = '_';
			RequestSnapshot( name );
			snapped = true;
		}
		break;
	}

	case 7:   // Roll : hold crouch (numpad 8), then walk forward; log Harry's matrices.
	{
		static DWORD lastLog = 0;
		DWORD t = now - phaseStart;
		if ( step == 0 ) {
			InterlockedExchange( &g_holdMs2, 3500 );
			InterlockedExchange( &g_holdKey2, VK_NUMPAD8 );   // Crouch.
			mp_log( "[AT] Roll : holding crouch, then W.\n" );
			step = 1; snapped = false;
		}
		else if ( step == 1 && t >= 400 ) {
			InterlockedExchange( &g_holdMs, 2500 );
			InterlockedExchange( &g_holdKey, 'W' );
			step = 2;
		}
		if ( now - lastLog >= 100 && t < 4500 ) {
			const Matrix4f& m = harry->m_transformMatrix;
			const Matrix4f& rb = harry->m_rigidBodyMatrix;
			const PlayerSnapshot* tg = GetPuppetTarget( MainPeer() );
			mp_log( "[AT] roll t=%4u clip 0x%.8X ground %d pos (%.2f %.2f %.2f) | xf r0 (%.2f %.2f %.2f) r1 (%.2f %.2f %.2f) r2 (%.2f %.2f %.2f) t (%.2f %.2f %.2f) | rb r0 (%.2f %.2f %.2f) r2 (%.2f %.2f %.2f) t (%.2f %.2f %.2f) | puppet z %.2f\n",
				t, tg ? tg->clipCRC : 0, harry->m_onGround, harry->m_position.x, harry->m_position.y, harry->m_position.z,
				m.data[0][0], m.data[0][1], m.data[0][2], m.data[1][0], m.data[1][1], m.data[1][2], m.data[2][0], m.data[2][1], m.data[2][2],
				m.data[3][0], m.data[3][1], m.data[3][2],
				rb.data[0][0], rb.data[0][1], rb.data[0][2], rb.data[2][0], rb.data[2][1], rb.data[2][2], rb.data[3][0], rb.data[3][1], rb.data[3][2],
				MainPeer()->puppet.beast ? MainPeer()->puppet.beast->m_worldMatrix.data[3][2] : 0.0F );
			lastLog = now;
		}
		if ( (!snapped && t >= 1500) || (snapped && t >= 2300 && t < 2360) ) {
			RequestSnapshot( snapped ? "08_roll_b" : "08_roll_a" );
			snapped = true;
		}
		if ( t >= 6000 ) { phase = 6; phaseStart = now; step = -1; snapped = false; }
		break;
	}

	case 6:   // Collision : walk Harry into the puppet held just ahead of him, solid vs not.
	{
		static int trial = 0;
		static Vector3f start, s_collideDir;
		static bool s_collideFar = false;
		DWORD t = now - phaseStart;
		if ( step == -1 ) {   // Back away from the gate into the open space behind Harry.
			if ( t == 0 || !snapped ) {
				InterlockedExchange( &g_holdMs, 600 );
				InterlockedExchange( &g_holdKey, 'S' );
				snapped = true;
			}
			if ( t >= 2500 ) { step = 0; phaseStart = now; }
			break;
		}
		if ( step == 0 ) {
			// TRIAL_FAR = control run with the puppet out of the way.
			static const uint32_t TRIAL_FAR = 0xFFFFFFFF;
			static const uint32_t TRIALS[] = { TRIAL_FAR, 1, 0, 1, 0 };   // 1 = solid (the game's default), 0 = our puppet.
			static const int NUM_TRIALS = sizeof(TRIALS) / sizeof(TRIALS[0]);
			if ( trial >= NUM_TRIALS ) {
				g_puppetPinned = false; g_puppetSolid = false;
				phase = 2; phaseStart = now; step = 0; snapped = false;   // Circle next : the walk moves the camera.
				break;
			}
			s_collideFar = (TRIALS[trial] == TRIAL_FAR);
			g_puppetSolid = !s_collideFar && TRIALS[trial] == 1;
			start = harry->m_position;
			InterlockedExchange( &g_holdMs, 250 );   // Short step to get the walking direction.
			InterlockedExchange( &g_holdKey, (trial % 2) ? 'S' : 'W' );   // Out into the field, then back.
			step = 1; phaseStart = now; snapped = false;
		}
		else if ( step == 1 && t >= 1200 ) {
			static Vector3f dir;
			float dx = harry->m_position.x - start.x, dy = harry->m_position.y - start.y;
			float len = sqrtf( dx * dx + dy * dy );
			if ( len < 0.1F ) { mp_log( "[AT] Harry didn't move, skipping trial %d.\n", trial ); trial++; step = 0; break; }
			dir.x = dx / len; dir.y = dy / len; dir.z = 0.0F;
			start = harry->m_position;
			g_puppetPin.x = start.x + dir.x * 2.0F; g_puppetPin.y = start.y + dir.y * 2.0F; g_puppetPin.z = start.z;
			g_puppetPinned = true;
			mp_log( "[AT] Collision trial %d : puppet %s, walking into it.\n", trial,
				s_collideFar ? "out of the way" : g_puppetSolid ? "solid" : "not solid" );
			s_collideDir = dir;
			step = 2; phaseStart = now;
		}
		else if ( step == 2 && t >= 500 ) {
			InterlockedExchange( &g_holdMs, 500 );
			InterlockedExchange( &g_holdKey, (trial % 2) ? 'S' : 'W' );
			step = 3; phaseStart = now; snapped = false;
		}
		else if ( step == 3 ) {
			// Keep the puppet 1 unit in front of Harry, along his movement.
			static Vector3f lastPos;
			if ( t > 0 ) {
				float vx = harry->m_position.x - lastPos.x, vy = harry->m_position.y - lastPos.y;
				float vl = sqrtf( vx * vx + vy * vy );
				if ( vl > 0.01F ) { s_collideDir.x = vx / vl; s_collideDir.y = vy / vl; }
			}
			lastPos = harry->m_position;
			float ahead = s_collideFar ? -15.0F : 1.0F;   // Control : far behind him.
			g_puppetPin.x = harry->m_position.x + s_collideDir.x * ahead;
			g_puppetPin.y = harry->m_position.y + s_collideDir.y * ahead;
			g_puppetPin.z = harry->m_position.z;
			if ( !snapped && t >= 250 ) {
				char name[40];
				sprintf_s( name, "07_collide_%d_%s", trial, s_collideFar ? "none" : g_puppetSolid ? "solid" : "ghost" );
				RequestSnapshot( name );
				snapped = true;
			}
			if ( t >= 1500 ) {
				float dx = harry->m_position.x - start.x, dy = harry->m_position.y - start.y;
				mp_log( "[AT] Collision trial %d (%s) : Harry moved %.2f (about 8.7 with no puppet, about 3.9 when blocked).\n",
					trial, s_collideFar ? "NO PUPPET" : g_puppetSolid ? "puppet ahead, solid" : "puppet ahead, NOT solid", sqrtf( dx * dx + dy * dy ) );
				g_puppetPinned = false;
				trial++; step = 0; phaseStart = now;
			}
		}
		break;
	}

	case 3:   // Back to idle once it stops.
		if ( now - phaseStart < 3000 ) break;
		LogTelemetry( harry, "final" );
		RequestSnapshot( "05_stopped" );
		if ( g_itemFailures ) mp_log( "[AT] FAIL : %d item steps wrong.\n", g_itemFailures );
		if ( g_windowFailures ) mp_log( "[AT] FAIL : the game window stays on top of others.\n" );
		InterlockedExchange( &g_autotestDone, (g_itemFailures || g_windowFailures) ? 2 : 1 );
		break;
	}
}

#endif // PTLE_MP_EMBEDTESTS
