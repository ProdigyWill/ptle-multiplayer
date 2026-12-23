// Custom skins and the camera (PTLE_MP_SKINVIEWTEST=1, with PTLE_MP_MODELTEST) : Harry runs,
// jumps and aims the TNT, then arrives in the Great Tree, whose opening moves the camera by
// itself. The skin has to be drawn with the view the game draws Harry's own body with, and
// no piece of the outfit under it may show. PTLE_MP_TESTOUTFIT=3 : on Retro Harry.

#include "tests/autotest.h"

#include "ptle/levels/level_info.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );


static bool CheckSkinViews( const char* what )
{
	const SkinViews v = TestSkinViews();
	const bool ok = v.draws > 60 && !v.off && !v.stock;
	mp_log( "[AT] Skin view, %s : drawn %d times, %d with another view than the game's (by up to %.2f), %d pieces of the outfit left : %s\n",
		what, v.draws, v.off, v.worst, v.stock, ok ? "ok" : "WRONG" );
	return ok;
}

void StepSkinView( EIHarry*, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	const DWORD t = now - phaseStart;
	static bool ok = true;

	// A picture now and then.
	static DWORD lastShot = 0;
	static int shots = 0;
	if ( step >= 1 && now - lastShot >= 400 ) {
		lastShot = now;
		char name[32];
		sprintf_s( name, "view_%d_%02d", step, shots++ );
		RequestSnapshot( name );
	}

	switch ( step )
	{
	case 0:
		g_puppetOffset.z = 60.0F;   // Out of the way : its pieces aren't Harry's.
		if ( t < 1500 ) return;
		g_tagDiagOn = true;         // Pieces left to the game are looked at.
		TestSkinViews();
		InterlockedExchange( &g_holdMs, 6000 );  InterlockedExchange( &g_holdKey, 'W' );
		InterlockedExchange( &g_holdMs2, 5000 ); InterlockedExchange( &g_holdKey2, 'D' );
		break;

	case 1:
		if ( t > 2000 && t < 2100 ) InterlockedExchange( &g_tapKey, VK_NUMPAD2 );
		if ( t < 7000 ) return;
		if ( !CheckSkinViews("running") ) ok = false;
		InventoryItem::setItemInHand( InventoryItem::TNT );
		break;

	case 2:
		if ( t < 2000 ) return;
		InterlockedExchange( &g_holdMs, 4000 ); InterlockedExchange( &g_holdKey, VK_DOWN );
		break;

	case 3:
		if ( t < 6000 ) return;
		if ( !CheckSkinViews("aiming") ) ok = false;
		ScheduleWorldLoad( (void*) 0x917028, levelCRC::GREAT_TREE, false );
		break;

	case 4:   // Its opening runs about 8 seconds, then Harry runs on.
		if ( t > 14000 && t < 14100 ) { InterlockedExchange( &g_holdMs, 5000 ); InterlockedExchange( &g_holdKey, 'W' ); }
		if ( t < 20000 ) return;
		if ( !CheckSkinViews("the Great Tree") ) ok = false;
		InterlockedExchange( &g_autotestDone, ok ? 1 : 2 );
		return;
	}
	shots = 0;
	step++;
	phaseStart = now;
}

#endif // PTLE_MP_EMBEDTESTS
