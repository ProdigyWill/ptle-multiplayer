// What Harry can do (PTLE_MP_LEVELTEST=15, PTLE_MP_MOVESFILE) : a text file of moves, one a
// line, so new ones can be tried without building again. Its numbers are what
// scripts/levels/check.py goes by.
//
//	name  x y z turn  length  key@at+for key@at+for ...
//
// Times in ms from when he's put there. Keys : F forward, B back, L left, R right, J jump,
// D dash, A attack, C crouch. PTLE_MP_LEVELPART=n/count : only every count-th line.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"

#include "ptle/ERLevel.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <vector>

#ifdef PTLE_MP_EMBEDTESTS

struct MoveKey { WORD key; int from, to; };

struct Move
{
	char  name[32];
	LevelFlag at;
	int   length;
	std::vector<MoveKey> keys;
};

static WORD KeyFor( char letter )
{
	switch ( letter )
	{
	case 'F': return 'W';
	case 'B': return 'S';
	case 'L': return 'A';
	case 'R': return 'D';
	case 'J': return VK_NUMPAD2;
	case 'D': return VK_NUMPAD3;
	case 'A': return VK_NUMPAD4;
	case 'C': return VK_NUMPAD8;
	}
	return 0;
}

static void ReadMoves( std::vector<Move>& moves )
{
	char path[MAX_PATH] = { 0, }, part[16] = { 0, };
	GetEnvironmentVariableA( "PTLE_MP_MOVESFILE", path, sizeof(path) );
	int mine = 1, of = 1;
	if ( GetEnvironmentVariableA( "PTLE_MP_LEVELPART", part, sizeof(part) ) ) sscanf_s( part, "%d/%d", &mine, &of );
	FILE* f = 0;
	if ( fopen_s( &f, path, "r" ) != 0 || !f ) return;

	char line[512];
	for ( int number = 0; fgets( line, sizeof(line), f ); ) {
		Move m;
		int used = 0;
		if ( line[0] == '#' ) continue;
		if ( sscanf_s( line, "%31s %f %f %f %f %d%n", m.name, (unsigned) sizeof(m.name), &m.at.position[0], &m.at.position[1], &m.at.position[2], &m.at.turn, &m.length, &used ) < 6 ) continue;
		char* context = 0;
		for ( char* word = strtok_s( line + used, " \t\r\n", &context ); word; word = strtok_s( 0, " \t\r\n", &context ) ) {
			int from = 0, length = 0;
			if ( word[1] == '@' && sscanf_s( word + 2, "%d+%d", &from, &length ) == 2 ) {
				const MoveKey key = { KeyFor( word[0] ), from, from + length };
				m.keys.push_back( key );
			}
		}
		if ( number++ % of == mine - 1 ) moves.push_back( m );
	}
	fclose( f );
}

static bool Holds( const Move& m, WORD key, int elapsed )
{
	for ( const MoveKey& k : m.keys )
		if ( k.key == key && elapsed >= k.from && elapsed < k.to ) return true;
	return false;
}

void StepLevelMoves( EIHarry* harry, DWORD now )
{
	static const char LETTERS[] = "FBLRJDAC";
	static std::vector<Move> moves;
	static bool started = false;
	static float peak;
	static short lastState;
	static Vector3f leftAt;      // Where he left the ground first...
	static int leftMs, landMs;   // ...when, and when he was back on it.
	static Vector3f landAt;

	if ( moves.empty() ) ReadMoves( moves );
	const int elapsed = (int) (now - g_phaseStart);
	if ( g_step >= (int) moves.size() ) {
		if ( elapsed > 300 ) InterlockedExchange( &g_autotestDone, moves.empty() ? 2 : 1 );
		return;
	}
	const Move& m = moves[g_step];
	if ( !started ) {
		PutHarry( harry, m.at );
		g_phaseStart = now;
		started   = true;
		peak      = -1000.0F;
		lastState = -1;
		leftMs    = landMs = 0;
		return;
	}
	for ( const char* letter = LETTERS; *letter; letter++ ) SendKey( KeyFor( *letter ), Holds( m, KeyFor( *letter ), elapsed ) );

	const Vector3f at = harry->m_position;
	const short state = *(short*) ((uint8_t*) harry + HARRY_STATE);
	if ( elapsed > 550 ) {
		if ( at.z > peak ) peak = at.z;
		if ( !leftMs && !harry->m_onGround ) { leftMs = elapsed; leftAt = at; }
		if ( leftMs && !landMs && harry->m_onGround && elapsed > leftMs + 60 ) { landMs = elapsed; landAt = at; }
	}
	if ( state != lastState ) mp_log( "[AT] MOVE %s %d : (%.2f, %.2f, %.2f) state %d %s\n", m.name, elapsed, at.x, at.y, at.z, state, *(const char**) (0x8EAB38 + state * 0x30 + 4) );
	else mp_log( "[AT] MOVEAT %s %d %.2f %.2f %.2f %d\n", m.name, elapsed, at.x, at.y, at.z, harry->m_onGround );
	lastState = state;
	if ( elapsed < m.length ) return;

	const float dx = landAt.x - leftAt.x, dy = landAt.y - leftAt.y;
	mp_log( "[AT] MOVED %s : peak %.2f, off at (%.1f, %.1f, %.1f) %d ms, down at (%.1f, %.1f, %.1f) %d ms : %.2f far in %d ms; ended (%.1f, %.1f, %.1f), health %d\n", m.name, peak,
		leftAt.x, leftAt.y, leftAt.z, leftMs, landAt.x, landAt.y, landAt.z, landMs, sqrtf( dx * dx + dy * dy ), landMs - leftMs, at.x, at.y, at.z, (int) harry->m_healthValue );
	RequestSnapshot( m.name );
	for ( const char* letter = LETTERS; *letter; letter++ ) SendKey( KeyFor( *letter ), false );
	started = false;
	g_step++;
	g_phaseStart = now;
}

#endif // PTLE_MP_EMBEDTESTS
