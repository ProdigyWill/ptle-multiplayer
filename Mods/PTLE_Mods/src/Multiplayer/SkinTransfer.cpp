#include "Characters.h"
#include "SkinFile.h"

#include "Network.h"
#include "Outfits.h"
#include "MenuPages.h"
#include "menu.h"
#include "overlay.h"
#include "ui.h"
#include "net/transport.h"
#include "tests.h"


// Each request asks for one chunk. Stopping requests cancels the download, even if
// the last packet is lost. The relay stamps the sender and routes by target.
static const int CHUNK = 1280;
static const int MAX_CHUNKS = (SkinFile::MAX_BYTES + CHUNK - 1) / CHUNK;
enum SkinOp : uint8_t { REQUEST, DATA };

#pragma pack(push, 1)
struct SkinMessage
{
	uint8_t target;
	uint8_t op;
	uint8_t id[CHARACTER_ID_SIZE];
	uint16_t chunk;
	uint32_t size;
};
#pragma pack(pop)
static_assert( PACKET_HEADER_SIZE + sizeof(SkinMessage) + CHUNK <= MAX_PACKET, "Skin packet too large" );

static bool Same( const uint8_t* a, const uint8_t* b )
{
	return a && b && !memcmp(a, b, CHARACTER_ID_SIZE);
}

static bool Supported()
{
	return g_transport && g_transport->RoutesSkins();
}

// Consent applies to this one file in this room : not to a copy of it under another name,
// which the room would hear. Renamed, it stays shared (it keeps its path's place).
// Cache the checked bytes so
// a player asking for more chunks can't make us repeatedly read the file.
static bool g_share;
static bool g_downloadsAllowed;
static bool g_reviewing;
static bool g_returnToOffers;
static uint8_t g_sharedId[CHARACTER_ID_SIZE];
static const char* g_sharedPath;
static uint8_t g_source[SkinFile::MAX_BYTES];
static int g_sourceSize;
static uint32_t g_lastReply;

// The chunk each player asked for last. They're answered in turn : several players
// can download at once, and none waits behind another whose requests come first.
struct Waiting
{
	bool asked;
	uint16_t chunk;
	uint32_t serial;
};
static Waiting g_waiting[MAX_PEERS];
static int g_lastAnswered;

#ifdef PTLE_MP_EMBEDTESTS
static int g_fault;
void TestSkinFault( int fault )
{
	g_fault = fault;
}

// For this many requests, another player's comes just before each real one.
static int g_rivalRequests;
void TestRivalDownload( int requests )
{
	g_rivalRequests = requests;
}

// The page's next button waits this many frames, as if the game's thread had the network.
static int g_heldFrames;
void TestHoldSkinAction( int frames )
{
	g_heldFrames = frames;
}
#endif

bool SharingCharacter()
{
	return g_share && Supported() && CharacterPath() == g_sharedPath && Same(g_sharedId, CharacterId());
}

const char* SharedSkinName()
{
	return SharingCharacter() ? CharacterNameAt( g_sharedPath ) : 0;
}

static void SetSharing( bool on )
{
	g_share = false;
	memset( g_waiting, 0, sizeof(g_waiting) );
	if ( on && Supported() && CharacterId() ) {
		memcpy( g_sharedId, CharacterId(), CHARACTER_ID_SIZE );
		g_sharedPath = CharacterPath();
		g_share = ReadSkin( g_sharedPath, g_sharedId, g_source, &g_sourceSize );
	}
	g_lastInfoSent = 0;
}

enum DownloadState { IDLE, CONFIRM, RECEIVING };
struct Download
{
	DownloadState state;
	int player;
	char name[MAX_SKIN_NAME + 1];
	const char* nameError;
	uint8_t id[CHARACTER_ID_SIZE];
	uint32_t serial;
	uint32_t progress, lastRequest;
	int size, bytes, first;
	bool received[MAX_CHUNKS];
	uint32_t asked[MAX_CHUNKS];
};

static Download g_download;

