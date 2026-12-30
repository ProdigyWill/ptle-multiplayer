#include "menu.h"

#include "overlay.h"

#include <Windows.h>

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


static const int MAX_ROWS = 13;            // The body's height, in rows.
static const int HINT_LINES = 3;           // The selected row's hint, at most.
static const DWORD OPEN_MS = 160;          // The menu fades in.

static const char DEFAULT_KEYS[] = OVERLAY_UP OVERLAY_DOWN " : move    " OVERLAY_LEFT OVERLAY_RIGHT " : change    Enter : select    Tab : next page    Esc : close";
static const char COLOUR_KEYS[] = "Type a color    Enter : set it    Esc : leave it    Ctrl + V : paste";
static const char TEXT_KEYS[] = "Type    Enter : done    Esc : done    Ctrl + V : paste";

static const char DEFAULT_PAD_KEYS[] = OVERLAY_UP OVERLAY_DOWN " : move    " OVERLAY_LEFT OVERLAY_RIGHT " : change    Jump : select    Run : back    L1 / R1 : page";
static const char LIST_KEYS[]        = OVERLAY_UP OVERLAY_DOWN " : page    Enter : open    Esc : close";
static const char LIST_PAD_KEYS[]    = OVERLAY_UP OVERLAY_DOWN " : page    Jump : open    Run : close";
// On a page with nothing to select.
static const char SHOWN_KEYS[]       = OVERLAY_UP OVERLAY_DOWN " : page    Esc : close";
static const char SHOWN_PAD_KEYS[]   = OVERLAY_UP OVERLAY_DOWN " : page    Run : close";
static const char TYPING_PAD_KEYS[]   = "Type on the keyboard    Jump : done    Run : done";

void Menu::Open( bool onPageList )
{
	m_open = true;
	m_onPageList = onPageList;
	m_row = 0;
	m_rowInView = true;
	m_scroll = m_scrollTo = 0.0F;
	m_editing = false;
	m_openedAt = GetTickCount();
	m_snap = true;
}

void Menu::Close()
{
	m_open = false;
}

void Menu::ShowPage( int page )
{
	m_page = page;
	m_row = m_rowCount = 0;
	m_rowInView = true;
	m_scroll = m_scrollTo = m_scrollMax = 0.0F;
	m_snap = true;
}

bool Menu::Hit( const Rect& r ) const
{
	if ( m_onPage && (m_in.mouseY < m_body.y || m_in.mouseY >= m_body.y + m_body.h) ) return false;   // Scrolled out of view.
	return m_in.mouseInside && m_in.mouseX >= r.x && m_in.mouseX < r.x + r.w && m_in.mouseY >= r.y && m_in.mouseY < r.y + r.h;
}

float Menu::Ease( int index, float target )
{
	if ( index < 0 || index >= MAX_ANIMS ) return target;
	float& v = m_anim[index];
	if ( m_snap ) v = target;
	else {
		float k = m_dt * 16.0F;
		v += (target - v) * (k > 1.0F ? 1.0F : k);
		if ( fabsf( target - v ) < 0.002F ) v = target;
	}
	return v;
}

// While the page list has the keys, Up and Down go through the pages. It gets them on a page
// with nothing to select, too (once that has scrolled as far as it goes).
void Menu::PageListKeys()
{
	const bool scrolls = (m_in.down && m_scrollTo < m_scrollMax) || (m_in.up && m_scrollTo > 0.0F);
	if ( (m_in.up || m_in.down) && m_rowCount == 0 && !scrolls ) m_onPageList = true;
	if ( m_in.mouseClicked ) m_onPageList = false;
	if ( !m_onPageList ) return;

	m_in.nextPage += m_in.down;
	m_in.prevPage += m_in.up;
	if ( (m_in.accept || m_in.right) && m_rowCount > 0 ) m_onPageList = false;
	m_in.up = m_in.down = m_in.left = m_in.right = m_in.accept = m_in.del = m_in.shiftLeft = m_in.shiftRight = 0;
}

void Menu::Begin( const MenuInput& input, float screenW, float screenH, float textHeight, const char* title, const char* version,
	const char* status, uint32_t statusColor )
{
	m_in = input;
	m_h = textHeight;
	m_keepOpen = false;
	m_editDrawn = false;
	m_copy[0] = 0;
	m_keys = 0;
	m_capture = m_captureNext;   // A list selected last frame keeps Up / Down.
	m_captureNext = -1;
	m_listKeys = m_capture >= 0 && m_capture == m_row;
	if ( m_editing ) m_in.up = m_in.down = m_in.left = m_in.right = m_in.nextPage = m_in.prevPage = 0;   // Typing : the keys are the text's.

	PageListKeys();
	KeepRowInView();

	DWORD now = GetTickCount();
	m_dt = m_lastTick ? (now - m_lastTick) / 1000.0F : 0.0F;
	if ( m_dt > 0.1F ) m_dt = 0.1F;
	m_lastTick = now;

	// Keys : pages, then rows (wrapping), from what was declared last frame.
	if ( m_pageCount > 0 ) {
		int from = m_page >= 0 ? m_page : (m_in.nextPage ? -1 : 0);   // (No page showing : Tab, the first; Shift + Tab, the last.)
		int page = m_page < 0 && !m_in.nextPage && !m_in.prevPage ? -1 : (from + m_in.nextPage - m_in.prevPage) % m_pageCount;
		if ( page < 0 && (m_in.nextPage || m_in.prevPage) ) page += m_pageCount;
		if ( page != m_page ) ShowPage( page );
	}
	// (Past the last row, or the first : what's there without rows to select, before going round.)
	const int move = m_in.down - m_in.up;
	const bool past = move > 0 ? m_row >= m_rowCount - 1 && m_scrollTo < m_scrollMax : m_row <= 0 && m_scrollTo > 0.0F;
	if ( move && m_capture != m_row ) {
		if ( past ) ScrollBy( move * m_rowH * 2.0F );
		else if ( m_rowCount > 0 ) {
			m_row = (m_row + move) % m_rowCount;
			if ( m_row < 0 ) m_row += m_rowCount;
			m_follow = true;
		}
	}

	// The layout, in text heights : the header, the page's title, its rows, the hint and
	// the keys. The rows get what height is left (within reason).
	const float h = m_h;
	m_pad = floorf( h * 0.9F );
	m_inset = floorf( h * 0.85F );
	const float headH = floorf( h * 2.7F ), titleH = floorf( h * 4.0F ), hintH = floorf( h * 3.4F ), footH = floorf( h * 2.5F );
	const float fixed = headH + titleH + hintH + footH;
	m_rowH = floorf( (screenH - 2.0F * h - fixed) / MAX_ROWS );
	if ( m_rowH > floorf( h * 1.75F ) ) m_rowH = floorf( h * 1.75F );
	if ( m_rowH < floorf( h * 1.4F ) ) m_rowH = floorf( h * 1.4F );

	float w = h * 46.0F;
	if ( w > screenW - 2.0F * h ) w = screenW - 2.0F * h;
	if ( m_narrow && w > floorf( screenW * 0.6F ) - 2.0F * h ) w = floorf( screenW * 0.6F ) - 2.0F * h;
	const float ph = fixed + m_rowH * MAX_ROWS;

	// Opening : a fade, and a little rise.
	float t = (now - m_openedAt) / (float) OPEN_MS;
	if ( t > 1.0F ) t = 1.0F;
	float ease = 1.0F - (1.0F - t) * (1.0F - t) * (1.0F - t);
	OverlaySetAlpha( ease );

	m_panel.x = m_narrow ? floorf( h ) : floorf( (screenW - w) * 0.5F );
	m_panel.y = floorf( (screenH - ph) * 0.5F + (1.0F - ease) * h * 1.2F );
	m_panel.w = floorf( w );
	m_panel.h = floorf( ph );
	const float sideW = floorf( h * (m_narrow ? 3.4F : 10.5F) );   // Narrow : the pages' icons only.
	m_tabs.x = m_panel.x;
	m_tabs.y = m_panel.y + headH;
	m_tabs.w = sideW;
	m_tabs.h = m_panel.h - headH - footH;
	m_titleX = m_tabs.x + sideW + m_pad * 1.3F;
	m_titleY = m_tabs.y + floorf( h * 1.0F );
	m_body.x = m_titleX;
	m_body.y = m_tabs.y + titleH;
	m_body.w = m_panel.x + m_panel.w - m_pad * 1.3F - m_body.x;
	m_body.h = m_rowH * MAX_ROWS;
	m_hintArea.x = m_body.x;
	m_hintArea.y = m_body.y + m_body.h;
	m_hintArea.w = m_body.w;
	m_hintArea.h = hintH;
	m_foot.x = m_panel.x;
	m_foot.y = m_panel.y + m_panel.h - footH;
	m_foot.w = m_panel.w;
	m_foot.h = footH;

	m_onPage = false;
	m_firstInView = m_lastInView = -1;
	m_rowInView = true;
	MoveScroll();

	// The panel : over the game darkened (a little, when it's to show beside it).
	OverlayRect( 0.0F, 0.0F, screenW, screenH, m_narrow ? 0x26000000 : UI_BACKDROP );
	const float radius = floorf( h * 0.75F );
	UiPanel( m_panel.x, m_panel.y, m_panel.w, m_panel.h, radius, false );
	OverlayRect( m_tabs.x, m_tabs.y, m_tabs.w, m_tabs.h, UI_SIDEBAR );
	OverlayRect( m_tabs.x + m_tabs.w, m_tabs.y, 1.0F, m_tabs.h, UI_HAIRLINE );
	OverlayRect( m_panel.x, m_tabs.y, m_panel.w, 1.0F, UI_HAIRLINE );
	OverlayRect( m_panel.x, m_foot.y, m_panel.w, 1.0F, UI_HAIRLINE );

	// The header : the mod's badge, name and version; the status at the right.
	const float mid = floorf( m_panel.y + headH * 0.5F ), badge = floorf( h * 1.6F );
	const float bx = m_panel.x + m_pad;
	OverlayRoundRectGradient( bx, mid - badge * 0.5F, badge, badge, floorf( badge * 0.28F ), 0xFFFFCB5C, 0xFFE59A1E );
	OverlaySetFont( FONT_SMALL );
	OverlayTextMid( floorf( bx + (badge - OverlayTextWidth( "MP" )) * 0.5F ), mid, "MP", UI_ON_ACCENT );
	OverlaySetFont( FONT_BOLD );
	float x = bx + badge + floorf( h * 0.65F );
	OverlayTextMid( x, mid, title, UI_TEXT );
	x += OverlayTextWidth( title ) + floorf( h * 0.5F );
	if ( version ) {
		OverlaySetFont( FONT_SMALL );
		OverlayTextMid( x, mid, version, UI_TEXT_FAINT );
		x += OverlayTextWidth( version );
	}
	if ( status ) {
		OverlaySetFont( FONT_SMALL );
		char fitted[96];   // (A long room name : cut short rather than over the title.)
		OverlayFitText( status, m_panel.x + m_panel.w - m_pad - x - h * 3.0F, fitted, sizeof(fitted) );
		status = fitted;
		const float dot = floorf( h * 0.22F ), sw = OverlayTextWidth( status ), pillH = floorf( h * 1.45F );
		const float pw = floorf( sw + dot * 2.0F + h * 1.55F ), px = m_panel.x + m_panel.w - m_pad - pw;
		OverlayRoundRect( px, mid - pillH * 0.5F, pw, pillH, pillH * 0.5F, UI_FIELD );
		OverlayCircle( px + h * 0.6F + dot, mid, dot + 2.0F, UiAlpha( statusColor, 0.25F ) );
		OverlayCircle( px + h * 0.6F + dot, mid, dot, statusColor );
		OverlayTextMid( px + h * 0.95F + dot * 2.0F, mid, status, UI_TEXT_DIM );
	}
	OverlaySetFont( FONT_BODY );

	m_declPage = 0;
	m_declY = 0.0F;
	m_declSelectable = 0;
	m_declTab = 0;
	m_declGroup = 0;
	m_group = -1;
	m_cardOpen = false;
	m_listShown = false;
	m_hint = 0;
	for ( int i = 0; i < MAX_PAGES; i++ ) m_nextTabY[i] = 0.0F;
	for ( int i = 0; i < MAX_GROUPS; i++ ) m_nextGroupY[i] = 0.0F;
	for ( int i = 0; i < MAX_ANIMS; i++ ) m_nextRowY[i] = 0.0F;
}



