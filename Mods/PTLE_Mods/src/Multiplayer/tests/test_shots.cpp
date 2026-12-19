// Shots (PTLE_MP_SHOTTEST, two games, on the same spot) : 2 walks ahead and watches; 1
// fires a sling rock and throws a TNT its way. 2 sees both leave 1's puppet and fly, and
// they hurt nothing : its Harry keeps its health, the TNT's blast is held back. Then 2 fires
// a copy of the rock through its own Harry, as if 1 had : it goes through, as 1's real one
// goes through 1's puppet of 2.

#include "tests/autotest.h"

#include "Projectiles.h"

#include "gizmod/item/InventoryItem.h"
#include "gizmod/types/Projectile.h"
#include "ptle/EIProjectile.h"

#ifdef PTLE_MP_EMBEDTESTS


static int g_shotsSeen = 0, g_rocksSeen = 0, g_tntsSeen = 0, g_blasts = 0;
static EIProjectile* g_lastShot = 0;
static Vector3f g_lastShotFrom;
static Vector3f g_rockVelocity;                          // The copied rock's, as it left.
static const uint32_t PROJECTILE_VELOCITY = 0x22C;

void TestFiredShot( int player, EIProjectile* shot )
{
	g_shotsSeen++;
	const uint32_t type = shot->m_projectileTypeInfo ? shot->m_projectileTypeInfo->m_typeID : 0;
	if ( type == ProjectileType::SLING_ROCK && !g_rocksSeen ) g_rockVelocity = *(Vector3f*) ((uint8_t*) shot + PROJECTILE_VELOCITY);
	if ( type == ProjectileType::SLING_ROCK ) g_rocksSeen++;
	if ( type == ProjectileType::TNT_HARRY ) g_tntsSeen++;
	g_lastShot = shot;
	g_lastShotFrom.x = shot->m_worldTransform.data[3][0];
	g_lastShotFrom.y = shot->m_worldTransform.data[3][1];
	g_lastShotFrom.z = shot->m_worldTransform.data[3][2];
	mp_log( "[AT] Shots : player %d's shot 0x%.8X left their puppet at (%.1f, %.1f, %.1f).\n", player, type, g_lastShotFrom.x, g_lastShotFrom.y, g_lastShotFrom.z );
}

void TestBlockedShot( const char* what, const EIProjectile* shot )
{
	if ( strcmp( what, "blast" ) == 0 ) g_blasts++;
	mp_log( "[AT] Shots : a shown shot's %s held back at (%.1f, %.1f, %.1f).\n", what,
		shot->m_worldTransform.data[3][0], shot->m_worldTransform.data[3][1], shot->m_worldTransform.data[3][2] );
}

static Vector3f V( float x, float y, float z )
{
	Vector3f v;
	v.x = x; v.y = y; v.z = z;
	return v;
}

static int OtherPlayer()
{
	const int me = g_transport ? g_transport->PlayerId() : -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) if ( i != me && g_players[i].present ) return i;
	return -1;
}

