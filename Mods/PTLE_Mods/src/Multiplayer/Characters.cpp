#include "Characters.h"
#include "SkinFile.h"

#include "Multiplayer.h"
#include "MenuPages.h"
#include "Settings.h"
#include "menu.h"

#include <bcrypt.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#pragma comment( lib, "bcrypt.lib" )


// A skin is self-contained. Only list files directly inside the character folder.
static const int MAX_CHARACTERS = 64;
struct CharacterFile
{
	char name[MAX_SKIN_NAME + 1];
	char path[MAX_PATH];
	uint8_t id[CHARACTER_ID_SIZE];
	bool hashed;
};

static CharacterFile g_files[MAX_CHARACTERS];
static const char* g_paths[MAX_CHARACTERS + 1] = {};
static const char* g_labels[MAX_CHARACTERS + 1] = { "Off" };
static int g_count = 0;
static int g_choice = 0;
static char g_folder[MAX_PATH];

// Match the complete SKN1 file, including its texture. Its name doesn't count : a shared skin's
// is only sent to suggest one (SuggestSkinName).
static bool SkinHash( const uint8_t* data, int size, uint8_t* id )
{
	BCRYPT_ALG_HANDLE sha = 0;
	if ( !BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, 0, 0)) ) return false;
	bool ok = BCRYPT_SUCCESS( BCryptHash(sha, 0, 0, (PUCHAR) data, size, id, CHARACTER_ID_SIZE) );
	BCryptCloseAlgorithmProvider( sha, 0 );
	return ok;
}

static bool HashSkin( FILE* file, uint8_t* id )
{
	if ( fseek(file, 0, SEEK_END) ) return false;
	long size = ftell( file );
	rewind( file );
	if ( size < SkinFile::MIN_BYTES || size > SkinFile::MAX_BYTES ) return false;
	uint8_t* data = (uint8_t*) malloc( size );
	if ( !data ) return false;
	bool ok = fread( data, 1, size, file ) == (size_t) size && !memcmp(data, "SKN1", 4) && SkinHash(data, size, id);
	free( data );
	rewind( file );
	return ok;
}

static bool ValidSkin( const uint8_t* data, int size, const uint8_t* expected )
{
	if ( size < 8 || size > SkinFile::MAX_BYTES || memcmp(data, "SKN1", 4) ) return false;
	uint32_t corners;
	memcpy( &corners, data + 4, 4 );
	if ( !SkinFile::ValidCount(corners) ) return false;
	if ( size != 8 + sizeof(SkinFile::WeightedCorner) * corners + SkinFile::TEXTURE_BYTES ) return false;
	for ( uint32_t i = 0; i < corners; i++ ) {
		SkinFile::WeightedCorner c;
		memcpy( &c, data + 8 + sizeof(c) * i, sizeof(c) );
		if ( !SkinFile::Influences(c) ) return false;
	}
	uint8_t digest[CHARACTER_ID_SIZE];
	return SkinHash( data, size, digest ) && !memcmp(digest, expected, sizeof(digest));
}

bool ReadSkin( const char* path, const uint8_t* id, uint8_t* data, int* size )
{
	FILE* file = 0;
	if ( !path || fopen_s(&file, path, "rb") ) return false;
	*size = (int) fread( data, 1, SkinFile::MAX_BYTES, file );
	bool complete = fgetc(file) == EOF && !ferror(file);
	fclose( file );
	return complete && ValidSkin( data, *size, id );
}

