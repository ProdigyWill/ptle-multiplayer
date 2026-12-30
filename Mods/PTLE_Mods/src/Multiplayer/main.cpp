// --------------------------------------------------------------------------------
// Multiplayer : players see each other in the same level, through a relay server
// (server/relay.py). Each other player is an Evil Harry (a puppet) moved by their
// snapshots.
//
// This file : the plugin (onEnable installs the hooks and connects), the log, the
// crash logger and Harry's tick hook. The settings are in Settings.cpp, the network
// in Network.cpp, the puppets in Puppets.cpp.
//
// Hotkeys (only while the game window has focus) :
//   F1 : the menu (players, display settings, keys).
// --------------------------------------------------------------------------------


/*
David note :

There are several "TODO" comments in this file and other files indicating changes to be
made in the future and features to be made core.
Do NOT remove them, I use these to Ctrl+F locations that require my attention.
*/


#include <time.h>
#include <Windows.h>
#include <ShlObj.h>
#include <share.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "gizmod/Gizmod.h"
#include "gizmod/GizmodPlugin.h"
#include "gizmod/event/LoadLevelEvent.h"
#include "gizmod/event/LevelLoadedEvent.h"

#include "injector/injector.hpp"

#include "ptle/EIHarry.h"
#include "ptle/EIEvilHarryP.h"
#include "ptle/ERAnim.h"
#include "ptle/ERLevel.h"
#include "ptle/ERCharacter.h"
#include "ptle/EIStaticModel.h"

#include "ptle/types/types.h"

#include "utils/func.h"

#include "Multiplayer.h"
#include "Network.h"
#include "Puppets.h"
#include "PuppetAnims.h"
#include "PuppetItems.h"
#include "PuppetFixes.h"
#include "Projectiles.h"
#include "Render.h"
#include "Outfits.h"
#include "Input.h"
#include "MenuPages.h"
#include "AnimViewer.h"
#include "Idles.h"
#include "Settings.h"

#include "version.h"
#include "net/transport.h"

#include "tests.h"

#include "gamemodes/HideAndSeek/HideAndSeek.h"
#include "gamemodes/PropHunt/PropHunt.h"
#include "gamemodes/PropHunt/Disguises.h"
#include "gamemodes/PropHunt/Hits.h"
#include "gamemodes/PropHunt/DisguiseBrowser.h"
#include "levels/CustomLevels.h"
#include "levels/LevelObjects.h"
#include "levels/LevelPieces.h"



typedef void (__thiscall *TickFunc)( EInstance* );
typedef void (__thiscall *RenderFunc)( EInstance* self, void* context, void* arg );

GET_METHOD( 0x4B2CD0, void, EIHarry_Tick, EIHarry* );
GET_METHOD( 0x4B0950, void, EIHarry_ReadControls, EIHarry* );   // Harry's tick's first two calls : the controls read
GET_METHOD( 0x4B11A0, void, EIHarry_KeepControls, EIHarry* );   // (+0xB7C), then copied for the camera (+0x34C).

int g_gameMode = MODE_OFF;   // F1 -> Gamemodes; Multiplayer.ini, [Gamemodes] Mode.



// --------------------------------------------------------------------------------
// Logging : Gizmod console + %LOCALAPPDATA%\PTLE Multiplayer\logs\multiplayer.log
// (the game folder isn't writable without admin rights, and nothing of the mod's
// belongs in the player's Documents).
// --------------------------------------------------------------------------------
static FILE* g_logFile = 0;
static CRITICAL_SECTION g_logLock;
char g_logDir[MAX_PATH] = { 0, };

// Shortcut.
static inline Logger* logger() { return Gizmod::getInstance()->getLogger(); }

// %LOCALAPPDATA%\PTLE Multiplayer (created) : what the mod writes goes there.
bool GetDataDir( char* path )
{
	if ( FAILED(SHGetFolderPathA(0, CSIDL_LOCAL_APPDATA, 0, 0, path)) ) return false;
	strcat_s( path, MAX_PATH, "\\PTLE Multiplayer" );
	CreateDirectoryA( path, 0 );
	return true;
}

