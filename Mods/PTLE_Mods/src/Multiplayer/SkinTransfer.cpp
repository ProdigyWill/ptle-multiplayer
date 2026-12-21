#include "Characters.h"
#include "SkinFile.h"

#include "Network.h"
#include "MenuPages.h"
#include "menu.h"
#include "net/transport.h"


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

// Consent applies to this one model in this room. Cache the checked bytes so
// a player asking for more chunks can't make us repeatedly read the file.
static bool g_share;
static bool g_downloadsAllowed;
static bool g_reviewing;
static uint8_t g_sharedId[CHARACTER_ID_SIZE];
static uint8_t g_source[SkinFile::MAX_BYTES];
static int g_sourceSize;
static uint32_t g_lastReply;

#ifdef PTLE_MP_EMBEDTESTS
static int g_fault;
void TestSkinFault( int fault )
{
	g_fault = fault;
}
#endif

bool SharingCharacter()
{
	return g_share && Supported() && Same(g_sharedId, CharacterId());
}

static void SetSharing( bool on )
{
	g_share = false;
	if ( on && Supported() && CharacterId() ) {
		memcpy( g_sharedId, CharacterId(), CHARACTER_ID_SIZE );
		g_share = ReadSkin( CharacterPath(), g_sharedId, g_source, &g_sourceSize );
	}
	g_lastInfoSent = 0;
}

enum DownloadState { IDLE, CONFIRM, RECEIVING };
struct Download
{
	DownloadState state;
	int player;
	uint8_t id[CHARACTER_ID_SIZE];
	uint32_t serial;
	uint32_t started, progress, lastRequest;
	int size, bytes, first;
	bool received[MAX_CHUNKS];
	uint32_t asked[MAX_CHUNKS];
};

static Download g_download;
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
	g_share = false;
	g_downloadsAllowed = false;
	g_reviewing = false;
	Finish( 0 );
}

void ForgetTransfer( int player )
{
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
	g_status = 0;
	Download& d = g_download;
	memset( &d, 0, sizeof(d) );
	d.state = CONFIRM;
	d.player = player;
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
	static uint32_t serial = now;
	g_download.serial = ++serial;
	g_download.state = RECEIVING;
	g_download.started = now;
	g_download.progress = now;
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
		if ( offset >= g_sourceSize || now - g_lastReply < Interval() ) return;
		g_lastReply = now;
		m.target = (uint8_t) player;
		m.op = DATA;
		m.size = g_sourceSize;
		int bytes = g_sourceSize - offset;
		Send( me, serial, m, g_source + offset, bytes < CHUNK ? bytes : CHUNK );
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

	const char* error = InstallSkin( g_result, d.size, d.id );
	if ( !error ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			PlayerInfo& p = g_players[i];
			if ( p.present && p.hasCharacter && Same(p.characterId, d.id) ) p.characterPath = FindCharacter( d.id );
		}
	}
	Finish( error ? error : "Installed" );
}

void UpdateTransfers( int me, uint32_t now )
{
	if ( g_share && !SharingCharacter() ) SetSharing( false );
	Download& d = g_download;
	if ( d.state == IDLE ) return;
	if ( me < 0 || !StillOffered() ) {
		Finish( "Offer ended" );
		return;
	}
	if ( d.state != RECEIVING ) return;
	if ( now - d.progress > 10000 || now - d.started > 180000 ) {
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
	if ( !g_reviewing ) {
		if ( g_menu.Action("Review skin downloads", "Downloads are off. Read the risks before enabling them for this room.") ) {
			g_reviewing = true;
			g_menu.FocusRow( 0 );
		}
		return;
	}

	g_menu.Section( "Skin downloads" );
	g_menu.Notice( "Only download from people you trust",
		"Player-made skins may contain offensive content or crash the game even after file checks. "
		"Each download needs your approval. Saved skins stay on your PC after you leave." );
	// Declare both rows before restoring focus. Otherwise the menu clamps it
	// to the first row when the player declines.
	bool decline = g_menu.Action( "Keep downloads off", "You can review this notice again later." );
	bool accept = g_menu.Action( "I accept the risks", "Enable downloads for this room. You still choose and confirm each file." );
	if ( decline || accept ) {
		g_downloadsAllowed = accept;
		g_reviewing = false;
		g_menu.FocusRow( CharacterId() ? 1 : 0 );
	}
}

bool ReviewingDownloads()
{
	return g_reviewing && Supported();
}

void SkinMenu()
{
	if ( !Supported() ) {
		if ( g_status ) g_menu.Info( "Skin", g_status, Menu::GOLD );
		if ( CharacterId() ) g_menu.Info( "Skin sharing", "Needs a compatible relay" );
		else g_menu.Info( "Custom skin", "Choose in Appearance" );
		return;
	}
	bool review = false;
	if ( !g_downloadsAllowed ) {
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			if ( !Offered(i) ) continue;
			review = true;
			break;
		}
	}
	if ( !review ) g_reviewing = false;
	if ( g_reviewing ) {
		DownloadNotice();
		return;
	}
	g_menu.Section( "Custom skins" );
	if ( CharacterId() ) {
		bool on = SharingCharacter();
		char label[64];
		sprintf_s( label, "Share %s", CharacterName() );
		if ( g_menu.Toggle(label, &on, "Anyone in this room can save this skin. Only share files you can distribute.") ) {
			g_status = 0;
			SetSharing( on );
			if ( on && !g_share ) g_status = "Cannot share this file";
		}
	}
	else g_menu.Info( "My skin", "Choose in Appearance" );
	if ( g_status ) g_menu.Info( "Skin", g_status, Menu::GOLD );
	Download& d = g_download;
	if ( d.state != IDLE ) {
		char label[64];
		sprintf_s( label, "%.24s / %02x%02x%02x%02x%02x%02x", PlayerName(d.player), d.id[0], d.id[1], d.id[2], d.id[3], d.id[4], d.id[5] );
		g_menu.Info( "Skin", label );
		if ( g_menu.Action("Cancel", "Stop this transfer and discard partial data.") ) {
			Finish( "Cancelled" );
			return;
		}
		if ( d.state == CONFIRM ) {
			if ( g_menu.Button("Confirm download", "Up to 2.25 MB", "Save this skin to Characters and show it in game. Only accept skins from people you trust.") )
				Confirm( NetNowMs() );
		}
		else {
			char progress[32];
			sprintf_s( progress, "%d%%", d.size ? 100 * d.bytes / d.size : 0 );
			g_menu.Info( "Downloading", progress );
		}
		return;
	}
	if ( review ) {
		DownloadNotice();
		return;
	}
	for ( int i = 0; i < MAX_PEERS; i++ ) {
		const PlayerInfo& p = g_players[i];
		if ( !p.present || !p.hasCharacter || p.characterPath ) continue;
		if ( !p.sharing ) g_menu.Info( p.name, "Not shared" );
		else if ( g_menu.Button("Download", p.name, "Review this player's missing skin before downloading.") ) Ask( i );
	}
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

bool TestAwaitingConsent()
{
	return g_download.state == CONFIRM && !g_download.lastRequest && !g_download.bytes;
}
#endif
