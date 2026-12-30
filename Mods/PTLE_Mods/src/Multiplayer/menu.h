#pragma once

// The in-game menu (F1) : a panel with the pages down the left and the current
// page on the right, its rows grouped in cards, driven by the keyboard and the
// mouse. Drawn with the overlay, in the look of ui.h.
//
// It is rebuilt every frame from the code that owns the settings ("immediate
// mode") : between Begin and End, each page is declared with Page(), and if that
// returns true (it's the one showing) its rows are declared in order. A row that
// edits a value returns true on the frame the player changed it :
//
//     menu.Begin( input, w, h, textHeight, "Multiplayer", "0.3.7", "3 players", UI_GOOD );
//     if ( menu.Page( "Display", "How the others look on screen." ) ) {
//         if ( menu.Toggle( "Name tags", &showTags, "Names above the other players." ) ) Save();
//     }
//     menu.End();
//
// Adding a setting is one line where its value lives; adding a page is one Page().

#include "ui.h"

#include <stddef.h>
#include <stdint.h>


// What the player did since the last frame.
struct MenuInput
{
	int up, down, left, right;     // Presses (with key repeat).
	int accept, back;              // Enter, Esc.
	int nextPage, prevPage;        // Tab, Shift + Tab.
	int del;                       // Delete.
	int pageUp, pageDown;          // Page Up, Page Down (with key repeat).
	int shiftLeft, shiftRight;     // Shift + Left / Right (not in left, right).
	float mouseX, mouseY;          // Overlay pixels.
	bool mouseInside;              // Over the game's image.
	bool mouseDown;                // Left button held.
	bool mouseClicked;             // Left button went down this frame.
	bool mouseMoved;
	int wheel;                     // Mouse wheel notches (up : positive).
	const char* typed;             // Characters typed since the last frame ('\b' : Backspace; may be 0).
	const char* pasted;            // The clipboard's text, on Ctrl + V (may be 0).
	bool copy;                     // Ctrl + C.
};

class Menu
{
public:
	// Text colors for the rows that take one.
	static const uint32_t WHITE = UI_TEXT, DIM = UI_TEXT_DIM, GOLD = UI_ACCENT, GREEN = UI_GOOD;

	bool IsOpen() const { return m_open; }
	int CurrentPage() const { return m_page; }
	int CurrentRow() const { return m_row; }   // Among the page's selectable rows.
	// The page list has the keys : Up and Down go through the pages, Right or Enter goes into
	// one. With a controller, back comes here from a page, and closes the menu from here.
	bool OnPageList() const { return m_onPageList; }
	// Where a page's tab (or a group's heading) was drawn last frame, for the tests to
	// click; false : not shown (in a closed group).
	bool TabCenter( int page, float* x, float* y ) const { return Center( page >= 0 && page < MAX_PAGES ? m_tabY[page] : -1.0F, x, y ); }
	bool GroupCenter( int group, float* x, float* y ) const { return Center( group >= 0 && group < MAX_GROUPS ? m_groupY[group] : -1.0F, x, y ); }
	// A page's (or a group's) place in the list, by its name, for the tests (-1 : none).
	int PageIndex( const char* name ) const { return IndexOf( m_pageNames, MAX_PAGES, name ); }
	int GroupIndex( const char* name ) const { return IndexOf( m_groupNames, MAX_GROUPS, name ); }
	bool GroupOpen( int group ) const { return group >= 0 && group < MAX_GROUPS && m_groupShown[group]; }
	// Where a selectable row of the current page was drawn last frame, for the tests to
	// click; false : not shown.
	bool RowCenter( int row, float* x, float* y ) const
	{
		if ( row < 0 || row >= MAX_ANIMS || m_rowY[row] <= 0.0F ) return false;
		*x = m_body.x + m_body.w * 0.5F;
		*y = m_rowY[row];
		return true;
	}
	// Where the last List was drawn, for the tests to point at; false : none yet.
	bool ListItem( int item, float* x, float* y ) const   // (Counted from the first one showing.)
	{
		*x = m_list.x + m_list.w * 0.4F;
		*y = m_list.y + m_h * 1.5F * (item + 0.5F);
		return *y < m_list.y + m_list.h;
	}
	bool ListCenter( float* x, float* y ) const
	{
		*x = m_list.x + m_list.w * 0.5F;
		*y = m_list.y + m_list.h * 0.5F;
		return m_list.h > 0.0F;
	}
	// How much of the current page is still below what's shown (pixels; 0 : its end shows).
	float BelowView() const { return m_scrollMax - m_scrollTo; }
	// onPageList : the page list has the keys first (a controller's way in).
	void Open( bool onPageList = false );
	void Close();
	// Shows this page from the next frame on (its name, as given to Page).
	void GoTo( const char* page ) { m_goTo = page; }