// What a button of the page asked for. The page is on the drawing thread, and may not
// change any of this while the game's thread is updating the network : it's only noted
// here, and done on the first frame that gets the network's lock (DoSkinAction), the next
// one nearly always. Only the drawing thread uses it.
enum SkinActionType { ACTION_NONE, ACTION_SHARE, ACTION_STOP_SHARING, ACTION_ALLOW_DOWNLOADS, ACTION_ASK, ACTION_CONFIRM, ACTION_CANCEL };
struct SkinAction
{
	SkinActionType type;
	int player;       // ACTION_ASK's.
	LONG room;        // g_roomsJoined then : an answer given in one room doesn't count in the next.
};
static SkinAction g_action;
static volatile LONG g_roomsJoined = 0;

static void AskFor( SkinActionType type, int player = -1 )
{
	g_action.type   = type;
	g_action.player = player;
	g_action.room   = g_roomsJoined;
}

static uint8_t g_result[SkinFile::MAX_BYTES];
static const char* g_status;

// Keep transfers below 63 packets per second combined. The relay allows 150
// and the game normally needs 60 for snapshots, plus info and control packets.
static uint32_t Interval()
{
	return SharingCharacter() && g_download.state == RECEIVING ? 32 : 16;
}

static void Finish( const char* status )
{
	g_download.state = IDLE;
	g_status = status;
}

void ResetSharing()
{
	InterlockedIncrement( &g_roomsJoined );
	g_share = false;
	memset( g_waiting, 0, sizeof(g_waiting) );
	g_downloadsAllowed = false;
	g_reviewing = false;
	g_returnToOffers = false;
	Finish( 0 );
}

void ForgetTransfer( int player )
{
	g_waiting[player].asked = false;
	if ( g_download.state != IDLE && g_download.player == player ) Finish( "Player left" );
}

static bool Offered( int player )
{
	const PlayerInfo& p = g_players[player];
	return Supported() && p.present && p.hasCharacter && p.sharing && !p.characterPath;
}

static void Ask( int player )
{
	if ( !g_downloadsAllowed || g_download.state != IDLE || !Offered(player) ) return;
	g_status = LibraryError();   // Before the download rather than after it.
	if ( g_status ) return;
	Download& d = g_download;
	memset( &d, 0, sizeof(d) );
	d.state = CONFIRM;
	d.player = player;
	SuggestSkinName( d.name, g_players[player].skinName, PlayerName(player) );
	d.nameError = SkinNameError( d.name );
	memcpy( d.id, g_players[player].characterId, CHARACTER_ID_SIZE );
}

static bool StillOffered()
{
	int player = g_download.player;
	return g_downloadsAllowed && Offered(player) && Same(g_download.id, g_players[player].characterId);
}

static void Confirm( uint32_t now )
{
	if ( g_download.state != CONFIRM || !StillOffered() ) return;
	g_download.nameError = SkinNameError( g_download.name );
	if ( g_download.nameError ) return;
	static uint32_t serial = now;
	g_download.serial = ++serial;
	g_download.state = RECEIVING;
	g_download.progress = now;
}

void DoSkinAction()
{
#ifdef PTLE_MP_EMBEDTESTS
	if ( g_action.type != ACTION_NONE && g_heldFrames > 0 ) { g_heldFrames--; return; }
#endif
	const SkinAction action = g_action;
	g_action.type = ACTION_NONE;
	if ( action.type == ACTION_NONE || action.room != g_roomsJoined ) return;

	TestEnterNetwork();
	switch ( action.type )
	{
	case ACTION_SHARE:
		SetSharing( true );
		g_status = g_share ? 0 : "Cannot share this file";
		break;
	case ACTION_STOP_SHARING:
		SetSharing( false );
		g_status = 0;
		break;
	case ACTION_ALLOW_DOWNLOADS:
		g_downloadsAllowed = true;
		break;
	case ACTION_ASK:
		// The highlight moves here, with the page : the list can be drawn again before this,
		// and took it for itself. The review page then started on Confirm.
		Ask( action.player );
		g_returnToOffers = true;
		g_menu.FocusRow( 0 );
		break;
	case ACTION_CONFIRM:
		Confirm( NetNowMs() );
		break;
	case ACTION_CANCEL:
		if ( g_download.state != IDLE ) Finish( "Cancelled" );   // (Else it ended meanwhile, and says how.)
		break;
	}
	TestLeaveNetwork();
}