// --------------------------------------------------------------------------------
// Scrolling.
// --------------------------------------------------------------------------------
// Page Up / Down and the wheel leave the selected row where it is. Out of view, the nearest one
// that shows is selected instead. If none does, its keys don't change it : they bring it back.
void Menu::KeepRowInView()
{
	if ( m_scrolled && !m_rowInView && !m_editing && m_firstInView >= 0 ) {
		m_row = m_row < m_firstInView ? m_firstInView : m_lastInView;
		m_rowInView = true;
	}
	m_scrolled = false;
	if ( m_rowInView || m_editing || m_onPageList ) return;
	if ( !m_in.accept && !m_in.left && !m_in.right && !m_in.del && !m_in.shiftLeft && !m_in.shiftRight ) return;

	m_in.accept = m_in.left = m_in.right = m_in.del = m_in.shiftLeft = m_in.shiftRight = 0;
	m_follow = true;
}

void Menu::ScrollBy( float pixels )
{
	m_scrollTo += pixels;
	if ( m_scrollTo > m_scrollMax ) m_scrollTo = m_scrollMax;
	if ( m_scrollTo < 0.0F ) m_scrollTo = 0.0F;
}

void Menu::MoveScroll()
{
	const float to = m_scrollTo;
	const bool overList = m_listShown && Hit( m_list );   // (Last frame's : it scrolls itself.)
	if ( m_in.wheel && Hit( m_panel ) && !overList ) ScrollBy( m_in.wheel * m_rowH * -3.0F );
	if ( m_capture != m_row ) ScrollBy( (m_in.pageDown - m_in.pageUp) * m_body.h * 0.8F );
	m_scrolled = m_scrollTo != to;

	const float before = m_offset;
	const float k = m_dt * 18.0F;
	m_scroll += (m_scrollTo - m_scroll) * (k > 1.0F ? 1.0F : k);
	if ( m_snap || fabsf( m_scrollTo - m_scroll ) < 1.0F ) m_scroll = m_scrollTo;
	m_offset = floorf( m_scroll );
	m_sel.y -= m_offset - before;   // The highlight goes with its row.
}

void Menu::EndRows()
{
	CloseCard();
	if ( !m_onPage ) return;

	m_onPage = false;
	OverlaySetClip();
	const float length = m_declY + m_offset - floorf( m_h * 0.7F );   // (Without the room after its last card.)
	m_scrollMax = length > m_body.h ? length - m_body.h : 0.0F;
	ScrollBy( 0.0F );
	if ( m_scrollMax <= 0.0F ) return;

	const float w = floorf( m_h * 0.25F ), x = m_body.x + m_body.w + floorf( m_pad * 0.45F );
	OverlayRoundRect( x, m_body.y, w, m_body.h, w * 0.5F, 0x14FFFFFF );
	OverlayRoundRect( x, floorf( m_body.y + m_body.h * m_offset / length ), w, floorf( m_body.h * m_body.h / length ), w * 0.5F, 0x66FFFFFF );
}



// --------------------------------------------------------------------------------
// The page list.
// --------------------------------------------------------------------------------
int Menu::IndexOf( const char* const* names, int count, const char* name )
{
	for ( int i = 0; i < count; i++ )
		if ( names[i] && strcmp( names[i], name ) == 0 ) return i;
	return -1;
}

Menu::Rect Menu::NextTab()
{
	const float tabH = floorf( m_h * 2.05F ), margin = floorf( m_h * 0.45F );
	Rect tab = { m_tabs.x + margin, m_tabs.y + margin + m_declTab * tabH, m_tabs.w - 2.0F * margin, tabH };
	m_declTab++;
	return tab;
}

