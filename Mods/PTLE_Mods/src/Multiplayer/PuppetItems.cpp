#include "PuppetItems.h"

#include "PuppetAnims.h"
#include "Multiplayer.h"
#include "Network.h"
#include "tests.h"

#include "net/snapshot.h"
#include "util/MatrixUtils.h"

#include "gizmod/Gizmod.h"
#include "gizmod/item/InventoryItem.h"
#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/EItemRaft.h"
#include "ptle/EItemBase.h"
#include "utils/func.h"

#include <Windows.h>

#include <string.h>


ItemStruct* ITEM_TABLE = (ItemStruct*) 0x8EEB90;
static const int NUM_ITEMS = 9;

EItemBase* GetItemObject( int index ) { return ITEM_TABLE[index].m_object; }

int GetHeldItem( EIHarry* harry )
{
	EInventory* inv = harry->m_inventory;
	if ( !inv ) return -1;

	EItemBase* held = inv->m_itemInHandNext;
	if ( !held ) return -1;

	for ( int i = 0; i < NUM_ITEMS; i++ )
		if ( GetItemObject(i) == held ) return i;
	return -1;
}

static inline void ShowModel( EInstance* model, bool show )
{
	uint32_t flags = model->m_flags;
	model->m_flags = show ? (flags | INSTANCE_VISIBLE) : (flags & ~INSTANCE_VISIBLE);
}

void ApplyPuppetItem( EIEvilHarryP* p )
{
	if ( p->m_pickaxeModel0 ) ShowModel( p->m_pickaxeModel0, false );
	if ( p->m_pickaxeModel1 ) ShowModel( p->m_pickaxeModel1, false );
}

// Items draw themselves (vtable slot 4 : (context, arg)) while out (item state
// +0x70 is 2-4, byte +0x91 set; the raft also needs byte +0x108), including while
// Harry takes them out and puts them away : most with their own matrix at +0x30;
// the animated ones (sling, shield, raft) with their bones; the pickaxes on Harry's
// hand matrices.
//
// Each time one draws for Harry, the latest snapshot notes where, relative to his
// transform. Since the puppet shows the same pose, the puppet's render then draws
// the item there relative to the puppet's transform, with those fields forced for
// the duration of the call.
typedef void (__thiscall *ItemDrawFunc)( void* item, void* context, void* arg );
static const uint32_t ITEM_SLOT_DRAW = 4 * 4;
static Matrix4f g_puppetItemPose[MAX_ITEM_BONES];     // The copy's bones (static : 16-byte aligned).

// "anim" : offset of the item's animated model (an EAnimController), 0 if none.
// "shown" : a byte its draw needs set (cleared as soon as Harry's is put away, so
// the copy forces it), 0 if none. (The raft's is "inflated" : without it, its draw
// only poses it.)
// The stink bomb isn't in the wheel menu, but costs nothing to cover.
static const struct { int item; uint32_t vtable; uint32_t anim; uint32_t shown; } DRAWN_ITEMS[] = {
	{ InventoryItem::TORCH,      0x89A200, 0,    0     },
	{ InventoryItem::TNT,        0x89A160, 0,    0     },
	{ InventoryItem::RAFT,       0x8949B0, 0xA4, 0x108 },
	{ InventoryItem::SLING,      0x8971D0, 0xA0, 0x104 },
	{ InventoryItem::SHIELD,     0x896F90, 0xA4, 0x108 },
	{ InventoryItem::GAS_MASK,   0x87CAD8, 0,    0     },
	{ InventoryItem::CANTEEN,    0x86DCB0, 0,    0     },
	{ InventoryItem::STINK_BOMB, 0x8994B8, 0,    0     },
	{ InventoryItem::PICKAXES,   0x88ED70, 0,    0     },
};
static const int NUM_DRAWN_ITEMS = sizeof(DRAWN_ITEMS) / sizeof(DRAWN_ITEMS[0]);
static_assert( NUM_DRAWN_ITEMS == NUM_ITEM_SLOTS, "DecodeSnapshot checks the slot against NUM_ITEM_SLOTS" );
static ItemDrawFunc g_origItemDraw[NUM_DRAWN_ITEMS];

int g_puppetItemDraws = 0;            // For the autotest.
int g_aimItemDraws = 0;
int g_copyDrawsAlone = 0;             // For the autotest : copies drawn while Harry draws no item.
static DWORD g_harryItemDrawTime = 0;

