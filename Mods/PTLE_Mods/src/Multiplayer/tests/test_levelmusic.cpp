// The music tool (PTLE_MP_LEVELTEST=20, on The Drowned Sun) : what's chosen plays, is kept, and goes away
// again. PTLE_MP_ALLTRACKS=1 : then every track of the game's in turn, as somebody going through them would.

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelFile.h"
#include "levels/LevelMusic.h"
#include "levels/LevelObjects.h"

#include <stdio.h>

#ifdef PTLE_MP_EMBEDTESTS

static uint32_t Playing()
{
	return *(const uint32_t*) 0x910850;
}

// The first checkpoint in a mood with other music than the level's.
static const LevelFlag* ElsewhereIn( const CustomLevel& level, uint32_t* music )
{
	for ( const LevelFlag& flag : level.checkpoints )
		for ( size_t i = level.moods.size(); i-- > 0; ) {
			const LevelMood& mood = level.moods[i];
			if ( mood.waits >= 0 || !mood.box.Has( flag.position ) ) continue;
			if ( !mood.music || mood.music == level.music ) break;
			*music = mood.music;
			return &flag;
		}
	return 0;
}

void StepLevelMusic( EIHarry* harry, DWORD now )
{
	static const DWORD CHANGES_MS = 3000;     // It waits a second, then the one that plays fades out.
	static uint32_t chosen = 0, elsewhere = 0;
	static int track = 0;

	const DWORD elapsed = now - g_phaseStart;
	const CustomLevel* level = PlayingLevel();
	const LevelFlag* there = level ? ElsewhereIn( *level, &elsewhere ) : 0;
	if ( !there ) {
		Check( "a level with music", false );
		InterlockedExchange( &g_autotestDone, 2 );
		return;
	}
	if ( elapsed < CHANGES_MS ) return;

	MusicView view;
	switch ( g_step )
	{
	case 0:
		Check( "it's offered, and off", MusicToolOffered() && !GetMusicView( view ) );
		Check( "the level's own music", Playing() == level->music );
		SetMusicTool( MUSIC_TOOL_SHOWN );
		StepMusic( 1 );
		Check( "it knows where he is", GetMusicView( view ) && view.areas[view.here].anywhere && view.areas.size() == level->moods.size() + 1 );
		chosen = view.areas[view.here].chosen;
		Check( "another track", chosen && chosen != level->music );
		break;
	case 1:
		Check( "it plays", Playing() == chosen );
		RequestSnapshot( "music_1_start" );
		break;
	case 2:
		SetMusicTool( MUSIC_TOOL_OFF );
		break;
	case 3:
		Check( "off : the level's own again", Playing() == level->music );
		ForgetMusicAreas();                      // (As when it's loaded another time : they come from the file.)
		SetMusicTool( MUSIC_TOOL_CHOICES );
		break;
	case 4:
		Check( "kept", Playing() == chosen );
		SetMusicTool( MUSIC_TOOL_SHOWN );
		PutHarry( harry, *there );
		break;
	case 5:
		Check( "elsewhere nothing was chosen", Playing() == elsewhere && GetMusicView( view ) && !view.areas[view.here].chosen );
		RequestSnapshot( "music_2_elsewhere" );
		MusicToolKey( VK_OEM_4 );
		break;
	case 6:
		Check( "[ : the one before", GetMusicView( view ) && Playing() == view.areas[view.here].chosen && Playing() != elsewhere );
		MusicToolKey( VK_BACK );
		break;
	case 7:
		Check( "Backspace : the level's own", Playing() == elsewhere );
		if ( !GetEnvironmentVariableA( "PTLE_MP_ALLTRACKS", 0, 0 ) ) track = NumMusicTracks();
		else ChooseMusic( track );
		break;
	default:
		if ( track < NumMusicTracks() ) {
			if ( Playing() != GetMusicTrack( track ).crc ) {
				mp_log( "[AT] Track %d (%s) : %.8X plays.\n", track, GetMusicTrack( track ).name, Playing() );
				Check( "every track", false );
			}
			if ( ++track < NumMusicTracks() ) { ChooseMusic( track ); break; }
		}
		mp_log( "[AT] MUSIC : %d wrong.\n", g_wrong );
		InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
		return;
	}
	g_phaseStart = now;
	g_step++;
}

#endif // PTLE_MP_EMBEDTESTS