static const char NAME_CHARS[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-";

static bool NameTaken( const char* name )
{
	for ( int i = 0; i < g_count; i++ )
		if ( !_stricmp(g_files[i].name, name) ) return true;

	// Or a file added since the game started, which isn't in the list.
	char path[MAX_PATH];
	if ( !g_folder[0] || strlen(g_folder) + strlen(name) + sizeof("\\.skin") > MAX_PATH ) return false;
	sprintf_s( path, "%s\\%s.skin", g_folder, name );
	return GetFileAttributesA( path ) != INVALID_FILE_ATTRIBUTES;
}

// Names Windows or the menu keeps for itself.
static bool IsReserved( const char* name )
{
	static const char* const NAMES[] = { "Off", "CON", "PRN", "AUX", "NUL" };
	for ( const char* reserved : NAMES )
		if ( !_stricmp(name, reserved) ) return true;
	return strlen(name) == 4 && (!_strnicmp(name, "COM", 3) || !_strnicmp(name, "LPT", 3)) && name[3] >= '0' && name[3] <= '9';
}

// A local filename, never a path from another player.
static const char* LocalNameError( const char* name )
{
	size_t n = strlen( name );
	if ( !n || n >= sizeof(g_files[0].name) ) return "Use 1 to 31 characters";
	if ( strspn(name, NAME_CHARS) != n ) return "Use letters, numbers, spaces, - or _";
	if ( name[0] == ' ' || name[n - 1] == ' ' ) return "Remove spaces at either end";
	if ( IsReserved(name) ) return "That name is reserved";
	if ( NameTaken(name) ) return "Already in your library";
	return 0;
}

// A download needs room for both the final file and its temporary suffix.
static bool DownloadPathFits( const char* name )
{
	return strlen(g_folder) + strlen(name) + sizeof("\\.skin.part") <= MAX_PATH;
}

static bool PartialFileExists( const char* name )
{
	if ( !DownloadPathFits(name) ) return false;
	char path[MAX_PATH];
	sprintf_s( path, "%s\\%s.skin.part", g_folder, name );
	return GetFileAttributesA( path ) != INVALID_FILE_ATTRIBUTES;
}

const char* SkinNameError( const char* name )
{
	if ( const char* error = LocalNameError(name) ) return error;
	if ( !DownloadPathFits(name) ) return "Choose a shorter name";
	if ( PartialFileExists(name) ) return "Unfinished download. Choose another name";
	return 0;
}

void CleanSkinName( const char* in, int length, char (&out)[MAX_SKIN_NAME + 1] )
{
	int n = 0;
	for ( int i = 0; i < length && n < MAX_SKIN_NAME; i++ ) {
		// (A zero is in no name, but strchr finds the one that ends the list.)
		if ( !in[i] || !strchr(NAME_CHARS, in[i]) || (in[i] == ' ' && !n) ) continue;
		out[n++] = in[i];
	}
	while ( n && out[n - 1] == ' ' ) n--;
	out[n] = 0;
}

// Note : theirs and player come from another player's game. Only what CleanSkinName leaves of
// them gets into the name : never a folder, an extension or a name Windows keeps for itself.
// And it's only a suggestion : they can change it, and no file is ever replaced.
void SuggestSkinName( char (&name)[MAX_SKIN_NAME + 1], const char* theirs, const char* player )
{
	char base[MAX_SKIN_NAME + 1];
	CleanSkinName( theirs, (int) strlen(theirs), base );
	if ( !base[0] || IsReserved(base) ) {
		char who[MAX_SKIN_NAME + 1];
		CleanSkinName( player, (int) strlen(player), who );
		if ( who[0] ) _snprintf_s( base, _TRUNCATE, "From %s", who );
		else strcpy_s( base, "Shared skin" );
	}

	strcpy_s( name, base );
	for ( int i = 2; i <= 999 && (NameTaken(name) || PartialFileExists(name)); i++ ) {
		char number[8];
		sprintf_s( number, " %d", i );
		int keep = MAX_SKIN_NAME - (int) strlen( number );   // Cut short, if both don't fit.
		if ( keep > (int) strlen(base) ) keep = (int) strlen( base );
		while ( keep && base[keep - 1] == ' ' ) keep--;
		sprintf_s( name, "%.*s%s", keep, base, number );
	}
}

// Why no skin can be saved, whatever its name, or 0.
const char* LibraryError()
{
	if ( g_count == MAX_CHARACTERS ) return "Your library is full";
	if ( !g_folder[0] || !DownloadPathFits("x") ) return "Invalid folder";
	return 0;
}

const char* InstallSkin( const uint8_t* data, int size, const uint8_t* id, const char* name )
{
	if ( !ValidSkin(data, size, id) ) return "Invalid skin or checksum";
	if ( const char* error = SkinNameError(name) ) return error;
	if ( const char* error = LibraryError() ) return error;
#ifdef PTLE_MP_EMBEDTESTS
	// Keep pair downloads out of both fixture libraries on the next run.
	char scratch[MAX_PATH];
	bool testing = GetEnvironmentVariableA( "PTLE_MP_CHARACTERTEST", 0, 0 ) != 0;
	if ( testing ) {
		if ( strlen(g_folder) + 60 >= MAX_PATH ) return "Invalid test folder";
		sprintf_s( scratch, "%s\\run-%lu", g_folder, GetCurrentProcessId() );
	}
	const char* destination = testing ? scratch : g_folder;
#else
	const char* destination = g_folder;
#endif
	CreateDirectoryA( destination, 0 );
	DWORD flags = GetFileAttributesA( destination );
	if ( flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT) ) return "Check character folder";

	// MoveFile also rejects files added outside the game since startup.
	CharacterFile& item = g_files[g_count];
	strcpy_s( item.name, name );
	sprintf_s( item.path, "%s\\%s.skin", destination, item.name );
	char temp[MAX_PATH];
	sprintf_s( temp, "%s.part", item.path );
	HANDLE file = CreateFileA( temp, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0 );
	if ( file == INVALID_HANDLE_VALUE ) return "Cannot create file";
	DWORD written = 0;
	bool ok = WriteFile( file, data, size, &written, 0 ) && written == (DWORD) size && FlushFileBuffers( file );
	CloseHandle( file );
	if ( !ok || !MoveFileA(temp, item.path) ) {
		DeleteFileA( temp );
		return "Cannot save skin";
	}
	memcpy( item.id, id, CHARACTER_ID_SIZE );
	item.hashed = true;
	// Counted last : the menu may be listing them on the other thread.
	g_labels[g_count + 1] = item.name;
	g_paths[g_count + 1]  = item.path;
	InterlockedIncrement( (volatile LONG*) &g_count );
	return 0;
}