	// Narrow : the menu keeps to the left of the screen (the game shows at the right). Before Begin.
	void SetNarrow( bool narrow ) { m_narrow = narrow; }

	// The menu is used with a controller : the footer names its buttons, by what they do in
	// the game (which ones they are is the player's choice). Before Begin.
	void SetPad( bool pad ) { m_byPad = pad; }

	// title, version : at the top left. status : at the top right, after a dot of
	// statusColor (may be 0).
	void Begin( const MenuInput& input, float screenW, float screenH, float textHeight, const char* title, const char* version,
		const char* status, uint32_t statusColor );

	// Declares a page. True : it's the current one, declare its rows now.
	// description : a line under its title (may be 0). icon : beside its tab (UiIcon).
	bool Page( const char* name, const char* description = 0, int icon = ICON_NONE );
	// A heading in the page list with pages under it, declared between Group and
	// EndGroup. Clicking it shows them and opens the first; it stays open while one of
	// them is showing. Tab goes through them all the same.
	void Group( const char* name, int icon = ICON_NONE );
	void EndGroup();

	// Select a row when switching between a page and its confirmation.
	void FocusRow( int row ) { m_row = row; m_onPageList = false; m_snap = m_follow = true; }
	void FocusNextRow() { FocusRow( m_declSelectable ); }

	// Rows that only show something. A long right side is cut short ("...") rather
	// than run into the left.
	void Progress( const char* label, int percent );
	void Notice( const char* title, const char* message );
	void Info( const char* left, const char* right, uint32_t color = WHITE );
	// A key and what it does : the key drawn as a key, at the right.
	void Shortcut( const char* label, const char* key );
	// A player : their avatar (in PlayerColor( id )), their name, a tag after it (may
	// be 0 : "You", a version...) and a line under it; a note at the right (may be 0).
	void Person( int id, const char* name, const char* tag, uint32_t tagColor, const char* detail, const char* note );
	// A section's title over the rows that follow it, which are grouped in a card.
	// columns : the titles of a table's columns, at the card's top.
	void Section( const char* title, const char* const* columns = 0, int count = 0 );
	// A table : where its columns start (fractions of the row's width; the last
	// column is put against the right edge), then its rows, closer together than
	// the settings and not selectable. A cell too long for its column is cut short.
	void Columns( const float* at, int count );
	void TableRow( const char* const* cells, int count, uint32_t color = WHITE );

	// Rows the player can change (true : changed this frame). hint : shown at the
	// bottom while the row is selected (may be 0).
	bool Toggle( const char* label, bool* value, const char* hint = 0 );
	bool Choice( const char* label, int* index, const char* const* names, int count, const char* hint = 0 );
	bool Slider( const char* label, int* value, int min, int max, int step, const char* hint = 0 );
	bool Swatches( const char* label, int* index, const uint32_t* colors, int count, const char* hint = 0 );
	// danger : it loses something (reset, delete) : in red.
	bool Action( const char* label, const char* hint = 0, bool danger = false );
	// A compact player row. A hint makes the status an action.
	bool PlayerStatus( int id, const char* name, const char* status, uint32_t color, const char* hint = 0 );
	// A row with a value at the right; Enter or a click : true (e.g. "press a key to use").
	// waiting : the value is being chosen (it pulses).
	bool Button( const char* label, const char* value, const char* hint = 0, bool waiting = false );
	// A colour : a swatch of it and its hex code. Enter : type a hex code or R, G, B
	// (Enter again sets it, Esc gives up); Ctrl + V pastes one; Ctrl + C copies it.
	bool Colour( const char* label, uint8_t rgb[3], const char* hint = 0 );