void Menu::DrawTab( const Rect& tab, const char* name, int icon, bool current, bool child )
{
	const float r = floorf( m_h * 0.4F ), mid = floorf( tab.y + tab.h * 0.5F );
	if ( current ) {
		OverlayRoundRect( tab.x, tab.y + 1.0F, tab.w, tab.h - 2.0F, r, UI_ACCENT_SOFT );
		OverlayRoundRect( tab.x, mid - tab.h * 0.25F, 3.0F, tab.h * 0.5F, 1.5F, UI_ACCENT );
		if ( m_onPageList ) OverlayRoundRectOutline( tab.x, tab.y + 1.0F, tab.w, tab.h - 2.0F, r, 1.5F, UI_ACCENT );
	}
	else if ( Hit( tab ) ) OverlayRoundRect( tab.x, tab.y + 1.0F, tab.w, tab.h - 2.0F, r, 0x0DFFFFFF );
	if ( m_narrow ) {   // Icons only (a dot for a page that has none).
		if ( icon != ICON_NONE ) UiIcon( icon, floorf( tab.x + tab.w * 0.5F ), mid, floorf( m_h * 1.0F ), current ? UI_ACCENT : UI_TEXT_DIM );
		else OverlayCircle( floorf( tab.x + tab.w * 0.5F ), mid, 3.0F, current ? UI_ACCENT : UI_TEXT_FAINT );
		return;
	}
	float x = tab.x + floorf( m_h * 0.7F );
	if ( child ) {   // Under its group : a line down from it, a dot for this page.
		const float lx = tab.x + floorf( m_h * 1.15F );
		OverlayRect( lx, tab.y, 1.0F, tab.h, UI_HAIRLINE );
		OverlayCircle( lx + 0.5F, mid, current ? 3.0F : 2.0F, current ? UI_ACCENT : UI_TEXT_FAINT );
		x = tab.x + floorf( m_h * 2.2F );
	}
	else if ( icon != ICON_NONE ) {
		UiIcon( icon, x + m_h * 0.5F, mid, floorf( m_h * 1.0F ), current ? UI_ACCENT : UI_TEXT_DIM );
		x += floorf( m_h * 1.55F );
	}
	OverlaySetFont( FONT_BODY );
	char text[64];
	OverlayFitText( name, tab.x + tab.w - x - m_h * 0.4F, text, sizeof(text) );
	OverlayTextMid( x, mid, text, current ? UI_TEXT : UI_TEXT_DIM );
}

void Menu::Group( const char* name, int icon )
{
	EndRows();
	if ( m_group >= 0 ) EndGroup();
	if ( m_declGroup >= MAX_GROUPS ) return;
	int g = m_group = m_declGroup++;
	m_groupNames[g] = name;
	int first = m_groupFirst[g] = m_declPage;
	int count = m_groupCount[g];   // (Last frame's.)
	bool holdsCurrent = m_page >= first && m_page < first + count;
	Rect tab = NextTab();
	bool shown = m_groupOpened[g] || holdsCurrent;
	if ( m_in.mouseClicked && Hit( tab ) ) {
		if ( !shown ) {   // Open : its first page.
			m_groupOpened[g] = shown = true;
			ShowPage( first );
		}
		else {   // Closed, and none of its pages showing.
			m_groupOpened[g] = shown = false;
			if ( holdsCurrent ) { ShowPage( -1 ); holdsCurrent = false; }
		}
	}
	m_groupShown[g] = shown;
	m_nextGroupY[g] = tab.y + tab.h * 0.5F;
	DrawTab( tab, name, icon, false, false );
	if ( m_narrow ) return;
	// A chevron : down when open, right when closed.
	const float size = floorf( m_h * 0.55F );
	UiChevron( tab.x + tab.w - m_h * 0.8F, floorf( tab.y + tab.h * 0.5F ), size, shown ? 3 : 1, 1.6F, holdsCurrent ? UI_TEXT : UI_TEXT_FAINT );
}

void Menu::EndGroup()
{
	if ( m_group < 0 ) return;
	m_groupCount[m_group] = m_declPage - m_groupFirst[m_group];
	if ( !m_groupShown[m_group] ) m_groupOpened[m_group] = false;
	m_group = -1;
}

bool Menu::Page( const char* name, const char* description, int icon )
{
	EndRows();
	int index = m_declPage++;
	bool inGroup = m_group >= 0;
	if ( index < MAX_PAGES ) m_pageNames[index] = name;
	if ( m_goTo && strcmp( m_goTo, name ) == 0 ) {
		m_goTo = 0;
		m_onPageList = false;
		ShowPage( index );
	}
	if ( !inGroup || m_groupShown[m_group] ) {   // (In a closed group : no tab.)
		Rect tab = NextTab();
		if ( m_in.mouseClicked && Hit( tab ) && index != m_page ) ShowPage( index );
		DrawTab( tab, name, icon, index == m_page, inGroup );
		if ( index < MAX_PAGES ) m_nextTabY[index] = tab.y + tab.h * 0.5F;
	}
	bool current = index == m_page;
	if ( current ) {
		if ( m_snap ) m_offset = floorf( m_scroll );   // (Chosen just now : from its top.)
		m_declY = -m_offset;
		m_declSelectable = 0;
		m_columnCount = 0;
		// Its title, and what it's for.
		OverlaySetFont( FONT_TITLE );
		OverlayTextMid( m_titleX, floorf( m_titleY + OverlayFontSize() * 0.4F ), name, UI_TEXT );
		if ( description ) {
			OverlaySetFont( FONT_SMALL );
			char text[160];
			OverlayFitText( description, m_body.w, text, sizeof(text) );
			OverlayTextMid( m_titleX, floorf( m_titleY + m_h * 1.85F ), text, UI_TEXT_DIM );
		}
		OverlaySetFont( FONT_BODY );
		m_onPage = true;
		OverlaySetClip( m_body.y - 1.0F, m_body.y + m_body.h + 1.0F );
	}
	return current;
}



// --------------------------------------------------------------------------------
// Rows, in cards.
// --------------------------------------------------------------------------------
void Menu::OpenCard()
{
	if ( m_cardOpen ) return;
	m_cardOpen = true;
	m_cardMark = OverlayMark();
	m_cardTop = m_body.y + m_declY;
	m_cardRows = 0;
	m_declY += floorf( m_h * 0.2F );
}

void Menu::CloseCard()
{
	if ( !m_cardOpen ) return;
	m_cardOpen = false;
	m_declY += floorf( m_h * 0.2F );
	const float bottom = m_body.y + m_declY;
	const size_t from = OverlayMark();
	OverlayRoundRect( m_body.x, m_cardTop, m_body.w, bottom - m_cardTop, floorf( m_h * 0.55F ), UI_CARD );
	OverlayRoundRectOutline( m_body.x, m_cardTop, m_body.w, bottom - m_cardTop, floorf( m_h * 0.55F ), 1.0F, UI_CARD_EDGE );
	OverlayMoveBehind( m_cardMark, from );
	m_declY += floorf( m_h * 0.7F );   // Room before what comes next.
}

Menu::Rect Menu::NextRow( float height )
{
	if ( height <= 0.0F ) height = m_rowH;
	OpenCard();
	Rect r = { m_body.x + m_inset, floorf( m_body.y + m_declY ), m_body.w - 2.0F * m_inset, height };
	if ( m_cardRows > 0 ) OverlayRect( r.x, r.y, r.w, 1.0F, UI_HAIRLINE );   // Between this row and the one above.
	m_cardRows++;
	m_declY += height;
	return r;
}

void Menu::Section( const char* title, const char* const* columns, int count )
{
	CloseCard();
	// Its title over the card, in small capitals spread out a little.
	OverlaySetFont( FONT_SMALL );
	const float y = floorf( m_body.y + m_declY + m_h * 0.55F ), spacing = floorf( m_h * 0.08F + 0.5F );
	float x = m_body.x + floorf( m_h * 0.15F );
	for ( const char* c = title; *c; c++ ) {
		char one[2] = { (char) toupper( (unsigned char) *c ), 0 };
		OverlayTextMid( x, y, one, UI_TEXT_FAINT );
		x += OverlayTextWidth( one ) + spacing;
	}
	OverlaySetFont( FONT_BODY );
	m_declY += floorf( m_h * 1.3F );
	OpenCard();
	if ( columns && count > 0 && m_columnCount > 0 ) {   // The columns' titles, at the card's top.
		Rect r = NextRow( floorf( m_h * 1.35F ) );
		OverlaySetFont( FONT_SMALL );
		for ( int i = 0; i < count && i < m_columnCount; i++ ) {
			float cx = i == m_columnCount - 1 && i > 0 ? r.x + r.w - OverlayTextWidth( columns[i] ) : r.x + r.w * m_columns[i];
			OverlayTextMid( cx, floorf( r.y + r.h * 0.5F ), columns[i], UI_TEXT_FAINT );
		}
		OverlaySetFont( FONT_BODY );
	}
}

void Menu::Columns( const float* at, int count )
{
	m_columnCount = count < MAX_COLUMNS ? count : MAX_COLUMNS;
	for ( int i = 0; i < m_columnCount; i++ ) m_columns[i] = at[i];
}