static void OpenLogFile()
{
	InitializeCriticalSection( &g_logLock );

	char path[MAX_PATH];
	if ( !GetDataDir(path) ) return;
	strcat_s( path, "\\logs" );
	CreateDirectoryA( path, 0 );
	// PTLE_MP_INSTANCE=<name> : logs\<name>\ (several games running at once).
	char instance[32];
	DWORD n = GetEnvironmentVariableA( "PTLE_MP_INSTANCE", instance, sizeof(instance) );
	if ( n > 0 && n < sizeof(instance) ) {
		strcat_s( path, "\\" );
		strcat_s( path, instance );
		CreateDirectoryA( path, 0 );
	}
	strcpy_s( g_logDir, path );
	strcat_s( path, "\\multiplayer.log" );

	// The last games' logs are kept : multiplayer-1.log (the one before), -2, -3. A crash
	// is in its game's log, which the restart used to overwrite. Not for the autotest
	// (it runs often : the player's own games would soon be gone).
	char env[4];
	const bool autotest = GetEnvironmentVariableA( "PTLE_MP_AUTOTEST", env, sizeof(env) ) && env[0] == '1';
	if ( !autotest ) {
		const int KEEP = 3;
		char from[MAX_PATH], to[MAX_PATH];
		for ( int i = KEEP; i >= 1; i-- ) {
			if ( i > 1 ) sprintf_s( from, "%s\\multiplayer-%d.log", g_logDir, i - 1 );
			else strcpy_s( from, path );
			sprintf_s( to, "%s\\multiplayer-%d.log", g_logDir, i );
			MoveFileExA( from, to, MOVEFILE_REPLACE_EXISTING );
		}
	}

	g_logFile = _fsopen( path, "w", _SH_DENYWR );
}

bool GameHasFocus()
{
	HWND fg = GetForegroundWindow();
	if ( !fg ) return false;
	DWORD pid = 0;
	GetWindowThreadProcessId( fg, &pid );
	return pid == GetCurrentProcessId();   // Game window or its console.
}

void mp_log( const char* fmt, ... )
{
	char buf[1024];
	va_list args;
	va_start( args, fmt );
	vsnprintf_s( buf, _TRUNCATE, fmt, args );
	va_end( args );

	EnterCriticalSection( &g_logLock );
	logger()->log( buf );
	if ( g_logFile ) {
		SYSTEMTIME t;
		GetLocalTime( &t );
		fprintf( g_logFile, "%02d:%02d:%02d.%03d %s", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, buf );
		fflush( g_logFile );
	}
	LeaveCriticalSection( &g_logLock );
}

// "name.dll+0x1234" for an address inside a loaded module (a crash in a mod or a
// system DLL : their addresses change from one PC to the next), else false.
static bool DescribeAddress( uint32_t address, char* out, int size )
{
	HMODULE module = 0;
	if ( !GetModuleHandleExA( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR) address, &module ) || !module ) return false;
	char path[MAX_PATH] = { 0, };
	GetModuleFileNameA( module, path, MAX_PATH );
	const char* name = strrchr( path, '\\' );
	sprintf_s( out, size, "%s+0x%X", name ? name + 1 : path, address - (uint32_t) module );
	return true;
}

// Records crashes (address + registers + what's on the stack) before Gizmod's crash
// handler runs : every exception that is an error (access violation, stack
// overflow, division by zero, heap corruption...), first-chance, capped so handled
// ones don't flood the log. Looking through the stack (IsBadReadPtr...) raises
// exceptions of its own on this thread : those are ours, not logged (they used to
// use up the cap, so a real crash after them went unlogged).
static volatile DWORD g_crashLoggerThread = 0;

static const char* ExceptionName( DWORD code )
{
	switch ( code ) {
	case EXCEPTION_ACCESS_VIOLATION:      return "access violation";
	case EXCEPTION_STACK_OVERFLOW:        return "stack overflow";
	case EXCEPTION_ILLEGAL_INSTRUCTION:   return "illegal instruction";
	case EXCEPTION_PRIV_INSTRUCTION:      return "privileged instruction";
	case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "integer division by zero";
	case EXCEPTION_INT_OVERFLOW:          return "integer overflow";
	case EXCEPTION_IN_PAGE_ERROR:         return "in-page error";
	case EXCEPTION_DATATYPE_MISALIGNMENT: return "misaligned data";
	case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array bounds exceeded";
	case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "noncontinuable exception";
	case 0xC0000374:                      return "heap corruption";
	case 0xC0000409:                      return "stack buffer overrun";
	case 0xE06D7363:                      return "C++ exception";
	}
	if ( (code & 0xF0000000) == 0xC0000000 ) return "error";
	return 0;
}

