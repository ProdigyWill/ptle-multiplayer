// PTLE_MP_CHARACTERTEST=1 / 2 : both games see the other player's character.
#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

#include "Characters.h"


void StepCharacters( int side, DWORD now )
{
	struct Stage
	{
		const char* shot;
		const char* choice[2];
		int local[2];
		int remote[2];
	};
	// Different names for the same models. The two Extra files differ by one pixel.
	static const Stage stages[] = {
		{ "different", { "Orbit", "Scout" }, { 6640, 3880 }, { 3880, 6640 } },
		{ "same", { "Orbit", "Robot" }, { 6640, 6640 }, { 6640, 6640 } },
		{ "off", { "Off", "Scout" }, { 0, 3880 }, { 3880, 0 } },
		{ "mismatch", { "Extra", "Extra" }, { 3880, 3880 }, { 0, 0 } },
		{ "missing", { "OnlyHere", "Robot" }, { 6640, 6640 }, { 6640, 0 } },
		{ "back", { "Explorer", "Robot" }, { 3880, 6640 }, { 6640, 3880 } },
	};
	static bool failed = false;
	DWORD elapsed = now - g_phaseStart;
	if ( g_step > _countof(stages) ) {
		if ( elapsed > 5000 ) InterlockedExchange( &g_autotestDone, failed ? 2 : 1 );
		return;
	}

	int me = g_transport ? g_transport->PlayerId() : -1;
	int other = -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		if ( i != me && g_players[i].present && g_peers[i].target && g_peers[i].puppet.beast ) other = i;
	}
	if ( elapsed > 45000 ) {
		mp_log( "[AT] Characters : timed out at step %d.\n", g_step );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}
	if ( other < 0 ) return;

	// The two games finish loading at different times. Use a colour byte in the
	// same info packet to acknowledge each stage before either game moves on.
	int index = side - 1;
	static int checked = 0;
	if ( g_step ) {
		int marker = 100 + 2 * g_step;
		int received = g_players[other].colors[0][0];
		if ( received < marker || received > marker + 2 ) return;
		if ( checked != g_step ) {
			const Stage& stage = stages[g_step - 1];
			int local = TestCharacterTriangles();
			int remote = TestRemoteTriangles( other );
			bool match = g_players[other].characterPath != 0;
			bool ok = local == stage.local[index] && remote == stage.remote[index] && match == (remote > 0);
			if ( elapsed < 3000 || (!ok && elapsed < 10000) ) return;
			mp_log( "[AT] Characters : %s local %d remote %d : %s\n", stage.shot, local, remote, ok ? "ok" : "WRONG" );
			if ( !ok ) failed = true;
			RequestSnapshot( stage.shot );
			checked = g_step;
			g_myColors[0][0] = (uint8_t) (marker + 1);
			g_phaseStart = now;
			return;
		}
		if ( received == marker || elapsed < 500 ) return;
	}
	if ( g_step < _countof(stages) ) {
		ChooseCharacter( stages[g_step].choice[index] );
		g_myColors[0][0] = (uint8_t) (102 + 2 * g_step);
	}
	g_phaseStart = now;
	g_step++;
}

#endif