void Menu::TableRow( const char* const* cells, int count, uint32_t color )
{
	Rect r = NextRow( floorf( m_h * 1.45F ) );
	const float mid = floorf( r.y + r.h * 0.5F );
	if ( count > m_columnCount ) count = m_columnCount;

	// Right to left : each cell is cut short ("...") where the next one starts, so a
	// long one (an area's name) never runs into its neighbour. The last is whole.
	float next = r.x + r.w + m_pad;
	for ( int i = count - 1; i >= 0; i-- ) {
		if ( !cells[i] || !cells[i][0] ) continue;
		float x = i == m_columnCount - 1 && i > 0 ? r.x + r.w - OverlayTextWidth( cells[i] ) : r.x + r.w * m_columns[i];
		char text[128];
		OverlayFitText( cells[i], next - m_pad - x, text, sizeof(text) );
		OverlayTextMid( x, mid, text, color );
		next = x;
	}
}

void Menu::Progress( const char* label, int percent )
{
	Rect r = NextRow( floorf( m_rowH * 1.6F ) );
	const float mid = floorf( r.y + m_rowH * 0.5F );
	char text[16];
	sprintf_s( text, "%d%%", percent );
	OverlayTextMid( r.x, mid, label, UI_TEXT );
	OverlayTextMid( r.x + r.w - OverlayTextWidth( text ), mid, text, UI_ACCENT );

	const float y = floorf( r.y + m_rowH ), height = floorf( m_h * 0.3F );
	OverlayRoundRect( r.x, y, r.w, height, height * 0.5F, UI_FIELD_STRONG );
	const float fill = floorf( r.w * percent / 100.0F );
	if ( fill > 0.0F ) OverlayRoundRect( r.x, y, fill, height, height * 0.5F, UI_ACCENT );
}

void Menu::Info( const char* left, const char* right, uint32_t color )
{
	Rect r = NextRow();
	const float mid = floorf( r.y + r.h * 0.5F );
	const uint32_t rightColor = color == WHITE ? UI_TEXT_DIM : color;
	if ( !left || !left[0] || !right || !right[0] ) {
		if ( left && left[0] ) OverlayTextMid( r.x, mid, left, color );
		if ( right && right[0] ) OverlayTextMid( r.x + r.w - OverlayTextWidth( right ), mid, right, rightColor );
		return;
	}

	// Too long together (a long name, and an area's name) : the right side is cut
	// short first, down to half the row, then the left.
	const float gap = m_h;
	char l[128], rt[128];
	float rightMax = r.w - gap - OverlayTextWidth( left );
	if ( rightMax < r.w * 0.5F ) rightMax = r.w * 0.5F;
	OverlayFitText( right, rightMax, rt, sizeof(rt) );
	const float rw = OverlayTextWidth( rt );
	OverlayFitText( left, r.w - gap - rw, l, sizeof(l) );
	OverlayTextMid( r.x, mid, l, color );
	OverlayTextMid( r.x + r.w - rw, mid, rt, rightColor );
}

void Menu::Shortcut( const char* label, const char* key )
{
	Rect r = NextRow();
	const float mid = floorf( r.y + r.h * 0.5F );
	Label( r, label );
	UiKeycap( r.x + r.w - UiKeycapWidth( key ), mid, key );
}

void Menu::Person( int id, const char* name, const char* tag, uint32_t tagColor, const char* detail, const char* note )
{
	Rect r = NextRow( floorf( m_rowH * 1.3F ) );
	const float mid = floorf( r.y + r.h * 0.5F ), radius = floorf( m_h * 0.8F );
	UiAvatar( r.x + radius, mid, radius, id, name );
	float x = r.x + radius * 2.0F + floorf( m_h * 0.65F );
	float noteW = 0.0F;
	if ( note && note[0] ) {
		OverlaySetFont( FONT_SMALL );
		noteW = OverlayTextWidth( note );
		OverlayTextMid( r.x + r.w - noteW, mid, note, UI_TEXT_DIM );
		noteW += m_h;
	}
	const float lineMid = detail && detail[0] ? floorf( mid - m_h * 0.42F ) : mid;
	OverlaySetFont( FONT_BOLD );
	char text[96];
	const float tagW = tag && tag[0] ? UiPillWidth( tag ) + floorf( m_h * 0.45F ) : 0.0F;
	OverlayFitText( name, r.x + r.w - noteW - x - tagW, text, sizeof(text) );
	OverlayTextMid( x, lineMid, text, UI_TEXT );
	float after = x + OverlayTextWidth( text ) + floorf( m_h * 0.45F );
	if ( tagW > 0.0F ) UiPill( after, lineMid, tag, UiAlpha( tagColor, 0.18F ), tagColor );
	if ( detail && detail[0] ) {
		OverlaySetFont( FONT_SMALL );
		OverlayFitText( detail, r.x + r.w - noteW - x, text, sizeof(text) );
		OverlayTextMid( x, floorf( mid + m_h * 0.55F ), text, UI_TEXT_DIM );
	}
	OverlaySetFont( FONT_BODY );
}

bool Menu::PlayerStatus( int id, const char* name, const char* status, uint32_t color, const char* hint )
{
	Rect r;
	bool clicked = false, selected = false;
	if ( hint ) selected = Selectable( hint, &r, &clicked );
	else r = NextRow();

	const float mid = floorf( r.y + r.h * 0.5F );
	const float radius = floorf( m_h * 0.63F );
	UiAvatar( r.x + radius, mid, radius, id, name );
	const float x = r.x + 2.0F * radius + m_h * 0.5F;
	const float right = r.x + r.w - UiPillWidth( status );
	char text[96];
	OverlayFitText( name, right - x - m_h, text, sizeof(text) );
	OverlayTextMid( x, mid, text, UI_TEXT );
	UiPill( right, mid, status, UiAlpha( color, 0.16F ), color );
	return clicked || (selected && m_in.accept);
}

bool Menu::Selectable( const char* hint, Rect* row, bool* clicked, float height, bool highlight )
{
	*row = NextRow( height );
	int index = m_declSelectable++;
	const float middle = row->y + row->h * 0.5F;
	if ( index < MAX_ANIMS && middle >= m_body.y && middle < m_body.y + m_body.h ) m_nextRowY[index] = middle;
	bool over = Hit( *row );
	if ( over && (m_in.mouseMoved || m_in.mouseClicked) ) {   // The mouse selects what it points at.
		m_row = index;
		m_onPageList = false;
	}
	*clicked = over && m_in.mouseClicked;
	bool selected = index == m_row && !m_onPageList;
	if ( selected && m_follow ) {   // With the title over it, and the card's edge under it.
		const float top = row->y - m_body.y + m_offset, bottom = top + row->h;
		if ( top - m_h * 2.0F < m_scrollTo ) m_scrollTo = index ? top - m_h * 2.0F : 0.0F;
		if ( bottom + m_h > m_scrollTo + m_body.h ) m_scrollTo = bottom + m_h - m_body.h;
		m_follow = false;
	}
	// In view, once the page is where it's scrolling to.
	const float shownAt = middle + m_offset - m_scrollTo;
	const bool inView = shownAt >= m_body.y && shownAt < m_body.y + m_body.h;
	if ( inView ) {
		if ( m_firstInView < 0 ) m_firstInView = index;
		m_lastInView = index;
	}
	if ( index == m_row ) m_rowInView = inView;
	if ( selected ) {
		m_hint = 0;
		if ( hint ) {
			strncpy_s( m_hintText, hint, _TRUNCATE );
			m_hint = m_hintText;
		}
		if ( highlight ) {
			// The highlight glides to the selected row, behind the card's rows.
			Rect to = { m_body.x + floorf( m_h * 0.3F ), row->y + 2.0F, m_body.w - floorf( m_h * 0.6F ), row->h - 4.0F };
			if ( m_snap || m_sel.w <= 0.0F ) m_sel = to;
			else {
				float k = m_dt * 22.0F;
				if ( k > 1.0F ) k = 1.0F;
				m_sel.x += (to.x - m_sel.x) * k; m_sel.y += (to.y - m_sel.y) * k;
				m_sel.w += (to.w - m_sel.w) * k; m_sel.h += (to.h - m_sel.h) * k;
			}
			const size_t from = OverlayMark();
			OverlayRoundRect( m_sel.x, m_sel.y, m_sel.w, m_sel.h, floorf( m_h * 0.4F ), UI_ACCENT_SOFT );
			OverlayRoundRect( m_sel.x, m_sel.y + m_sel.h * 0.22F, 3.0F, m_sel.h * 0.56F, 1.5F, UI_ACCENT );
			OverlayMoveBehind( m_cardMark, from );
		}
	}
	return selected;
}