static void Send( int me, uint32_t serial, const SkinMessage& message, const uint8_t* data, int bytes )
{
	uint8_t packet[MAX_PACKET];
	EncodeHeader( PACKET_SKIN, (uint8_t) me, serial, packet );
	memcpy( packet + PACKET_HEADER_SIZE, &message, sizeof(message) );
	int length = PACKET_HEADER_SIZE + sizeof(message);
	if ( bytes ) memcpy( packet + length, data, bytes );
	g_transport->Send( packet, length + bytes );
}

// One chunk at a time, to the next player waiting.
static void AnswerRequests( int me, uint32_t now )
{
	if ( me < 0 || !SharingCharacter() || now - g_lastReply < Interval() ) return;
	for ( int i = 1; i <= MAX_PEERS; i++ ) {
		int player = (g_lastAnswered + i) % MAX_PEERS;
		Waiting& w = g_waiting[player];
		if ( !w.asked ) continue;
		w.asked = false;
		g_lastAnswered = player;
		g_lastReply = now;

		SkinMessage m;
		m.target = (uint8_t) player;
		m.op = DATA;
		memcpy( m.id, g_sharedId, CHARACTER_ID_SIZE );
		m.chunk = w.chunk;
		m.size = g_sourceSize;
		int offset = w.chunk * CHUNK;
		int bytes = g_sourceSize - offset;
		Send( me, w.serial, m, g_source + offset, bytes < CHUNK ? bytes : CHUNK );
		return;
	}
}

void ReceiveSkin( int me, int player, uint32_t serial, const uint8_t* data, int length, uint32_t now )
{
	if ( me < 0 || me == player || !Supported() || length < (int) sizeof(SkinMessage) ) return;
	SkinMessage m;
	memcpy( &m, data, sizeof(m) );
	length -= sizeof(m);
	if ( m.target != me || m.chunk >= MAX_CHUNKS ) return;
	int offset = m.chunk * CHUNK;
	if ( m.op == REQUEST ) {
		if ( length || m.size || !SharingCharacter() || !Same(m.id, g_sharedId) ) return;
		if ( offset >= g_sourceSize ) return;
#ifdef PTLE_MP_EMBEDTESTS
		const int rival = MAX_PEERS - 1;   // Nobody : the relay drops its replies.
		if ( g_rivalRequests > 0 && player != rival ) {
			g_rivalRequests--;
			ReceiveSkin( me, rival, serial, data, sizeof(m), now );
		}
#endif
		g_waiting[player] = { true, m.chunk, serial };
		return;
	}

	Download& d = g_download;
	if ( d.state != RECEIVING || player != d.player || serial != d.serial || !StillOffered() ) return;
	if ( !Same(m.id, d.id) || !d.asked[m.chunk] || d.received[m.chunk] ) return;
#ifdef PTLE_MP_EMBEDTESTS
	// Damage one reply locally. No malformed traffic is sent to the relay.
	if ( g_fault == 1 ) {
		length--;
		g_fault = 0;
	}
	if ( g_fault == 2 && m.chunk == 5 ) {
		g_fault = 0;
		g_netLog( "[AT] Dropped chunk 5.\n" );
		return;
	}
#endif
	if ( m.op != DATA || m.size < SkinFile::MIN_BYTES || m.size > SkinFile::MAX_BYTES ||
		(d.size && m.size != d.size) || offset >= (int) m.size ) {
		Finish( "Invalid skin packet" );
		return;
	}
	int remaining = m.size - offset;
	if ( length != (remaining < CHUNK ? remaining : CHUNK) ) {
		Finish( "Invalid chunk length" );
		return;
	}
	memcpy( g_result + offset, data + sizeof(m), length );
	d.received[m.chunk] = true;
	d.size = m.size;
	d.bytes += length;
	d.progress = now;
	while ( d.first < MAX_CHUNKS && d.received[d.first] ) d.first++;
	if ( d.bytes != d.size ) return;

	const char* error = InstallSkin( g_result, d.size, d.id, d.name );
	if ( !error ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			PlayerInfo& p = g_players[i];
			if ( p.present && p.hasCharacter && Same(p.characterId, d.id) ) p.characterPath = FindCharacter( d.id );
		}
	}
	Finish( error );   // The player row shows Installed on success.
}