static void NoteHarryItemDraw( int slot, EItemBase* item )
{
	EIHarry* owner = item->m_harry;
	PlayerSnapshot* s = LatestSnapshot();
	if ( !owner || owner != Gizmod::getHarry() || !s ) return;
	// Until it has inflated, the raft's draw only poses it (something else shows it).
	if ( DRAWN_ITEMS[slot].item == InventoryItem::RAFT && !((EItemRaft*) item)->m_inflated ) return;
	Matrix4f inverse;
	if ( !MatInverseAffine( owner->m_transformMatrix, &inverse ) ) return;

	s->itemBones = 0;
	if ( DRAWN_ITEMS[slot].anim ) {
		int bones = 0;
		Matrix4f* pose = GetPose( (EAnimController*) ((uint8_t*) item + DRAWN_ITEMS[slot].anim), &bones );
		static bool logged[NUM_DRAWN_ITEMS] = { false, };
		if ( !logged[slot] ) {
			mp_log( "[MP] Item %d's animated model has %d bones.\n", DRAWN_ITEMS[slot].item, bones );
			logged[slot] = true;
		}
		if ( !pose || bones <= 0 || bones > MAX_ITEM_BONES ) return;
		MatsMul( pose, bones, inverse, s->itemPose );   // Posed by the draw that just ran.
		s->itemBones = bones;
	}
	Matrix4f world;
	CopyMatrix( world, item->m_matrix );
	MatMul( world, inverse, &s->itemLocal );
	s->itemState = item->m_state;
	s->drawnSlot = slot;
	g_harryItemDrawTime = GetTickCount();
}

// The game doesn't draw Harry's item when it doesn't need to (on the raft beside a
// wall, the camera goes into his head : the raft isn't drawn), but it's still out :
// the others kept seeing his raft vanish. While the item last drawn is still out,
// a frame without its draw sends it as it was last drawn (relative to Harry).
static struct { int slot; int itemState; int itemBones; Matrix4f itemLocal; Matrix4f itemPose[MAX_ITEM_BONES]; } g_lastItemDraw = { -1 };

void KeepUndrawnItem( EIHarry* harry )          // On the snapshot about to be sent.
{
	if ( !g_haveLocal ) return;
	PlayerSnapshot& s = g_local;
	if ( s.drawnSlot >= 0 ) {   // Drawn : noted.
		g_lastItemDraw.slot = s.drawnSlot;
		g_lastItemDraw.itemState = s.itemState;
		g_lastItemDraw.itemBones = s.itemBones;
		g_lastItemDraw.itemLocal = s.itemLocal;
		if ( s.itemBones > 0 ) memcpy( g_lastItemDraw.itemPose, s.itemPose, s.itemBones * sizeof(Matrix4f) );
		return;
	}
	int slot = g_lastItemDraw.slot;
	if ( slot < 0 ) return;
	int index = DRAWN_ITEMS[slot].item;
	EItemBase* item = GetItemObject( index );
	if ( !item || GetHeldItem(harry) != index || item->m_state != 3 ) { g_lastItemDraw.slot = -1; return; }   // Put away.
	s.drawnSlot = slot;
	s.itemState = g_lastItemDraw.itemState;
	s.itemBones = g_lastItemDraw.itemBones;
	s.itemLocal = g_lastItemDraw.itemLocal;
	if ( s.itemBones > 0 ) memcpy( s.itemPose, g_lastItemDraw.itemPose, s.itemBones * sizeof(Matrix4f) );
	static DWORD lastLog = 0;
	if ( GetTickCount() - lastLog > 5000 ) {
		lastLog = GetTickCount();
		mp_log( "[MP] Harry's item %d is out but wasn't drawn (camera in his head?) : sent as last drawn.\n", index );
	}
}

// Swaps a Matrix4f field (maybe not 16-byte aligned) for "m * base", keeping the old one.
static void SwapMatrix( void* field, const Matrix4f& m, const Matrix4f& base, Matrix4f* saved )
{
	Matrix4f world;
	MatMul( m, base, &world );
	memcpy( saved, field, sizeof(Matrix4f) );
	memcpy( field, &world, sizeof(Matrix4f) );
}

