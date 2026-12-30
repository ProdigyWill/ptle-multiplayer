// Custom levels with other players : one game refusing bad levels (PTLE_MP_LEVELTEST=11), and
// two that invite, join, get a level and race (12 and 13, PTLE_MP_COURSE : the course).

#include "tests/test_level.h"

#include "levels/CustomLevels.h"
#include "levels/LevelClock.h"
#include "levels/LevelHud.h"
#include "levels/LevelLibrary.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"
#include "levels/LevelPlace.h"
#include "levels/LevelRace.h"
#include "levels/LevelRoom.h"
#include "levels/LevelsMenu.h"
#include "levels/LevelShare.h"
#include "Input.h"
#include "Network.h"
#include "Puppets.h"
#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "menu.h"
#include "MenuPages.h"

#include "util/MemoryWriter.h"

#include <limits>

#ifdef PTLE_MP_EMBEDTESTS

static const uint32_t ARENA = 0xCFD2FE10;

static void Done()
{
	mp_log( "[AT] ROOM : %d wrong.\n", g_wrong );
	InterlockedExchange( &g_autotestDone, g_wrong ? 2 : 1 );
}

// Waited this long for something that doesn't come : the test ends.
static bool TooLong( const char* what, DWORD elapsed, DWORD limit )
{
	if ( elapsed < limit ) return false;
	Check( what, false );
	Done();
	return true;
}


// --------------------------------------------------------------------------------
// The test's own library, in this game's log folder : empty at first.
// --------------------------------------------------------------------------------

static std::string g_library;

