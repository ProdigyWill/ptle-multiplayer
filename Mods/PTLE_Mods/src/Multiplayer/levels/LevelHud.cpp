#include "LevelHud.h"

#include "LevelRace.h"
#include "LevelRoom.h"
#include "Input.h"
#include "MenuPad.h"
#include "MenuPages.h"
#include "Multiplayer.h"

#include "overlay.h"
#include "ui.h"

#include <Windows.h>

#include <math.h>
#include <stdio.h>
#include <string.h>


static const uint32_t CARD_MS  = 12000;
static const int      GO_MS    = 1200;    // "Go!" stays this long.
static const uint32_t PLACE_MS = 5000;


bool InvitationCardShown()
{
	Invitation invitation;
	return LevelInvitation( invitation ) && invitation.age < CARD_MS;
}

static bool RaceShown( const RaceView& race )
{
	if ( !race.on ) return false;
	return race.toStart > -GO_MS || (race.myPlace && GetTickCount() - race.placedAt < PLACE_MS);
}

bool LevelHudShown()
{
	RaceView race;
	GetRace( race );
	return InvitationCardShown() || RaceShown( race );
}

// Fades in over its first moments and out over its last.
static float Fade( float age, float length )
{
	static const float IN_MS = 180.0F, OUT_MS = 600.0F;
	float alpha = (length - age) / OUT_MS;
	if ( alpha > age / IN_MS ) alpha = age / IN_MS;
	return alpha < 0.0F ? 0.0F : alpha > 1.0F ? 1.0F : alpha;
}

// Who, their level, and the key to join them.
static void DrawInvitation( float sw, float h, float listEnd )
{
	Invitation invitation;
	if ( !LevelInvitation( invitation ) || invitation.age >= CARD_MS ) return;

	char title[80], detail[128];
	sprintf_s( title, "%s invites you", PlayerName( invitation.player ) );
	const LevelState& level = invitation.level;
	sprintf_s( detail, level.author[0] ? "%s " OVERLAY_DOT " %s" : "%s", level.name, level.author );

	const float avatar = floorf( h * 1.05F ), pad = floorf( h * 0.8F ), ph = floorf( h * 3.5F );
	OverlaySetFont( FONT_BOLD );
	float textW = OverlayTextWidth( title );
	OverlaySetFont( FONT_SMALL );
	if ( OverlayTextWidth( detail ) > textW ) textW = OverlayTextWidth( detail );
	char button[80], keys[96] = "F1 : join";
	MenuButtonName( button );
	if ( g_padSeenAny && strcmp( button, "None" ) != 0 ) sprintf_s( keys, "F1 or %s : join", button );
	const float w = floorf( pad + 2.0F * avatar + pad + textW + 2.0F * pad + UiKeysWidth( keys ) + pad );
	const float x = listEnd > 0.0F ? floorf( sw - w - h ) : floorf( (sw - w) * 0.5F );
	const float y = floorf( listEnd > 0.0F ? listEnd + h * 0.5F : h * 1.2F ), mid = floorf( y + ph * 0.5F );

	OverlaySetAlpha( Fade( (float) invitation.age, (float) CARD_MS ) );
	UiPanel( x, y, w, ph, floorf( h * 0.7F ), true );
	UiAvatar( x + pad + avatar, mid, avatar, invitation.player, PlayerName( invitation.player ) );
	const float textX = x + 2.0F * pad + 2.0F * avatar;
	OverlaySetFont( FONT_BOLD );
	OverlayTextMid( textX, floorf( mid - h * 0.62F ), title, UI_TEXT );
	OverlaySetFont( FONT_SMALL );
	OverlayTextMid( textX, floorf( mid + h * 0.68F ), detail, UI_TEXT_DIM );
	UiKeys( x + w - pad - UiKeysWidth( keys ), mid, keys, UI_TEXT_DIM );
	OverlaySetFont( FONT_BODY );
	OverlaySetAlpha( 1.0F );
}

static void DrawCentred( float sw, float y, int font, const char* text, uint32_t color )
{
	OverlaySetFont( font );
	OverlayText( floorf( (sw - OverlayTextWidth( text )) * 0.5F ), floorf( y ), text, color );
	OverlaySetFont( FONT_BODY );
}

static void DrawRace( const RaceView& race, float sw, float sh, float h )
{
	const float top = sh * 0.2F;
	if ( race.toStart > 3000 ) {
		DrawCentred( sw, top + h * 2.0F, FONT_TITLE, "Get ready", UI_TEXT );
	}
	else if ( race.toStart > -GO_MS ) {
		char count[8] = "Go!";
		if ( race.toStart > 0 ) sprintf_s( count, "%d", (race.toStart + 999) / 1000 );
		else OverlaySetAlpha( Fade( 1000.0F - race.toStart, 1000.0F + GO_MS ) );
		DrawCentred( sw, top, FONT_HUGE, count, race.toStart > 0 ? UI_TEXT : UI_GOOD );
	}
	else if ( race.myPlace ) {
		OverlaySetAlpha( Fade( (float) (GetTickCount() - race.placedAt), (float) PLACE_MS ) );
		DrawCentred( sw, top, FONT_TITLE, "You finished", UI_TEXT );
		DrawCentred( sw, top + h * 1.4F, FONT_HUGE, PlaceName( race.myPlace ), UI_ACCENT );
	}
	OverlaySetAlpha( 1.0F );
}

void DrawLevelHud( float sw, float sh, float h, float listEnd )
{
	RaceView race;
	GetRace( race );

	// Whoever is in the menu when a race begins has to see it.
	static uint64_t begun = 0;
	if ( race.on && race.startsAt != begun && race.toStart > 0 ) SetMenuOpen( false );
	begun = race.startsAt;

	if ( g_menu.IsOpen() ) return;
	DrawInvitation( sw, h, listEnd );
	if ( RaceShown( race ) ) DrawRace( race, sw, sh, h );
}
