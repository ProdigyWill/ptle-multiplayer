// What Harry can do (PTLE_MP_LEVELTEST=15, PTLE_MP_MOVESFILE) : a text file of moves, one a
// line, so new ones can be tried without building again. Its numbers are what
// scripts/levels/check.py goes by.
//
//	name  x y z turn  length  key@at+for key@at+for ...
//
// Times in ms from when he's put there. Keys : F forward, B back, L left, R right, J jump,
// D run (Heroic Dash when it's mashed), A attack, C crouch, I the item key, 0 1 6 7 9 those of the number pad,
// u d l r his arm (the right stick) or the item in his hand.
// item@at+n : he has item n in his hand from then on (sling, torch, pickaxes, TNT, shield, raft :
// 0 to 5; none : 9), shot@at+0 : a picture then, put@at+0 : he's put back as at a flag, again@at+0 : the
// menu's "Start again" (he's put back where the move began, not at the level's start).
// hearts:n : how many he has as it begins (all of them, without it).
// want:<what> : what must have come of it, or the test fails. A signal of the level's; back (he was
// put back at a flag), hit (thrown back, a heart gone), unhurt, treasure, state<n>, up<z> (that
// high), past<y>, music<CRC> (it plays) or home (what's taken by hand is there, in its own place), each with ! before
// it for the opposite. hearts<n> : he has that many as it ends.
// PTLE_MP_LEVELPART=n/count : only every count-th line.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"
#include "levels/LevelShots.h"
#include "levels/LevelSignals.h"

#include "ptle/ERLevel.h"

#include "gizmod/item/InventoryItem.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#ifdef PTLE_MP_EMBEDTESTS

struct MoveKey { WORD key; int from, to; };
enum { TAKE_PICTURE = -1, PUT_BACK = -2, START_AGAIN = -3 };
struct MoveItem { int at, item; };   // An item, or one of those.

struct Move
{
	char  name[32];
	LevelFlag at;
	int   length;
	int   hearts;     // 0 : all.
	std::vector<MoveKey> keys;
	std::vector<MoveItem> items;
	std::vector<std::string> wants;
};

