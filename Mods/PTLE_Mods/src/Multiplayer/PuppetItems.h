#pragma once

#include "Multiplayer.h"


// Held items : which one Harry holds, where his game drew it (sent in the snapshot),
// and the same item drawn on the puppets as their player's game drew it.

// EInstance flags (offset 0x2C).
static const uint32_t INSTANCE_VISIBLE = 0x1;

int GetHeldItem( EIHarry* harry );

	/// Hides the puppet's own pickaxes : it shows its player's item instead.
void ApplyPuppetItem( EIEvilHarryP* p );

	/// Draws the item the puppet's snapshot says Harry drew, if it is "slot".
void DrawPuppetItem( Peer* peer, int slot, void* context, void* arg );

void KeepUndrawnItem( EIHarry* harry );
void InstallItemDrawHooks();


#ifdef PTLE_MP_EMBEDTESTS   // For the tests (tests/).

extern ItemStruct* ITEM_TABLE;

EItemBase* GetItemObject( int index );

extern int g_puppetItemDraws;   // For the autotest.
extern int g_aimItemDraws;
extern int g_copyDrawsAlone;   // For the autotest : copies drawn while Harry draws no item.

#endif