static LONG CALLBACK CrashLogger( EXCEPTION_POINTERS* e )
{
	static volatile LONG count = 0;
	DWORD code = e->ExceptionRecord->ExceptionCode;
	const char* name = ExceptionName( code );
	if ( !name ) return EXCEPTION_CONTINUE_SEARCH;              // Not an error (debugger messages, thread names...).
	if ( g_crashLoggerThread == GetCurrentThreadId() ) return EXCEPTION_CONTINUE_SEARCH;   // Our own stack probing.
	static volatile LONG cppCount = 0;   // C++ exceptions are often caught (drivers...) : a few only, apart from the rest.
	if ( code == 0xE06D7363 ? InterlockedIncrement( &cppCount ) > 3 : InterlockedIncrement( &count ) > 12 ) return EXCEPTION_CONTINUE_SEARCH;

	CONTEXT* c = e->ContextRecord;
	if ( code == EXCEPTION_STACK_OVERFLOW ) {   // Little stack left : one short line, no stack walk.
		mp_log( "[MP] EXCEPTION 0xC00000FD (stack overflow) at EIP 0x%.8X ESP=%.8X\n", c->Eip, c->Esp );
		return EXCEPTION_CONTINUE_SEARCH;
	}
	g_crashLoggerThread = GetCurrentThreadId();
	if ( code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR )
		mp_log( "[MP] EXCEPTION 0x%.8X (%s) at EIP 0x%.8X (%s 0x%.8X) EAX=%.8X EBX=%.8X ECX=%.8X EDX=%.8X ESI=%.8X EDI=%.8X ESP=%.8X\n",
			code, name, c->Eip,
			e->ExceptionRecord->ExceptionInformation[0] == 8 ? "executing" : e->ExceptionRecord->ExceptionInformation[0] ? "writing" : "reading",
			(uint32_t) e->ExceptionRecord->ExceptionInformation[1],
			c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Esp );
	else
		mp_log( "[MP] EXCEPTION 0x%.8X (%s) at EIP 0x%.8X EAX=%.8X EBX=%.8X ECX=%.8X EDX=%.8X ESI=%.8X EDI=%.8X ESP=%.8X\n",
			code, name, c->Eip, c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Esp );

	char where[MAX_PATH + 16];
	if ( DescribeAddress( c->Eip, where, sizeof(where) ) ) mp_log( "[MP]   in %s\n", where );

	// Return addresses from the stack help locate the caller (in the game, or in a
	// mod's or a system DLL's code).
	uint32_t* sp = (uint32_t*) c->Esp;
	for ( int i = 0, shown = 0; i < 96 && shown < 16; i++ ) {
		uint32_t v = 0;
		if ( !IsBadReadPtr( sp + i, 4 ) ) v = sp[i];
		if ( v >= 0x401000 && v < 0x869000 ) { mp_log( "[MP]   stack+%02X : 0x%.8X\n", i * 4, v ); shown++; }
		else if ( v >= 0x10000 && DescribeAddress( v, where, sizeof(where) ) ) {
			mp_log( "[MP]   stack+%02X : 0x%.8X %s\n", i * 4, v, where );
			shown++;
		}
	}
	g_crashLoggerThread = 0;
	return EXCEPTION_CONTINUE_SEARCH;
}



// --------------------------------------------------------------------------------
// Custom Harry tick.
// This is where we handle updating gamemode state, emotes, and perform
//  network communication.
// --------------------------------------------------------------------------------

static void HandleHotkeys( EIHarry* harry )
{
	HandleDisguiseBrowser( harry );   // (First : [ and ] are its while it's open.)
	HandleAnimViewer( harry );
	EmotePreviewTick( harry );
}