static WORD KeyFor( char letter )
{
	if ( letter >= '0' && letter <= '9' ) return (WORD) (VK_NUMPAD0 + letter - '0');
	switch ( letter )
	{
	case 'F': return 'W';
	case 'B': return 'S';
	case 'L': return 'A';
	case 'R': return 'D';
	case 'J': return VK_NUMPAD2;
	case 'D': return VK_NUMPAD6;
	case 'A': return VK_NUMPAD4;
	case 'C': return VK_NUMPAD8;
	case 'I': return VK_NUMPAD5;
	case 'u': return VK_UP;
	case 'd': return VK_DOWN;
	case 'l': return VK_LEFT;
	case 'r': return VK_RIGHT;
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
		m.hearts = 0;
		if ( line[0] == '#' ) continue;
		if ( sscanf_s( line, "%31s %f %f %f %f %d%n", m.name, (unsigned) sizeof(m.name), &m.at.position[0], &m.at.position[1], &m.at.position[2], &m.at.turn, &m.length, &used ) < 6 ) continue;
		char* context = 0;
		for ( char* word = strtok_s( line + used, " \t\r\n", &context ); word; word = strtok_s( 0, " \t\r\n", &context ) ) {
			int from = 0, length = 0;
			if ( strncmp( word, "want:", 5 ) == 0 ) {
				m.wants.push_back( word + 5 );
				continue;
			}
			if ( sscanf_s( word, "hearts:%d", &m.hearts ) == 1 ) continue;
			static const struct { const char* word; int item; } DOES[] = { { "item@", 0 }, { "shot@", TAKE_PICTURE }, { "put@", PUT_BACK }, { "again@", START_AGAIN } };
			bool isItem = false;
			for ( const auto& d : DOES ) {
				const size_t size = strlen( d.word );
				if ( strncmp( word, d.word, size ) != 0 ) continue;
				isItem = true;
				if ( sscanf_s( word + size, "%d+%d", &from, &length ) < 1 ) continue;
				const MoveItem item = { from, d.item ? d.item : length };
				m.items.push_back( item );
			}
			if ( isItem ) continue;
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

// What has come of a move.
struct Outcome
{
	bool  states[256];
	float peak, farthest;   // Z, y.
	bool  back, hit;
	int   hearts;           // As it ends.
	int   treasures;        // Before it.
	bool  followed;
	int   putAt;            // When he was last put somewhere by the move itself.
	DWORD shotAt;           // When a shot began, and how long it was shown (0 : none has ended).
	int   shotMs;
	Vector3f lastAt;        // Where he was a tick ago.
};

// What he takes by hand is all there, in its place.
static bool IsAllHome( const CustomLevel& level )
{
	static const float NEAR_IT = 0.5F;

	for ( size_t i = 0; i < level.pieces.size(); i++ ) {
		const LevelPiece& p = level.pieces[i];
		if ( !p.grabbed ) continue;
		const EInstance* piece = FindObject( Gizmod::getLevel(), PieceID( (int) i ) );
		if ( !piece || !PieceIsThere( (int) i ) ) return false;
		const AABB& b = piece->m_bounds;
		const float off[3] = { (b.m_min.x + b.m_max.x) / 2.0F - p.position[0], (b.m_min.y + b.m_max.y) / 2.0F - p.position[1], (b.m_min.z + b.m_max.z) / 2.0F - p.position[2] };
		mp_log( "[AT] HOME : piece %d is (%.2f, %.2f, %.2f) from its place.\n", (int) i + 1, off[0], off[1], off[2] );
		for ( float o : off )
			if ( fabsf( o ) > NEAR_IT ) return false;
	}
	return true;
}

static bool Came( const Outcome& o, const char* what )
{
	const CustomLevel* level = PlayingLevel();
	if ( what[0] == '!' ) return !Came( o, what + 1 );
	if ( strcmp( what, "back" ) == 0 ) return o.back;
	if ( strcmp( what, "hit" ) == 0 ) return o.hit;
	if ( strcmp( what, "home" ) == 0 ) return level && IsAllHome( *level );
	if ( strncmp( what, "hearts", 6 ) == 0 ) return o.hearts == atoi( what + 6 );
	if ( strcmp( what, "unhurt" ) == 0 ) return !o.hit && !o.back;
	if ( strcmp( what, "skipped" ) == 0 ) return o.shotMs > 0 && o.shotMs < 1000;      // (Each is longer.)
	if ( strcmp( what, "treasure" ) == 0 ) return TreasuresFound() > o.treasures;
	if ( strncmp( what, "state", 5 ) == 0 ) return o.states[atoi( what + 5 ) & 255];
	if ( strncmp( what, "up", 2 ) == 0 ) return o.peak >= atof( what + 2 );
	if ( strncmp( what, "music", 5 ) == 0 ) return *(const uint32_t*) 0x910850 == strtoul( what + 5, 0, 16 );
	if ( strncmp( what, "past", 4 ) == 0 ) return o.farthest >= atof( what + 4 );
	for ( size_t i = 0; level && i < level->signals.size(); i++ )
		if ( strcmp( level->signals[i].name.c_str(), what ) == 0 ) return SignalIsOn( (int) i );
	return false;
}

void StepLevelMoves( EIHarry* harry, DWORD now )
{
	static const char LETTERS[] = "FBLRJDACIudlr01679";
	static size_t itemsDone;
	static std::vector<Move> moves;
	static bool started = false;
	static float peak;
	static short lastState;
	static Vector3f leftAt;      // Where he left the ground first...
	static int leftMs, landMs;   // ...when, and when he was back on it.
	static Vector3f landAt;
	static Outcome outcome;
	static int wrong = 0;

	if ( moves.empty() ) ReadMoves( moves );
	const int elapsed = (int) (now - g_phaseStart);
	if ( g_step >= (int) moves.size() ) {
		if ( elapsed > 300 ) InterlockedExchange( &g_autotestDone, moves.empty() || wrong ? 2 : 1 );
		return;
	}
	const Move& m = moves[g_step];
	if ( !started ) {
		PutHarry( harry, m.at );
		harry->m_inventory->m_itemInHandNext = 0;
		g_phaseStart = now;
		started   = true;
		peak      = -1000.0F;
		lastState = -1;
		leftMs    = landMs = 0;
		itemsDone = 0;
		harry->m_healthValue = m.hearts ? m.hearts : harry->m_healthMax;
		outcome = Outcome();
		outcome.peak = outcome.farthest = -1e9F;
		outcome.treasures = TreasuresFound();
		return;
	}
	while ( itemsDone < m.items.size() && elapsed >= m.items[itemsDone].at ) {
		const MoveItem& item = m.items[itemsDone++];
		if ( item.item >= 0 && item.item < 6 ) InventoryItem::setItemInHand( (InventoryItem::Item) item.item );
		else if ( item.item >= 0 ) harry->m_inventory->m_itemInHandNext = 0;
		else if ( item.item == PUT_BACK || item.item == START_AGAIN ) {
			if ( item.item == START_AGAIN ) RestartCustomLevel();
			PutHarry( harry, m.at );
			outcome.putAt = elapsed;
		}
		else {
			char name[64];
			sprintf_s( name, "%s_%d", m.name, elapsed );
			RequestSnapshot( name );
		}
	}
	for ( const char* letter = LETTERS; *letter; letter++ ) SendKey( KeyFor( *letter ), Holds( m, KeyFor( *letter ), elapsed ) );

	const Vector3f at = harry->m_position;
	const short state = *(short*) ((uint8_t*) harry + HARRY_STATE);
	outcome.states[state & 255] = true;
	if ( LevelShotShown() && !outcome.shotAt ) outcome.shotAt = now;
	if ( !LevelShotShown() && outcome.shotAt && !outcome.shotMs ) outcome.shotMs = (int) (now - outcome.shotAt);
	outcome.hearts = harry->m_healthValue;
	outcome.hit |= harry->m_healthValue < (m.hearts ? m.hearts : harry->m_healthMax);
	if ( elapsed > outcome.putAt + 60 ) {
		if ( !outcome.followed || outcome.putAt ) {    // (He may be thrown back at once.)
			outcome.lastAt.x = m.at.position[0];
			outcome.lastAt.y = m.at.position[1];
		}
		const float jump = fabsf( at.x - outcome.lastAt.x ) + fabsf( at.y - outcome.lastAt.y );
		if ( jump > 15.0F ) outcome.back = true;
		outcome.followed = true;
		outcome.putAt    = 0;
		outcome.lastAt   = at;
		if ( at.y > outcome.farthest && !outcome.back ) outcome.farthest = at.y;
	}
	if ( elapsed > 550 ) {
		if ( at.z > peak ) outcome.peak = peak = at.z;
		if ( !leftMs && !harry->m_onGround ) { leftMs = elapsed; leftAt = at; }
		if ( leftMs && !landMs && harry->m_onGround && elapsed > leftMs + 60 ) { landMs = elapsed; landAt = at; }
	}
	if ( state != lastState ) mp_log( "[AT] MOVE %s %d : (%.2f, %.2f, %.2f) state %d %s\n", m.name, elapsed, at.x, at.y, at.z, state, *(const char**) (0x8EAB38 + state * 0x30 + 4) );
	else {
		const float* hand = harry->m_matRHandHold.data[3];
		mp_log( "[AT] MOVEAT %s %d %.2f %.2f %.2f %d hand %.2f %.2f %.2f arm %.2f %.2f dash %d %d\n", m.name, elapsed, at.x, at.y, at.z, harry->m_onGround, hand[0], hand[1], hand[2],
			*(float*) ((uint8_t*) harry + 0x368), *(float*) ((uint8_t*) harry + 0x36C),
			*(int*) ((uint8_t*) harry + 0xBE4), *(int*) ((uint8_t*) harry + 0xBE8) );
	}
	lastState = state;
	if ( elapsed < m.length ) return;

	const float dx = landAt.x - leftAt.x, dy = landAt.y - leftAt.y;
	mp_log( "[AT] MOVED %s : peak %.2f, off at (%.1f, %.1f, %.1f) %d ms, down at (%.1f, %.1f, %.1f) %d ms : %.2f far in %d ms; ended (%.1f, %.1f, %.1f), health %d\n", m.name, peak,
		leftAt.x, leftAt.y, leftAt.z, leftMs, landAt.x, landAt.y, landAt.z, landMs, sqrtf( dx * dx + dy * dy ), landMs - leftMs, at.x, at.y, at.z, (int) harry->m_healthValue );
	for ( const std::string& want : m.wants ) {
		const bool ok = Came( outcome, want.c_str() );
		mp_log( "[AT] WANT %s : %s : %s\n", m.name, want.c_str(), ok ? "ok" : "WRONG" );
		if ( !ok ) wrong++;
	}
	RequestSnapshot( m.name );
	for ( const char* letter = LETTERS; *letter; letter++ ) SendKey( KeyFor( *letter ), false );
	started = false;
	g_step++;
	g_phaseStart = now;
}

#endif // PTLE_MP_EMBEDTESTS