void Menu::Label( const Rect& row, const char* label, uint32_t color )
{
	OverlaySetFont( FONT_BODY );
	OverlayTextMid( row.x, floorf( row.y + row.h * 0.5F ), label, color );
}



// --------------------------------------------------------------------------------
// The rows that change something.
// --------------------------------------------------------------------------------
bool Menu::Toggle( const char* label, bool* value, const char* hint )
{
	Rect r; bool clicked;
	const int index = m_declSelectable;
	bool selected = Selectable( hint, &r, &clicked );
	bool changed = clicked || (selected && (m_in.accept || m_in.left || m_in.right));
	if ( changed ) *value = !*value;
	Label( r, label );

	// A switch : its knob slides across, the track lights up.
	const float t = Ease( index, *value ? 1.0F : 0.0F );
	const float th = floorf( m_h * 1.1F ), tw = floorf( th * 1.85F ), mid = floorf( r.y + r.h * 0.5F );
	const float tx = r.x + r.w - tw, ty = mid - th * 0.5F, knob = th * 0.5F - 3.0F;
	OverlayRoundRect( tx, ty, tw, th, th * 0.5F, UiMix( UI_FIELD_STRONG, UI_ACCENT, t ) );
	const float kx = tx + th * 0.5F + (tw - th) * t;
	OverlayCircle( kx, mid + 1.0F, knob, 0x40000000 );
	OverlayCircle( kx, mid, knob, UiMix( 0xFFD9DDD8, 0xFFFFFFFF, t ) );
	return changed;
}

bool Menu::Choice( const char* label, int* index, const char* const* names, int count, const char* hint )
{
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked );
	if ( count <= 0 ) return false;
	if ( *index < 0 || *index >= count ) *index = 0;

	// "<  name  >" at the right : the arrows are where the mouse steps back and forth.
	const float ar = floorf( m_h * 0.58F ), gap = floorf( m_h * 0.5F ), mid = floorf( r.y + r.h * 0.5F );
	float widest = 0.0F;
	for ( int i = 0; i < count; i++ ) { float w = OverlayTextWidth( names[i] ); if ( w > widest ) widest = w; }
	const float room = r.w - OverlayTextWidth( label ) - m_h - 4.0F * ar - 2.0F * gap;   // (A narrow menu : the names are cut short.)
	if ( widest > room ) widest = room > m_h ? room : m_h;
	const float rightC = r.x + r.w - ar, leftC = rightC - ar - gap - widest - gap - ar;
	int step = 0;
	if ( selected ) step = m_in.right + m_in.accept - m_in.left;
	if ( clicked ) step = (m_in.mouseX < leftC + ar + gap) ? -1 : 1;
	if ( step ) {
		*index = (*index + step) % count;
		if ( *index < 0 ) *index += count;
	}
	Label( r, label );
	const uint32_t arrowBack = selected ? UI_FIELD_STRONG : UI_FIELD, arrow = selected ? UI_ACCENT : UI_TEXT_DIM;
	OverlayCircle( leftC, mid, ar, arrowBack );
	OverlayCircle( rightC, mid, ar, arrowBack );
	UiChevron( leftC - 1.0F, mid, floorf( ar * 0.75F ), 0, 1.8F, arrow );
	UiChevron( rightC + 1.0F, mid, floorf( ar * 0.75F ), 1, 1.8F, arrow );
	char name[96];
	OverlayFitText( names[*index], widest, name, sizeof(name) );
	const float w = OverlayTextWidth( name );
	OverlayTextMid( floorf( leftC + ar + gap + (widest - w) * 0.5F ), mid, name, UI_TEXT );
	return step != 0;
}

bool Menu::Slider( const char* label, int* value, int min, int max, int step, const char* hint )
{
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked );
	int old = *value;
	const float mid = floorf( r.y + r.h * 0.5F );
	const float boxW = floorf( OverlayTextWidth( "0000" ) + m_h * 0.8F ), boxH = floorf( m_h * 1.3F );
	const float boxX = r.x + r.w - boxW;
	const float th = floorf( m_h * 0.28F ) < 4.0F ? 4.0F : floorf( m_h * 0.28F );
	Rect track = { floorf( r.x + r.w * 0.42F ), mid - th * 0.5F, 0.0F, th };
	track.w = boxX - floorf( m_h * 1.1F ) - track.x;
	Rect grab = { track.x - m_h * 0.5F, r.y, track.w + m_h, r.h };
	if ( selected ) *value += (m_in.right - m_in.left) * step;
	if ( m_in.mouseDown && Hit( grab ) && max > min ) {   // Click or drag along the track.
		float f = (m_in.mouseX - track.x) / track.w;
		if ( f < 0.0F ) f = 0.0F;
		if ( f > 1.0F ) f = 1.0F;
		*value = min + (int) (f * (max - min) / step + 0.5F) * step;
	}
	if ( *value < min ) *value = min;
	if ( *value > max ) *value = max;

	Label( r, label );
	const float f = max > min ? (float) (*value - min) / (float) (max - min) : 0.0F;
	OverlayRoundRect( track.x, track.y, track.w, track.h, th * 0.5F, UI_FIELD_STRONG );
	OverlayRoundRect( track.x, track.y, track.w * f < th ? th : track.w * f, track.h, th * 0.5F, UI_ACCENT );
	const float kx = track.x + track.w * f, kr = floorf( m_h * 0.48F );
	OverlayCircle( kx, mid + 1.5F, kr, 0x50000000 );
	OverlayCircle( kx, mid, kr, 0xFFFFFFFF );
	if ( selected ) OverlayCircleOutline( kx, mid, kr + 3.0F, 2.0F, UiAlpha( UI_ACCENT, 0.6F ) );
	char text[16];
	sprintf_s( text, "%d", *value );
	OverlayRoundRect( boxX, mid - boxH * 0.5F, boxW, boxH, floorf( m_h * 0.35F ), UI_FIELD );
	OverlayTextMid( floorf( boxX + (boxW - OverlayTextWidth( text )) * 0.5F ), mid, text, UI_TEXT );
	return *value != old;
}

bool Menu::Swatches( const char* label, int* index, const uint32_t* colors, int count, const char* hint )
{
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked );
	if ( count <= 0 ) return false;
	int old = *index;
	if ( selected && m_in.right != m_in.left ) {   // (-1 : none picked yet.)
		*index = (*index + m_in.right - m_in.left) % count;
		if ( *index < 0 ) *index += count;
	}
	const float size = floorf( m_h * 1.1F ), gap = floorf( m_h * 0.36F ), radius = floorf( size * 0.28F );
	const float x0 = r.x + r.w - count * size - (count - 1) * gap - 3.0F, y = floorf( r.y + (r.h - size) * 0.5F );
	for ( int i = 0; i < count; i++ ) {
		Rect s = { x0 + i * (size + gap) - gap * 0.5F, r.y, size + gap, r.h };
		if ( clicked && Hit( s ) ) *index = i;
	}
	Label( r, label );
	for ( int i = 0; i < count; i++ ) {
		float x = x0 + i * (size + gap);
		if ( i == *index ) OverlayRoundRectOutline( x - 4.0F, y - 4.0F, size + 8.0F, size + 8.0F, radius + 4.0F, 2.0F, selected ? UI_ACCENT : UI_TEXT );
		OverlayRoundRect( x, y, size, size, radius, colors[i] | 0xFF000000 );
		OverlayRoundRectOutline( x, y, size, size, radius, 1.0F, 0x26FFFFFF );
	}
	return *index != old;
}