void UpdateTransfers( int me, uint32_t now )
{
	if ( g_share && !SharingCharacter() ) SetSharing( false );
	AnswerRequests( me, now );
	Download& d = g_download;
	if ( d.state == IDLE ) return;
	if ( me < 0 || !StillOffered() ) {
		Finish( "Offer ended" );
		return;
	}
	if ( d.state != RECEIVING ) return;
	// No limit on the whole download : it's slow when many share one player's bandwidth.
	if ( now - d.progress > 10000 ) {
		Finish( "Download timed out" );
		return;
	}
	// Leave bandwidth for snapshots. Retry holes in a bounded sliding window.
	if ( now - d.lastRequest < Interval() ) return;
	int chunks = d.size ? (d.size + CHUNK - 1) / CHUNK : 1;
	for ( int i = d.first; i < chunks && i < d.first + 64; i++ ) {
		if ( d.received[i] || (d.asked[i] && now - d.asked[i] < 650) ) continue;
		SkinMessage request = {};
		request.target = (uint8_t) d.player;
		request.op = REQUEST;
		memcpy( request.id, d.id, CHARACTER_ID_SIZE );
		request.chunk = (uint16_t) i;
#ifdef PTLE_MP_EMBEDTESTS
		if ( i == 5 && d.asked[i] ) g_netLog( "[AT] Retrying chunk 5.\n" );
#endif
		d.asked[i] = now;
		d.lastRequest = now;
		Send( me, d.serial, request, 0, 0 );
		break;
	}
}

// Review once per room. Accepting only reveals the offers. Each file still
// requires a separate confirmation bound to the sender and full digest.
static void DownloadNotice()
{
	g_menu.Section( "Skin downloads" );
	g_menu.Notice( "Only download from people you trust",
		"Player-made skins may contain offensive content or crash the game even after file checks. "
		"Each download needs your approval. Saved skins stay on your PC after you leave." );
	if ( g_menu.Action("Keep downloads off", "You can review this notice again later.") )
		g_reviewing = false;
	else if ( g_menu.Action("I accept the risks", "Enable downloads for this room. You still choose and confirm each file.") ) {
		AskFor( ACTION_ALLOW_DOWNLOADS );
		g_reviewing = false;
	}
}

static void TransferMenu()
{
	Download& d = g_download;
	g_menu.Section( d.state == CONFIRM ? "Review download" : "Downloading skin" );
	g_menu.Info( "From", PlayerName(d.player) );
	char id[16];
	sprintf_s( id, "%02x%02x%02x%02x%02x%02x", d.id[0], d.id[1], d.id[2], d.id[3], d.id[4], d.id[5] );
	g_menu.Info( "Skin ID", id );
	if ( d.state == CONFIRM ) {
		g_menu.Info( "File size", "Up to 2.25 MB" );
		const char* name = g_menu.NameField( "Save as", d.name, "Your name for it, without .skin. The suggested one is what its owner calls it. Enter saves your edit." );
		if ( name ) {
			d.nameError = SkinNameError( name );
			if ( !d.nameError ) strcpy_s( d.name, name );
		}
		if ( d.nameError ) g_menu.Info( "Name", d.nameError, Menu::GOLD );
		g_menu.Notice( "Save this skin?", "You will see it on this player right away. Your own appearance stays the same." );
	}
	else if ( d.size ) {
		char progress[48];
		sprintf_s( progress, "%.2f of %.2f MB", d.bytes / 1000000.0, d.size / 1000000.0 );
		g_menu.Progress( progress, 100 * d.bytes / d.size );
	}
	else g_menu.Info( "Waiting for the first packet", 0, Menu::DIM );
	if ( g_menu.Action("Cancel", "Return to your skins without saving the file.") )
		AskFor( ACTION_CANCEL );
	else if ( d.state == CONFIRM && g_menu.Action("Confirm download", "Save this skin on your PC. Only accept skins from people you trust.") ) {
		if ( !d.nameError ) AskFor( ACTION_CONFIRM );
		g_menu.FocusRow( 0 );
	}
}

