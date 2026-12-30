// PTLE_MP_CHARACTERTEST=1 / 2 : both games see the other player's character.
#include "tests/autotest.h"

#ifdef PTLE_MP_EMBEDTESTS

#include "Characters.h"


// Start with Review selected. Decline once, reopen, then accept.
static bool TestNotice( int other, uint32_t elapsed )
{
	static int stage = 0;
	static uint32_t last = 0;
	if ( stage == 8 ) return TestDownloadsAllowed();
	if ( elapsed < last + 450 ) return false;
	if ( stage == 7 ) {
		// Wait for the room list to regain focus after accepting.
		if ( !TestDownloadsAllowed() ) return false;
		stage++;
		return true;
	}
	if ( !TestDisclaimerBlocks(other, stage == 1 || stage == 2 || stage >= 4) ) {
		mp_log( "[AT] Characters : disclaimer WRONG at %d.\n", stage );
		InterlockedExchange( &g_autotestDone, 2 );
		return false;
	}
	switch ( stage ) {
	case 0:
	case 2:
	case 3:
	case 6:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 1:
		RequestSnapshot( "disclaimer" );
		break;
	case 4:
		InterlockedIncrement( &g_menuKeys[MK_DOWN] );
		break;
	case 5:
		RequestSnapshot( "accept" );
		break;
	}
	last = elapsed;
	stage++;
	return false;
}