// "#RRGGBB", "RRGGBB", "0xRRGGBB", "#RGB", "R, G, B", "R G B", "rgb(R, G, B)".
static bool ParseColour( const char* text, uint8_t rgb[3] )
{
	char s[64]; int n = 0;
	for ( const char* c = text; *c && n < 63; c++ ) s[n++] = (char) tolower( (unsigned char) *c );
	s[n] = 0;
	while ( n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == '\t') ) s[--n] = 0;
	int numbers[3] = { 0, 0, 0 }, count = 0;
	bool decimal = false, letters = false;
	for ( const char* c = s; *c; c++ ) {
		if ( *c == ',' || *c == '(' ) decimal = true;
		if ( isalpha( (unsigned char) *c ) && *c != 'x' ) letters = true;
	}
	for ( const char* c = s; *c; ) {   // The numbers in it.
		if ( !isdigit( (unsigned char) *c ) ) { c++; continue; }
		char* end;
		long v = strtol( c, &end, 10 );
		if ( count < 3 ) numbers[count] = (int) v;
		count++;
		c = end;
	}
	if ( strncmp( s, "rgb", 3 ) == 0 ) decimal = true;
	if ( !decimal && !letters && count == 3 && strchr( s, ' ' ) ) decimal = true;   // "220 50 40".
	if ( decimal ) {
		if ( count != 3 ) return false;
		for ( int i = 0; i < 3; i++ ) if ( numbers[i] < 0 || numbers[i] > 255 ) return false;
		for ( int i = 0; i < 3; i++ ) rgb[i] = (uint8_t) numbers[i];
		return true;
	}
	char hex[8]; int h = 0;
	const char* c = s;
	while ( *c == ' ' || *c == '#' ) c++;
	if ( c[0] == '0' && c[1] == 'x' ) c += 2;
	for ( ; *c && *c != ' '; c++ ) {
		if ( !isxdigit( (unsigned char) *c ) || h == 6 ) return false;
		hex[h++] = *c;
	}
	while ( *c == ' ' ) c++;
	if ( *c ) return false;
	if ( h == 3 ) { hex[4] = hex[5] = hex[2]; hex[2] = hex[3] = hex[1]; hex[1] = hex[0]; h = 6; }
	if ( h != 6 ) return false;
	hex[6] = 0;
	unsigned long v = strtoul( hex, 0, 16 );
	rgb[0] = (uint8_t) (v >> 16); rgb[1] = (uint8_t) (v >> 8); rgb[2] = (uint8_t) v;
	return true;
}

// A field at the right of a row : its box, outlined while it's being typed into.
static void Field( float x, float mid, float w, float h, bool editing )
{
	OverlayRoundRect( x, mid - h * 0.5F, w, h, floorf( h * 0.3F ), editing ? 0x40000000 : UI_FIELD );
	if ( editing ) OverlayRoundRectOutline( x, mid - h * 0.5F, w, h, floorf( h * 0.3F ), 1.5F, UI_ACCENT );
}

// The typing cursor, blinking.
static bool CaretOn() { return (GetTickCount() / 530) % 2 == 0; }

bool Menu::Colour( const char* label, uint8_t rgb[3], const char* hint )
{
	Rect r; bool clicked;
	int index = m_declSelectable;
	bool selected = Selectable( hint, &r, &clicked );
	bool editing = m_editing && m_editRow == index;
	bool changed = false;
	if ( editing && !selected ) m_editing = editing = false;   // Moved away : given up.
	if ( selected && m_in.pasted ) {
		uint8_t c[3];
		if ( ParseColour( m_in.pasted, c ) ) { memcpy( rgb, c, 3 ); changed = true; }
		m_editing = editing = false;
	}
	else if ( editing ) {
		for ( const char* t = m_in.typed; t && *t; t++ ) {
			size_t n = strlen( m_edit );
			if ( *t == '\b' ) { if ( n ) m_edit[n - 1] = 0; }
			else if ( n + 1 < sizeof(m_edit) ) { m_edit[n] = *t; m_edit[n + 1] = 0; }
		}
		if ( m_in.accept ) {
			uint8_t c[3];
			if ( !m_edit[0] ) m_editing = editing = false;
			else if ( ParseColour( m_edit, c ) ) { memcpy( rgb, c, 3 ); changed = true; m_editing = editing = false; }
		}
		if ( m_in.back ) { m_editing = editing = false; m_keepOpen = true; }
	}
	else if ( selected && (m_in.accept || clicked) ) {
		m_editing = editing = true;
		m_editRow = index;
		m_edit[0] = 0;
	}
	if ( editing ) m_editDrawn = true;
	if ( selected && m_in.copy ) sprintf_s( m_copy, "#%02X%02X%02X", rgb[0], rgb[1], rgb[2] );

	Label( r, label );
	const float mid = floorf( r.y + r.h * 0.5F ), fh = floorf( m_h * 1.3F );
	const uint32_t color = 0xFF000000 | ((uint32_t) rgb[0] << 16) | ((uint32_t) rgb[1] << 8) | rgb[2];
	char shown[40];
	uint8_t parsed[3];
	const bool ok = !editing || !m_edit[0] || ParseColour( m_edit, parsed );
	if ( editing ) sprintf_s( shown, "%s%s", m_edit, CaretOn() ? "|" : " " );
	else sprintf_s( shown, "#%02X%02X%02X", rgb[0], rgb[1], rgb[2] );
	const float codeW = OverlayTextWidth( "#DDDDDDD" );
	float w = OverlayTextWidth( shown );
	if ( w < codeW ) w = codeW;
	const float fw = floorf( w + m_h * 0.9F ), fx = r.x + r.w - fw;
	const float sw = floorf( m_h * 2.6F ), sx = fx - floorf( m_h * 0.5F ) - sw;
	OverlayRoundRect( sx, mid - fh * 0.5F, sw, fh, floorf( fh * 0.3F ), color );
	OverlayRoundRectOutline( sx, mid - fh * 0.5F, sw, fh, floorf( fh * 0.3F ), 1.0F, 0x33FFFFFF );
	Field( fx, mid, fw, fh, editing );
	OverlayTextMid( fx + floorf( m_h * 0.45F ), mid, shown, !ok ? UI_BAD : editing ? UI_TEXT : UI_TEXT_DIM );
	return changed;
}

bool Menu::Button( const char* label, const char* value, const char* hint, bool waiting )
{
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked );
	Label( r, label );
	if ( value ) {
		const float mid = floorf( r.y + r.h * 0.5F );
		if ( waiting ) {   // Waiting for a key : the box pulses.
			const float pulse = 0.55F + 0.45F * sinf( GetTickCount() * 0.008F );
			OverlaySetFont( FONT_SMALL );
			const float w = floorf( OverlayTextWidth( value ) + m_h * 1.2F ), fh = floorf( m_h * 1.3F ), x = r.x + r.w - w;
			OverlayRoundRect( x, mid - fh * 0.5F, w, fh, floorf( fh * 0.3F ), UI_ACCENT_SOFT );
			OverlayRoundRectOutline( x, mid - fh * 0.5F, w, fh, floorf( fh * 0.3F ), 1.5F, UiAlpha( UI_ACCENT, pulse ) );
			OverlayTextMid( x + floorf( m_h * 0.6F ), mid, value, UI_ACCENT );
			OverlaySetFont( FONT_BODY );
		}
		else UiKeycap( r.x + r.w - UiKeycapWidth( value ), mid, value );
	}
	return clicked || (selected && m_in.accept);
}

bool Menu::Action( const char* label, const char* hint, bool danger )
{
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked );
	const uint32_t color = danger ? UI_BAD : UI_ACCENT;
	Label( r, label, color );
	UiChevron( r.x + r.w - m_h * 0.4F, floorf( r.y + r.h * 0.5F ), floorf( m_h * 0.55F ), 1, 1.8F, selected ? color : UI_TEXT_FAINT );
	return clicked || (selected && m_in.accept);
}

const char* Menu::NameField( const char* label, const char* current, const char* hint )
{
	const int row = m_declSelectable;
	const bool typing = m_editing && m_editRow == row;
	if ( !typing ) strcpy_s( m_name, current ? current : "" );
	TextField( label, m_name, sizeof(m_name), "Enter a new name", hint );
	if ( m_editing && m_editRow == row ) {
		if ( !typing ) m_name[0] = 0;
		SetKeys( "Type a name    Enter : save    Esc : cancel", "Type a name on the keyboard    Jump : save    Run : cancel" );
	}
	return typing && m_in.accept && !m_in.back && m_row == row && m_name[0] ? m_name : 0;
}

