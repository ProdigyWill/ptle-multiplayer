#include "DisguiseBrowser.h"

#ifdef PTLE_MP_DEVTOOLS

#include "Disguises.h"

#include "Input.h"

#include "gizmod/Gizmod.h"

#include "ptle/EIHarry.h"
#include "ptle/EIStaticModel.h"
#include "ptle/ERLevel.h"
#include "ptle/types/types.h"
#include "ptle/containers/HashMap/HashMap.h"

#include <stdio.h>
#include <math.h>


static const int MAX_MODELS = 256;

static bool       g_open = false;
static LevelModel g_models[MAX_MODELS];
static int        g_numModels = 0;
static int        g_at = 0;           // The one Harry wears.
static Disguise   g_browsed;


static const char* TypeName( EInstance* i )
{
	const type_info_t* t = get_object_type( i );
	return (t && t->get_name()) ? t->get_name() : "(no name)";
}

int ListLevelModels( LevelModel* out, int max, const Vector3f& at )
{
	ERLevel* level = Gizmod::getLevel();
	if ( !level ) return 0;

	int n = 0;
	for ( HashMapEntry* e = level->m_entitiesByID.m_iterateFirst; e; e = e->m_iterateNext ) {
		EIStaticModel* m = type_cast<EIStaticModel>( (EInstance*) e->m_ptr );
		if ( !m || !m->m_modelResource ) continue;

		const float* p = m->m_worldTransform.data[3];
		const float dx = p[0] - at.x, dy = p[1] - at.y, dz = p[2] - at.z;
		const float distance = sqrtf( dx * dx + dy * dy + dz * dz );
		int i = 0;
		while ( i < n && out[i].crc != m->m_modelCRC ) i++;
		if ( i == n ) {
			if ( n == max ) continue;
			const AABB& b = m->m_bounds;
			const float bx = b.m_max.x - b.m_min.x, by = b.m_max.y - b.m_min.y, bz = b.m_max.z - b.m_min.z;
			LevelModel& l = out[n++];
			l.crc      = m->m_modelCRC;
			l.count    = 0;
			l.size     = sqrtf( bx * bx + by * by + bz * bz );
			l.height   = bz;
			l.nearest  = distance;
			l.type     = TypeName( m );
			l.drawable = *(void**) ((uint8_t*) m + 0x158) != 0;   // Its render items (Disguises.cpp).
		}
		out[i].count++;
		if ( distance < out[i].nearest ) out[i].nearest = distance;
	}

	// The nearest first (few : a simple sort).
	for ( int i = 1; i < n; i++ )
		for ( int j = i; j > 0 && out[j].nearest < out[j - 1].nearest; j-- ) {
			const LevelModel swap = out[j];
			out[j] = out[j - 1];
			out[j - 1] = swap;
		}
	return n;
}

// The next drawable one, step at a time (1 or -1) from where we are.
static void Move( int step )
{
	for ( int k = 0; k < g_numModels; k++ ) {
		g_at = (g_at + step + g_numModels) % g_numModels;
		if ( g_models[g_at].drawable ) break;
	}
	const LevelModel& m = g_models[g_at];
	mp_log( "[PH] Browser : model 0x%.8X (x %d, size %.1f, nearest %.1f, %s).\n", m.crc, m.count, m.size, m.nearest, m.type );
}

void HandleDisguiseBrowser( EIHarry* harry )
{
	if ( InterlockedExchange( &g_reqBrowser, 0 ) ) {
		g_open = !g_open;
		if ( g_open ) {
			g_numModels = ListLevelModels( g_models, MAX_MODELS, harry->m_position );
			g_at = g_numModels - 1;
			mp_log( "[PH] Disguise browser opened : %d models in this level.\n", g_numModels );
			if ( g_numModels ) Move( 1 );
			else g_open = false;
		}
		else mp_log( "[PH] Disguise browser closed.\n" );
	}
	if ( !g_open ) return;

	// [ and ] are ours while it's open (the animation viewer's otherwise).
	const int by = InterlockedExchange( &g_reqNext, 0 ) - InterlockedExchange( &g_reqPrev, 0 )
	             + InterlockedExchange( &g_reqNext10, 0 ) - InterlockedExchange( &g_reqPrev10, 0 );
	if ( by ) Move( by > 0 ? 1 : -1 );
}

const Disguise* BrowsedDisguise()
{
	if ( !g_open || g_at >= g_numModels ) return 0;

	g_browsed.level = Gizmod::getCurrentLevelCRC();
	g_browsed.model = g_models[g_at].crc;
	g_browsed.scale = 1.0F;
	g_browsed.lift  = 0.0F;
	g_browsed.name  = "(browser)";
	return &g_browsed;
}

bool DisguiseBrowserText( char* line0, char* line1, size_t size )
{
	if ( !g_open || g_at >= g_numModels ) return false;

	const uint32_t level = Gizmod::getCurrentLevelCRC();
	const LevelModel& m = g_models[g_at];
	const char* listed = 0;
	for ( int i = 0; i < NumDisguises( level ); i++ )
		if ( GetDisguise( level, i )->model == m.crc ) listed = GetDisguise( level, i )->name;
	sprintf_s( line0, size, "Disguise browser   %d of %d   model 0x%.8X   x %d   size %.1f   nearest %.1f   %s",
		g_at + 1, g_numModels, m.crc, m.count, m.size, m.nearest, m.type );
	sprintf_s( line1, size, "%s%s%s   [ ] : the one before / the next   F9 : close", listed ? "In the list : \"" : "Not in the list", listed ? listed : "", listed ? "\"" : "" );
	return true;
}

#endif // PTLE_MP_DEVTOOLS