// Draws item slot "slot" as snapshot "t" saw it, relative to "base" instead of
// Harry's transform, whatever state Harry's item is in now.
static void DrawItemAt( int slot, const PlayerSnapshot* t, const Matrix4f& base, void* context, void* arg )
{
	int index = DRAWN_ITEMS[slot].item;
	EItemBase* item = GetItemObject( index );
	EIHarry* harry = Gizmod::getHarry();
	if ( !item || !harry ) return;

	// Animated items : the snapshot's bones, marked posed so the draw keeps them.
	EAnimController* anim = (EAnimController*) (DRAWN_ITEMS[slot].anim ? (uint8_t*) item + DRAWN_ITEMS[slot].anim : 0);
	Matrix4f* harryPose = 0;
	uint32_t stamp = 0;
	if ( anim ) {
		int bones = 0;
		harryPose = GetPose( anim, &bones );   // (None yet if Harry never took his out : the copy brings its own.)
		if ( !t->itemBones || bones != t->itemBones ) return;
		MatsMul( t->itemPose, bones, base, g_puppetItemPose );
		stamp = anim->m_frameStamp;
		anim->m_pose = g_puppetItemPose;
		anim->m_frameStamp = *RENDER_FRAME;
	}

	Matrix4f savedMatrix, savedRight, savedLeft;
	SwapMatrix( &item->m_matrix, t->itemLocal, base, &savedMatrix );
	bool hands = index == InventoryItem::PICKAXES;   // They draw on Harry's hands.
	if ( hands ) {
		SwapMatrix( &harry->m_matRHandHold, t->handR, base, &savedRight );
		SwapMatrix( &harry->m_matLHand, t->handL, base, &savedLeft );
	}
	int savedState = item->m_state;
	bool savedActive = item->m_active;
	uint32_t shown = DRAWN_ITEMS[slot].shown;
	bool savedShown = shown ? FIELD(item, bool, shown) : false;
	item->m_state = t->itemState;
	item->m_active = true;
	if ( shown ) FIELD(item, bool, shown) = true;

	g_origItemDraw[slot]( item, context, arg );
	g_puppetItemDraws++;
	if ( GetTickCount() - g_harryItemDrawTime > 150 ) g_copyDrawsAlone++;

	if ( shown ) FIELD(item, bool, shown) = savedShown;
	item->m_active = savedActive;
	item->m_state = savedState;
	if ( hands ) {
		CopyMatrix( harry->m_matLHand, savedLeft );
		CopyMatrix( harry->m_matRHandHold, savedRight );
	}
	CopyMatrix( item->m_matrix, savedMatrix );
	if ( anim ) {
		anim->m_pose = harryPose;
		anim->m_frameStamp = stamp;
	}
}

// Draws the item the puppet's snapshot says Harry drew, if it is "slot".
void DrawPuppetItem( Peer* peer, int slot, void* context, void* arg )
{
	if ( !peer->puppet.beast ) return;
	const PlayerSnapshot* t = GetPuppetTarget( peer );
	if ( !t || t->drawnSlot != slot ) return;
	DrawItemAt( slot, t, peer->puppet.beast->m_transformMatrix, context, arg );
}

// The copies are drawn by the puppets' render (the raft's too : it used to be drawn
// right after Harry's own raft, so the other players' rafts vanished whenever Harry
// put his away).
#define ITEM_DRAW_HOOK( n ) \
	static void __fastcall ItemDraw_Hook##n( EItemBase* item, void*, void* context, void* arg ) \
	{ \
		if ( TestHidesHarryItem(item) ) return; \
		g_origItemDraw[n]( item, context, arg ); \
		NoteHarryItemDraw( n, item ); \
	}
ITEM_DRAW_HOOK( 0 )
ITEM_DRAW_HOOK( 1 )
ITEM_DRAW_HOOK( 2 )
ITEM_DRAW_HOOK( 3 )
ITEM_DRAW_HOOK( 4 )
ITEM_DRAW_HOOK( 5 )
ITEM_DRAW_HOOK( 6 )
ITEM_DRAW_HOOK( 7 )
ITEM_DRAW_HOOK( 8 )
static void* const ITEM_DRAW_HOOKS[] = {
	&ItemDraw_Hook0, &ItemDraw_Hook1, &ItemDraw_Hook2, &ItemDraw_Hook3, &ItemDraw_Hook4,
	&ItemDraw_Hook5, &ItemDraw_Hook6, &ItemDraw_Hook7, &ItemDraw_Hook8,
};
static_assert( sizeof(ITEM_DRAW_HOOKS) / sizeof(ITEM_DRAW_HOOKS[0]) == NUM_DRAWN_ITEMS, "one hook per drawn item" );


void InstallItemDrawHooks()
{
	for ( int i = 0; i < NUM_DRAWN_ITEMS; i++ ) {
		const uint32_t slot = DRAWN_ITEMS[i].vtable + ITEM_SLOT_DRAW;
		g_origItemDraw[i] = injector::ReadMemory<ItemDrawFunc>( slot );
		injector::WriteMemory( slot, ITEM_DRAW_HOOKS[i] );
	}
}