static const uint8_t* FileId( const char* path )
{
	for ( int i = 0; i < g_count; i++ )
		if ( g_files[i].path == path && g_files[i].hashed ) return g_files[i].id;
	return 0;
}

const uint8_t* CharacterId()
{
	return CharacterLoadFailed() ? 0 : FileId( CharacterPath() );
}

const char* FindCharacter( const uint8_t* id )
{
	for ( int i = 0; i < g_count; i++ )
		if ( g_files[i].hashed && !memcmp(g_files[i].id, id, CHARACTER_ID_SIZE) ) return g_files[i].path;
	return 0;
}

// Check the open file again in case the player replaced it since startup.
bool CheckCharacterFile( FILE* file, const char* path )
{
	const uint8_t* expected = FileId( path );
	uint8_t actual[CHARACTER_ID_SIZE];
	return expected && HashSkin(file, actual) && !memcmp(expected, actual, CHARACTER_ID_SIZE);
}

void FindCharacters( const char* config, bool autotest, const char* instance )
{
#ifdef PTLE_MP_EMBEDTESTS
	if ( autotest ) {
		DWORD n = GetEnvironmentVariableA( "PTLE_MP_CHARACTERDIR", g_folder, MAX_PATH );
		if ( !n || n >= MAX_PATH ) return;
		char side[4];
		if ( GetEnvironmentVariableA("PTLE_MP_CHARACTERTEST", side, sizeof(side)) == 1 && (side[0] == '1' || side[0] == '2') ) {
			if ( n + 3 > MAX_PATH ) return;
			strcat_s( g_folder, "\\" );
			strcat_s( g_folder, side );
		}
	}
	else
#endif
	{
		// Another copy of the game on this computer has its own library, like its own
		// settings, so two copies can try sharing a skin with each other.
		if ( strlen(config) + sizeof("\\Characters-") + (instance ? strlen(instance) : 0) > MAX_PATH ) return;
		if ( instance ) sprintf_s( g_folder, "%s\\Characters-%s", config, instance );
		else sprintf_s( g_folder, "%s\\Characters", config );
	}

	if ( strlen(g_folder) + sizeof("\\*.skin") > MAX_PATH ) return;
	char pattern[MAX_PATH];
	sprintf_s( pattern, "%s\\*.skin", g_folder );
	WIN32_FIND_DATAA entry;
	HANDLE search = FindFirstFileA( pattern, &entry );
	if ( search == INVALID_HANDLE_VALUE ) return;
	do {
		if ( entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) ) continue;
		const char* file = entry.cFileName;
		size_t n = strspn( file, NAME_CHARS );
		if ( !n || n >= sizeof(g_files[0].name) || _stricmp(file + n, ".skin") ) continue;
		if ( file[0] == ' ' || file[n - 1] == ' ' || !_stricmp(file, "Off.skin") ) continue;
		if ( strlen(g_folder) + sizeof("\\") + strlen(file) > MAX_PATH ) continue;
		CharacterFile& item = g_files[g_count++];
		strncpy_s( item.name, file, n );
		sprintf_s( item.path, "%s\\%s", g_folder, file );
		FILE* skin = 0;
		if ( !fopen_s(&skin, item.path, "rb") ) {
			item.hashed = HashSkin( skin, item.id );
			fclose( skin );
		}
		int i = g_count;
		while ( i > 1 && _stricmp(g_labels[i - 1], item.name) > 0 ) {
			g_labels[i] = g_labels[i - 1];
			g_paths[i]  = g_paths[i - 1];
			i--;
		}
		g_labels[i] = item.name;
		g_paths[i]  = item.path;
	} while ( g_count < MAX_CHARACTERS && FindNextFileA(search, &entry) );
	FindClose( search );
}

