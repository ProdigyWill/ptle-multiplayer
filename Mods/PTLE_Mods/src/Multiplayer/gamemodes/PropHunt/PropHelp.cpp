#include "PropHelp.h"

#include "Disguises.h"
#include "Placement.h"
#include "PropHunt.h"

#include "Input.h"
#include "MenuPages.h"
#include "Network.h"

#include "overlay.h"
#include "ui.h"

#include <Windows.h>

#include <math.h>
#include <stdio.h>


static const int   MAX_ROWS = 3;
static const DWORD SHOWN_MS = 14000, GONE_MS = 500;   // Not drawn for this long (the menu, a load) : it starts again.
static const float IN_MS = 200.0F, OUT_MS = 800.0F;

// What the player has done since the game started.
static bool g_disguised = false, g_locked = false, g_placed = false;

// What's worth saying now, a "keys : what" each. Returns how many. (The arrows are the d-pad's
// on a controller, as in most games : the user's choice. A stick is called one.)
static int HelpRows( char (&rows)[MAX_ROWS][96] )
{
	char hold[40];
	const bool pad = PhUsesController();
	if ( pad ) ButtonShortName( g_swapButton, hold );
	else strcpy_s( hold, KeyName( g_swapKey ) );

	int count = 0;
	if ( !g_phLocked ) {
		if ( !g_disguised && NumDisguises( ShownLevel() ) )
			sprintf_s( rows[count++], "%s + " OVERLAY_LEFT " " OVERLAY_RIGHT " : choose a disguise", hold );
		if ( !g_locked )
			sprintf_s( rows[count++], "%s + " OVERLAY_UP " : lock yourself in place", hold );
	}
	else if ( !g_placed && g_phDisguise != NO_DISGUISE ) {
		strcpy_s( rows[count++], OVERLAY_LEFT " " OVERLAY_RIGHT " : turn it" );
		strcpy_s( rows[count++], OVERLAY_UP " " OVERLAY_DOWN " : raise or lower it" );
		sprintf_s( rows[count++], pad ? "%s + left stick : move it a little" : "%s + walk : move it a little", hold );
	}
	return count;
}

#ifdef PTLE_MP_EMBEDTESTS
// The first of them now.
const char* TestPropHelp()
{
	static char rows[MAX_ROWS][96];
	return HelpRows( rows ) ? rows[0] : "";
}
#endif

static void NoteWhatIsKnown()
{
	const PropPlacement& p = PhMyPlacement();
	g_disguised |= g_phDisguise != NO_DISGUISE;
	g_locked    |= g_phLocked;
	g_placed    |= p.turned || p.x != 0.0F || p.y != 0.0F || p.z != 0.0F;
}

void DrawPropHelp( float x, float y, float h )
{
	static int   shown = 0;               // How many rows, the last time...
	static DWORD since = 0, drawnAt = 0;  // ...since when, and when that was.

	NoteWhatIsKnown();
	char rows[MAX_ROWS][96];
	const int   count = HelpRows( rows );
	const DWORD now   = GetTickCount();
	if ( count != shown || now - drawnAt > GONE_MS ) since = now;
	shown   = count;
	drawnAt = now;
	const float age = (float) (now - since);
	if ( !count || age >= SHOWN_MS ) return;

	float width = 0.0F;
	for ( int i = 0; i < count; i++ ) width = fmaxf( width, UiKeysWidth( rows[i] ) );
	const float pad = floorf( h * 0.6F ), rowH = floorf( h * 1.55F );
	OverlaySetAlpha( fminf( 1.0F, fminf( age / IN_MS, (SHOWN_MS - age) / OUT_MS ) ) );
	UiPanel( x, y, floorf( width + 2.0F * pad ), count * rowH + pad, floorf( h * 0.6F ), true );
	for ( int i = 0; i < count; i++ )
		UiKeys( x + pad, floorf( y + pad * 0.5F + (i + 0.5F) * rowH ), rows[i], UI_TEXT );
	OverlaySetAlpha( 1.0F );
	OverlaySetFont( FONT_BODY );
}