// The game's tick, called so that the registers a caller expects kept (EBX, ESI, EDI,
// EBP) really are. Note : the game's tick runs other mods' hooks, and one made with an
// older MAKE_THISCALL_WRAPPER (shared/utils/func.h) changes EDI, which the game's tick
// doesn't save. 0.3.3's optimized hook below kept "self" in EDI across the call, read a
// return address instead of Harry, and skipped all its work (no F1 menu, no network).
static __declspec(naked) void __stdcall CallHarryTick( EIHarry* harry )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		mov  ecx, [esp + 20]
		call dword ptr EIHarry_Tick
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  4
	}
}

// Only the start of Harry's tick : his controls read and kept for the rest of the game
// (his +0x34C .. +0x36F, which the camera reads), so L2 and R2 still turn the camera
// while the rest of him is held.
static __declspec(naked) void __stdcall CallHarryControls( EIHarry* harry )
{
	__asm {
		push ebx
		push esi
		push edi
		push ebp
		mov  ecx, [esp + 20]
		call dword ptr EIHarry_ReadControls
		mov  ecx, [esp + 20]
		call dword ptr EIHarry_KeepControls
		pop  ebp
		pop  edi
		pop  esi
		pop  ebx
		ret  4
	}
}

// The level at Harry's last tick.
static ERLevel* g_tickedWorld = 0;
static uint32_t g_tickedCRC = 0;
static long g_tickedLoads = 0;   // From the arena to a custom level built on it, the other two stay the same.

static bool InAnotherLevel( const EIHarry* harry )
{
	return g_tickedWorld != harry->m_world || g_tickedCRC != Gizmod::getCurrentLevelCRC() || g_tickedLoads != g_levelsLoaded;
}

static void __stdcall _EIHarry_Tick_Hook( EIHarry* self )
{
	TestBeforeHarryTick();

	// A lock doesn't come along to another level : the first tick there is what gives him a pose.
	// Without it we crashed reading the pose (a locked prop who joined a custom level).
	if ( self == Gizmod::getHarry() && InAnotherLevel( self ) ) PhLevelLoaded();

	// Prop hunt's lock : only the start of the game's tick (his controls), so Harry stays
	// exactly as he is, in the air or mid-animation, and the camera still turns.
	if ( self != Gizmod::getHarry() || !PhHoldsHarry() ) CallHarryTick( self );
	else CallHarryControls( self );

	HookGameWindowProc();

	g_harryTickAt = GetTickCount();
	if ( InterlockedIncrement(&g_harryTicks) == 1 ) {
		mp_log( "[MP] Harry tick hook is running (this 0x%.8X, global Harry 0x%.8X).\n", self, Gizmod::getHarry() );
		if ( !g_autotest )
			Toast( "F1 : multiplayer menu" );
	}

	// TODO: this is useless at the moment. Though we might spawn actual Harrys in the future.
	if ( self != Gizmod::getHarry() ) return;

	ERLevel* world = self->m_world;

	// Another level since the puppet was spawned. The load events don't cover every
	// way of changing levels (the "Go to" menu, loading a save), this does.
	// TODO: Gizmod 0.4 gotta get on top of this.
	if ( InAnotherLevel( self ) ) {
		g_tickedWorld = world;   // So this change isn't seen again.
		g_tickedCRC   = Gizmod::getCurrentLevelCRC();
		g_tickedLoads = g_levelsLoaded;

		ForgetPuppets();
		CheckMyOutfit();
		PhLevelLoaded();
	}
	DropLostPuppets();
	ReplaceStalledPuppets();
	CheckLevelLeaving( world );

	if ( !g_origPresent ) {   // The overlay draws as frames are presented.
		HookPresent();
		InterlockedExchange( &g_reqMenu, 0 );   // An F1 pressed before there was anything to draw (the main menu) doesn't count.
	}
	EmoteTick( self );
	WearMyOutfit( self );
	PushLocalSnapshot( self );
	NetUpdate();
	FireShots( NetNowMs() );   // Other players' shots, as their puppets fire them.
	HsUpdate( self );
	PhUpdate( self );
	CustomLevelTick( self );
	// Another player in this level : show them (Evil Harry appears on his own).
	// (The autotest spawns the main peer's itself, when its steps need it.)
	if ( g_networked ) {
		uint32_t now = NetNowMs();
		for ( int i = 0; i < MAX_PEERS; i++ ) {
			Peer* p = &g_peers[i];
			if ( p->puppet.beast || !p->target || now - p->puppet.lastSpawnTry < 1000 ) continue;
			if ( TestSpawnsPuppet(p) ) continue;

			p->puppet.lastSpawnTry = now;
			mp_log( "[NET] Player %d is in this level : spawning their puppet.\n", i );

			SpawnPuppet( p );
		}
	}

	TestAfterHarryTick( self );
	HandleHotkeys( self );
}
MAKE_THISCALL_WRAPPER( EIHarry_Tick_Hook, _EIHarry_Tick_Hook );



