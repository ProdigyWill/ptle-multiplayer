// Outfits (PTLE_MP_SKINTEST=1) : the puppet wears each in turn; then ours, Retro Harry's colours too,
// put on by a level load and then changed in the level.

#include "tests/autotest.h"

#include "ptle/ERCharacter.h"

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
		static ERModel* drawn = 0;   // Harry's model before an outfit change in the level : what's drawn changes too, not just the CRC.
		static bool firstChecked = false;
		DWORD t = now - phaseStart;
		EIEvilHarryP* b = MainPeer()->puppet.beast;
		if ( !firstChecked ) {   // Nicole was chosen before the game started : she's on from the first level.
			firstChecked = true;
			bool ok = g_firstLevelModel == OUTFITS[1].model;
			mp_log( "[AT] Outfit : Nicole chosen before the first level, worn there (model 0x%.8X) : %s\n", g_firstLevelModel, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
		}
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
			drawn = harry->m_model;
			SpawnPuppet( MainPeer() );   // It replays us : what the others see.
			ChangeMyOutfit( 1 );   // Then changed from the menu, in the level : Nicole, Default, Retro, Harry, each at once.
			step = 110; phaseStart = now;
		}
		else if ( step >= 110 && step <= 113 ) {
			static const int WANT[4] = { 1, SNOWY_OUTFIT, RETRO_OUTFIT, 0 };   // Default : the snowy clothes, the level's own.
			static const char* const SHOTS[4] = { "outfit_9_live_nicole", "outfit_10_live_default", "outfit_11_live_retro", "outfit_12_live_harry" };
			static bool checked = false;
			if ( t < 1500 ) break;
			if ( !checked ) {
				int want = WANT[step - 110];
				// The character's own skeleton, for Harry and the puppet : Nicole's eyes were wrong on another's.
				ERCharacter* skeleton = harry->m_animController.m_characterResource;
				ERCharacter* puppetSkeleton = b ? b->m_animController.m_characterResource : 0;
				bool ok = Gizmod::getCurrentLevelCRC() == 0x7652BAFC && g_myWornOutfit == want && harry->m_modelCRC == OUTFITS[want].model
					&& harry->m_model && harry->m_model != drawn
					&& skeleton && skeleton->m_crc == harry->m_characterCRC
					&& puppetSkeleton && puppetSkeleton->m_crc == harry->m_characterCRC
					&& b && MainPeer()->puppet.shownOutfit == want   // The puppet that replays us wears it too.
					&& (want != RETRO_OUTFIT || g_retroSwaps > 100);  // Retro : in our colours.
				mp_log( "[AT] Outfit : %s, changed in the level (model 0x%.8X, 0x%.8X; character 0x%.8X, skeletons 0x%.8X and the puppet's 0x%.8X; the puppet's %d; %d pieces in our colours) : %s\n",
					OUTFITS[want].name, harry->m_modelCRC, harry->m_model, harry->m_characterCRC, skeleton ? skeleton->m_crc : 0, puppetSkeleton ? puppetSkeleton->m_crc : 0,
					MainPeer()->puppet.shownOutfit, g_retroSwaps, ok ? "ok" : "WRONG" );
				drawn = harry->m_model;
				if ( !ok ) failures++;
				RequestSnapshot( SHOTS[step - 110] );
				checked = true;
			}
			if ( t < 2000 ) break;   // The picture is taken a few frames later : not of the next outfit.
			checked = false;
			if ( step == 110 ) ChangeMyOutfit( OUTFIT_DEFAULT );
			if ( step == 111 ) ChangeMyOutfit( RETRO_OUTFIT );
			if ( step == 112 ) ChangeMyOutfit( 0 );
			g_retroSwaps = 0;
			step = step == 113 ? 103 : step + 1;
			phaseStart = now;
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