const char* CharacterName()
{
	return g_labels[g_choice];
}

const char* CharacterNameAt( const char* path )
{
	for ( int i = 0; i < g_count; i++ )
		if ( g_files[i].path == path ) return g_files[i].name;
	return 0;
}

const char* CharacterPath()
{
	return g_paths[g_choice];
}

void ChooseCharacter( const char* name )
{
	g_choice = 0;
	for ( int i = 1; i <= g_count; i++ )
		if ( !_stricmp(name, g_labels[i]) ) g_choice = i;
}

static const char* RenameCharacter( const char* name )
{
	if ( !strcmp(name, CharacterName()) ) return 0;
	// Only the capitals change : the name is this file's own, so not taken.
	if ( _stricmp(name, CharacterName()) ) {
		if ( const char* error = LocalNameError(name) ) return error;
	}

	// Keep the path buffer in place. The renderer and room list refer to it.
	for ( int i = 0; i < g_count; i++ ) {
		CharacterFile& item = g_files[i];
		if ( item.path != CharacterPath() ) continue;
		const char* slash = strrchr( item.path, '\\' );
		if ( !slash ) return "Invalid folder";
		char path[MAX_PATH];
		int prefix = (int) (slash + 1 - item.path);
		if ( prefix + strlen(name) + sizeof(".skin") > MAX_PATH ) return "Path too long";
		sprintf_s( path, "%.*s%s.skin", prefix, item.path, name );
		if ( !MoveFileA(item.path, path) ) return "Check the name and folder permissions";
		strcpy_s( item.path, path );
		strcpy_s( item.name, name );
		SaveSettings();
		return 0;
	}
	return "Skin not found";
}

void CharacterMenu()
{
	if ( !g_count ) {
		const char* library = strrchr( g_folder, '\\' );
		g_menu.Info( "Wearing", "Regular outfit" );
		g_menu.Info( "Add .skin files before launch", library ? library + 1 : "Characters", Menu::GOLD );
		return;
	}
	static const char* error = 0;
	if ( g_menu.Choice("Wearing", &g_choice, g_labels, g_count + 1,
		"Choose Off to wear your outfit. Changing skins turns sharing off.") ) {
		error = 0;
		SaveSettings();
	}
	if ( g_choice ) {
		const char* name = g_menu.NameField( "Rename", 0, "Rename this .skin file on your PC. Enter saves the name. Esc cancels." );
		if ( name ) error = RenameCharacter( name );
		if ( error ) g_menu.Info( "Name", error, Menu::GOLD );
	}
	if ( CharacterLoadFailed() ) g_menu.Info( "Couldn't load skin", "Using regular outfit", Menu::GOLD );
}

#ifdef PTLE_MP_EMBEDTESTS
// Whatever a player calls their skin, what's suggested is a plain file name we can save under.
static bool TestSentNames()
{
	static const struct { const char* sent; int length; const char* suggested; } NAMES[] = {
		{ "Space Cat", 9, "Space Cat" },
		{ "..\\..\\mods\\evil.asi", 20, "modsevilasi" },
		{ "C:/Windows/x", 12, "CWindowsx" },
		{ "\\\\server\\share", 14, "servershare" },
		{ "cat.skin\0.asi", 13, "catskinasi" },
		{ "%s%n%s", 6, "sns" },
		{ "  padded  ", 10, "padded" },
		{ "CON", 3, "From Kit" },
		{ "com1", 4, "From Kit" },
		{ "Off", 3, "From Kit" },
		{ "N:U:L", 5, "From Kit" },
		{ "\xE9\xFF\n\t", 4, "From Kit" },
		{ "", 0, "From Kit" },
		{ "a name that is much too long to be one of ours", 46, "a name that is much too long to" },
	};
	bool ok = true;
	for ( const auto& n : NAMES ) {
		char clean[MAX_SKIN_NAME + 1], name[MAX_SKIN_NAME + 1];
		CleanSkinName( n.sent, n.length, clean );
		SuggestSkinName( name, clean, "Kit" );
		const bool right = !strcmp( name, n.suggested ) && !SkinNameError( name );
		if ( !right ) mp_log( "[AT] Characters : sent \"%s\", suggested \"%s\" : WRONG\n", n.sent, name );
		ok = ok && right;
	}
	// Nobody has a name to go by.
	char name[MAX_SKIN_NAME + 1];
	SuggestSkinName( name, "", "\xE9" );
	if ( strcmp(name, "Shared skin") ) ok = false;
	mp_log( "[AT] Characters : names from other players : %s\n", ok ? "ok" : "WRONG" );
	return ok;
}