void StepShots( EIHarry* harry, DWORD now )
{
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;
	const DWORD t = now - phaseStart;
	static int failures = 0, startHealth = 0, movedChecks = 0;
	struct Local { static void Check( const char* what, bool ok ) { mp_log( "[AT] Shots : %s : %s\n", what, ok ? "ok" : "WRONG" ); if ( !ok ) failures++; } };
	struct Finish { static void After( DWORD now ) {
		static DWORD at = 0;
		if ( !at ) at = now;
		else if ( now - at >= 3000 ) InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
	} };
	g_puppetOffset.x = g_puppetOffset.y = g_puppetOffset.z = 0.0F;   // Puppets where the players are, as in play.
	const int other = OtherPlayer();

	if ( step == 0 ) {   // Both : the other one's puppet is here.
		const Peer* p = other >= 0 ? &g_peers[other] : 0;
		if ( p && p->puppet.beast && p->target && t >= 4000 ) { step = 1; phaseStart = now; }
		else if ( t >= 45000 ) { Local::Check( "the other game's puppet is here", false ); step = 9; }
		return;
	}

	if ( g_shotTest == 1 ) {   // Fires.
		if ( step == 1 && t >= 2500 ) {   // (The other one has walked ahead.)
			for ( int i = 0; i < 8; i++ ) ITEM_TABLE[i].m_unlocked = 1;
			Local::Check( "sling in hand", InventoryItem::setItemInHand( InventoryItem::SLING ) );
			step = 2; phaseStart = now;
		}
		else if ( step == 2 && t >= 1500 ) { InterlockedExchange( &g_tapKey, VK_UP ); step = 3; phaseStart = now; }   // Fire.
		else if ( step == 3 && t >= 2000 ) {
			Local::Check( "the sling fired", ShotsFired() == 1 );
			Local::Check( "TNT in hand", InventoryItem::setItemInHand( InventoryItem::TNT ) );
			step = 4; phaseStart = now;
		}
		else if ( step == 4 && t >= 1500 ) { InterlockedExchange( &g_tapKey, VK_UP ); step = 5; phaseStart = now; }   // Readies it...
		else if ( step == 5 && t >= 3000 ) {   // ...and throws it.
			InterlockedExchange( &g_holdMs, 1200 ); InterlockedExchange( &g_holdKey, VK_UP );
			step = 6; phaseStart = now;
		}
		else if ( step == 6 ) {
			if ( ShotsFired() == 2 ) { Local::Check( "the TNT was thrown", true ); step = 7; phaseStart = now; }
			else if ( t >= 4000 ) { Local::Check( "the TNT was thrown", false ); step = 9; }
		}
		else if ( step == 7 && t >= 8000 ) step = 9;   // (While the other one watches it land.)
		else if ( step == 9 ) Finish::After( now );
		return;
	}

	// 2 : walks ahead, watches.
	if ( step == 1 ) {
		InterlockedExchange( &g_holdMs, 700 ); InterlockedExchange( &g_holdKey, 'W' );
		step = 2; phaseStart = now;
	}
	else if ( step == 2 && t >= 1500 ) {
		startHealth = harry->m_healthValue;
		step = 3; phaseStart = now;
	}
	else if ( step == 3 ) {
		// A shot that just left : in flight a few ticks later, away from where it started.
		if ( g_lastShot && movedChecks < g_shotsSeen ) {
			const Matrix4f& m = g_lastShot->m_worldTransform;
			const float dx = m.data[3][0] - g_lastShotFrom.x, dy = m.data[3][1] - g_lastShotFrom.y, dz = m.data[3][2] - g_lastShotFrom.z;
			const float moved = sqrtf( dx * dx + dy * dy + dz * dz );
			static DWORD seenAt = 0;
			if ( !seenAt ) seenAt = now;
			if ( now - seenAt >= 100 ) {
				mp_log( "[AT] Shots : shot %d flew %.2f in %u ms.\n", g_shotsSeen, moved, now - seenAt );
				Local::Check( "the shot flies", moved > 0.5F && moved < 1000.0F );
				movedChecks = g_shotsSeen;
				seenAt = 0;
			}
		}
		if ( g_rocksSeen && g_tntsSeen && g_blasts && movedChecks == g_shotsSeen ) { step = 4; phaseStart = now; }
		else if ( t >= 30000 ) { step = 4; phaseStart = now; }
	}
	else if ( step == 4 && t >= 1500 ) {   // (Its blast would have landed by now.)
		RequestSnapshot( "shots_after" );
		Local::Check( "a sling rock left the other one's puppet", g_rocksSeen == 1 );
		Local::Check( "a TNT left the other one's puppet", g_tntsSeen == 1 );
		Local::Check( "the TNT's blast was held back", g_blasts == 1 );
		mp_log( "[AT] Shots : health %d, %d before.\n", harry->m_healthValue, startHealth );
		Local::Check( "they hurt nobody", harry->m_healthValue >= startHealth );
		step = 5; phaseStart = now;
	}
	else if ( step == 5 ) {   // A rock from 20 units behind Harry, at his chest, the way the real one flew.
		static Vector3f from, dir;
		static float speed = 0.0F, furthest = -1e9F;
		static int seenBefore = 0;
		const Vector3f h = V( harry->m_rigidBodyMatrix.data[3][0], harry->m_rigidBodyMatrix.data[3][1], harry->m_rigidBodyMatrix.data[3][2] );
		if ( t < 100 ) {
			const Vector3f& v = g_rockVelocity;
			speed = sqrtf( v.x * v.x + v.y * v.y );
			if ( speed < 0.1F || other < 0 ) { Local::Check( "a rock to copy", false ); step = 9; return; }
			dir  = V( v.x / speed, v.y / speed, 0.0F );
			from = V( h.x - dir.x * 20.0F, h.y - dir.y * 20.0F, h.z + 2.0F );
			uint8_t packet[PACKET_HEADER_SIZE + 28] = { 0, };
			const uint32_t type = ProjectileType::SLING_ROCK;
			const Vector3f velocity = V( v.x, v.y, 0.0F );
			memcpy( packet + PACKET_HEADER_SIZE, &type, 4 );
			memcpy( packet + PACKET_HEADER_SIZE + 4, &from, 12 );
			memcpy( packet + PACKET_HEADER_SIZE + 16, &velocity, 12 );
			seenBefore = g_shotsSeen;
			furthest   = -1e9F;
			ReceiveShot( other, 1000000, packet, sizeof(packet) );
			mp_log( "[AT] Shots : a rock from (%.1f, %.1f, %.1f) at Harry (%.1f, %.1f, %.1f).\n", from.x, from.y, from.z, h.x, h.y, h.z );
			phaseStart = now - 100;
			return;
		}
		if ( g_shotsSeen > seenBefore && t < 800 ) {   // (Read while surely still flying.)
			const Matrix4f& m = g_lastShot->m_worldTransform;
			const float along = (m.data[3][0] - from.x) * dir.x + (m.data[3][1] - from.y) * dir.y;
			if ( along > furthest ) furthest = along;
		}
		if ( t < 1500 ) return;
		mp_log( "[AT] Shots : the rock got %.1f along its way (Harry at 20).\n", furthest );
		Local::Check( "the rock went through Harry", furthest > 25.0F );
		Local::Check( "still unhurt", harry->m_healthValue >= startHealth );
		step = 9;
	}
	else if ( step == 9 ) Finish::After( now );
}

#endif // PTLE_MP_EMBEDTESTS