static void MySkin( bool online )
{
	CharacterMenu();
	if ( !CharacterId() ) {
		if ( online ) g_menu.Info( "Share with room", "Choose a skin first", Menu::DIM );
		return;
	}

	if ( g_myWornOutfit >= 0 && g_myWornOutfit < NUM_OUTFITS )
		g_menu.Info( "Friends without this skin see", OUTFITS[g_myWornOutfit].name );
	if ( !online ) return;
	bool on = SharingCharacter();
	if ( g_menu.Toggle("Share with room", &on, "Anyone in this room can save the skin you wear, and sees its name. Only share files you can distribute.") )
		AskFor( on ? ACTION_SHARE : ACTION_STOP_SHARING );
}

void SkinMenu()
{
	if ( g_download.state != IDLE ) {
		TransferMenu();
		return;
	}

	const int me = g_transport ? g_transport->PlayerId() : -1;
	const bool online = g_networked && me >= 0 && Supported();
	int offers = 0, skins = 0;
	if ( online ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			if ( i == me || !g_players[i].present || !g_players[i].hasCharacter ) continue;
			skins++;
			if ( Offered(i) ) offers++;
		}
	}
	if ( !offers ) g_reviewing = false;
	if ( g_reviewing ) {
		DownloadNotice();
		return;
	}

	// Leave room for every player and the last transfer result.
	if ( skins < 5 ) g_menu.Section( "My skin" );
	MySkin( online );
	g_menu.Section( "Room skins" );
	if ( !online ) {
		g_menu.Info( "Sharing", g_networked && me >= 0 ? "Needs a compatible relay" : "Join a room to share skins" );
		return;
	}

	// Return to the offers even if installing the first skin added a selector.
	if ( g_returnToOffers ) {
		if ( offers ) g_menu.FocusNextRow();
		else g_menu.FocusRow( 0 );
		g_returnToOffers = false;
	}
	if ( g_status ) g_menu.Info( "Transfer", g_status, Menu::GOLD );
	if ( offers && !g_downloadsAllowed ) {
		char count[48];
		sprintf_s( count, "%d available", offers );
		if ( g_menu.Button("Review downloads", count, "Downloads are off. Read the risks before enabling them for this room.") ) {
			g_reviewing = true;
			g_returnToOffers = true;
			g_menu.FocusRow( 0 );
		}
		return;
	}

	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const PlayerInfo& p = g_players[i];
		if ( i == me || !p.present || !p.hasCharacter ) continue;
		char label[MAX_NAME + MAX_SKIN_NAME + 8];
		strcpy_s( label, p.name );
		if ( p.sharing && p.skinName[0] ) {
			strcat_s( label, "  " OVERLAY_DOT "  " );
			strcat_s( label, p.skinName );
		}
		if ( p.characterPath ) g_menu.PlayerStatus( i, p.name, "Installed", UI_GOOD );
		else if ( !p.sharing ) g_menu.PlayerStatus( i, label, "Not shared", UI_TEXT_DIM );
		else if ( g_menu.PlayerStatus(i, label, "Download", UI_ACCENT, "Review this player's skin before saving it.") ) {
			AskFor( ACTION_ASK, i );
			return;
		}
	}
	if ( !skins ) g_menu.Info( "No other custom skins in this room", 0, Menu::DIM );
}

#ifdef PTLE_MP_EMBEDTESTS
bool TestDownloadsAllowed()
{
	return g_downloadsAllowed;
}

bool TestDisclaimerBlocks( int player, bool open )
{
	if ( !Offered(player) || g_reviewing != open || g_downloadsAllowed ) return false;
	Ask( player );
	return g_download.state == IDLE;
}

bool TestSkinError()
{
	return g_status && !strcmp(g_status, "Invalid chunk length");
}

int TestDownloadBytes()
{
	return g_download.state == RECEIVING ? g_download.bytes : -1;
}

// As the page's Share with room.
void TestShare()
{
	AskFor( ACTION_SHARE );
}

// The name the review page suggests.
const char* TestSkinName()
{
	return g_download.name;
}

bool TestAwaitingConsent()
{
	return g_download.state == CONFIRM && !g_download.lastRequest && !g_download.bytes;
}
#endif
