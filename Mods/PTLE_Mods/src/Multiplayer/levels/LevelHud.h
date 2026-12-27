#pragma once


// What custom levels put on the screen while playing : an invitation to join one, a race's
// countdown, and where we finished. Drawn with the overlay (Render.cpp's DrawOverlay).

	/// Is there anything ?
bool LevelHudShown();

	/// listEnd : where the player list ends (0 : it isn't shown). The invitation goes under it.
void DrawLevelHud( float sw, float sh, float h, float listEnd );

	/// The invitation is up, with its "F1 : join" (the menu then opens on the levels' page).
bool InvitationCardShown();
