// Outfits (PTLE_MP_SKINTEST=1) : the puppet wears each in turn; then ours, Retro Harry's colours too.

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );


void StepOutfits( EIHarry* harry, DWORD now )
{
	// The step state the tests share (autotest.h).
	DWORD& phaseStart = g_phaseStart;
	int&   step       = g_step;

	switch ( g_phase )
	{
	// Outfits : the puppet wears each in turn; then ours, which a level load puts on Harry.
	case 700: {
		static int failures = 0;
		DWORD t = now - phaseStart;
		EIEvilHarryP* b = MainPeer()->puppet.beast;
		if ( step < NUM_OUTFITS ) {
			if ( !b ) { InterlockedExchange( &g_autotestDone, 2 ); break; }
			g_testOutfit = step;
			if ( t < 2500 ) break;

			bool ok = MainPeer()->puppet.shownOutfit == step && b->m_modelCRC == OUTFITS[step].model;
			mp_log( "[AT] Outfit : the puppet as %s : %s\n", OUTFITS[step].name, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			char name[40];
			sprintf_s( name, "outfit_%d_%s", step, OUTFITS[step].name );
			for ( char* c = name; *c; c++ ) if ( *c == ' ' ) *c = '_';
			RequestSnapshot( name );
			step++; phaseStart = now;
		}
		else if ( step == NUM_OUTFITS ) {   // Ours : Retro, then the level again.
			g_testOutfit = -1;
			g_myOutfit = 3;
			ApplyMyOutfit();
			ScheduleWorldLoad( (void*) 0x917028, Gizmod::getCurrentLevelCRC(), false );
			step++; phaseStart = now;
		}
		else if ( step == 100 ) {
			if ( t < 9000 ) break;
			bool ok = g_myWornOutfit == SNOWY_OUTFIT;
			mp_log( "[AT] Outfit : Snowy Harry chosen, after the level loaded again (model 0x%.8X) : %s\n", harry->m_modelCRC, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "outfit_6_snowy" );
			g_myOutfit = 0;   // Then Harry, in a snowy level (Spinja Lair) : still the jungle clothes.
			ApplyMyOutfit();
			ScheduleWorldLoad( (void*) 0x917028, 0x7652BAFC, false );
			step = 101; phaseStart = now;
		}
		else if ( step == 101 ) {
			if ( t < 12000 ) break;
			bool ok = Gizmod::getCurrentLevelCRC() == 0x7652BAFC && g_myWornOutfit == 0 && harry->m_modelCRC == OUTFITS[0].model;
			mp_log( "[AT] Outfit : Harry chosen, in a snowy level (model 0x%.8X) : %s\n", harry->m_modelCRC, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "outfit_7_harry_in_snow" );
			g_myOutfit = OUTFIT_DEFAULT;   // Then Default there : the snowy clothes, as the game has it.
			ApplyMyOutfit();
			ScheduleWorldLoad( (void*) 0x917028, 0x7652BAFC, false );
			step = 102; phaseStart = now;
		}
		else if ( step == 102 ) {
			if ( t < 12000 ) break;
			bool ok = g_myWornOutfit == SNOWY_OUTFIT;
			mp_log( "[AT] Outfit : Default chosen, in a snowy level (model 0x%.8X) : %s\n", harry->m_modelCRC, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "outfit_8_default_in_snow" );
			step = 103; phaseStart = now;
		}
		else if ( step == 103 ) {
			if ( t < 1000 ) break;
			InterlockedExchange( &g_autotestDone, failures ? 2 : 1 );
		}
		else if ( step == NUM_OUTFITS + 1 ) {
			if ( t < 9000 ) break;
			bool ok = g_myWornOutfit == 3 && harry->m_modelCRC == OUTFITS[3].model;
			mp_log( "[AT] Outfit : Harry after the level loaded again (model 0x%.8X) : %s\n", harry->m_modelCRC, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			SpawnPuppet( MainPeer() );   // It replays us : Retro too.
			static const uint8_t TEST[RETRO_PARTS][3] = { { 245, 245, 245 }, { 255, 161, 123 }, { 220, 50, 40 }, { 50, 100, 220 } };
			memcpy( g_myColors, TEST, sizeof(g_myColors) );   // White hair, red shirt, blue trousers.
			g_retroSwaps = g_retroMatched = g_retroUnmatched = 0;
			step++; phaseStart = now;
		}
		else if ( step == 104 ) {
			if ( t < 2500 ) break;
			bool ok = g_retroSwaps > 100 && g_retroUnmatched * 50 < g_retroMatched;
			mp_log( "[AT] Outfit : walking, still in our colours (%d pieces drawn with them; owner found for %d, not for %d) : %s\n",
				g_retroSwaps, g_retroMatched, g_retroUnmatched, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			g_myOutfit = SNOWY_OUTFIT;   // Then Snowy Harry, in a level that isn't snowy.
			ApplyMyOutfit();
			ScheduleWorldLoad( (void*) 0x917028, Gizmod::getCurrentLevelCRC(), false );
			step = 100; phaseStart = now;
		}
		else {
			if ( t < 3000 ) break;
			bool ok = b && MainPeer()->puppet.shownOutfit == 3 && g_retroSwaps > 100 && g_retroUnmatched * 50 < g_retroMatched;
			mp_log( "[AT] Outfit : the puppet that replays us, both in our colours (%d pieces drawn with them; owner found for %d, not for %d) : %s\n",
				g_retroSwaps, g_retroMatched, g_retroUnmatched, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "outfit_5_ours" );
			InterlockedExchange( &g_holdMs, 2500 ); InterlockedExchange( &g_holdKey, 'W' );   // Then the same, walking : Harry's colours flashed back to the game's.
			g_retroSwaps = g_retroMatched = g_retroUnmatched = 0;
			step = 104; phaseStart = now;
		}
		break;
	}
	}
}

#endif // PTLE_MP_EMBEDTESTS