// Open Appearance > Custom skins and move past Wearing and Rename to Share.
// Each step waits for the previous frame to declare the new rows.
static bool TestSharing( int side, int other, uint32_t elapsed )
{
	static int stage = -2;
	static uint32_t last = 0;
	if ( elapsed < last + 450 ) return false;
	if ( stage <= 0 ) {
		if ( stage == -2 ) InterlockedIncrement( &g_reqMenu );
		if ( stage == -1 ) InterlockedExchange( &g_menuKeys[MK_NEXT], g_menu.PageIndex( "Custom skins" ) );
		if ( stage == 0 ) InterlockedExchange( &g_menuKeys[MK_DOWN], 2 );
		stage++;
		last = elapsed;
		return false;
	}
	if ( side == 1 ) {
		if ( stage == 1 ) {
			if ( SharingCharacter() ) return false;
			bool valid = TestInvalidSkins();
			mp_log( "[AT] Characters : skin validation and download names : %s\n", valid ? "ok" : "WRONG" );
			if ( !valid ) {
				InterlockedExchange( &g_autotestDone, 2 );
				return false;
			}
			TestRivalDownload( 720 );   // 12 seconds of requests : longer than the download's timeout.
			InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
			last = elapsed;
			stage++;
			return false;
		}
		if ( !SharingCharacter() ) return false;
		if ( stage == 2 ) {
			RequestSnapshot( "sharing" );
			last = elapsed;
			stage++;
			return false;
		}
		if ( stage == 3 ) {
			InterlockedIncrement( &g_menuKeys[MK_BACK] );
			stage++;
		}
		return true;
	}

	// First cancel a real transfer. Next reject a truncated reply. Finally
	// lose a chunk and let the receiver fill the gap and install the model.
	switch ( stage ) {
	case 1:
		// Navigation uses the previous frame's row count. Let the new offer draw.
		if ( !g_players[other].sharing ) return false;
		{
			static uint32_t offeredAt = elapsed;
			if ( elapsed - offeredAt < 450 ) return false;
		}
		InterlockedIncrement( &g_menuKeys[MK_DOWN] );
		break;
	case 2:
		if ( !TestNotice(other, elapsed) ) return false;
		RequestSnapshot( "offer" );
		break;
	case 3:
		// The game's thread has the network for a few frames : the list is drawn again meanwhile.
		TestHoldSkinAction( 3 );
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 6:
	case 8:
	case 10:
	case 13:
	case 15:
	case 22:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 4:
	case 11:
		if ( !TestAwaitingConsent() ) return false;
		mp_log( "[AT] Characters : no requests before consent.\n" );
		if ( strcmp(TestSkinName(), "OnlyHere") ) {
			mp_log( "[AT] Characters : suggests \"%s\", not its owner's name for it : WRONG.\n", TestSkinName() );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		if ( g_menu.CurrentRow() != 0 ) {
			mp_log( "[AT] Characters : the review page starts on row %d, not on Save as : WRONG.\n", g_menu.CurrentRow() );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		InterlockedExchange( &g_menuKeys[MK_DOWN], 2 );
		break;
	case 5:
		RequestSnapshot( "confirm" );
		break;
	case 7:
		if ( TestDownloadBytes() < 32 * 1280 ) return false;
		RequestSnapshot( "progress" );
		break;
	case 9:
		if ( TestDownloadBytes() != -1 || TestRemoteTriangles(other) ) return false;
		RequestSnapshot( "cancelled" );
		break;
	case 12:
		TestSkinFault( 1 );
		break;
	case 14:
		if ( !TestSkinError() || TestRemoteTriangles(other) ) return false;
		mp_log( "[AT] Characters : rejected truncated packet, kept regular outfit.\n" );
		RequestSnapshot( "error" );
		break;
	case 16:
		if ( !TestAwaitingConsent() ) return false;
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );   // Save as.
		break;
	case 17:
		strcpy_s( g_testPaste, "Sun Robot" );
		break;
	case 18:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 19:
		RequestSnapshot( "save_as" );
		break;
	case 20:
		InterlockedExchange( &g_menuKeys[MK_DOWN], 2 );
		break;
	case 21:
		TestSkinFault( 2 );
		break;
	case 23:
		if ( !g_players[other].characterPath ) return false;
		RequestSnapshot( "installed" );
		break;
	case 24:
		if ( !g_players[other].characterPath || !strstr(g_players[other].characterPath, "\\Sun Robot.skin") ) {
			mp_log( "[AT] Characters : Save as WRONG.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		ChooseCharacter( "Sun Robot" );
		InterlockedIncrement( &g_menuKeys[MK_DOWN] );
		break;
	case 25:
	case 29:
	case 33:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );   // Rename.
		break;
	case 26:
		strcpy_s( g_testPaste, "Robot" );   // Already in this library.
		break;
	case 27:
	case 35:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 28:
	case 32:
		if ( strcmp(CharacterName(), "Sun Robot") || !g_menu.IsOpen() || !CharacterPath() ||
			GetFileAttributesA(CharacterPath()) == INVALID_FILE_ATTRIBUTES ) {
			mp_log( "[AT] Characters : duplicate name or cancelled rename WRONG.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		if ( stage == 28 ) RequestSnapshot( "duplicate" );
		break;
	case 30:
	case 34:
		strcpy_s( g_testPaste, "Moon Robot" );
		break;
	case 31:
		InterlockedIncrement( &g_menuKeys[MK_BACK] );
		break;
	case 36:
		if ( strcmp(CharacterName(), "Moon Robot") || !g_players[other].characterPath || !strstr(g_players[other].characterPath, "\\Moon Robot.skin") ||
			GetFileAttributesA(CharacterPath()) == INVALID_FILE_ATTRIBUTES || !TestRemoteTriangles(other) ) {
			mp_log( "[AT] Characters : local rename WRONG.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		mp_log( "[AT] Characters : saved and renamed the downloaded skin, still visible.\n" );
		RequestSnapshot( "renamed" );
		break;
	case 37:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 38:
		strcpy_s( g_testPaste, "MOON robot" );   // The same name in other capitals.
		break;
	case 39:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 40:
		if ( strcmp(CharacterName(), "MOON robot") ) {
			mp_log( "[AT] Characters : rename to other capitals WRONG.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		break;
	case 41:
		ChooseCharacter( "Robot" );
		InterlockedIncrement( &g_menuKeys[MK_BACK] );
		break;
	default:
		return true;
	}
	last = elapsed;
	stage++;
	return false;
}

// Both players offer their own Scout variation, then request the other one.
// A new model must never inherit the previous offer or confirmation.
static bool TestExchange( int other, uint32_t elapsed )
{
	static int step = -1;
	static uint32_t last = 0;
	if ( elapsed < last + 500 ) return false;
	switch ( step ) {
	case -1:
		if ( SharingCharacter() || TestDownloadBytes() >= 0 ) return false;
		InterlockedIncrement( &g_reqMenu );
		break;
	case 0:   // F1 remembers the page but starts on Wearing.
		InterlockedExchange( &g_menuKeys[MK_DOWN], 2 );
		break;
	case 1:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 2:
		if ( !SharingCharacter() || !g_players[other].sharing ) return false;
		break;
	case 3:
		InterlockedIncrement( &g_menuKeys[MK_DOWN] );
		break;
	case 4:
		if ( !TestNotice(other, elapsed) ) return false;
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 5:
		if ( !TestAwaitingConsent() ) {
			static bool captured = false;
			if ( !captured ) RequestSnapshot( "exchange_wait" );
			captured = true;
			return false;
		}
		// Both call theirs Extra : ours stays, and theirs gets a number.
		if ( strcmp(TestSkinName(), "Extra 2") ) {
			mp_log( "[AT] Characters : suggests \"%s\" beside our own Extra : WRONG.\n", TestSkinName() );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		InterlockedExchange( &g_menuKeys[MK_DOWN], 2 );
		break;
	case 6:
		InterlockedIncrement( &g_menuKeys[MK_ACCEPT] );
		break;
	case 7:
		if ( !g_players[other].characterPath ) return false;
		if ( !strstr(g_players[other].characterPath, "\\Extra 2.skin") ) {
			mp_log( "[AT] Characters : saved under another name : WRONG.\n" );
			InterlockedExchange( &g_autotestDone, 2 );
			return false;
		}
		InterlockedIncrement( &g_menuKeys[MK_BACK] );
		break;
	default:
		return true;
	}
	step++;
	last = elapsed;
	return false;
}

// The last thing : the same model twice, under two names. Sharing one says nothing of the other.
static bool TestSecondName( int side, uint32_t elapsed )
{
	static int  stage = 0;
	static bool ok = true;
	if ( side == 2 ) {   // The other one : it may never hear it.
		for ( const PlayerInfo& p : g_players ) if ( p.present && strstr( p.skinName, "Private" ) ) ok = false;
		if ( stage == 0 && elapsed > 4500 ) {
			stage = 1;
			mp_log( "[AT] Characters : the name of another copy isn't heard : %s\n", ok ? "ok" : "WRONG" );
		}
		return ok;
	}
	if ( stage == 0 && elapsed > 300 ) {
		ChooseCharacter( "OnlyHere" );
		ok = TestCopySkin( "Private copy" );
		TestShare();
		stage = 1;
	}
	if ( stage == 1 && elapsed > 1300 ) {
		if ( !SharingCharacter() ) ok = false;
		ChooseCharacter( "Private copy" );
		stage = 2;
	}
	if ( stage == 2 && elapsed > 3300 ) {
		if ( SharingCharacter() || strcmp( CharacterName(), "Private copy" ) ) ok = false;
		mp_log( "[AT] Characters : another copy of the shared skin isn't shared : %s\n", ok ? "ok" : "WRONG" );
		stage = 3;
	}
	return ok;
}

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
		{ "download", { "OnlyHere", "Robot" }, { 6640, 6640 }, { 6640, 6640 } },
		{ "exchange", { "Extra", "Extra" }, { 3880, 3880 }, { 3880, 3880 } },
		{ "back", { "Explorer", "Robot" }, { 3880, 6640 }, { 6640, 3880 } },
	};
	static bool failed = false;
	static bool watching = false;
	if ( !watching ) WatchNetwork( 0, 15 );   // After each button, the game's thread is in the network most of the time : they meet.
	watching = true;
	DWORD elapsed = now - g_phaseStart;
	if ( g_step > _countof(stages) ) {
		if ( !TestSecondName( side, elapsed ) ) failed = true;
		if ( elapsed > 5000 ) {
			ResetSharing();
			if ( TestDownloadsAllowed() ) failed = true;
			mp_log( "[AT] Characters : the skin page used the network %d time(s), %d clash(es) with the game's thread : %s\n",
				g_netDrawingUses, g_netClashes, g_netDrawingUses && !g_netClashes ? "ok" : "WRONG" );
			if ( !g_netDrawingUses || g_netClashes ) failed = true;
			InterlockedExchange( &g_autotestDone, failed ? 2 : 1 );
		}
		return;
	}

	int me = g_transport ? g_transport->PlayerId() : -1;
	int other = -1;
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		if ( i != me && g_players[i].present && g_peers[i].target && g_peers[i].puppet.beast ) other = i;
	}
	if ( elapsed > 110000 ) {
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
			bool download = !strcmp(stage.shot, "download");
			if ( download && !TestSharing(side, other, elapsed) ) return;
			bool exchange = !strcmp(stage.shot, "exchange");
			if ( exchange && !TestExchange(other, elapsed) ) return;
			int local = TestCharacterTriangles();
			int remote = TestRemoteTriangles( other );
			bool match = g_players[other].characterPath != 0;
			bool ok = local == stage.local[index] && remote == stage.remote[index] && match == (remote > 0);
			if ( elapsed < 3000 || (!ok && elapsed < (download || exchange ? 95000U : 10000U)) ) return;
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
