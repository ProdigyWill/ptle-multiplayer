// Outfits (PTLE_MP_SKINTEST=1) : the puppet wears each in turn; then ours, Retro Harry's colours too.
// With PlayAsAnyone installed, PlayAsAnyone's characters as well : the puppet as Leech, Bittenbinder
// and Micay, then our Harry as Leech (and the puppet that replays us).

#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

GET_METHOD( 0x5EBA90, void, ScheduleWorldLoad, void*, uint32_t, bool );


// PlayAsAnyone's character of that name (its model; 0 : none).
static uint32_t FindCharacter( const char* name )
{
	for ( int i = 0; i < CharacterCount(); i++ )
		if ( strcmp( CharacterName( CharacterAt(i) ), name ) == 0 ) return CharacterAt( i );
	return 0;
}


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
		static bool charactersDone = false;
		static const char* const CHARACTERS[] = { "Leech", "Bittenbinder", "Micay" };
		static const int NUM_CHARACTERS = sizeof(CHARACTERS) / sizeof(CHARACTERS[0]);
		static int poseCopies = 0;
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
		else if ( step == NUM_OUTFITS && HavePlayAsAnyone() && !charactersDone ) {   // PlayAsAnyone's characters first.
			mp_log( "[AT] Outfit : PlayAsAnyone is here, %d characters.\n", CharacterCount() );
			step = 200; phaseStart = now;
		}
		else if ( step >= 200 && step < 200 + NUM_CHARACTERS ) {   // The puppet as each.
			if ( !b ) { InterlockedExchange( &g_autotestDone, 2 ); break; }
			const char* name = CHARACTERS[step - 200];
			uint32_t character = FindCharacter( name );
			g_testOutfit = 0;
			g_testCharacter = character;
			if ( t < 2500 ) break;

			bool ok = character && MainPeer()->puppet.shownCharacter == character && b->m_modelCRC == character;
			mp_log( "[AT] Outfit : the puppet as PlayAsAnyone's %s (model 0x%.8X) : %s\n", name, b->m_modelCRC, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			char shot[40];
			sprintf_s( shot, "character_%d_%s", step - 200, name );
			RequestSnapshot( shot );
			step++; phaseStart = now;
		}
		else if ( step == 200 + NUM_CHARACTERS ) {   // Ours : Leech, then the level again.
			g_testOutfit = -1;
			g_testCharacter = 0;
			ChooseCharacter( FindCharacter("Leech") );
			ApplyMyOutfit();
			ScheduleWorldLoad( (void*) 0x917028, Gizmod::getCurrentLevelCRC(), false );
			step = 210; phaseStart = now;
		}
		else if ( step == 210 ) {
			if ( t < 9000 ) break;
			uint32_t leech = FindCharacter( "Leech" );
			bool ok = harry->m_modelCRC == leech && g_myWornCharacter == leech && g_myWornOutfit == 0 && g_local.bones == CharacterBones( leech );
			mp_log( "[AT] Outfit : Harry as Leech after the level loaded again (model 0x%.8X, %d bones sent) : %s\n", harry->m_modelCRC, g_local.bones, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "character_3_ours" );
			SpawnPuppet( MainPeer() );   // It replays us : Leech too.
			poseCopies = g_puppetPoseCopies;
			step = 211; phaseStart = now;
		}
		else if ( step == 211 ) {
			if ( t < 3000 ) break;
			uint32_t leech = FindCharacter( "Leech" );
			bool ok = b && MainPeer()->puppet.shownCharacter == leech && b->m_modelCRC == leech && g_puppetPoseCopies > poseCopies + 30;
			mp_log( "[AT] Outfit : the puppet that replays us, as Leech (%d poses copied) : %s\n", g_puppetPoseCopies - poseCopies, ok ? "ok" : "WRONG" );
			if ( !ok ) failures++;
			RequestSnapshot( "character_4_ours_replayed" );
			ChooseCharacter( 0 );   // Back to Harry : the Retro outfit next.
			charactersDone = true;
			step = NUM_OUTFITS; phaseStart = now;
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