	// Type a replacement from scratch. Returns it only when Enter confirms it.
	const char* NameField( const char* label, const char* current, const char* hint );
	// Text typed in place : Enter (or a click) starts typing, Enter or Esc stops. True
	// as it changes. placeholder : shown while it's empty (may be 0).
	bool TextField( const char* label, char* text, int size, const char* placeholder = 0, const char* hint = 0 );
	// Eight slots round a ring (a wheel's), the first at the top, clockwise; names[i] 0 :
	// empty. Left / Right move *cursor round it. Returns what the player asked for :
	// Enter or a click, choose the slot's content; Delete, empty it; Shift + Left / Right,
	// move it round (*cursor moved with it, *swapFrom where it was).
	enum { RING_NONE, RING_CHOOSE, RING_CLEAR, RING_SWAP };
	int Ring( const char* const* names, int* cursor, const char* centre, int* swapFrom, const char* hint = 0 );
	// A list scrolling through visible rows. While it's selected, Up / Down go through it
	// (out of it at its ends), Page Up / Down by pages; the mouse wheel over it scrolls it.
	// True : *cursor chosen (Enter, a click).
	bool List( const char* const* names, const char* const* tags, int count, int* cursor, int* scroll, int visible, const char* hint = 0 );
	// Esc, this frame : taken by the page (back out of something), the menu stays open.
	bool Back();
	// The footer's keys, this frame (0 : the usual) : "Enter : choose    Esc : back".
	// padKeys : the same for a controller (0 : keys).
	void SetKeys( const char* keys, const char* padKeys = 0 ) { m_keys = m_byPad ? (padKeys ? padKeys : keys) : keys; }

	// Text for the clipboard (Ctrl + C on a row that has some), this frame; 0 : none.
	const char* CopyText() const { return m_copy[0] ? m_copy : 0; }
	bool IsTyping() const { return m_open && m_editing; }

	// Draws the footer. The menu closes itself on Esc (IsOpen then says so).
	void End();

private:
	static const int MAX_PAGES = 16, MAX_GROUPS = 4, MAX_COLUMNS = 6, MAX_ANIMS = 64;
	struct Rect { float x, y, w, h; };
	bool Center( float y, float* outX, float* outY ) const
	{
		*outX = m_tabs.x + m_tabs.w * 0.5F;
		*outY = y;
		return y > 0.0F;
	}
	static int IndexOf( const char* const* names, int count, const char* name );
	Rect NextTab();
	void DrawTab( const Rect& tab, const char* name, int icon, bool current, bool child );
	// Starts a row the player can select (height 0 : a row's; highlight : drawn when
	// selected); true : it's the selected one.
	bool Selectable( const char* hint, Rect* row, bool* clicked, float height = 0.0F, bool highlight = true );
	Rect NextRow( float height = 0.0F );   // (0 : a row's height.) Inside the card, which it opens if none is.
	void OpenCard();
	void CloseCard();
	// The mouse is over it (a page's rows : where the page shows them).
	bool Hit( const Rect& r ) const;
	void ShowPage( int page );            // (-1 : none.)
	void PageListKeys();
	void ScrollBy( float pixels );
	void MoveScroll();                    // The wheel and Page Up / Down, then a part of the way there.
	void KeepRowInView();                 // After scrolling, and before the selected row gets its keys.
	void EndRows();                       // The current page is all declared : how long it is, and its scroll bar.
	void Label( const Rect& row, const char* label, uint32_t color = WHITE );
	float Ease( int index, float target );   // A value easing towards target (an animation), per selectable row.
	void DrawHint();
	void DrawFooter();