bool Menu::TextField( const char* label, char* text, int size, const char* placeholder, const char* hint )
{
	Rect r; bool clicked;
	int index = m_declSelectable;
	bool selected = Selectable( hint, &r, &clicked );
	bool editing = m_editing && m_editRow == index;
	bool changed = false;
	if ( editing && !selected ) m_editing = editing = false;   // Moved away.
	if ( editing ) {
		const char* sources[2] = { m_in.typed, m_in.pasted };
		for ( int s = 0; s < 2; s++ ) {
			for ( const char* t = sources[s]; t && *t; t++ ) {
				size_t n = strlen( text );
				if ( *t == '\b' ) { if ( n ) { text[n - 1] = 0; changed = true; } }
				else if ( (unsigned char) *t >= ' ' && (int) n + 1 < size ) { text[n] = *t; text[n + 1] = 0; changed = true; }
			}
		}
		if ( m_in.accept ) m_editing = editing = false;
		if ( m_in.back ) { m_editing = editing = false; m_keepOpen = true; }
	}
	else if ( selected && (m_in.accept || clicked) ) {
		m_editing = editing = true;
		m_editRow = index;
	}
	if ( selected && m_in.copy && text[0] ) strncpy_s( m_copy, text, _TRUNCATE );
	if ( editing ) {
		m_editDrawn = true;
		SetKeys( TEXT_KEYS, TYPING_PAD_KEYS );
	}

	Label( r, label );
	const float mid = floorf( r.y + r.h * 0.5F ), fh = floorf( m_h * 1.3F );
	float fw = floorf( r.w - OverlayTextWidth( label ) - m_h * 1.2F );
	if ( fw > floorf( r.w * 0.5F ) ) fw = floorf( r.w * 0.5F );
	const float fx = r.x + r.w - fw;
	Field( fx, mid, fw, fh, editing );
	char shown[256];
	if ( editing ) sprintf_s( shown, "%s%s", text, CaretOn() ? "|" : "" );
	else strncpy_s( shown, text[0] ? text : (placeholder ? placeholder : ""), _TRUNCATE );
	char fitted[256];
	OverlayFitText( shown, fw - m_h * 0.9F, fitted, sizeof(fitted) );
	OverlayTextMid( fx + floorf( m_h * 0.45F ), mid, fitted, editing || text[0] ? UI_TEXT : UI_TEXT_FAINT );
	return changed;
}

int Menu::Ring( const char* const* names, int* cursor, const char* centre, int* swapFrom, const char* hint )
{
	const int SLOTS = 8;
	Rect r; bool clicked;
	bool selected = Selectable( hint, &r, &clicked, floorf( m_rowH * 7.0F ), false );
	int action = RING_NONE;
	const float boxW = floorf( m_h * 8.5F < r.w * 0.3F ? m_h * 8.5F : r.w * 0.3F ), boxH = floorf( m_h * 1.55F );
	const float cx = floorf( r.x + r.w * 0.5F ), cy = floorf( r.y + r.h * 0.5F );
	const float rx = r.w * 0.5F - boxW * 0.5F, ry = r.h * 0.5F - boxH * 0.5F - floorf( m_h * 0.35F );
	Rect boxes[SLOTS];
	for ( int s = 0; s < SLOTS; s++ ) {
		float a = s * 0.7853982F;
		boxes[s].x = floorf( cx + sinf( a ) * rx - boxW * 0.5F );
		boxes[s].y = floorf( cy - cosf( a ) * ry - boxH * 0.5F );
		boxes[s].w = boxW;
		boxes[s].h = boxH;
		if ( Hit( boxes[s] ) ) {   // The mouse points at a slot, a click chooses for it.
			if ( m_in.mouseMoved || m_in.mouseClicked ) *cursor = s;
			if ( m_in.mouseClicked ) action = RING_CHOOSE;
		}
	}
	if ( *cursor < 0 || *cursor >= SLOTS ) *cursor = 0;
	if ( selected && action == RING_NONE ) {
		int old = *cursor;
		int move = m_in.right - m_in.left, swap = m_in.shiftRight - m_in.shiftLeft;
		if ( swap ) { *cursor = ((old + swap) % SLOTS + SLOTS) % SLOTS; *swapFrom = old; action = RING_SWAP; }
		else if ( move ) *cursor = ((old + move) % SLOTS + SLOTS) % SLOTS;
		if ( m_in.accept ) action = RING_CHOOSE;
		else if ( m_in.del ) action = RING_CLEAR;
	}

	// The hub, with the wheel's name; spokes out to the slots; the slots over them.
	const float hub = floorf( ry * 0.5F );
	for ( int s = 0; s < SLOTS; s++ ) {
		float a = s * 0.7853982F, sx = sinf( a ), sy = -cosf( a );
		bool current = s == *cursor;
		OverlayLine( cx + sx * hub, cy + sy * hub, cx + sx * rx * 0.78F, cy + sy * ry * 0.78F, current ? 2.0F : 1.0F,
			current ? UiAlpha( UI_ACCENT, selected ? 0.7F : 0.35F ) : UI_HAIRLINE );
	}
	OverlayCircle( cx, cy, hub, 0x33000000 );
	OverlayCircleOutline( cx, cy, hub, 1.5F, selected ? UiAlpha( UI_ACCENT, 0.45F ) : UI_CARD_EDGE );
	if ( centre ) {
		OverlaySetFont( FONT_BOLD );
		char text[64];
		OverlayFitText( centre, hub * 1.75F, text, sizeof(text) );
		OverlayTextMid( floorf( cx - OverlayTextWidth( text ) * 0.5F ), cy, text, UI_ACCENT );
	}
	for ( int s = 0; s < SLOTS; s++ ) {
		const Rect& b = boxes[s];
		bool current = s == *cursor;
		const float br = b.h * 0.5F, mid = floorf( b.y + b.h * 0.5F );
		uint32_t fill = current && selected ? 0xFF4A3B17 : current ? 0xFF2E3530 : 0xFF232926;
		OverlayShadow( b.x, b.y + 2.0F, b.w, b.h, br, 6.0F, 0x40000000 );
		OverlayRoundRect( b.x, b.y, b.w, b.h, br, fill );
		OverlayRoundRectOutline( b.x, b.y, b.w, b.h, br, current ? 1.5F : 1.0F, current ? (selected ? UI_ACCENT : UI_TEXT_DIM) : UI_CARD_EDGE );
		// Its number in a dot at the left, the emote's name in the rest.
		char number[4], name[96];
		sprintf_s( number, "%d", s + 1 );
		const float dot = floorf( b.h * 0.33F ), dx = b.x + br;
		OverlayCircle( dx, mid, dot, current && selected ? UI_ACCENT : UI_FIELD_STRONG );
		OverlaySetFont( FONT_SMALL );
		OverlayTextMid( floorf( dx - OverlayTextWidth( number ) * 0.5F + 0.5F ), mid, number, current && selected ? UI_ON_ACCENT : UI_TEXT );
		OverlaySetFont( names[s] ? FONT_BODY : FONT_SMALL );
		const float left = dx + dot + floorf( m_h * 0.4F ), room = b.x + b.w - br * 0.6F - left;
		OverlayFitText( names[s] ? names[s] : "Empty", room, name, sizeof(name) );
		OverlayTextMid( floorf( left + (room - OverlayTextWidth( name )) * 0.5F ), mid, name, !names[s] ? UI_TEXT_FAINT : current && selected ? UI_TEXT : UI_TEXT_DIM );
	}
	OverlaySetFont( FONT_BODY );
	return action;
}