// A long name that's taken still gets its number.
static bool TestTakenName()
{
	static const char LONG_NAME[] = "Thirty-one letters is the most_";
	char path[MAX_PATH], suggestion[MAX_SKIN_NAME + 1];
	sprintf_s( path, "%s\\%s.skin", g_folder, LONG_NAME );
	HANDLE file = CreateFileA( path, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0 );
	if ( file == INVALID_HANDLE_VALUE ) return false;
	CloseHandle( file );
	SuggestSkinName( suggestion, LONG_NAME, "Kit" );
	const bool ok = !strcmp( suggestion, "Thirty-one letters is the mos 2" ) && !SkinNameError( suggestion );
	DeleteFileA( path );
	mp_log( "[AT] Characters : a taken name of 31 letters : %s\n", ok ? "ok" : "WRONG" );
	return ok;
}

static bool TestDownloadNames()
{
	// Only remove the temporary file this test created.
	char path[MAX_PATH];
	sprintf_s( path, "%s\\From Kit.skin.part", g_folder );
	HANDLE file = CreateFileA( path, GENERIC_WRITE, 0, 0, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0 );
	if ( file == INVALID_HANDLE_VALUE ) return false;
	CloseHandle( file );
	char suggestion[32];
	SuggestSkinName( suggestion, "", "Kit" );
	bool taken = SkinNameError( "From Kit" ) && !strcmp(suggestion, "From Kit 2");
	if ( !DeleteFileA(path) ) return false;
	mp_log( "[AT] Characters : unfinished download name : %s\n", taken ? "ok" : "WRONG" );

	// Exactly three letters fit, including the temporary suffix and terminator.
	char saved[MAX_PATH];
	strcpy_s( saved, g_folder );
	memset( g_folder, 'x', sizeof(g_folder) );
	g_folder[MAX_PATH - sizeof("\\Kit.skin.part")] = 0;
	bool fits = !LibraryError() && !SkinNameError("Kit") && SkinNameError("Kits");
	strcpy_s( g_folder, saved );
	mp_log( "[AT] Characters : download path boundary : %s\n", fits ? "ok" : "WRONG" );
	return taken && fits;
}

bool TestCopySkin( const char* name )
{
	uint8_t* data = (uint8_t*) malloc( SkinFile::MAX_BYTES );
	if ( !data ) return false;
	int size = 0;
	const bool ok = CharacterId() && ReadSkin( CharacterPath(), CharacterId(), data, &size ) && !InstallSkin( data, size, CharacterId(), name );
	free( data );
	return ok;
}

// A bad mesh must fail even if its sender advertises the correct hash for it.
bool TestInvalidSkins()
{
	uint8_t* data = (uint8_t*) malloc( SkinFile::MAX_BYTES );
	if ( !data ) return false;
	int size = 0;
	bool ok = CharacterId() && ReadSkin( CharacterPath(), CharacterId(), data, &size );
	if ( ok ) {
		uint8_t hash[CHARACTER_ID_SIZE];
		data[size - 1] ^= 1;
		ok = !ValidSkin( data, size, CharacterId() );
		data[size - 1] ^= 1;
		ok = ok && SkinHash(data, size - 1, hash) && !ValidSkin(data, size - 1, hash);
		// Magic, corner count, coordinates, UV, joint index and weights.
		const int offsets[] = { 0, 4, 8, 20, 28, 32 };
		for ( int offset : offsets ) {
			uint32_t saved;
			memcpy( &saved, data + offset, 4 );
			memset( data + offset, 0xFF, 4 );
			if ( !SkinHash(data, size, hash) || ValidSkin(data, size, hash) ) ok = false;
			memcpy( data + offset, &saved, 4 );
		}
	}
	free( data );

	// A file saved in the folder since the start takes its name too.
	char path[MAX_PATH];
	sprintf_s( path, "%s\\Added later.skin", g_folder );
	FILE* file = 0;
	if ( SkinNameError("Added later") || fopen_s(&file, path, "wb") ) return false;
	fclose( file );
	if ( !SkinNameError("Added later") ) ok = false;
	DeleteFileA( path );
	return TestDownloadNames() && TestSentNames() && TestTakenName() && ok;
}
#endif