static int CountFiles( const std::string& folder )
{
	int count = 0;
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( (folder + "\\*").c_str(), &entry );
	if ( search == INVALID_HANDLE_VALUE ) return 0;
	do if ( !(entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ) count++;
	while ( FindNextFileA( search, &entry ) );
	FindClose( search );
	return count;
}

static void DeleteLevels( const std::string& folder )
{
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( (folder + "\\*.level").c_str(), &entry );
	if ( search == INVALID_HANDLE_VALUE ) return;
	do DeleteFileA( (folder + "\\" + entry.cFileName).c_str() );
	while ( FindNextFileA( search, &entry ) );
	FindClose( search );
}

static void MakeLibrary()
{
	g_library = std::string( g_logDir ) + "\\levels";
	CreateDirectoryA( g_library.c_str(), 0 );
	DeleteLevels( g_library + "\\Downloaded" );
	DeleteLevels( g_library );
	TestLevelsFolder( g_library.c_str() );
}

static std::string ReadText( const std::string& path )
{
	std::string text;
	FILE* f = 0;
	if ( fopen_s( &f, path.c_str(), "rb" ) != 0 || !f ) return text;
	for ( int c = fgetc( f ); c != EOF; c = fgetc( f ) ) text += (char) c;
	fclose( f );
	return text;
}

static void WriteText( const std::string& path, const std::string& text )
{
	FILE* f = 0;
	if ( fopen_s( &f, path.c_str(), "wb" ) != 0 || !f ) return;
	fwrite( text.c_str(), 1, text.size(), f );
	fclose( f );
}


// --------------------------------------------------------------------------------
// Bad levels (11). They're handed to the code that reads other players' packets, as if a
// player had sent them.
// --------------------------------------------------------------------------------

static const int SENDER = 5;   // Nobody : the test speaks for them.

static const char GOOD[] =
	"name ../../../evil\nauthor Someone\nbase CFD2FE10\nremove EIPusca EIPuscaMinion EIPuscaRigidBody EIProjectileGen EICinematic\n"
	"remove EIParticleEmitDanger EICameraBossPenguin EICameraWatch\nstart 0 -120 6.5 0\nfall 2\nmodel disc 43D0085C\npiece disc 0 -120 0 0\n";

static std::string With( const char* line )
{
	return std::string( GOOD ) + line + "\n";
}

// Its first piece loops and hurts, so it lets him through. The good one's first is its start.
static std::string Looping()
{
	std::string text = GOOD;
	return text.insert( text.find( "piece" ), "piece disc 60 -40 40 0 move 0 0 -20 4 loop hurts\n" );
}

static std::string TooManySignals()
{
	std::string text = GOOD;
	for ( int i = 0; i <= MAX_SIGNALS; i++ ) text += "signal s" + std::to_string( i ) + " again\n";
	return text;
}

static void SendChunk( uint32_t hash, uint32_t size, int chunk, const char* bytes, int length )
{
	uint8_t data[1400];
	MemoryWriter w( data, sizeof(data) );
	w.write<uint8_t>( LEVEL_DATA );
	w.write<uint32_t>( hash );
	w.write<uint32_t>( size );
	w.write<uint16_t>( (uint16_t) chunk );
	w.write( bytes, length );
	ReceiveLevelPacket( 0, SENDER, data, w.getPtr(), NetNowMs() );
}

// Asked for and sent whole. True : it was taken.
static bool Sent( const std::string& text, uint32_t hash )
{
	const std::string folder = g_library + "\\Downloaded";
	const int before = CountFiles( folder );
	TestDownload( "A test", hash, (uint32_t) text.size() );
	for ( int chunk = 0; chunk * LEVEL_CHUNK < (int) text.size(); chunk++ ) {
		const int left = (int) text.size() - chunk * LEVEL_CHUNK;
		SendChunk( hash, (uint32_t) text.size(), chunk, &text[chunk * LEVEL_CHUNK], left < LEVEL_CHUNK ? left : LEVEL_CHUNK );
	}
	LevelDownload download;
	GetLevelDownload( download );
	mp_log( "[AT] ROOM : %s\n", download.error[0] ? download.error : "taken" );
	AskForLevel( LEVEL_NOTHING );   // (It would go there.)
	return !download.on && !download.error[0] && CountFiles( folder ) == before + 1;
}

static std::string Repeated( const char* line, int times )
{
	std::string all;
	for ( int i = 0; i < times; i++ ) all += line;
	return all;
}

static bool Refused( const std::string& text )
{
	const int before = CountFiles( g_library + "\\Downloaded" );
	const bool taken = Sent( text, NameCRC( text.c_str(), (int) text.size() ) );
	return !taken && CountFiles( g_library + "\\Downloaded" ) == before;
}

// A place of its own, made here : a square floor and one model like it, as LevelPlace.h has them.
struct PlaceMaker
{
	std::string bytes;
	uint32_t shader     = 0x1F0F3D51;   // "collision".
	float    ambient    = 0.5F, reach = 50.0F;
	uint8_t  material   = 0;
	uint16_t lastCorner = 3, lights = 0;
	int      models     = 1, meshes = 1, triangles = 1;   // (The triangles : of what's solid, over and over.)

	template <typename T> void Put( T value ) { bytes.append( (const char*) &value, sizeof(value) ); }

	// Lists of 16-bit numbers : the low bytes of how much each differs from the last, then the high ones.
	void PutLists( const uint16_t* numbers, int lists, int count )
	{
		std::string high;
		for ( int list = 0; list < lists; list++ ) {
			uint16_t last = 0;
			for ( int i = 0; i < count; i++ ) {
				const uint16_t step = (uint16_t) (numbers[i * lists + list] - last);
				last = numbers[i * lists + list];
				bytes += (char) (step & 0xFF);
				high  += (char) (step >> 8);
			}
		}
		bytes += high;
	}

	void PutMesh( bool solid )
	{
		static const uint16_t CORNERS[] = { 0, 0, 0, 6400, 0, 0, 6400, 6400, 0, 0, 6400, 0 }, COORDS[] = { 0, 0, 512, 0, 512, 512, 0, 512 };
		std::vector<uint16_t> list = { 0, 1, 2, 0, 2, lastCorner };
		const int count = solid ? 2 * triangles : 2;
		for ( int i = 2; i < count; i++ )
			for ( int k = 0; k < 3; k++ ) list.push_back( list[k] );
		Put<uint8_t>( material );
		Put<uint16_t>( 4 );
		Put<uint16_t>( (uint16_t) count );
		Put( -reach );
		Put( -120.0F - reach );
		Put( 0.0F );
		PutLists( CORNERS, 3, 4 );
		if ( !solid ) {
			PutLists( COORDS, 2, 4 );
			bytes.append( 16, (char) 128 );
		}
		PutLists( &list[0], 3, count );
	}

	void PutShape()
	{
		Put<uint16_t>( 1 );
		Put<uint8_t>( 0 );
		Put<uint8_t>( (uint8_t) meshes );
		for ( int i = 0; i < meshes; i++ ) PutMesh( false );
		Put<uint16_t>( 1 );
		PutMesh( true );
	}

	// The level's lines : base 64, of deflate data that isn't packed.
	std::string Lines( const char* more = "", size_t cut = 0 )
	{
		static const char DIGITS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

		bytes = "PLC1";
		Put<uint16_t>( 1 );
		Put( shader );
		for ( int i = 0; i < 3; i++ ) Put( ambient );
		Put( lights );
		PutShape();
		Put<uint16_t>( (uint16_t) models );
		for ( int i = 0; i < models; i++ ) PutShape();
		bytes.resize( bytes.size() - cut );

		static const size_t BLOCK = 60000;
		std::string packed;
		for ( size_t at = 0; at < bytes.size(); at += BLOCK ) {
			const std::string block = bytes.substr( at, BLOCK );
			const uint16_t size = (uint16_t) block.size(), inverse = (uint16_t) ~size;
			packed += (char) (at + BLOCK >= bytes.size());   // The last one ?
			packed.append( (const char*) &size, 2 );
			packed.append( (const char*) &inverse, 2 );
			packed += block;
		}
		packed.resize( (packed.size() + 2) / 3 * 3 );   // (What's after the end isn't read.)
		std::string line = "place ";
		for ( size_t i = 0; i < packed.size(); i += 3 ) {
			const uint32_t three = (uint8_t) packed[i] << 16 | (uint8_t) packed[i + 1] << 8 | (uint8_t) packed[i + 2];
			for ( int shift = 18; shift >= 0; shift -= 6 ) line += DIGITS[three >> shift & 63];
		}
		return line + "\n" + more;
	}
};

static std::string WithPlace( PlaceMaker maker, const char* more = "", size_t cut = 0 )
{
	return GOOD + maker.Lines( more, cut );
}

static void CheckBadPlaces()
{
	const PlaceMaker good;
	const std::string fine = WithPlace( good, "own thing 1\npiece thing 0 0 0 0\n" );
	Check( "a level with a place of its own is taken", Sent( fine, NameCRC( fine.c_str(), (int) fine.size() ) ) );
	Check( "not cut short", Refused( WithPlace( good, "", 1 ) ) );
	Check( "nor with text that isn't one", Refused( With( "place !!!!" ) ) );
	Check( "nor with one that isn't packed right", Refused( With( "place AAAAAAAA" ) ) );
	Check( "nor with a piece of a model it doesn't have", Refused( WithPlace( good, "own thing 2\npiece thing 0 0 0 0\n" ) ) );
	Check( "nor with a sky it doesn't have", Refused( WithPlace( good, "own thing 2\ndome thing\n" ) ) );
	Check( "but with a sky that moves", !Refused( WithPlace( good, "own thing 1\ndome thing sways 9 900\ndome thing twinkles\ndome thing falls 24 95 265\n" ) ) );
	Check( "not with one that falls all the time", Refused( WithPlace( good, "own thing 1\ndome thing falls 0 95 265\n" ) ) );
	Check( "nor with one that spins", Refused( WithPlace( good, "own thing 1\ndome thing sways 9 0\n" ) ) );
	std::string skies = "own thing 1\n";
	for ( int i = 0; i <= MAX_SKIES; i++ ) skies += "dome thing\n";
	Check( "nor with too many skies", Refused( WithPlace( good, skies.c_str() ) ) );
	Check( "nor with a model of its own, but no place", Refused( With( "own thing 1\npiece thing 0 0 0 0" ) ) );

	PlaceMaker bad = good;
	bad.shader = 0x12345678;
	Check( "nor with a shader the game doesn't have", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.material = 1;
	Check( "nor with one that's not in its list", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.lastCorner = 4;
	Check( "nor with a corner that isn't there", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.reach = std::numeric_limits<float>::quiet_NaN();
	Check( "nor with a place that isn't a number", Refused( WithPlace( bad ) ) );
	bad.reach = 1e30F;
	Check( "nor with one too far away", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.ambient = 1e30F;
	Check( "nor with a blinding light", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.lights = 0xFFFF;
	Check( "nor with more lights than it says", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.models = MAX_PLACE_MODELS + 1;
	Check( "nor with too many models", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.triangles = 14000;
	Check( "nor with one wall ten thousand times over", Refused( WithPlace( bad ) ) );
	bad = good;
	bad.meshes = 200;
	std::string many = "own thing 1\n";
	for ( int i = 0; i < 30; i++ ) many += "piece thing 0 0 0 0\n";
	Check( "nor with more to draw than the game can", Refused( WithPlace( bad, many.c_str() ) ) );
	const std::string spoken = With( "zone all -900 -900 -900 900 900 900 say %s%s%s%s%s%s%s%s" );
	Check( "but one that says strange things is", Sent( spoken, NameCRC( spoken.c_str() ) ) );
	Check( "nor with music the game doesn't have", Refused( With( "music 12345678" ) ) );
	Check( "nor in one of its rooms", Refused( With( "mood 0 0 0 9 9 9 0 0 0 100 12345678" ) ) );
	Check( "nor with a flag that waits for nothing", Refused( With( "checkpoint 0 -120 6.5 0 when" ) ) );
	Check( "nor with too many signals", Refused( TooManySignals() ) );
}

static void CheckBadLevels()
{
	const std::string good = GOOD;
	const uint32_t hash = NameCRC( GOOD );
	char name[32];
	sprintf_s( name, "\\Downloaded\\%.8X.level", hash );
	WriteText( g_library + "\\mine.level", "name Mine\n" );

	Check( "a good level is taken", Sent( good, hash ) );
	Check( "under our own name for it, not the sender's", ReadText( g_library + name ) == good );
	Check( "a second time, beside the first", Sent( good, hash ) && ReadText( g_library + name ) == good );
	Check( "not when a byte changed on the way", !Sent( With( "# x" ), NameCRC( With( "# y" ).c_str() ) ) );
	Check( "nor with a zero in it", Refused( good + std::string( 1, '\0' ) + "x\n" ) );
	Check( "nor empty", Refused( "\n" ) );
	Check( "nor too big", Refused( good + std::string( MAX_LEVEL_SIZE, '#' ) ) );
	Check( "nor with a number that isn't one", Refused( With( "piece disc nan 0 0 0" ) ) );
	Check( "nor an endless one", Refused( With( "piece disc inf 0 0 0" ) ) );
	Check( "nor a huge one", Refused( With( "piece disc 1e30 0 0 0" ) ) );
	Check( "nor one too many of them", Refused( With( "piece disc 0 0 0 0 0" ) ) );
	Check( "nor a move in no time", Refused( With( "piece disc 0 0 0 0 move 1 1 1 0" ) ) );
	Check( "nor a line we don't know", Refused( With( "script evil" ) ) );
	Check( "nor on another of the game's levels", Refused( With( "base 93F89D45" ) ) );
	Check( "nor on none of them", Refused( With( "base 12345678" ) ) );
	Check( "nor without Harry's start", Refused( With( "remove EIPlayerStart" ) ) );
	Check( "nor with a model the game doesn't have", Refused( With( "model x 12345678\npiece x 0 0 0 0" ) ) );
	Check( "nor with a start he falls from for ever", Refused( With( "fall 50" ) ) );
	Check( "nor with a flag he does", Refused( With( "checkpoint 0 0 -50 0" ) ) );
	Check( "a vine is fine", !Refused( With( "vine 0 -120 40\nvine 0 -100 40 look 2" ) ) );
	Check( "but not one that hangs nowhere", Refused( With( "vine 0 -120" ) ) );
	Check( "nor one of a look there isn't", Refused( With( "vine 0 -120 40 look 9" ) ) );
	Check( "nor half a jungle of them", Refused( With( Repeated( "vine 0 -120 40\n", MAX_VINES + 1 ).c_str() ) ) );
	Check( "levers are fine, and what happens once both are flipped", !Refused( With( "lever 0 -120 0 90 gives a until c\nlever 9 -120 0 0 metal gives b\nsignal c when a when b" ) ) );
	Check( "but not one that does nothing", Refused( With( "lever 0 -120 0 90" ) ) );
	Check( "nor one on its head", Refused( With( "lever 0 -120 0 90 gives a tilt 180 0" ) ) );
	Check( "nor a wall of them", Refused( With( Repeated( "lever 0 -120 0 90 gives a\n", MAX_LEVERS + 1 ).c_str() ) ) );
	Check( "nor a signal that waits for more than there may be", Refused( With( "signal e when a when b when c when d" ) ) );
	Check( "coconuts at any moment, once a signal says so, are fine", !Refused( With( "thrower coconut 0 -120 40 0 0 -1 0.8 phase 0.5 uneven 1 seeks 30 when a when b after 1" ) ) );
	Check( "but not more uneven than that", Refused( With( "thrower coconut 0 -120 40 0 0 -1 0.8 uneven 2" ) ) );
	Check( "nor waiting for more than there may be", Refused( With( "thrower coconut 0 -120 40 0 0 -1 0.8 when a when b when c when d" ) ) );
	Check( "a signal that's for good in the end is fine", !Refused( With( "signal a again until b" ) ) );
	Check( "but not until nothing", Refused( With( "signal a again until" ) ) );
	Check( "water lit as one of the game's own is fine", !Refused( With( "water 0 -120 0 20 20 deadly lit 9D6149E1 DDF232AF" ) ) );
	Check( "but not as half of one", Refused( With( "water 0 -120 0 20 20 deadly lit 9D6149E1" ) ) );
	Check( "what rolls out is fine", !Refused( With( "piece disc 0 0 0 0 when a move 0 9 0 2 deadly spent" ) ) );
	Check( "but not what never goes", Refused( With( "piece disc 0 0 0 0 deadly spent" ) ) );
	Check( "nor what begins to roll and isn't steady", Refused( With( "piece disc 0 0 0 0 when a move 0 9 0 2 gathers 0.5 1" ) ) );
	Check( "nor what gathers speed for longer than it goes", Refused( With( "piece disc 0 0 0 0 when a move 0 9 0 2 steady gathers 0.5 3" ) ) );
	Check( "nor what begins faster than it goes", Refused( With( "piece disc 0 0 0 0 when a move 0 9 0 2 steady gathers 1.5 1" ) ) );
	Check( "but one that does it right is fine", !Refused( With( "piece disc 0 0 0 0 when a move 0 9 0 2 steady gathers 0.5 1" ) ) );
	Check( "a finish that gives a signal is fine", !Refused( With( "finish 0 -120 6.5 0 gives done" ) ) );
	Check( "but not one that gives nothing", Refused( With( "finish 0 -120 6.5 0 gives" ) ) );
	Check( "a shot for three signals is fine", !Refused( With( "shot a+b+c 0 0 9 0 9 9 2" ) ) );
	Check( "but not for four, or for none after a plus", Refused( With( "shot a+b+c+d 0 0 9 0 9 9 2" ) ) );
	Check( "a quiet flag is fine", !Refused( With( "checkpoint 0 -120 6.5 0 quiet" ) ) );
	WriteText( g_library + "\\model.level", With( "model x 12345678\npiece x 0 0 0 0" ) );
	Check( "not even from our own folder : the game would crash", !StartCustomLevel( (g_library + "\\model.level").c_str() ) );
	DeleteFileA( (g_library + "\\model.level").c_str() );
	std::string many = good;
	for ( int i = 0; i < MAX_PIECES + 1; i++ ) many += "piece disc 0 0 0 0\n";
	Check( "nor with too many pieces", Refused( many ) );
	Check( "our own files are as they were", ReadText( g_library + "\\mine.level" ) == "name Mine\n" && CountFiles( g_library ) == 1 );
}

// Chunks that don't fit what was asked for are left out.
static void CheckBadChunks()
{
	const std::string good = GOOD;
	const uint32_t hash = NameCRC( GOOD ), size = (uint32_t) good.size();
	LevelDownload download;
	TestDownload( "Chunks", hash, size );
	SendChunk( hash, size, 7, &good[0], size );
	SendChunk( hash, size, 0xFFFF, &good[0], size );
	SendChunk( hash, size, 0, &good[0], size - 1 );
	SendChunk( hash, size, 0, &good[0], 0 );
	SendChunk( hash, size + 1, 0, &good[0], size );
	SendChunk( hash ^ 1, size, 0, &good[0], size );
	GetLevelDownload( download );
	Check( "chunks that don't fit are left out", download.on && download.percent == 0 && !download.error[0] );
	CancelLevelDownload();
}

// Whoever comes into a room while in a level waits to hear who else is in it, before
// counting as the first there. (Whether the first update's time is even or odd.)
static void CheckFirstInLevel()
{
	CustomLevel level;
	char error[256];
	Check( "the level can be read", ReadLevelText( GOOD, level, error, sizeof(error) ) );
	for ( uint32_t odd = 0; odd < 2; odd++ ) {
		const uint32_t came = ((NetNowMs() - 10000) & ~1U) | odd;
		LevelState mine;
		ResetLevelRoom();
		EnterLevel( level, false );
		UpdateLevelRoom( 0, came );
		Check( "just come into the room, he isn't the first in the level yet", MyLevelState( mine ) && !mine.clockRank );
		UpdateLevelRoom( 0, came + 2000 );
		Check( "nor a moment later", MyLevelState( mine ) && !mine.clockRank );
		UpdateLevelRoom( 0, came + 3000 );
		Check( "then, with nobody else in it, he is", MyLevelState( mine ) && mine.clockRank == 1 );
	}
	LeftLevel();
	ResetLevelRoom();
}

// The menu asks for a level while the network's update is under way : its time is before
// the question's.
static void CheckAskedDuringUpdate()
{
	const uint32_t began = NetNowMs();
	Sleep( 3 );
	TestDownload( "During an update", 0x12345678, 100 );
	UpdateLevelRoom( 0, began );
	LevelDownload download;
	GetLevelDownload( download );
	Check( "a level asked for during an update isn't given up at once", download.on && !download.error[0] );
	CancelLevelDownload();
}

// Another room in the middle of a countdown, still in the same level : the race stays behind.
static void CheckRaceLeftWithRoom()
{
	CustomLevel level;
	char error[256];
	Check( "the level can be read", ReadLevelText( GOOD, level, error, sizeof(error) ) );
	RaceView race;
	EnterLevel( level, false );
	Check( "a race holds him at the start", StartRace() && HeldAtStart() );
	ResetLevelRoom();   // (As JoinRoom does.)
	Check( "in another room he's free at once", !HeldAtStart() );
	GetRace( race );
	Check( "and in no race", !race.on );
	LeaveRace();
	LeftLevel();
}

// The sender, in this level and this race.
static void SendRace( const CustomLevel& level, const RaceNews& race )
{
	uint8_t data[64];
	MemoryWriter w( data, sizeof(data) );
	w.write<uint8_t>( LEVEL_STATE );
	w.write<uint32_t>( level.hash );
	w.write<uint32_t>( (uint32_t) level.text.size() );
	w.write<uint8_t>( 1 );      // There.
	w.write<uint32_t>( 0 );     // No invitation.
	w.write<uint16_t>( 1 );     // Their clock's rank.
	w.write<uint8_t>( race.starter );
	w.write<uint64_t>( race.startsAt );
	w.write<uint32_t>( race.finishedIn );
	w.write<uint8_t>( 0 );      // No name, no author.
	w.write<uint8_t>( 0 );
	ReceiveLevelPacket( 0, SENDER, data, w.getPtr(), NetNowMs() );
}

// We finish after 10.1 s and are told we're 1st. Then we hear they took 10.0 s : the packet
// that said so at the time was lost.
static void CheckLateFinisher( EIHarry* harry )
{
	static const int SETTLED_MS = 1100;
	CustomLevel level;
	char error[256];
	Check( "the level can be read", ReadLevelText( GOOD, level, error, sizeof(error) ) );
	EnterLevel( level, false );
	g_players[SENDER].present = true;

	RaceView view;
	RaceNews race = { SENDER, LevelClockMs() - 10100, 0 };
	SendRace( level, race );
	RaceTick( harry );
	FinishRace();
	g_testClockShift += SETTLED_MS;
	RaceTick( harry );
	GetRace( view );
	Check( "we're told we finished 1st", view.on && view.finished == 1 && view.myPlace == 1 );

	race.finishedIn = 10000;
	SendRace( level, race );
	RaceTick( harry );
	GetRace( view );
	mp_log( "[AT] ROOM : %d finished, the last is %s; we're told %s.\n", view.finished, view.order[1], PlaceName( view.myPlace ) );
	Check( "a faster one heard of late makes us 2nd in the list", view.finished == 2 && strcmp( view.order[1], g_myName ) == 0 );
	Check( "and in what we're told", view.myPlace == 2 );

	g_testClockShift -= SETTLED_MS;
	g_players[SENDER].present = false;
	ForgetLevelPlayer( SENDER );
	LeaveRace();
	LeftLevel();
	ResetLevelRoom();
}

// Any bytes at all, as each kind of packet : the game has to stay up. Some each tick : when
// the game's thread is busy for 250 ms, the one that draws reads the network instead. True : done.
static bool SendNoise()
{
	static int left = 100000;
	for ( int i = 0; i < 1500 && left > 0; i++, left-- ) {
		uint8_t data[200];
		const int length = 1 + rand() % sizeof(data);
		for ( int k = 0; k < length; k++ ) data[k] = (uint8_t) rand();
		data[0] = (uint8_t) (rand() % 7);
		if ( rand() % 2 && length > 1 ) data[1] = 0;   // (Often meant for us.)
		ReceiveLevelPacket( 0, SENDER, data, length, NetNowMs() );
	}
	if ( left > 0 ) return false;
	ForgetLevelPlayer( SENDER );
	Check( "noise is ignored", true );
	return true;
}

// A locked prop comes into the level : its lock leaves out most of Harry's tick, so the level
// couldn't move him any more, nor a race let him go.
static void CheckPropHuntEnds( EIHarry* harry )
{
	const int mode = g_gameMode;
	g_gameMode = MODE_PROP_HUNT;
	HsSetRole( ROLE_HIDER );
	PhToggleLock( "test" );
	const bool held = PhHoldsHarry();
	PhUpdate( harry );
	Check( "prop hunt ends in a custom level", held && g_gameMode == MODE_OFF && g_hsMyRole == ROLE_SEEKER && !g_phLocked && !PhHoldsHarry() );
	SetGameMode( mode );
}

// (In the game's own arena.)
static void CheckPropHuntStays( EIHarry* harry )
{
	const int mode = g_gameMode;
	g_gameMode = MODE_PROP_HUNT;
	PhUpdate( harry );
	Check( "but not in the game's own levels", !PlayingLevel() && PlayingPropHunt() );
	SetGameMode( mode );
}

// The same level again and again, with another player's puppet in it each time : the new level
// has the old one's CRC and its address too. The puppet goes with the old one, at once. (The
// first visit is to the looping one : nothing of it may be left in the next.)
static const int VISITS = 4;
static DWORD g_loadedAt = 0;

static long g_loadsThen = 0;

static void GoToTheGoodOne( DWORD now )
{
	g_loadsThen = g_levelsLoaded;
	g_loadedAt  = 0;
	char name[32];
	sprintf_s( name, "\\Downloaded\\%.8X.level", NameCRC( GOOD ) );
	AskForLevel( LEVEL_JOIN, (g_library + name).c_str() );
	g_phaseStart = now;
	g_step++;
}

static void StepRefuse( EIHarry* harry, DWORD now )
{
	// Once he dies, and asks for the level in his first tick back : asked for right then, the game
	// dropped it, and he was nowhere for the others and never came back from his next death.
	static bool dying = false, died = false;
	if ( dying ) {
		if ( harry->m_healthValue <= 0 ) return;
		dying = false;
		GoToTheGoodOne( now );
		return;
	}

	long& loads = g_loadsThen;
	const DWORD elapsed = now - g_phaseStart;
	if ( g_step == 0 ) {
		static bool checked = false;
		if ( !checked ) {
			MakeLibrary();
			CheckBadLevels();
			CheckBadPlaces();
			CheckBadChunks();
			CheckFirstInLevel();
			CheckAskedDuringUpdate();
			CheckRaceLeftWithRoom();
			CheckLateFinisher( harry );
			CheckPropHuntStays( harry );
		}
		checked = true;
		if ( !SendNoise() ) return;
		Sent( GOOD, NameCRC( GOOD ) );
		WriteText( g_library + "\\looping.level", Looping() );
	}
	else {
		if ( loads != g_levelsLoaded ) {   // Its first tick.
			loads = g_levelsLoaded;
			Check( "the puppet from the level before is let go of", !MainPeer()->puppet.beast || PeerInLimbo( MainPeer() ) );
			g_loadedAt = now;
		}
		if ( !g_loadedAt ) { TooLong( "the level loads", elapsed, 20000 ); return; }
		if ( now - g_loadedAt < 2500 ) return;
		const CustomLevel* const level = PlayingLevel();
		Check( g_step == 1 ? "the looping one can be played" : "the good one can be played", level && CountPieces() == (g_step == 1 ? 2 : 1) );
		Check( "its start is solid", level && GroundBelow( *level, harry, level->start.position ) );
		if ( g_step == 1 ) Check( "a locked prop comes in free, and prop hunt is off", !PlayingPropHunt() && !g_phLocked );
		CheckPropHuntEnds( harry );
		Check( "and that puppet is gone", !MainPeer()->puppet.beast );
	}
	if ( g_step == VISITS ) { Done(); return; }
	if ( !MainPeer()->puppet.beast ) SpawnPuppet( MainPeer() );
	Check( "a puppet to leave behind", MainPeer()->puppet.beast != 0 );
	if ( g_step == 2 && !died ) {
		died = dying = true;
		harry->m_healthValue = 0;
		return;
	}
	if ( g_step > 0 ) { GoToTheGoodOne( now ); return; }

	loads      = g_levelsLoaded;
	g_loadedAt = 0;
	// From the game's own arena as a locked prop : his first tick in the level has to be a whole one (it crashed).
	g_gameMode = MODE_PROP_HUNT;
	HsSetRole( ROLE_HIDER );
	PhToggleLock( "test" );
	AskForLevel( LEVEL_JOIN, (g_library + "\\looping.level").c_str() );
	g_phaseStart = now;
	g_step++;
}


// --------------------------------------------------------------------------------
// Every one of the game's models (14, PTLE_MP_LEVELSDIR : levels with all of them) : a file
// from another player may use any. Goes through the folder, level after level.
// --------------------------------------------------------------------------------

static void StepModels( DWORD now )
{
	static std::vector<FoundLevel> levels;
	if ( levels.empty() ) ReadLibrary( levels );
	const DWORD elapsed = now - g_phaseStart;
	static int pictured = 0;
	if ( g_step > pictured && elapsed > 6000 ) {
		char name[32];
		sprintf_s( name, "models_%02d", pictured++ );
		RequestSnapshot( name );
	}
	if ( g_step > 0 && elapsed < 7000 ) return;   // Loading takes about 3 s of it.
	if ( g_step > 0 ) {
		const FoundLevel& last = levels[g_step - 1];
		mp_log( "[AT] MODELS : %s : %d of %d pieces.\n", last.name.c_str(), CountPieces(), last.pieces );
		Check( "all there", CountPieces() == last.pieces );
	}
	if ( g_step >= (int) levels.size() ) { Done(); return; }
	mp_log( "[AT] MODELS : %s next.\n", levels[g_step].name.c_str() );
	AskForLevel( LEVEL_START, levels[g_step].path.c_str() );
	g_phaseStart = now;
	g_step++;
}


// --------------------------------------------------------------------------------
// Two players (12 : the host, 13 : the guest, whose clock is set wrong by PTLE_MP_CLOCKSHIFT).
// Both run on this computer, so they compare notes in memory they share : how far each is, what
// their level's clock says next to the computer's, and when they were let go.
// --------------------------------------------------------------------------------

struct Notes
{
	volatile LONG     step[2];
	volatile LONGLONG clock[2];     // The level's clock less the computer's.
	volatile LONGLONG letGo[2];     // The computer's, when the race let them go.
};
static Notes* g_notes = 0;
static int g_me = 0;               // 0 : the host.

static LONGLONG ComputerMs()
{
	LARGE_INTEGER ticks, perSecond;
	QueryPerformanceCounter( &ticks );
	QueryPerformanceFrequency( &perSecond );
	return ticks.QuadPart / (perSecond.QuadPart / 1000);
}

static void OpenNotes()
{
	char name[128];
	sprintf_s( name, "PTLE_MP_TEST_%s", g_roomName );
	HANDLE memory = CreateFileMappingA( INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, sizeof(Notes), name );
	g_notes = memory ? (Notes*) MapViewOfFile( memory, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Notes) ) : 0;
}

static bool SeesOther()
{
	return MainPeer()->target != 0;
}

static bool OtherReached( int step )
{
	return g_notes->step[1 - g_me] >= step;
}

static void Go( int step, DWORD now )
{
	mp_log( "[AT] ROOM : step %d.\n", step );
	g_step = step;
	g_phaseStart = now;
	InterlockedExchange( &g_notes->step[g_me], step );
}

// True the first time it's asked in each step.
static bool Once()
{
	static int step = -1;
	if ( step == g_step ) return false;
	step = g_step;
	return true;
}

static bool There( const char* name )
{
	LevelState mine;
	return MyLevelState( mine ) && mine.there && strcmp( mine.name, name ) == 0;
}

static uint32_t g_courseHash = 0;
static std::string g_ownCourse;    // The guest's : another version, by the same file name.
static LONGLONG g_hostClock = 0;
static const char BIG_LEVEL[] = "The Drowned Sun";

static void PrepareLibraries()
{
	char course[MAX_PATH] = "";
	GetEnvironmentVariableA( "PTLE_MP_COURSE", course, sizeof(course) );
	const std::string text = ReadText( course );
	CustomLevel level;
	char error[256];
	Check( "the course can be read", ReadLevelFile( course, level, error, sizeof(error) ) );
	g_courseHash = level.hash;

	MakeLibrary();
	g_ownCourse = g_me == 0 ? text : text + "\n# Another version.\n";
	WriteText( g_library + "\\puscas-climb.level", g_ownCourse );
	if ( g_me != 0 ) return;
	// Only the host has this one : a place of its own, in 500 chunks or more.
	const std::string folder( course, strrchr( course, '\\' ) + 1 );
	const std::string big = ReadText( folder + "the-drowned-sun.level" );
	Check( "the big level can be read", ReadLevelText( big, level, error, sizeof(error) ) && level.place && strcmp( level.name, BIG_LEVEL ) == 0 );
	WriteText( g_library + "\\big.level", big );
}

// The clocks : the same for both to within a few frames, and the first one there keeps theirs.
static void CheckClocks()
{
	const LONGLONG apart = g_notes->clock[0] - g_notes->clock[1];
	mp_log( "[AT] ROOM : the level's clock is %lld ms apart in the two games (ours was set %d ms off).\n", apart, g_testClockShift );
	Check( "both games have the same clock", apart >= -25 && apart <= 25 );
	if ( g_me == 0 ) Check( "the first one there keeps theirs", llabs( g_notes->clock[0] - g_hostClock ) <= 1 );
}

static bool BothInRace( EIHarry* harry, DWORD now, DWORD elapsed )
{
	static Vector3f stood;
	static bool pictured = false, wasHeld = false, walked = false;
	RaceView race;
	GetRace( race );
	if ( !race.on || !race.startsAt ) {
		harry->m_healthValue = 3;      // (Hurt before it : they all start with all of their hearts.)
		return false;
	}

	if ( HeldAtStart() ) {
		if ( !wasHeld ) {
			InterlockedExchange( &g_holdMs, 7000 );   // Pressing forward from the start : it counts from "Go!".
			InterlockedExchange( &g_holdKey, 'W' );
			g_phaseStart = now;
		}
		if ( !pictured && race.toStart < 2500 ) {
			pictured = true;
			stood = harry->m_position;
			RequestSnapshot( "room_5_countdown" );
			LevelFlag start = PlayingLevel()->start;
			const Vector3f p = harry->m_position;
			const float dx = p.x - start.position[0], dy = p.y - start.position[1];
			mp_log( "[AT] ROOM : waits at (%.1f, %.1f, %.1f), %.1f from the start.\n", p.x, p.y, p.z, sqrtf( dx * dx + dy * dy ) );
			Check( "at the start", dx * dx + dy * dy < 5.0F * 5.0F && fabsf( p.z - start.position[2] ) < 3.0F );
			Check( "the menu is closed", !g_menu.IsOpen() );
			if ( g_me == 1 ) Check( "beside the other", dx * dx + dy * dy > 2.0F * 2.0F );
		}
		wasHeld = true;
		return false;
	}
	if ( !wasHeld ) return false;
	if ( !g_notes->letGo[g_me] ) {
		InterlockedExchange64( &g_notes->letGo[g_me], ComputerMs() );
		const Vector3f p = harry->m_position;
		mp_log( "[AT] ROOM : %d of %d hearts.\n", harry->m_healthValue, harry->m_healthMax );
		Check( "with all his hearts", harry->m_healthValue == harry->m_healthMax );
		Check( "held there until then", fabsf( p.x - stood.x ) + fabsf( p.y - stood.y ) < 0.5F );
		RequestSnapshot( "room_6_go" );
	}
	if ( !walked && race.toStart < -900 ) {
		walked = true;
		const Vector3f p = harry->m_position;
		mp_log( "[AT] ROOM : now at (%.1f, %.1f, %.1f).\n", p.x, p.y, p.z );
		Check( "then off he goes", fabsf( p.x - stood.x ) + fabsf( p.y - stood.y ) > 3.0F );
	}
	return walked;
}

static void CheckPlaces()
{
	RaceView race;
	GetRace( race );
	mp_log( "[AT] ROOM : %d finished, %d not yet : %s, %s. We're %s.\n", race.finished, race.running, race.order[0], race.order[1], PlaceName( race.myPlace ) );
	Check( "both finished", race.finished == 2 && race.running == 0 );
	Check( "the guest first", strcmp( race.order[0], "player-b" ) == 0 && strcmp( race.order[1], "player-a" ) == 0 );
	Check( "our own place", race.myPlace == (g_me == 1 ? 1 : 2) );
	const LONGLONG apart = g_notes->letGo[0] - g_notes->letGo[1];
	mp_log( "[AT] ROOM : let go %lld ms apart.\n", apart );
	Check( "both were let go together", apart >= -50 && apart <= 50 );
}

static void StepHost( EIHarry* harry, DWORD now, DWORD elapsed )
{
	switch ( g_step )
	{
	case 1:
		if ( !SeesOther() || !OtherReached( 1 ) ) { TooLong( "in the game's own arena they see each other", elapsed, 40000 ); return; }
		if ( elapsed < 2000 ) return;
		g_testSpoilChunks = 1;   // The guest's first try goes wrong.
		AskForLevel( LEVEL_START, (g_library + "\\puscas-climb.level").c_str() );
		Go( 2, now );
		break;
	case 2:
		if ( !There( "Pusca's climb" ) ) { TooLong( "in the course", elapsed, 30000 ); return; }
		if ( elapsed < 5000 ) return;
		Check( "nobody from the fight shows in the course", !SeesOther() );
		g_hostClock = g_notes->clock[0];
		Go( 3, now );
		break;
	case 3:   // The guest joins; then the race is theirs to start.
		if ( !OtherReached( 6 ) ) { TooLong( "the guest is here", elapsed, 90000 ); return; }
		Check( "we see them now", SeesOther() );
		CheckClocks();
		PutHarry( harry, PlayingLevel()->checkpoints[0] );
		Go( 6, now );
		break;
	case 6:
		if ( !BothInRace( harry, now, elapsed ) ) { TooLong( "the guest's race", elapsed, 40000 ); return; }
		Go( 7, now );
		break;
	case 7:
		if ( elapsed < 2500 ) return;
		PutHarry( harry, PlayingLevel()->finish );
		Go( 8, now );
		break;
	case 8:
		if ( elapsed < 1800 ) return;
		RequestSnapshot( "room_7_place" );
		CheckPlaces();
		Go( 9, now );
		break;
	case 9:
		if ( elapsed < 3000 || !OtherReached( 9 ) ) { TooLong( "the guest is done racing", elapsed, 40000 ); return; }
		AskForLevel( LEVEL_START, (g_library + "\\big.level").c_str() );
		Go( 10, now );
		break;
	case 10:
		if ( !OtherReached( 12 ) ) { TooLong( "the guest came along", elapsed, 110000 ); return; }
		Go( 12, now );
		break;
	default:
		if ( elapsed < 1500 ) return;
		Done();
	}
}

static void StepGuest( EIHarry* harry, DWORD now, DWORD elapsed )
{
	Invitation invitation;
	LevelDownload download;
	GetLevelDownload( download );
	LetGo();

	switch ( g_step )
	{
	case 1:
		if ( !SeesOther() || !OtherReached( 1 ) ) { TooLong( "in the game's own arena they see each other", elapsed, 40000 ); return; }
		Go( 2, now );
		break;
	case 2:   // Invited : told so, not taken along.
		if ( !OtherReached( 3 ) ) { TooLong( "the host is in the course", elapsed, 40000 ); return; }
		Check( "invited by the host", LevelInvitation( invitation ) && invitation.level.hash == g_courseHash );
		Check( "with a card", InvitationCardShown() );
		Check( "but still in the fight", !PlayingLevel() && Gizmod::getCurrentLevelCRC() == ARENA );
		Check( "where nobody from the course shows", !SeesOther() );
		Check( "and the list says where they are", strcmp( LevelName( g_players[MainPeer()->id].level ), "Pusca's climb" ) == 0 );
		RequestSnapshot( "room_1_invitation" );
		Go( 3, now );
		break;
	case 3:
		if ( elapsed < 800 ) return;
		if ( Once() ) InterlockedExchange( &g_reqMenu, 1 );
		if ( elapsed < 1800 ) return;
		Check( "F1 opens on the levels", g_menu.IsOpen() && g_menu.CurrentPage() == g_menu.PageIndex( LEVELS_PAGE_NAME ) );
		RequestSnapshot( "room_2_page" );
		Go( 4, now );
		break;
	case 4:   // The first try is spoiled on the way.
		if ( elapsed < 700 ) return;
		if ( Once() ) { ClickRow( 0 ); return; }
		if ( !download.error[0] ) { TooLong( "the damaged level is noticed", elapsed, 12000 ); return; }
		mp_log( "[AT] ROOM : %s\n", download.error );
		Check( "the damaged level is refused", strstr( download.error, "damaged" ) != 0 );
		Check( "and not kept", CountFiles( g_library + "\\Downloaded" ) == 0 );
		Check( "nor gone to", !PlayingLevel() );
		if ( elapsed < 1500 ) return;
		RequestSnapshot( "room_3_failed" );
		Go( 5, now );
		break;
	case 5: {
		if ( elapsed < 700 ) return;
		if ( Once() ) { ClickRow( 0 ); return; }
		if ( !There( "Pusca's climb" ) || !SeesOther() || !LevelClockAgreed() ) { TooLong( "in the course with the host", elapsed, 30000 ); return; }
		static DWORD since = 0;
		if ( !since ) since = now;
		if ( now - since < 3500 ) return;   // The clocks have settled.
		char name[32];
		sprintf_s( name, "\\Downloaded\\%.8X.level", g_courseHash );
		Check( "it's the host's version", PlayingLevel()->hash == g_courseHash && CountPieces() == (int) PlayingLevel()->pieces.size() );
		Check( "saved under our own name for it", NameCRC( ReadText( g_library + name ).c_str() ) == g_courseHash );
		Check( "our own version is as it was", ReadText( g_library + "\\puscas-climb.level" ) == g_ownCourse );
		Check( "the menu is closed", !g_menu.IsOpen() );
		CheckClocks();
		Go( 6, now );
		break;
	}
	case 6:   // Race, from the menu.
		if ( elapsed < 1500 || !OtherReached( 6 ) ) { TooLong( "the host is ready", elapsed, 40000 ); return; }
		if ( Once() ) InterlockedExchange( &g_reqMenu, 1 );
		if ( elapsed < 2400 ) return;
		OpenPage();
		g_step = 61;   // (Its parts : not for the host.)
		g_phaseStart = now;
		break;
	case 61:
		if ( elapsed < 1200 ) return;
		RequestSnapshot( "room_4_playing" );
		g_step = 62;
		g_phaseStart = now;
		break;
	case 62:
		if ( elapsed < 700 ) return;
		ClickRow( 0 );
		g_step = 63;
		break;
	case 63:
		if ( !BothInRace( harry, now, elapsed ) ) { TooLong( "our race", elapsed, 20000 ); return; }
		g_step = 7;
		g_phaseStart = now;
		break;
	case 7:
		if ( elapsed < 1000 ) return;
		PutHarry( harry, PlayingLevel()->finish );
		g_step = 8;
		g_phaseStart = now;
		break;
	case 8:
		if ( elapsed > 1500 && Once() ) RequestSnapshot( "room_7_place" );
		if ( elapsed < 4500 ) return;
		CheckPlaces();
		Go( 9, now );
		break;
	case 9:   // One we don't have at all, from a level we're in.
		if ( !LevelInvitation( invitation ) || strcmp( invitation.level.name, BIG_LEVEL ) != 0 ) { TooLong( "invited again", elapsed, 30000 ); return; }
		if ( elapsed < 1000 ) return;
		InterlockedExchange( &g_reqMenu, 1 );
		Go( 10, now );
		break;
	case 10: {
		if ( elapsed < 1200 ) return;
		float x, y;
		Check( "the list has ours, the one we got and the new one", g_menu.ListItem( 2, &x, &y ) );
		ClickRow( 0 );
		Go( 11, now );
		break;
	}
	case 11:
		if ( elapsed > 4000 && Once() ) {
			mp_log( "[AT] ROOM : %d%% of it.\n", download.percent );
			Check( "it's on its way", download.on && download.percent > 0 && download.percent < 100 );
			RequestSnapshot( "room_8_getting" );
			InterlockedExchange( &g_reqMenu, 1 );   // He closes the menu, and plays on until it's here.
		}
		if ( !There( BIG_LEVEL ) || !SeesOther() ) { TooLong( "in the other level with the host", elapsed, 90000 ); return; }
		if ( elapsed < 1300 ) return;
		mp_log( "[AT] ROOM : there %.1f s after asking.\n", elapsed / 1000.0F );
		Check( "in its own place", PlayingLevel()->place && CountPieces() == (int) PlayingLevel()->pieces.size() );
		RequestSnapshot( "room_9_together" );
		Check( "both levels are kept", CountFiles( g_library + "\\Downloaded" ) == 2 );
		Go( 12, now );
		break;
	default:   // The menu again, for the first time since : it stays open.
		if ( elapsed < 500 ) return;
		if ( Once() ) {
			Check( "the menu is still closed", !g_menu.IsOpen() );
			InterlockedExchange( &g_reqMenu, 1 );
		}
		if ( elapsed < 1700 ) return;
		Check( "F1 opens on the levels again, and stays open", g_menu.IsOpen() && g_menu.CurrentPage() == g_menu.PageIndex( LEVELS_PAGE_NAME ) );
		Done();
	}
}

void StepLevelRoom( EIHarry* harry, DWORD now )
{
	if ( g_levelTest == 11 ) { StepRefuse( harry, now ); return; }
	if ( g_levelTest == 14 ) { StepModels( now ); return; }

	if ( g_step == 0 ) {
		g_me = g_levelTest == 13 ? 1 : 0;
		OpenNotes();
		if ( !g_notes ) { Check( "the shared notes", false ); Done(); return; }
		PrepareLibraries();
		Go( 1, now );
		return;
	}
	InterlockedExchange64( &g_notes->clock[g_me], (LONGLONG) LevelClockMs() - ComputerMs() );
	static const int healthy = harry->m_healthValue;
	if ( Gizmod::getCurrentLevelCRC() == ARENA && !PlayingLevel() ) harry->m_healthValue = healthy;   // The fight goes on around him.
	if ( g_me == 0 ) StepHost( harry, now, now - g_phaseStart );
	else StepGuest( harry, now, now - g_phaseStart );
}

#endif // PTLE_MP_EMBEDTESTS