	bool m_open = false;
	const char* m_goTo = 0;               // GoTo's page, until it's declared.
	int m_page = 0, m_row = 0;            // Current page; selected row among its selectable ones.
	int m_pageCount = 0, m_rowCount = 0;  // As declared last frame.
	bool m_onPageList = false;

	// This frame.
	MenuInput m_in;
	float m_h, m_rowH, m_pad, m_inset;
	Rect m_panel, m_tabs, m_body, m_hintArea, m_foot;
	float m_titleX, m_titleY;
	Rect m_list = { 0, 0, 0, 0 };         // The last List's.
	int m_declPage, m_declSelectable, m_declTab, m_declGroup;
	float m_declY;                        // Where the next row goes, below the body's top.
	bool m_onPage = false;                // Its rows are being declared.
	int m_group = -1;                     // The group being declared (-1 : none).
	// A page longer than the body scrolls : the selected row always shows.
	float m_scroll = 0.0F, m_scrollTo = 0.0F;   // Where it is, on its way to where it's going (pixels).
	float m_scrollMax = 0.0F;             // As far as it goes (last frame's; 0 : it all fits).
	float m_offset = 0.0F;                // m_scroll in whole pixels : the rows are drawn this much higher.
	bool m_follow = false;                // Another row was selected with the keys : bring it into view.
	bool m_scrolled = false;              // The page was scrolled : if the selected row went out of view, another is selected.
	int m_firstInView = -1, m_lastInView = -1;   // The selectable rows in view (-1 : none).
	bool m_rowInView = true;              // The selected one is among them (last frame's, for its keys).
	bool m_listShown = false;             // A List was declared (it takes the wheel over it).
	bool m_cardOpen = false;              // Rows are going into a card.
	size_t m_cardMark = 0;                // Where its drawing began (its background goes behind).
	float m_cardTop = 0.0F;
	int m_cardRows = 0;
	float m_dt = 0.0F;                    // Seconds since the last frame (animations).
	unsigned long m_lastTick = 0, m_openedAt = 0;
	bool m_snap = true;                   // Animations jump to where they're going (a new page).

	// The selected row's highlight, gliding from row to row.
	Rect m_sel = { 0, 0, 0, 0 };
	float m_anim[MAX_ANIMS];
	float m_rowY[MAX_ANIMS] = { 0, }, m_nextRowY[MAX_ANIMS] = { 0, };   // Each selectable row's middle (0 : not shown).

	// The page list, as drawn last frame (and this one's, as it's declared) : each tab's
	// middle (0 : not shown) and the groups.
	float m_tabY[MAX_PAGES] = { 0, }, m_groupY[MAX_GROUPS] = { 0, };
	float m_nextTabY[MAX_PAGES] = { 0, }, m_nextGroupY[MAX_GROUPS] = { 0, };
	const char* m_pageNames[MAX_PAGES] = { 0, };
	const char* m_groupNames[MAX_GROUPS] = { 0, };
	bool m_groupOpened[MAX_GROUPS] = { false, };   // Opened by a click (and not closed since).
	bool m_groupShown[MAX_GROUPS] = { false, };    // Showing its pages this frame.
	int m_groupFirst[MAX_GROUPS] = { 0, }, m_groupCount[MAX_GROUPS] = { 0, };
	float m_columns[MAX_COLUMNS];
	int m_columnCount = 0;
	const char* m_hint;
	char m_hintText[400];                 // A copy : a page may build its hint in a buffer of its own, gone by End.
	bool m_editing = false;               // Typing into a text or color field.
	bool m_editDrawn = false;
	int m_editRow = -1;
	char m_name[128] = {};
	char m_edit[32] = { 0, };
	bool m_keepOpen = false;              // Esc ended the typing, not the menu.
	char m_copy[32] = { 0, };
	bool m_narrow = false;
	bool m_byPad = false;
	int m_capture = -1, m_captureNext = -1;   // The list that has Up / Down (this frame, the next).
	bool m_listKeys = false;                  // ... and it was selected as the frame began.
	const char* m_keys = 0;
};