bool Menu::List( const char* const* names, const char* const* tags, int count, int* cursor, int* scroll, int visible, const char* hint )
{
	Rect r; bool clicked;
	int index = m_declSelectable;
	const float itemH = floorf( m_h * 1.5F );
	bool selected = Selectable( hint, &r, &clicked, itemH * visible + 4.0F, false );
	r.y += 2.0F;
	r.h -= 4.0F;
	m_list = r;
	m_listShown = true;
	m_captureNext = index;
	bool chosen = false;
	if ( *cursor >= count ) *cursor = count - 1;
	if ( *cursor < 0 ) *cursor = 0;
	if ( selected && m_listKeys && m_capture == index ) {   // Up / Down are the list's (it was selected already); at its ends, out of it.
		if ( m_in.up && *cursor == 0 ) m_row = index > 0 ? index - 1 : (m_rowCount > 0 ? m_rowCount - 1 : 0);
		else if ( m_in.down && *cursor >= count - 1 ) m_row = index + 1 < m_rowCount ? index + 1 : 0;
		else {
			*cursor += m_in.down - m_in.up + (m_in.pageDown - m_in.pageUp) * visible;
			if ( *cursor >= count ) *cursor = count - 1;
			if ( *cursor < 0 ) *cursor = 0;
		}
		m_follow |= m_row != index;
		if ( m_in.accept && count > 0 ) chosen = true;
	}
	// The mouse wheel over the list : it scrolls (3 rows a notch), and the row then under
	// the pointer is the current one, as when it's pointed at (the cursor stays in view).
	if ( m_in.wheel && count > 0 && Hit( r ) ) {
		*scroll -= m_in.wheel * 3;
		if ( *scroll > count - visible ) *scroll = count - visible;
		if ( *scroll < 0 ) *scroll = 0;
		int under = *scroll + (int) ((m_in.mouseY - r.y) / itemH);
		*cursor = under < count ? under : count - 1;
	}
	// Scrolled so the cursor shows.
	if ( *cursor < *scroll ) *scroll = *cursor;
	if ( *cursor >= *scroll + visible ) *scroll = *cursor - visible + 1;
	if ( *scroll > count - visible ) *scroll = count - visible;
	if ( *scroll < 0 ) *scroll = 0;

	const bool bar = count > visible;
	const float barW = bar ? floorf( m_h * 0.25F ) : 0.0F;
	OverlaySetFont( FONT_BODY );
	for ( int i = *scroll; i < count && i < *scroll + visible; i++ ) {
		Rect item = { r.x, r.y + (i - *scroll) * itemH, r.w - barW - (bar ? m_h * 0.5F : 0.0F), itemH };
		if ( Hit( item ) ) {
			if ( m_in.mouseMoved || m_in.mouseClicked ) *cursor = i;
			if ( m_in.mouseClicked ) chosen = true;
		}
		const bool current = i == *cursor;
		const float mid = floorf( item.y + item.h * 0.5F );
		if ( current ) {
			OverlayRoundRect( item.x - m_h * 0.4F, item.y + 1.0F, item.w + m_h * 0.4F, item.h - 2.0F, floorf( m_h * 0.35F ), selected ? UI_ACCENT_SOFT : 0x12FFFFFF );
			if ( selected ) OverlayRoundRect( item.x - m_h * 0.4F, item.y + item.h * 0.25F, 3.0F, item.h * 0.5F, 1.5F, UI_ACCENT );
		}
		float tagW = 0.0F;
		if ( tags && tags[i] && tags[i][0] ) {
			tagW = UiPillWidth( tags[i] );
			UiPill( item.x + item.w - tagW - m_h * 0.2F, mid, tags[i], UI_FIELD, UI_TEXT_DIM );
			tagW += m_h * 0.8F;
		}
		char name[128];
		OverlayFitText( names[i], item.w - tagW, name, sizeof(name) );
		OverlayTextMid( item.x, mid, name, current && selected ? UI_TEXT : UI_TEXT_DIM );
	}
	if ( count <= 0 ) OverlayTextMid( r.x, floorf( r.y + itemH * 0.5F ), "Nothing found", UI_TEXT_FAINT );
	if ( bar ) {   // Where the rows shown are in the whole list.
		const float x = r.x + r.w - barW, h = r.h;
		OverlayRoundRect( x, r.y, barW, h, barW * 0.5F, 0x14FFFFFF );
		OverlayRoundRect( x, floorf( r.y + h * *scroll / count ), barW, floorf( h * visible / count ), barW * 0.5F, 0x66FFFFFF );
	}
	return chosen;
}

bool Menu::Back()
{
	if ( !m_in.back || m_keepOpen ) return false;
	m_keepOpen = true;
	return true;
}



// --------------------------------------------------------------------------------
// Text wrapping for notices and hints.
// --------------------------------------------------------------------------------
static int WrapText( const char* word, float width, char line[][240], int limit )
{
	int n = 0;
	while ( *word && n < limit ) {
		const char* end = word;
		while ( *end && *end != ' ' ) end++;
		char trial[240];
		sprintf_s( trial, "%s%s%.*s", line[n], line[n][0] ? " " : "", (int) (end - word), word );
		if ( line[n][0] && OverlayTextWidth( trial ) > width ) { n++; continue; }
		strcpy_s( line[n], trial );
		word = *end ? end + 1 : end;
	}
	int used = 0;
	for ( int i = 0; i < limit; i++ ) if ( line[i][0] ) used = i + 1;
	return used;
}

void Menu::Notice( const char* title, const char* message )
{
	char line[12][240] = {};
	const float pad = floorf( m_h * 0.75F );
	const float lineH = floorf( m_h * 1.22F );
	const int used = WrapText( message, m_body.w - 2.0F * (m_inset + pad), line, _countof(line) );
	Rect r = NextRow( pad * 2 + m_rowH + used * lineH );
	const float x = r.x + pad;
	const float mid = r.y + pad + m_h * 0.5F;
	UiIcon( ICON_INFO, x + m_h * 0.5F, mid, m_h, UI_WARN );
	OverlaySetFont( FONT_BOLD );
	OverlayTextMid( x + m_h * 1.4F, mid, title, UI_WARN );
	OverlaySetFont( FONT_BODY );
	for ( int i = 0; i < used; i++ )
		OverlayTextMid( x, mid + m_rowH + i * lineH, line[i], UI_TEXT );
}

// --------------------------------------------------------------------------------
// The bottom : the selected row's hint, then the keys.
// --------------------------------------------------------------------------------
void Menu::DrawHint()
{
	if ( !m_hint || !m_hint[0] ) return;
	OverlaySetFont( FONT_SMALL );
	const float iconX = m_hintArea.x + floorf( m_h * 0.5F ), textX = m_hintArea.x + floorf( m_h * 1.45F );
	const float width = m_hintArea.x + m_hintArea.w - textX, lineH = floorf( OverlayLineHeight() * 1.08F );
	char line[HINT_LINES][240] = { "", };
	const int used = WrapText( m_hint, width, line, HINT_LINES );
	const float top = floorf( m_hintArea.y + (m_hintArea.h - used * lineH) * 0.5F );
	UiIcon( ICON_INFO, iconX, floorf( top + lineH * 0.5F ), floorf( m_h * 0.85F ), UI_TEXT_FAINT );
	for ( int i = 0; i < used; i++ ) OverlayTextMid( textX, floorf( top + lineH * (i + 0.5F) ), line[i], UI_TEXT_DIM );
	OverlaySetFont( FONT_BODY );
}

void Menu::DrawFooter()
{
	const char* list  = m_rowCount == 0 ? (m_byPad ? SHOWN_PAD_KEYS : SHOWN_KEYS) : (m_byPad ? LIST_PAD_KEYS : LIST_KEYS);
	const char* usual = m_onPageList ? list : m_editing ? (m_byPad ? TYPING_PAD_KEYS : COLOUR_KEYS) : (m_byPad ? DEFAULT_PAD_KEYS : DEFAULT_KEYS);
	const char* keys  = m_keys ? m_keys : usual;
	const float mid = floorf( m_foot.y + m_foot.h * 0.5F );
	float w = UiKeysWidth( keys );
	float x = m_panel.x + m_pad;
	if ( w > m_panel.w - 2.0F * m_pad ) x = m_panel.x + floorf( (m_panel.w - w) * 0.5F );   // (Wider than the panel : centred, cut at both ends.)
	UiKeys( x, mid, keys, UI_TEXT_DIM );
}

void Menu::End()
{
	EndRows();
	if ( m_group >= 0 ) EndGroup();
	m_pageCount = m_declPage;
	// A download offer can disappear while its name is being edited.
	if ( !m_editDrawn ) m_editing = false;
	m_rowCount = m_declSelectable;
	if ( m_row >= m_rowCount ) m_row = m_rowCount > 0 ? m_rowCount - 1 : 0;
	for ( int i = 0; i < MAX_PAGES; i++ ) m_tabY[i] = m_nextTabY[i];
	for ( int i = 0; i < MAX_GROUPS; i++ ) m_groupY[i] = m_nextGroupY[i];
	for ( int i = 0; i < MAX_ANIMS; i++ ) m_rowY[i] = m_nextRowY[i];

	if ( m_page < 0 ) {   // No page showing (its group was closed).
		OverlaySetFont( FONT_SMALL );
		const char* text = "Choose a page on the left.";
		OverlayTextMid( m_body.x, floorf( m_body.y + m_h ), text, UI_TEXT_FAINT );
		OverlaySetFont( FONT_BODY );
	}
	DrawHint();
	DrawFooter();
	m_snap = false;
	OverlaySetAlpha( 1.0F );

	if ( m_in.back && !m_keepOpen ) {
		if ( m_byPad && !m_onPageList && m_rowCount > 0 ) m_onPageList = true;
		else Close();
	}
}