// --------------------------------------------------------------------------------
// Plugin.
// --------------------------------------------------------------------------------
// The PC game has one retail build, 1.0.12.18-1 : every address in this mod is
// that build's. Its version string, in .rdata.
// TODO: Gizmod 0.4 should perform corrupt / compat checks like this.
static const uint32_t GAME_VERSION_ADDRESS = 0x887B5C;
static const char GAME_VERSION[] = "Pitfall Harry    1.0.12.18-1";

static bool IsKnownGameVersion()
{
	MEMORY_BASIC_INFORMATION mbi;
	if ( !VirtualQuery( (void*) GAME_VERSION_ADDRESS, &mbi, sizeof(mbi) ) || mbi.State != MEM_COMMIT
		|| (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ) return false;
	if ( (uint8_t*) mbi.BaseAddress + mbi.RegionSize < (uint8_t*) GAME_VERSION_ADDRESS + sizeof(GAME_VERSION) ) return false;
	return memcmp( (void*) GAME_VERSION_ADDRESS, GAME_VERSION, sizeof(GAME_VERSION) ) == 0;
}

// Leaving the room when the game closes, so the others drop our puppet at once
// instead of after a timeout. The game ends through kernel32's ExitProcess (from
// its own import table, patched below), and so does the autotest (QuitGame).
ExitProcessFunc g_origExitProcess = ExitProcess;

void LeaveRoom()
{
	if ( g_transport ) g_transport->Leave();
}

static VOID WINAPI ExitProcess_Hook( UINT code )
{
	mp_log( "[MP] The game is closing (exit code %u).\n", code );   // A log that ends without this : the game was killed or crashed.
	LeaveRoom();
	g_origExitProcess( code );
}

// Points the game's import of kernel32's ExitProcess at the hook.
static bool HookGameExitProcess()
{
	uint8_t* image = (uint8_t*) GetModuleHandleA( 0 );
	IMAGE_NT_HEADERS* nt = (IMAGE_NT_HEADERS*) (image + ((IMAGE_DOS_HEADER*) image)->e_lfanew);
	const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if ( !dir.VirtualAddress ) return false;

	FARPROC target = GetProcAddress( GetModuleHandleA( "kernel32.dll" ), "ExitProcess" );
	for ( IMAGE_IMPORT_DESCRIPTOR* d = (IMAGE_IMPORT_DESCRIPTOR*) (image + dir.VirtualAddress); d->Name; d++ ) {
		if ( _stricmp( (const char*) (image + d->Name), "kernel32.dll" ) != 0 ) continue;
		IMAGE_THUNK_DATA* thunk = (IMAGE_THUNK_DATA*) (image + d->FirstThunk);
		for ( ; thunk->u1.Function; thunk++ ) {
			if ( (FARPROC) thunk->u1.Function != target ) continue;
			g_origExitProcess = (ExitProcessFunc) thunk->u1.Function;
			injector::WriteMemory( &thunk->u1.Function, (uint32_t) &ExitProcess_Hook, true );
			return true;
		}
	}
	return false;
}

#include "gizmod/event/HarryDeathEvent.h"
#include "gizmod/event/ProjectileShootEvent.h"

class MultiplayerPlugin : public GizmodPlugin
	, public ILoadLevelListener
	, public ILevelLoadedListener
	, public IHarryDeathListener
	, public IProjectileShootListener
{
public:

	virtual const char* getDisplayName() const { return "Multiplayer (puppet test)"; }
	virtual const char* getSystemName() const { return "Multiplayer"; }

	virtual void onEnable()
	{
		OpenLogFile();
		mp_log( "[MP] Multiplayer mod version %s.\n", MP_VERSION );
		if ( !IsKnownGameVersion() ) {
			mp_log( "[MP] This isn't the game version the mod was made for (PC 1.0.12.18-1) : the mod is off.\n" );
			MessageBoxA( 0, "The Multiplayer mod was made for Pitfall: The Lost Expedition PC version 1.0.12.18-1, "
				"and this copy of the game is a different version.\n\nThe mod is turned off. The game will run without it.",
				"Multiplayer mod", MB_OK | MB_ICONWARNING );
			return;
		}
		AddVectoredExceptionHandler( 1, CrashLogger );

		register_types();

		InitPeers();

		// Replace Harry and Evil Harry tick functions with our own.
		// TODO: 0.4 subclassing.
		const uint32_t harrySlot = EIHarry::VTABLE + VTABLE_SLOT_TICK;
		injector::WriteMemory( harrySlot, &EIHarry_Tick_Hook );
		InstallPuppetTickHook();

		InstallItemDrawHooks();
		InstallPuppetRenderHook();
		InstallShotHooks();
		InstallHarryRenderHook();
		InstallDisguiseVisibilityHooks();
		InstallPuppetHitHook();
		InstallPitHooks();
		InstallFadeHooks();
		InstallNoIdleVariations();
		HookCamera();
		InstallLevelObjectHooks();
		InstallPieceHooks();

		Gizmod::getInstance()->getEventListener()->registerEvent<LoadLevelEvent>( this );
		Gizmod::getInstance()->getEventListener()->registerEvent<LevelLoadedEvent>( this );
		Gizmod::getInstance()->getEventListener()->registerEvent<HarryDeathEvent>( this );
		Gizmod::getInstance()->getEventListener()->registerEvent<ProjectileShootEvent>( this );

		g_netLog = mp_log;
		NetConfig config;
		ReadSettingsFile( &config );
		ApplyMyOutfit();   // Before the first level loads.
		if ( !HookGameExitProcess() ) mp_log( "[NET] Couldn't hook the game's exit : the others drop us after a timeout.\n" );
		g_delayIndex = DELAY_AUTO;
		if ( config.delayMs > 0 ) {   // The nearest of the fixed choices.
			g_delayIndex = DELAY_AUTO + 1;
			const int n = countof(DELAY_CHOICES);
			for ( int i = DELAY_AUTO + 1; i < n; i++ ) {
				if ( abs(DELAY_CHOICES[i] - config.delayMs) < abs(DELAY_CHOICES[g_delayIndex] - config.delayMs) )
					g_delayIndex = i;
			}
		}
		mp_log( "[NET] Playback delay : %s.\n", DELAY_NAMES[g_delayIndex] );
		JoinRoom( config.server, config.room, config.name, config.echo );

		InstallHarryModelHook();

		InstallInputHooks();

		EnableTests();

		mp_log( "[MP] Hooked ticks. F1 menu.\n" );
	}

	virtual void onHarryDeath( HarryDeathEvent& e )
	{

	}

	// Our sling rocks and TNT, for the others to see.
	virtual void onProjectileShoot( ProjectileShootEvent& e )
	{
		NoteShot( e.getProjectileTypeCRC(), e.getSource(), e.getPosition(), e.getDirection() );
	}

	virtual void onLoadLevel( LoadLevelEvent& e )
	{
		mp_log( "[MP] Loading level 0x%.8X.\n", e.getLevelCRC() );
		NoteLevelLeaving( e.getLevelCRC() );
		ApplyMyOutfit();   // The game clears its cheats while it starts : set again before each level loads.
		ForgetRetroTextures();
		ForgetPuppets();
		ForgetShots();
		ForgetDisguiseCopies();
	}

	virtual void onLevelLoaded( LevelLoadedEvent& e )
	{
		ForgetPuppets();
		HsLevelLoaded();
		PhLevelLoaded();
	}
};

DECLARE_PLUGIN( MultiplayerPlugin );
