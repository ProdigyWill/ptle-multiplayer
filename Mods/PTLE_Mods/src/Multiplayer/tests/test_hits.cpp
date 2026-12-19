// Prop hunt's hits, two games (PTLE_MP_HITTEST=1 : the prop, 2 : the hunter), both in
// Abandoned Cavern on the same spot. The prop disguises and locks itself in place; the
// hunter attacks it : the prop dies, comes back a hunter, and the room hears it.

#include "tests/autotest.h"

#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/Hits.h"

#ifdef PTLE_MP_EMBEDTESTS


void StepHits( EIHarry* harry, DWORD now )
{
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int failures = 0, startHealth = 0;
	static DWORD foundAt = 0, attackAt = 0;
	struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Hits : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
	// The last step : finished a little after it's reached (the other game may still be checking).
	struct Finish { static void After( DWORD now ) {
		static DWORD at = 0;
		if ( !at ) at = now;
		else if ( now - at >= 3000 ) InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
	} };
	g_puppetOffset.x = 0.0F;   // Puppets where the players are, as in play.
	g_gameMode = MODE_PROP_HUNT;
	const int me = g_transport ? g_transport->PlayerId() : -1;
	int other = -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( i != me && g_players[i].present ) other = i;

	if ( g_hitTest == 1 ) {   // The prop.
		if ( step == 0 && t >= 6000 ) {   // A few steps ahead : in front of the hunter, who starts on the same spot.
			InterlockedExchange( &g_holdMs, 350 ); InterlockedExchange( &g_holdKey, 'W' );
			step = 10; phaseStart = now;
		}
		else if ( step == 10 && t >= 2000 ) {
			startHealth = harry->m_healthValue;
			HsSetRole( ROLE_HIDER );
			PhCycleDisguise( 1, "test" );
			PhToggleLock( "test" );
			Local::Check( "a prop, disguised and locked", g_phDisguise == 0 && g_phLocked );
			step = 1; phaseStart = now;
		}
		else if ( step == 1 && g_hsMyRole == ROLE_SEEKER ) {
			foundAt = now;
			mp_log( "[AT] Hits : found %u ms after hiding.\n", t );
			Local::Check( "hit : Harry dies", harry->m_healthValue <= 0 );
			step = 2;
		}
		else if ( step == 1 && t >= 60000 ) { Local::Check( "the hunter's attack finds us", false ); step = 3; }
		else if ( step == 2 && now - foundAt >= 10000 ) {   // (Back in about 4 s.)
			Local::Check( "back as a hunter, no disguise or lock", harry->m_healthValue >= startHealth && g_hsMyRole == ROLE_SEEKER && g_phDisguise == NO_DISGUISE && !g_phLocked );
			RequestSnapshot( "hit_3_prop_back" );
			step = 3;
		}
		else if ( step == 3 ) Finish::After( now );
		return;
	}

	// The hunter.
	if ( step == 0 && t >= 8000 ) {
		Local::Check( "a hunter", g_hsMyRole == ROLE_SEEKER );
		step = 1; phaseStart = now;
	}
	else if ( step == 1 ) {   // The prop ready : disguised, its puppet solid here.
		const Peer* p = other >= 0 ? &g_peers[other] : 0;
		const bool ready = p && g_players[other].role == ROLE_HIDER && g_players[other].disguise != NO_DISGUISE && p->puppet.beast;
		if ( ready && t >= 2000 ) {
			const Vector3f& at = p->puppet.beast->EIBeast::m_position;
			const float dx = at.x - harry->m_position.x, dy = at.y - harry->m_position.y;
			mp_log( "[AT] Hits : the prop's puppet is %.2f away.\n", sqrtf( dx * dx + dy * dy ) );
			Local::Check( "the prop's puppet is solid here", p->puppet.beast->m_enableCollision && PhPuppetSolid( other ) );
			RequestSnapshot( "hit_1_hunter_view" );
			SendKey( VK_NUMPAD4, true );   // Attack (the game's default key).
			attackAt = now;
			step = 2; phaseStart = now;
		}
		else if ( t >= 45000 ) { Local::Check( "the prop got ready", false ); step = 4; }
	}
	else if ( step == 2 && t >= 300 ) {
		mp_log( "[AT] Hits : Harry's state while attacking : %d.\n", *(short*) ((uint8_t*) harry + 0x3DC) );
		SendKey( VK_NUMPAD4, false );
		step = 3; phaseStart = now;
	}
	else if ( step == 3 && (g_testCaughtBy >= 0 || t >= 15000) ) {
		mp_log( "[AT] Hits : found heard %u ms after the attack.\n", now - attackAt );
		Local::Check( "our attack hit the prop's object", other >= 0 && g_hitOut[other].number != 0 );
		Local::Check( "we hear that we found them", g_testCaughtBy == me && g_testCaughtHider == other );
		Local::Check( "the found one is a hunter now", other >= 0 && g_players[other].role == ROLE_SEEKER );
		RequestSnapshot( "hit_2_found" );
		step = 4;
	}
	else if ( step == 4 ) Finish::After( now );
}

#endif // PTLE_MP_EMBEDTESTS
