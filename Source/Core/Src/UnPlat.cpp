/*=============================================================================
	UnPlat.cpp: Platform-specific routines-specific routines.
	Copyright 1997 Epic MegaGames, Inc. This software is a trade secret.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#if defined(PLATFORM_SDL)
#include "SDL2/SDL.h"
#elif defined(PLATFORM_MSVC)
#pragma warning( disable : 4201 )
#include <direct.h>
#include <io.h>
#else
#error "Unsupported platform."
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>  // EM_ASM for the return-to-launcher reload on a normal exit (appRequestExit)
#endif

#ifdef PLATFORM_WIN32
#include <windows.h>
#include <commctrl.h>
#include <intrin.h>
#include <sys/utime.h>
#else
#ifndef _GNU_SOURCE
#define _GNU_SOURCE 1
#endif
#ifndef UNREAL_STATIC
#include <dlfcn.h>
#endif
#include <fcntl.h>
#include <utime.h>
#include <sys/time.h>
#ifdef PLATFORM_X86
#include <cpuid.h>
#endif
#endif

#ifndef PLATFORM_MSVC
#include <unistd.h>
#endif
#if !defined(PLATFORM_WIN32) && !defined(__EMSCRIPTEN__) && !defined(PLATFORM_PSVITA)
#include <signal.h>
#include <errno.h>
#endif

#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <stdio.h>
#include <float.h>
#include <time.h>
#include <sys/stat.h>

#include <new>
#include <memory>

#include "Core.h"

#ifndef MAX_COMPUTERNAME_LENGTH
#define MAX_COMPUTERNAME_LENGTH 256
#endif

CORE_API FGlobalPlatform GTempPlatform;
INT GSlowTaskCount=0;
FILE* GLogFile=NULL;
char GLogFname[256]="";

/*-----------------------------------------------------------------------------
	Globals.
-----------------------------------------------------------------------------*/

CORE_API DWORD hWndMain=0, hWndProgressBar=0, hWndProgressText=0, hWndCallback=0;
static void UnrealAllocationErrorHandler( );

static void Recurse()
{
	guard(Recurse);
	Recurse();
	unguard;
}

/*-----------------------------------------------------------------------------
	USystem.
-----------------------------------------------------------------------------*/

void USystem::InternalClassInitializer( UClass* Class )
{
	guard(USystem::InternalClassInitializer);
	if( appStricmp(Class->GetName(),"System")==0 )
	{
		(new(Class,"PurgeCacheDays",      RF_Public)UIntProperty   (CPP_PROPERTY(PurgeCacheDays    ), "Options", CPF_Config ));
		(new(Class,"Suppress",            RF_Public)UNameProperty  (CPP_PROPERTY(Suppress          ), "Options", CPF_Config ))->ArrayDim = 16;
		(new(Class,"Paths",               RF_Public)UStringProperty(CPP_PROPERTY(Paths             ), "Options", CPF_Config, 96 ))->ArrayDim = 16;
		(new(Class,"SavePath",            RF_Public)UStringProperty(CPP_PROPERTY(SavePath          ), "Options", CPF_Config, 96 ));
		(new(Class,"CachePath",           RF_Public)UStringProperty(CPP_PROPERTY(CachePath         ), "Options", CPF_Config, 96 ));
		(new(Class,"CacheExt",            RF_Public)UStringProperty(CPP_PROPERTY(CacheExt          ), "Options", CPF_Config, 32 ));
	}
	unguard;
}
UBOOL USystem::Exec( const char* Cmd, FOutputDevice* Out )
{
	return 0;
}
IMPLEMENT_CLASS(USystem);

/*-----------------------------------------------------------------------------
	Relaunch.
-----------------------------------------------------------------------------*/

#if !defined(PLATFORM_WIN32) && !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && !defined(PLATFORM_PSVITA)
#define UE_RELAUNCH_SPAWNS 1

// What RELAUNCH starts once this process has exited: the running executable and the command's arguments.
static char GRelaunchPath[1024] = "";
static char GRelaunchArgs[4096] = "";

// Remember the relaunch; false when the running executable's path is unknown.
static UBOOL RelaunchRequest( const char* Args )
{
	const ssize_t Len = readlink( "/proc/self/exe", GRelaunchPath, ARRAY_COUNT(GRelaunchPath)-1 );
	GRelaunchPath[ Len>0 ? Len : 0 ] = 0;
	appStrncpy( GRelaunchArgs, Args, ARRAY_COUNT(GRelaunchArgs) );
	return GRelaunchPath[0] != 0;
}

// Start the remembered relaunch; appExit calls it after a clean shutdown.
static void RelaunchStart()
{
	debugf( NAME_Exit, "Relaunching %s %s", GRelaunchPath, GRelaunchArgs );

	// The arguments split as a shell splits them: at spaces, a double-quoted run keeping its spaces.
	static char Args[ARRAY_COUNT(GRelaunchArgs)];
	static char* Argv[256];
	INT Argc = 0;
	Argv[Argc++] = GRelaunchPath;
	appStrcpy( Args, GRelaunchArgs );
	for( char* Read=Args; Argc<(INT)ARRAY_COUNT(Argv)-1; )
	{
		while( *Read==' ' )
			Read++;
		if( !*Read )
			break;
		char* Write = Read;
		Argv[Argc++] = Write;
		UBOOL Quoted = 0;
		for( ; *Read && (Quoted || *Read!=' '); Read++ )
		{
			if( *Read=='"' )
				Quoted = !Quoted;
			else
				*Write++ = *Read;
		}
		if( *Read )
			Read++;
		*Write = 0;
	}
	Argv[Argc] = NULL;

	// A child waits until this process has ended (the pipe's write end closes with it), then becomes the new
	// game. Only async-signal-safe calls run in the child: the engine's other threads are not copied.
	int Pipe[2];
	if( pipe( Pipe ) != 0 )
	{
		debugf( NAME_Warning, "Relaunch: pipe failed: %s", strerror(errno) );
		return;
	}
	const pid_t Child = fork();
	if( Child == 0 )
	{
		signal( SIGTERM, SIG_DFL );
		signal( SIGHUP,  SIG_DFL );
		signal( SIGINT,  SIG_DFL );
		close( Pipe[1] );
		char Byte;
		while( read( Pipe[0], &Byte, 1 ) < 0 && errno == EINTR )
			;
		close( Pipe[0] );
		execv( Argv[0], Argv );
		static const char Failed[] = "Relaunch: execv failed.\n";
		ssize_t Written = write( 2, Failed, sizeof(Failed)-1 );
		(void)Written;
		_exit( 127 );
	}
	close( Pipe[0] );
	if( Child < 0 )
	{
		close( Pipe[1] );
		debugf( NAME_Warning, "Relaunch: fork failed: %s", strerror(errno) );
	}
}
#endif

/*-----------------------------------------------------------------------------
	FGlobalPlatform Command line.
-----------------------------------------------------------------------------*/

UBOOL FGlobalPlatform::Exec( const char* Cmd, FOutputDevice* Out )
{
	guard(FGlobalPlatform::Exec);
	const char* Str = Cmd;

	if( ParseCommand(&Str,"MEMSTAT") )
	{
#ifdef PLATFORM_WIN32
		MEMORYSTATUS B; B.dwLength = sizeof(B);
		GlobalMemoryStatus(&B);
		Out->Logf( "Memory available: Phys=%iK Pagef=%iK Virt=%iK", B.dwAvailPhys/1024, B.dwAvailPageFile/1024, B.dwAvailVirtual/1024 );
		Out->Logf( "Memory load = %i%%", B.dwMemoryLoad );
#else
		Out->Logf( "Not available on this platform." );
#endif
		return 1;
	}
	else if( ParseCommand(&Str,"EXIT") )
	{
		Out->Log( "Closing by request" );
		appRequestExit();
		return 1;
	}
	else if( ParseCommand(&Str,"APP") )
	{
		if( ParseCommand(&Str,"SET") )
		{
			Parse( Str, "PROGRESSBAR=",  hWndProgressBar );
			Parse( Str, "PROGRESSTEXT=", hWndProgressText );
			return 1;
		}
		else return 0;
	}
	else if( ParseCommand( &Cmd, "RELAUNCH" ) )
	{
		if( GIsRemoteClient || GInputCommands>0 )
		{
			Out->Logf( "RELAUNCH is not available while playing on a server, or from a key." );
			return 1;
		}
		char Parms[4096];
		appRelaunchParms( Cmd, Parms, ARRAY_COUNT(Parms) );
		Cmd = Parms;
		Out->Logf( "Relaunch: %s", Cmd );
#ifdef PLATFORM_WIN32
		char ThisFile[256];
		GetModuleFileName( NULL, ThisFile, ARRAY_COUNT(ThisFile) );
		ShellExecute( NULL, "open", ThisFile, Cmd, appBaseDir(), SW_SHOWNORMAL );
#elif UE_RELAUNCH_SPAWNS
		// The running executable starts again with the command's arguments once this process has exited; with
		// -server the game itself is the dedicated server.
		if( !RelaunchRequest( Cmd ) )
			appErrorf( "Failed to launch process. Relaunch: %s", Cmd );
#elif defined(__EMSCRIPTEN__)
		// A page cannot start a process: a fatal error that names the command's arguments.
		appErrorf( "Failed to launch process. Relaunch: %s", Cmd );
#endif
		appRequestExit();
		return 1;
	}
	else if( ParseCommand( &Cmd, "DEBUG" ) )
	{
		if( ParseCommand(&Cmd,"CRASH") )
		{
			appErrorf( "%s", "Unreal crashed at your request" );
			return 1;
		}
		else if( ParseCommand( &Cmd, "GPF" ) )
		{
			Out->Log("Unreal crashing with voluntary GPF");
			*(int *)NULL = 123;
			return 1;
		}
		else if( ParseCommand( &Cmd, "RECURSE" ) )
		{
			Out->Logf( "Recursing" );
			Recurse();
			return 1;
		}
		else if( ParseCommand( &Cmd, "EATMEM" ) )
		{
			Out->Log("Eating up all available memory");
			while( 1 )
			{
				void* Eat = appMalloc(65536,"EatMem");
				memset( Eat, 0, 65536 );
			}
			return 1;
		}
		else return 0;
	}
	else return 0; // Not executed.
	unguard;
}

/*-----------------------------------------------------------------------------
	Exit.
-----------------------------------------------------------------------------*/

CORE_API void appRequestExit()
{
	guard(appRequestExit);
	debugf("appRequestExit");
#if defined(PLATFORM_MSVC)
	PostQuitMessage( 0 );
#elif defined(PLATFORM_SDL)
	SDL_Event Ev;
	Ev.type = SDL_QUIT;
	Ev.quit.timestamp = SDL_GetTicks();
	SDL_PushEvent( &Ev );
#endif
	GIsRequestingExit=1;
#ifdef __EMSCRIPTEN__
	// A normal exit (the Exit menu, the `exit` command; a crash never comes here) returns the page to
	// the launcher: navigate to location.pathname, which drops any autostart query (?map=...). Deferred with
	// setTimeout(0) so it fires after the main loop unwinds. With threads the engine runs on a worker, which
	// cannot navigate, so the snippet runs on the browser main thread.
#ifdef __EMSCRIPTEN_PTHREADS__
	MAIN_THREAD_EM_ASM({
#else
	EM_ASM({
#endif
		if( typeof window !== 'undefined' )
		{
			console.log('[SHELL] Engine exit requested, returning to launcher');
			setTimeout(function(){ window.location.href = window.location.pathname; }, 0);
		}
	});
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	Exit signals.
-----------------------------------------------------------------------------*/

#if !defined(__EMSCRIPTEN__) && !defined(PLATFORM_PSVITA)
//
// SIGTERM, SIGHUP and SIGINT (on Windows: a console's Ctrl-C, Ctrl-Break or close) request a clean exit, which
// the main loop carries out. The handlers make async-signal-safe calls only (write and the exit flag). A second
// request is reported and ignored; SIGKILL still ends the process at once.
//
static const char* volatile GExitSignalName = NULL;
static volatile INT GExitSignals = 0;

static void WriteExitSignalLine( const char* Name, const char* Text )
{
#ifdef PLATFORM_WIN32
	HANDLE Out = GetStdHandle( STD_OUTPUT_HANDLE );
	DWORD Written;
	if( Out && Out!=INVALID_HANDLE_VALUE )
	{
		WriteFile( Out, Name, (DWORD)strlen(Name), &Written, NULL );
		WriteFile( Out, Text, (DWORD)strlen(Text), &Written, NULL );
	}
#else
	if( write( 1, Name, strlen(Name) ) >= 0 )
		(void)!write( 1, Text, strlen(Text) );
#endif
}

static void RequestExitFromSignal( const char* Name )
{
	if( GExitSignals++ )
	{
		WriteExitSignalLine( Name, ": exit already requested, ignored (SIGKILL ends the process now)\n" );
		return;
	}
	GExitSignalName = Name;
	WriteExitSignalLine( Name, ": exit requested\n" );
	GIsRequestingExit = 1;
}

#ifdef PLATFORM_WIN32
static BOOL WINAPI HandleConsoleControl( DWORD Type )
{
	switch( Type )
	{
		case CTRL_C_EVENT:
			RequestExitFromSignal( "Ctrl-C" );
			return TRUE;
		case CTRL_BREAK_EVENT:
			RequestExitFromSignal( "Ctrl-Break" );
			return TRUE;
		case CTRL_CLOSE_EVENT:
			// The process ends when this returns: give the engine the few seconds Windows allows to shut down.
			RequestExitFromSignal( "Console close" );
			for( INT i=0; i<45 && GIsStarted; i++ )
				Sleep( 100 );
			return TRUE;
		default:
			return FALSE;
	}
}
#else
static void HandleExitSignal( int Signal )
{
	RequestExitFromSignal( Signal==SIGTERM ? "SIGTERM" : Signal==SIGHUP ? "SIGHUP" : "SIGINT" );
}
#endif

static void InstallExitSignalHandlers()
{
#ifdef PLATFORM_WIN32
	SetConsoleCtrlHandler( HandleConsoleControl, TRUE );
#else
	// Installed before SDL starts, which then leaves these signals alone.
	struct sigaction Action;
	memset( &Action, 0, sizeof(Action) );
	Action.sa_handler = HandleExitSignal;
	sigemptyset( &Action.sa_mask );
	sigaction( SIGTERM, &Action, NULL );
	sigaction( SIGHUP,  &Action, NULL );
	sigaction( SIGINT,  &Action, NULL );
	// A closed connection is an error of send().
	signal( SIGPIPE, SIG_IGN );
#endif
}
#endif

/*-----------------------------------------------------------------------------
	Clipboard.
-----------------------------------------------------------------------------*/

CORE_API void ClipboardCopy( const char* Str )
{
	guard(ClipboardCopy);
#if defined(PLATFORM_MSVC)
	if( OpenClipboard(GetActiveWindow()) )
	{
		void* Data = GlobalAlloc( GMEM_DDESHARE, strlen(Str)+1 );
		strcpy( (char*)Data, Str );
		verify(EmptyClipboard());
		verify(SetClipboardData( CF_TEXT, Data ));
		verify(CloseClipboard());
	}
#elif defined(PLATFORM_SDL)
	SDL_SetClipboardText( Str );
#endif
	unguard;
}

CORE_API void ClipboardPaste( FString& Result )
{
	guard(ClipboardPasteString);
#if defined(PLATFORM_MSVC)
	if( OpenClipboard(GetActiveWindow()) )
	{
		void* V=GetClipboardData( CF_TEXT );
		if( V )
			Result = (char*)V;
		else
			Result = "";
		verify(CloseClipboard());
	}
	else
#elif defined(PLATFORM_SDL)
	if( SDL_HasClipboardText() )
	{
		char* Text = SDL_GetClipboardText();
		Result = Text;
		SDL_free( Text );
	}
	else
#endif
	{
		Result="";
	}
	unguard;
}

/*-----------------------------------------------------------------------------
	Machine state info.
-----------------------------------------------------------------------------*/

//
// Intel CPUID.
//
static void FGlobalPlatform_CPUID( int i, DWORD *A, DWORD *B, DWORD *C, DWORD *D )
{
#if !defined(PLATFORM_X86)
	*A = *B = *C = *D = 0;
#elif defined(PLATFORM_WIN32)
	int info[4] = { 0, 0, 0, 0 };
	__cpuid( info, i );
	*A = info[0];
	*B = info[1];
	*C = info[2];
	*D = info[3];
#else
	__get_cpuid( i, (unsigned int*)A, (unsigned int*)B, (unsigned int*)C, (unsigned int*)D );
#endif
}

/*-----------------------------------------------------------------------------
	Log.
-----------------------------------------------------------------------------*/

#ifndef PLATFORM_WIN32
static const char* _strdate( char* Buf )
{
	const time_t Now = time( NULL );
	strftime( Buf, 31, "%D", localtime( &Now ) );
	return Buf;
}
static const char* _strtime( char* Buf )
{
	const time_t Now = time( NULL );
	strftime( Buf, 31, "%T", localtime( &Now ) );
	return Buf;
}
#endif

//
// Close the log file.
//
void appCloseLog()
{
	guard(appCloseLog);
	if( GLogFile )
	{
		char Time[32], Date[32], Message[256];
		appSprintf( Message, "Log file closed, %s %s", _strdate(Date), _strtime(Time) );
		debugf( NAME_Log, "%s", Message );
		appFclose( GLogFile );
		GLogFile = NULL;
	}
	unguard;
}

//
// Open the log file.
// Not guarded.
//
void appOpenLog( const char* Fname )
{
	guard(appOpenLog);
	if( GLogFile )
		appCloseLog();
	if( Fname )
	{
		strcpy( GLogFname, Fname );
	}
	else
	{
		strcpy( GLogFname, appPackage() );
		strcat( GLogFname, ".log" );
		if( GIsEditor )
			strcpy( GLogFname, "Editor.log" );
		Parse( appCmdLine(), "LOG=", GLogFname, ARRAY_COUNT(GLogFname) );
	}
	GLogFile = appFopen( GLogFname, "w+t" );
	if( GLogFile )
	{
		setvbuf( GLogFile, 0, _IONBF, 4096 );
		char Time[32], Date[32], Message[256];
		appSprintf( Message, "Log file open, %s %s", _strdate(Date), _strtime(Time) );
		debugf( NAME_Log, "%s", Message );
	}
	else debugf( NAME_Log, "Failed to open log" );
	unguard;
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform init/exit.
-----------------------------------------------------------------------------*/

// The command line (appSetCmdLine, below), here so that appInit can report a cut line.
static char* CmdLine=NULL;
static char CmdLineBuf[4096] = "";
static UBOOL GCmdLineCut = 0;	// a token did not fit; appInit says so once the log is up

// A live ini without a [ConfigVersion] Version key was made before the config version: it gets Version=0, written to
// that file alone. An existing Version and every other key stay as they are.
static void appMarkConfigVersion( const char* Filename )
{
	guard(appMarkConfigVersion);
	char Version[64];
	FConfigFile* Cfg = GConfigCache.FindConfig( Filename, 0 );
	if( !Cfg || Cfg->GetString( "ConfigVersion", "Version", Version, ARRAY_COUNT(Version) ) )
		return;
	Cfg->SetString( "ConfigVersion", "Version", "0" );
	Cfg->Write();
	debugf( NAME_Init, "Config: %s has no [ConfigVersion]: Version=0 added", Filename );
	unguard;
}

void appInit()
{
	// Init.
	appOpenLog( NULL );
	strcpy( GErrorHist, "General protection fault!\r\n\r\nHistory: " );

#if !defined(__EMSCRIPTEN__) && !defined(PLATFORM_PSVITA)
	InstallExitSignalHandlers();
#endif

	// Command line.
	debugf( NAME_Init, "Compiled: " __DATE__ " " __TIME__ );
	debugf( NAME_Init, "Command line: %s", appCmdLine() );
	debugf( NAME_Init, "Base directory: %s", appBaseDir() );

	// Parameters.
	GIsStrict = ParseParam( appCmdLine(), "STRICT" );
	GUfrontLog = ParseParam( appCmdLine(), "UFRONTLOG" );

	// Ini.
	char Ini[MAX_INI_NAME + 1] = "";
	char Temp[MAX_INI_NAME + 1] = "";
	appStrcpy( Ini, appBaseDir() );
	if( Parse( appCmdLine(), "INI=", Temp, ARRAY_COUNT(Temp) ) )
	{
		appStrcat( Ini, Temp );
	}
	else
	{
		appStrcat( Ini, appPackage() );
		appStrcat( Ini, ".ini" );
		// Create Package.ini from Default.ini if it doesn't exist.
		if( appFSize( Ini ) <= 0 )
		{
			char DefaultIni[MAX_INI_NAME + 1];
			snprintf( DefaultIni, MAX_INI_NAME, "%sDefault.ini", appBaseDir() );
			appCopyFile( DefaultIni, Ini );
		}
	}

	FILE* F = appFopen( Ini, "at" );
	if( F )
		appFclose( F );
	else
		GSystem->Warnf( LocalizeError("IniReadOnly"), Ini );

	// Init config cache.
	GConfigCache.Init( Ini );
	appMarkConfigVersion( Ini );
	appApplyIniOverrides();

	// Language.
	if( GetConfigString( "Engine.Engine", "Language", Temp, ARRAY_COUNT(Temp) ) )
		SetLanguage( Temp );
	// Say which language this run uses.
	debugf( NAME_Init, "Language: %s", GetLanguage() );
	if( GCmdLineCut )
		debugf( NAME_Warning, "The command line is longer than %i characters: the arguments after '%s' were dropped",
			(INT)sizeof(CmdLineBuf), CmdLineBuf + Max(0, (INT)appStrlen(CmdLineBuf) - 40) );

	// Computer name.
	char Comp[MAX_COMPUTERNAME_LENGTH+1]="";
	DWORD Size=MAX_COMPUTERNAME_LENGTH+1;
#if defined(PLATFORM_WIN32)
	GetComputerName( Comp, &Size );
#else
	appStrcpy( Comp, "Default" );
	Size = appStrlen( Comp );
#endif
	char *d=GComputerName;
	for( char *c=Comp; *c!=0; c++ )
		if( appIsAlnum(*c) && d<GComputerName+ARRAY_COUNT(GComputerName)-1 )
			*d++ = *c;
	*d++ = 0;
	debugf( NAME_Init, "Computer: %s", GComputerName );

	// Core initialization.
	GObj.Init();
	GMem.Init( 65536 );
	GSys = new USystem;
	GObj.AddToRoot( GSys );
	for( INT i=0; i<ARRAY_COUNT(GSys->Suppress); i++ )
		if( GSys->Suppress[i]!=NAME_None )
			GSys->Suppress[i].SetFlags( RF_Suppress );

	// Randomize.
	srand( (unsigned)time( NULL ) );

#if defined(PLATFORM_WIN32)
	// Get memory.
	MEMORYSTATUS M;
	GlobalMemoryStatus(&M);
	GPhysicalMemory=M.dwTotalPhys;
	debugf( NAME_Init, "Memory total: Phys=%iM Pagef=%iM Virt=%iM", (INT)(M.dwTotalPhys/1048576), (INT)(M.dwTotalPageFile/1048576), (INT)(M.dwTotalVirtual/1048576) );

	// Working set.
	SIZE_T WsMin=0, WsMax=0;
	GetProcessWorkingSetSize( GetCurrentProcess(), &WsMin, &WsMax );
	debugf( NAME_Init, "Working set: %X / %X", (DWORD)WsMin, (DWORD)WsMax );
	//SetProcessWorkingSetSize( GetCurrentProcess(), 32*1024*1024, 64*1024*1024 );
 
	// Check Windows version.
	OSVERSIONINFO Version; Version.dwOSVersionInfoSize = sizeof(OSVERSIONINFO);
	GetVersionEx(&Version);
	if( Version.dwPlatformId == VER_PLATFORM_WIN32_NT )
	{
		debugf( NAME_Init, "Detected: Microsoft Windows NT %u.%u (Build: %u)",
			Version.dwMajorVersion,Version.dwMinorVersion,Version.dwBuildNumber);
	}
	else if( Version.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS )
	{
		debugf( NAME_Init, "Detected: Microsoft Windows 95 %u.%u (Build: %u)",
			Version.dwMajorVersion,Version.dwMinorVersion,Version.dwBuildNumber);
	}
	else
	{
		debugf( NAME_Init, "Detected: Windows %u.%u (Build: %u)",
			Version.dwMajorVersion,Version.dwMinorVersion,Version.dwBuildNumber);
		appErrorf( "%s", "Unreal requires Windows 95 or Windows NT" );
	}

	// CPU speed.
	LARGE_INTEGER lFreq;
	QueryPerformanceFrequency(&lFreq);
	DOUBLE Frequency = (DOUBLE)(SQWORD)(((QWORD)lFreq.LowPart) + ((QWORD)lFreq.HighPart<<32));
	check(Frequency!=0);
	GSecondsPerCycle = 1.0 / Frequency;
	debugf( NAME_Init, "CPU Timer Freq=%f Hz", (FLOAT)Frequency );

	// Get CPU info.
	SYSTEM_INFO SI;
	GetSystemInfo(&SI);
	GPageSize=SI.dwPageSize;
	GProcessorCount=SI.dwNumberOfProcessors;
	debugf( NAME_Init, "CPU Page size=%i, Processors=%i", SI.dwPageSize, SI.dwNumberOfProcessors );
#elif defined(PLATFORM_SDL)
	debugf( NAME_Init, "Detected: %s", SDL_GetPlatform() );

	// CPU speed.
	DOUBLE Frequency = SDL_GetPerformanceFrequency();
	check(Frequency!=0.0);
	GSecondsPerCycle = 1.0 / Frequency;
	debugf( NAME_Init, "CPU Timer Freq=%f Hz", (FLOAT)Frequency );

	// Get CPU info.
	GPageSize = 4096; // TODO: sysconf?
	GProcessorCount = SDL_GetCPUCount();
#endif // PLATFORM_

#if __INTEL__
	// Check processor version with CPUID.
	DWORD A=0, B=0, C=0, D=0;
	FGlobalPlatform_CPUID(0,&A,&B,&C,&D);
	char Brand[13]="", *Model, FeatStr[256]="";
	Brand[ 0] = B;
	Brand[ 1] = B>>8;
	Brand[ 2] = B>>16;
	Brand[ 3] = B>>24;
	Brand[ 4] = D;
	Brand[ 5] = D>>8;
	Brand[ 6] = D>>16;
	Brand[ 7] = D>>24;
	Brand[ 8] = C;
	Brand[ 9] = C>>8;
	Brand[10] = C>>16;
	Brand[11] = C>>24;
	Brand[12] = 0;
	FGlobalPlatform_CPUID( 1, &A, &B, &C, &D );
	switch( (A>>8) & 0x000f )
	{
		case 4:  Model="486-class processor";        break;
		case 5:  Model="Pentium-class processor";    break;
		case 6:  Model="PentiumPro-class processor"; break;
		case 7:  Model="P7-class processor";         break;
		default: Model="Unknown processor";          break;
	}
	if( (D & 0x00800000) && !ParseParam(appCmdLine(),"NOMMX") )
	{
		strcat( FeatStr, "MMX " );
		GIsMMX=1;
	}
	if( D & 0x00008000 )
	{
		strcat( FeatStr, "CMov " );
		GIsPentiumPro=1;
	}
	if( D & 0x00000001 ) strcat( FeatStr, "FPU " );
	if( D & 0x00000010 ) strcat( FeatStr, "TimeStamp " );

	// Check for K6 3D instructions.
	if( !ParseParam(appCmdLine(),"NOK6") )
	{
		FGlobalPlatform_CPUID( 0x80000000, &A, &B, &C, &D );
		if( A >= 0x80000001 )
		{
			FGlobalPlatform_CPUID( 0x80000001, &A, &B, &C, &D );
			if( D & 0x80000000 )
			{
				strcat( FeatStr, "AMD-3D " );
				GIsK63D=1;
			}
		}
	}

	// Print feature.
	debugf( NAME_Init, "CPU Detected: %s (%s)", Model, Brand );
	debugf( NAME_Init, "CPU Features: %s", FeatStr );
#endif

	// FPU.
	appEnableFastMath( 0 );

	// Handle operator new allocation errors.
	std::set_new_handler( UnrealAllocationErrorHandler );

	// Remove stray Save.tmp if it's still present for some reason.
	snprintf( Temp, sizeof(Temp), "%s" PATH_SEPARATOR "Save.tmp", PATH(GSys->SavePath) );
	appUnlink( Temp );
}

//
// Set low precision mode.
//
void appEnableFastMath( UBOOL Enable )
{
#ifdef PLATFORM_WIN32
	guard(appEnableFastMath);
	_controlfp( Enable ? (_PC_24) : (_PC_64), _MCW_PC );
	unguard;
#endif
}

//
// Shut down the platform-specific subsystem.
// Not guarded.
//
void appExit()
{
#if !defined(__EMSCRIPTEN__) && !defined(PLATFORM_PSVITA)
	if( GExitSignalName )
		debugf( NAME_Exit, "Exit requested by %s", GExitSignalName );
#endif
	debugf( NAME_Exit, "appExit" );
	appDumpAllocs( GSystem );
#if UE_RELAUNCH_SPAWNS
	// A RELAUNCH starts the game again after a clean shutdown, never after a crash.
	if( GRelaunchPath[0] && !GIsCriticalError )
		RelaunchStart();
#endif
	appCloseLog();
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform misc.
-----------------------------------------------------------------------------*/

#ifdef UNREAL_STATIC

//
// Load a library.
//
CORE_API void* appGetDllHandle( const char* Filename )
{
	guard(appGetDllHandle);

	char Test[1024];
	const char* PackageName = Filename;
	char* Cur;

	check(Filename);

	// Get GLoadedPackage symbol name from full path.
	while( ( Cur = appStrchr( PackageName, '/' ) ) != NULL )
		PackageName = Cur + 1;
	while( ( Cur = appStrchr( PackageName, '\\' ) ) != NULL )
		PackageName = Cur + 1;
	appSprintf( Test, "GLoaded%s", PackageName );
	if( (Cur = appStrchr( Test, '.' )) != NULL )
		*Cur = '\0';

	return appGetStaticExport( Test );

	unguard;
}

#else

//
// Load a library.
//
CORE_API void* appGetDllHandle( const char* Filename )
{
	guard(appGetDllHandle);
	check(Filename);

#ifdef PLATFORM_WIN32
	void* Result = (void*)LoadLibrary( Filename );
	if( Result )
	{
		char Temp[256];
		strcpy( Temp, Filename );
		strcat( Temp, DLLEXT );
		Result = (void*)LoadLibrary( Filename );
	}
#else
	char Test[1024];
	const char* PackageName = Filename;
	char* Cur;
	char* Error;
	void* Result;

	// Get GLoadedPackage symbol name from full path.
	while( ( Cur = appStrchr( PackageName, '/' ) ) != NULL )
		PackageName = Cur + 1;
	while( ( Cur = appStrchr( PackageName, '\\' ) ) != NULL )
		PackageName = Cur + 1;
	appSprintf( Test, "GLoaded%s", PackageName );
	if( (Cur = appStrchr( Test, '.' )) != NULL )
		*Cur = '\0';

	// Check if the library was linked to the executable.
	Result = (void*)dlopen( NULL, RTLD_NOW );
	Error = dlerror();
	if( Error != NULL )
	{
		debugf( "dlerror(): %s", Error );
	}
	else
	{
		(void*)dlsym( Result, Test );
		Error = dlerror();
		if( Error == NULL )
			return Result;
	}

	// Load the new library.
	Result = (void*)dlopen( Filename, RTLD_NOW );
	if( Result == NULL )
	{
		char Temp[1024];
		snprintf( Temp, sizeof(Temp), "%s%s%s", appBaseDir(), Filename, DLLEXT );
		Result = (void*)dlopen( Temp, RTLD_NOW );
	}
#endif

	return Result;
	unguard;
}

#endif

//
// Free a library.
//
CORE_API void appFreeDllHandle( void* DllHandle )
{
	guard(appFreeDllHandle);
	check(DllHandle);

#if defined(UNREAL_STATIC)
	// nothing
#elif defined(PLATFORM_WIN32)
	FreeLibrary( (HMODULE)DllHandle );
#else
	dlclose( DllHandle );
#endif

	unguard;
}

//
// Lookup the address of a DLL function
//
CORE_API void* appGetDllExport( void* DllHandle, const char* ProcName )
{
	guard(appGetDllExport);
	check(DllHandle);
	check(ProcName);

#if defined(UNREAL_STATIC)
	return appGetStaticExport( ProcName );
#elif defined(PLATFORM_WIN32)
	return (void*)GetProcAddress( (HMODULE)DllHandle, ProcName );
#else
	return (void*)dlsym( DllHandle, ProcName );
#endif

	unguard;
}

//
// Break the debugger.
//
void appDebugBreak()
{
	guard(appDebugBreak);

#ifdef PLATFORM_WIN32
	::DebugBreak();
#else
	__builtin_trap();
#endif

	unguard;
}

/*-----------------------------------------------------------------------------
	Timing.
-----------------------------------------------------------------------------*/

//
// Get time in seconds.
//
CORE_API DOUBLE appSeconds()
{
#ifdef PLATFORM_MSVC
	static LARGE_INTEGER ret;
	QueryPerformanceCounter(&ret);
	return (DOUBLE)ret.QuadPart * GSecondsPerCycle;
#elif defined(PLATFORM_SDL)
	return (DOUBLE)SDL_GetPerformanceCounter() * GSecondsPerCycle;
#else
	return 0;
#endif
}

CORE_API DWORD appCycles()
{
#ifdef PLATFORM_MSVC
	static LARGE_INTEGER ret;
	QueryPerformanceCounter(&ret);
	return ret.LowPart;
#elif defined(PLATFORM_SDL)
	return SDL_GetPerformanceCounter();
#else
	return 0;
#endif
}

CORE_API void appSleep( FLOAT Sec )
{
#ifdef PLATFORM_MSVC
	Sleep( Sec * 1000.f );
#else
	usleep( Sec * 1000000.f );
#endif
}

//
// Return the system time.
//
CORE_API void appSystemTime( INT& Year, INT& Month, INT& DayOfWeek, INT& Day, INT& Hour, INT& Min, INT& Sec, INT& MSec )
{
	guard(appSystemTime);

#ifdef PLATFORM_WIN32
	SYSTEMTIME st;
	GetLocalTime (&st);
	Year		= st.wYear;
	Month		= st.wMonth;
	DayOfWeek	= st.wDayOfWeek;
	Day			= st.wDay;
	Hour		= st.wHour;
	Min			= st.wMinute;
	Sec			= st.wSecond;
	MSec		= st.wMilliseconds;
#else
	const time_t T = time( NULL );
	const struct tm *LT = localtime( &T );
	struct timeval TV; gettimeofday( &TV, NULL );
	Year = LT->tm_year + 1900;
	Month = LT->tm_mon + 1;
	DayOfWeek = LT->tm_wday;
	Day = LT->tm_mday;
	Hour = LT->tm_hour;
	Min = LT->tm_min;
	Sec = LT->tm_sec;
	MSec = (INT)( TV.tv_usec / 1000 );
#endif

	unguard;
}

/*-----------------------------------------------------------------------------
	Link functions.
-----------------------------------------------------------------------------*/

//
// Launch a uniform resource locator (i.e. http://www.epicgames.com/unreal).
// This is expected to return immediately as the URL is launched by another
// task.
//
void appLaunchURL( const char* URL, const char* Parms, char* Error256 )
{
	guard(appLaunchURL);
	Error256[0]=0;
	debugf( NAME_Log, "LaunchURL %s", URL );

	// A web address only: anything else names a program or a file.
	if( !appIsBrowserURL( URL ) )
	{
		appSprintf( Error256, LocalizeError("UrlFailed") );
		return;
	}
#ifdef PLATFORM_WIN32
	INT Code = (INT)(PTRINT)ShellExecute(NULL,"open",URL,Parms,"",SW_SHOWNORMAL);
	if( Code<=32 )
		appSprintf( Error256, LocalizeError("UrlFailed") );
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	Names from scripts and packages.
-----------------------------------------------------------------------------*/

//
// Whether a setting stays as it is now: the game's folders and what the player's own server starts with, while playing on
// a server (appServerCommand).
//
CORE_API UBOOL appIsLockedSetting( const char* Section, const char* Key )
{
	if( !appServerCommand() )
		return 0;
	static const char* Keys[] = { "AdminPassword", "ServerActors", "ServerPackages" };
	for( INT i=0; i<ARRAY_COUNT(Keys); i++ )
		if( appStrnicmp( Key, Keys[i], appStrlen(Keys[i]) )==0 )
			return 1;
	return appStricmp( Section, "Core.System" )==0;
}

//
// The last part of a path: the name of the file alone.
//
CORE_API const char* appFileNameOnly( const char* Path )
{
	for( const char* c=Path; *c; c++ )
		if( *c=='/' || *c=='\\' || *c==':' )
			Path = c+1;
	return Path;
}

//
// Whether a path stays in the folder of the game: it is relative to System and goes up only once, at its start.
//
CORE_API UBOOL appIsGamePath( const char* Path )
{
	guard(appIsGamePath);
	if( *Path=='/' || *Path=='\\' || appStrchr(Path,':') )
		return 0;
	for( INT Part=0; ; Part++ )
	{
		// Windows ignores spaces and dots at the end of a name.
		INT   Len=0, Dots=0;
		UBOOL Others=0;
		for( ; Path[Len] && Path[Len]!='/' && Path[Len]!='\\'; Len++ )
		{
			if( Path[Len]=='.' )
				Dots++;
			else if( Path[Len]!=' ' )
				Others = 1;
		}
		if( Dots>1 && !Others && (Part || Len!=2) )
			return 0;
		if( !Path[Len] )
			return 1;
		Path += Len+1;
	}
	unguard;
}

//
// The command line for a new start of the game. Of the options that name files, a log in the System folder and the ini of
// this run are kept. The options are looked for anywhere in a part, as Parse does.
//
CORE_API void appRelaunchParms( const char* Parms, char* Result, INT Size )
{
	guard(appRelaunchParms);
	char Ini[256];
	if( !Parse( appCmdLine(), "INI=", Ini, ARRAY_COUNT(Ini) ) )
		appSprintf( Ini, "%s.ini", appPackage() );
	INT Used = 0;
	*Result  = 0;
	while( *Parms )
	{
		// The next part. Quotes keep spaces together.
		char  Part[1024], Text[1024];
		INT   PartLen=0, TextLen=0;
		UBOOL Quoted=0, Allowed=1;
		while( *Parms==' ' )
			Parms++;
		for( ; *Parms && (Quoted || *Parms!=' '); Parms++ )
		{
			const char Char = (BYTE)*Parms<' ' ? ' ' : *Parms;
			if( PartLen>=(INT)ARRAY_COUNT(Part)-1 )
				Allowed = 0;
			else
				Part[PartLen++] = Char;
			if( *Parms=='"' )
				Quoted = !Quoted;
			else if( TextLen<(INT)ARRAY_COUNT(Text)-1 )
				Text[TextLen++] = Char;
		}
		Part[PartLen] = Text[TextLen] = 0;

		static const char* Options[] = { "LOG=", "INI=", "INI:", "EXEC=", "INPUTTEST=", "ALLADMIN", "ADMINPASSWORD=" };
		for( INT i=0; i<ARRAY_COUNT(Options) && Allowed; i++ )
		{
			for( const char* Found=appStrfind(Text,Options[i]); Found && Allowed; Found=appStrfind(Found+1,Options[i]) )
			{
				const char* Value = Found + appStrlen(Options[i]);
				const INT   Len   = appStrlen( Value );
				if( i==0 )
				{
					Allowed = Len>=4 && appStricmp( Value+Len-4, ".log" )==0;
					for( ; *Value && Allowed; Value++ )
						Allowed = appIsAlnum(*Value) || *Value=='_' || *Value=='-' || *Value=='.';
				}
				else Allowed = i==1 && appStricmp( Value, Ini )==0;
			}
		}
		if( !PartLen )
			continue;
		if( Allowed && Used+PartLen+2<=Size )
		{
			if( Used )
				Result[Used++] = ' ';
			appStrcpy( Result+Used, Part );
			Used += PartLen;
		}
		else
			debugf( NAME_Warning, "Relaunch: %s is not allowed", Part );
	}
	unguard;
}

//
// Whether an address is one for a program outside of the game: http, https, ftp or mailto.
//
CORE_API UBOOL appIsBrowserURL( const char* URL )
{
	guard(appIsBrowserURL);
	for( const char* c=URL; *c; c++ )
		if( (BYTE)*c<=' ' || *c=='"' || *c=='<' || *c=='>' || *c=='|' || *c=='`' )
			return 0;
	return
		appStrnicmp( URL, "http://",  7 )==0
	||	appStrnicmp( URL, "https://", 8 )==0
	||	appStrnicmp( URL, "ftp://", 6 )==0
	||	appStrnicmp( URL, "mailto:", 7 )==0;
	unguard;
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform file finding.
-----------------------------------------------------------------------------*/

//
// Find a file.
//
UBOOL appFindPackageFile( const char* In, const FGuid* Guid, char* Out )
{
	guard(appFindPackageFile);

	// Only from this computer while the game runs.
	if( GIsRunning && !GIsEditor && (In[0]=='/' || In[0]=='\\') && (In[1]=='/' || In[1]=='\\') )
		return 0;

	// Don't return it if it's a library.
	if( strlen(In)>4 && stricmp( In + strlen(In) - (sizeof(DLLEXT)-1), DLLEXT )==0 )
		return 0;

	// Out holds 256 characters: a longer path is cut, and names no file.
	// Try file as specified.
	appStrncpy( Out, In, 256 );
	if( appFSize( Out ) >= 0 )
		return 1;

	// Try all of the predefined paths.
	for( DWORD i=0; i<ARRAY_COUNT(GSys->Paths)+(Guid!=NULL); i++ )
	{
		// Get directory only.
		char Temp[256];
		char* Ext;
		if( i<ARRAY_COUNT(GSys->Paths) )
		{
			if( *GSys->Paths[i]==0 )
				continue;
			appStrncpy( Temp, PATH(GSys->Paths[i]), 256 );
			Ext = appStrstr(Temp,"*");
			if( Ext )
				*Ext++ = 0;
			appStrncpy( Out, Temp, 256 );
			appStrncat( Out, In, 256 );
		}
		else
		{
			appStrncpy( Temp, PATH(GSys->CachePath), 256 );
			appStrncat( Temp, PATH_SEPARATOR, 256 );
			Ext = GSys->CacheExt;
			appStrncpy( Out, Temp, 256 );
			appStrncat( Out, Guid->String(Temp), 256 );
		}

		// Check for file.
		UBOOL Found = 0;
		Found = (appFSize(Out)>=0);
		if( !Found && Ext )
		{
			appStrncat( Out, Ext, 256 );
			Found = (appFSize( Out )>=0);
		}
		if( Found )
		{
			if( i==ARRAY_COUNT(GSys->Paths) )
			{
				// Update cache access time.
				_utime( Out, NULL );
			}
			return 1;
		}
	}

	// Not found.
	return 0;
	unguard;
}

//
// Clean out the file cache.
//
CORE_API void appCleanFileCache()
{
	guard(appCleanFileCache);
	char Temp[256];

	// Delete all temporary files.
	appSprintf( Temp, "%s" PATH_SEPARATOR "*.tmp", PATH(GSys->CachePath) );
	TArray<FString> Found = appFindFiles( Temp );
	for( INT i=0; i<Found.Num(); i++ )
	{
		appSprintf( Temp, "%s" PATH_SEPARATOR "%s", PATH(GSys->CachePath), *Found(i) );
		debugf( "Deleting temporary file: %s", Temp );
		unlink( Temp );
	}

	// Delete cache files that are no longer wanted.
	appSprintf( Temp, "%s" PATH_SEPARATOR "*%s", PATH(GSys->CachePath), GSys->CacheExt );
	Found = appFindFiles( Temp );
	if( GSys->PurgeCacheDays )
	{
		for( INT i=0; i<Found.Num(); i++ )
		{
			struct _stat Buf;
			appSprintf( Temp, "%s" PATH_SEPARATOR "%s", PATH(GSys->CachePath), *Found(i) );
			if( _stat(Temp,&Buf)==0 )
			{
				time_t CurrentTime, FileTime;
				FileTime = Buf.st_mtime;
				time( &CurrentTime );
				DOUBLE DiffSeconds = difftime( CurrentTime, FileTime );
				INT    DiffDays    = DiffSeconds / 60.0 / 60.0 / 24.0;
				if( DiffDays > GSys->PurgeCacheDays )
				{
					debugf( "Purging outdated file from cache: %s (%i days old)", Temp, DiffDays );
					unlink( Temp );
				}
			}
		}
	}
	unguard;
}

//
// Create a temporary file.
//
CORE_API void appCreateTempFilename( const char* Path, char* Result256 )
{
	guard(appCreateTempFilename);
	int i=rand();
	do
		appSprintf( Result256, "%s%04X.tmp", Path, i++ );
	while( appFSize(Result256)>0 );
	unguard;
}

//
// Move a file and overwrite the destination.
//
CORE_API UBOOL appMoveFile( const char* Src, const char* Dest )
{
	guard(appMoveFile);

	unlink( Dest );

#ifdef PLATFORM_WIN32
	//warning: MoveFileEx is broken on Windows 95 (Microsoft bug).
	UBOOL Success = MoveFile( Src, Dest )!=0;
#else
	UBOOL Success = rename( Src, Dest )==0;
#endif

	if( !Success )
		debugf( NAME_Warning, "Error moving file '%s' to '%s'", Src, Dest );

	return Success;
	unguard;
}

//
// Copy a file and overwrite the destination.
//
CORE_API UBOOL appCopyFile( const char* Src, const char* Dest )
{
	guard(appCopyFile);

	UBOOL Success = false;

#ifdef PLATFORM_WIN32
	//warning: MoveFileEx is broken on Windows 95 (Microsoft bug).
	Success = CopyFile( Src, Dest, 0 )!=0;
#else
	FILE* FSrc = appFopen( Src, "rb" );
	FILE* FDest = appFopen( Dest, "wb" );
	if( FSrc && FDest )
	{
		BYTE Buf[8192];
		INT N;
		Success = true;
		while( ( N = appFread( (void*)Buf, 1, sizeof(Buf), FSrc ) ) > 0 )
		{
			if( appFwrite( Buf, 1, N, FDest ) <= 0 )
			{
				Success = false;
				break;
			}
		}
	}
	if( FSrc ) appFclose( FSrc );
	if( FDest ) appFclose( FDest );
#endif

	if( !Success )
		debugf( NAME_Warning, "Error copying file '%s' to '%s'", Src, Dest );

	return Success;
	unguard;
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform Log routines.
-----------------------------------------------------------------------------*/

//
// Print a message on the debugging log.
//
// This code is unguarded because trapped errors will just try
// to log more errors, resulting in a recursive mess.
//
void FGlobalPlatform::WriteBinary( const void* Data, INT Length, EName Event )
{
	try
	{
		FName EventName = FName(Event);
		if( !(EventName.GetFlags() & RF_Suppress) )
		{
			INT FoundIndex=0;
#if defined(_DEBUG) && defined(PLATFORM_WIN32)
			OutputDebugString( *EventName );
			OutputDebugString( ": " );
			OutputDebugString( (char*)Data );
			OutputDebugString( "\n" );
#endif
			if( GLogFile )
			{
				fwrite( *EventName, strlen(*EventName), 1, GLogFile );
				fwrite( ": ", 2, 1, GLogFile );
				fwrite( Data, strlen((char*)Data), 1, GLogFile );
				fwrite( "\n", 1, 1, GLogFile );
			}
			// Mirror each log line (what Unreal.log gets) to stdout, for a terminal, a test harness or the host page.
			// The trailing '\n' flushes a line-buffered stdout.
			fputs( *EventName, stdout );
			fputs( ": ", stdout );
			fputs( (const char*)Data, stdout );
			fputc( '\n', stdout );
			if( GLogHook )
			{
				GLogHook->WriteBinary( Data, Length, Event );
			}
		}
	}
	catch( ... )
	{
		// Ignore errors here to avoid infinite recursive error reporting.
	}
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform windows specific routines.
-----------------------------------------------------------------------------*/

//
// Display a warning.
//
void VARARGS FGlobalPlatform::Warnf( const char* Fmt, ... )
{
	char TempStr[4096];
	GET_VARARGS(TempStr,Fmt);

	guard(Warnf);
	debugf( NAME_Warning, "%s", TempStr );
#if defined(PLATFORM_SDL)
	SDL_ShowSimpleMessageBox( SDL_MESSAGEBOX_WARNING, LocalizeError("Warning"), TempStr, SDL_GetKeyboardFocus() );
#elif defined(PLATFORM_WIN32)
	::MessageBox( NULL, TempStr, LocalizeError("Warning"), MB_OK|MB_TASKMODAL );
#endif
	unguard;
}

//
// Display a yes-no question.
//
UBOOL VARARGS FGlobalPlatform::YesNof( const char* Fmt, ... )
{
	char TempStr[4096];
	GET_VARARGS(TempStr,Fmt);

	guard(YesNof);
#if defined(PLATFORM_SDL)
	SDL_MessageBoxButtonData MsgBoxBtns[] =
	{
		{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes" },
		{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"  },
	};
	SDL_MessageBoxData MsgBox;
	MsgBox.window = SDL_GetKeyboardFocus();
	MsgBox.flags = SDL_MESSAGEBOX_INFORMATION | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
	MsgBox.title = LocalizeError("Question");
	MsgBox.message = TempStr;
	MsgBox.buttons = MsgBoxBtns;
	MsgBox.numbuttons = 2;
	MsgBox.colorScheme = NULL;
	INT Result = 0;
	SDL_ShowMessageBox( &MsgBox, &Result );
	return Result;
#elif defined(PLATFORM_WIN32)
	return( ::MessageBox( NULL, TempStr, LocalizeError("Question"), MB_YESNO|MB_TASKMODAL ) == IDYES);
#endif
	unguard;
}

/*-----------------------------------------------------------------------------
	FGlobalPlatform error handling.
-----------------------------------------------------------------------------*/

//
// Allocation error handler.
//
static void UnrealAllocationErrorHandler( )
{
	appErrorf( LocalizeError("OutOfMemory") );
}

//
// Immediate exit.
//
CORE_API void appForceExit()
{
	exit( 1 );
}

//
// Handle a critical error.
//warning: May be called at library startup time.
//
void appError( const char* Msg )
{
#ifdef _DEBUG
	if( GIsStarted )
	{
		debugf( NAME_Critical, "appError called while debugging:" );
		debugf( NAME_Critical, "%s", Msg );
		GObj.ShutdownAfterError();
		debugf( NAME_Critical, "Breaking debugger" );
	}
#ifdef PLATFORM_WIN32
	DebugBreak(); 
#else
	__builtin_trap();
#endif
#else
	if( GIsCriticalError )
	{
		debugf( NAME_Critical, "Error reentered: %s", Msg );
	}
	else
	{
		GIsCriticalError = 1;
		debugf( NAME_Critical, "appError called:" );
		debugf( NAME_Critical, "%s", Msg );
		GObj.ShutdownAfterError();
		appStrncpy( GErrorHist, Msg, ARRAY_COUNT(GErrorHist) );
		appStrncat( GErrorHist, "\r\n\r\n", ARRAY_COUNT(GErrorHist) );
		appStrncat( GErrorHist, LocalizeError("History"), ARRAY_COUNT(GErrorHist) );
		appStrncat( GErrorHist, ": ", ARRAY_COUNT(GErrorHist) );
	}
	throw( 1 );
#endif
}

//
// Global error handler with a formatted message.
//warning: May be called at library startup time.
//
void VARARGS appErrorf( const char* Fmt, ... )
{
	char TempStr[4096];
	GET_VARARGS(TempStr,Fmt);
	appError( TempStr );
}

CORE_API void VARARGS appUnwindf( const char* Fmt, ... )
{
	// Does not set GIsCriticalError: unguard calls this for every exception through a guarded scope, and most
	// are recoverable (a failed load unwinds with appThrowf and the loaders catch it). With the flag set,
	// UObject::~UObject skips its cleanup and leaves a dangling pointer in the object table. A fatal error
	// goes through appError(), which sets the flag itself.

	char TempStr[4096];
	GET_VARARGS( TempStr, Fmt );

	// History chain only for a critical error, so recovered load failures do not fill GErrorHist.
	if( GIsCriticalError )
	{
		static INT Count=0;
		if( Count++ )
			appStrncat( GErrorHist, " <- ", ARRAY_COUNT(GErrorHist) );
		appStrncat( GErrorHist, TempStr, ARRAY_COUNT(GErrorHist) );
	}

	debugf( NAME_Critical, "%s", TempStr );
}

/*-----------------------------------------------------------------------------
	Slow task and progress bar functions.
-----------------------------------------------------------------------------*/

//
// Begin a slow task, optionally bringing up a progress bar.  Nested calls may be made
// to this function, and the dialog will only go away after the last slow task ends.
//
void FGlobalPlatform::BeginSlowTask( const char* Task, UBOOL StatusWindow, UBOOL Cancelable )
{
	guard(FGlobalPlatform::BeginSlowTask);
#ifdef PLATFORM_WIN32
	if( hWndProgressBar && hWndProgressText )
	{
		SendMessage( (HWND)hWndProgressBar, PBM_SETRANGE, (WPARAM)0, MAKELPARAM(0, 100) );
		SendMessage( (HWND)hWndProgressText, WM_SETTEXT, (WPARAM)0, (LPARAM)Task );
		UpdateWindow( (HWND)hWndProgressText );
	}
#endif
	GIsSlowTask = ++GSlowTaskCount>0;
	unguard;
}

//
// End the slow task.
//
void FGlobalPlatform::EndSlowTask()
{
	guard(FGlobalPlatform::EndSlowTask);
	check(GSlowTaskCount>0);
	GIsSlowTask = --GSlowTaskCount>0;
	unguard;
}

//
// Update the progress bar.
//
UBOOL VARARGS FGlobalPlatform::StatusUpdatef( INT Numerator, INT Denominator, const char* Fmt, ... )
{
	guard(FGlobalPlatform::StatusUpdatef);

	char TempStr[4096];
	GET_VARARGS(TempStr,Fmt);

#ifdef PLATFORM_WIN32
	if( GIsSlowTask && hWndProgressBar && hWndProgressText )
	{
		SendMessage( (HWND)hWndProgressText, WM_SETTEXT, (WPARAM)0, (LPARAM)TempStr );
		SendMessage( (HWND)hWndProgressBar, PBM_SETPOS, (WPARAM)(Denominator ? 100*Numerator/Denominator : 0), (LPARAM)0 );
	}
#endif

	return 1;
	unguard;
}

/*-----------------------------------------------------------------------------
	Profile functions.
-----------------------------------------------------------------------------*/

//
// Read a string from the profile.
//
UBOOL GetConfigString
(
	const char*	Section,
	const char*	Key,
    char*		Value,
	INT			Size,
	const char*	Filename
)
{
	guard(GetConfigString);
	return GConfigCache.GetString( Section, Key, Value, Size, Filename );
	unguard;
}

CORE_API const char* GetConfigStr( const char* Section, const char* Key, const char* Filename )
{
	guard(GetConfigStr);
	static char Result[256]="";
	GetConfigString( Section, Key, Result, ARRAY_COUNT(Result), Filename );
	return Result;
	unguard;
}

//
// Read an array of strings from the profile.
//
UBOOL GetConfigStringArray
(
	const char*			Section,
	const char*			Key,
    TArray<FString>&	Value,
	const char*			Filename
)
{
	guard(GetConfigStringArray);
	char NewKey[256], NewValue[256];
	Value.Empty();
	for( INT i=0; i<32; i++ )
	{
		appSprintf( NewKey, "%s%i", Key, i );
		if( GetConfigString( Section, NewKey, NewValue, ARRAY_COUNT(NewValue), Filename ) )
			new( Value )FString( NewValue );
		else
			break;
	}
	return Value.Num()>0;
	unguard;
}

//
// Get an integer from the profile.
//
UBOOL GetConfigInt
(
	const char*	Section,
	const char*	Key,
	INT&		Value,
	const char*	Filename
)
{
	guard(GetConfigInt);
    char Text[80]; 
    if( GetConfigString( Section, Key, Text, sizeof(Text), Filename ) )
    {
		Value = appAtoi(Text);
		return 1;
    }
    return 0;
	unguard;
}

//
// Get a floating point number from the profile.
//
UBOOL GetConfigFloat
(
	const char*	Section,
	const char* Key,
	FLOAT&		Value,
	const char* Filename
)
{
	guard(GetConfigFloat);
    char Text[80]; 
    if( GetConfigString( Section, Key, Text, sizeof(Text), Filename ) )
    {
		Value = appAtof(Text);
		return 1;
    }
    return 0;
	unguard;
}

//
// Get a boolean from the profile.
//
UBOOL GetConfigBool
(
    const char*	Section,
	const char*	Key,
	UBOOL&		Value,
	const char* Filename
)
{
	guard(GetConfigBool);
    char Text[80]; 
    if( GetConfigString( Section, Key, Text, sizeof(Text), Filename ) )
    {
        if( stricmp(Text,"true")==0 )
            Value = 1;
		else
			Value = appAtoi(Text)==1;
		return 1;
    }
    return 0;
	unguard;
}

//
// Get an entire section of key-value pairs.
// Places a list of contiguous, null-terminated strings in Result, followed by a second null character.
//
UBOOL GetConfigSection
(
	const char*		Section,
	char*			Result,
	INT				Size,
	const char*		Filename
)
{
	guard(GetConfigSection);
	return GConfigCache.GetSection( Section, Result, Size, Filename );
	unguard;
}

//
// Write a string to the profile.
//
void SetConfigString
(
    const char* Section,
    const char* Key,
    const char* Value,
    const char* Filename
)
{
	guard(SetConfigString);
	if( !appIsLockedSetting( Section, Key ) )
		GConfigCache.SetString( Section, Key, Value, Filename );
	unguard;
}	

//
// Write an integer to the profile.
//
void SetConfigInt
(
    const char* Section,
	const char* Key,
	INT			Value,
	const char* Filename
)
{
	guard(SetConfigInt);
    char Text[30];
    appSprintf( Text, "%i", Value );
    SetConfigString( Section, Key, Text, Filename );
	unguard;
}

//
// Write a float to the profile.
//
void SetConfigFloat
(
    const char*	Section,
	const char*	Key,
	FLOAT		Value,
	const char* Filename
)
{
	guard(SetConfigFloat);
    char Text[30];
    appSprintf( Text, "%f", Value );
    SetConfigString( Section, Key, Text, Filename );
	unguard;
}

//
// Write a boolean to the profile.
//
void SetConfigBool
(
	const char* Section,
	const char* Key,
	UBOOL		Value,
	const char* Filename
)
{
	guard(SetConfigBool);
    SetConfigString( Section, Key, Value ? "True" : "False", Filename );
	unguard;
}

//
// Write all currently registered configs.
//
UBOOL SaveAllConfigs()
{
	guard(SaveAllConfigs);
	return GConfigCache.SaveAllConfigs();
	unguard;
}

/*-----------------------------------------------------------------------------
	Guids.
-----------------------------------------------------------------------------*/

//
// Create a new globally unique identifier.
//
CORE_API FGuid appCreateGuid()
{
	guard(appCreateGuid);

	FGuid Result;
#ifdef PLATFORM_WIN32
	check( CoCreateGuid( (GUID*)&Result )==S_OK );
#else
	appGetGUID( (void*)&Result.A );
#endif
	return Result;

	unguard;
}

/*-----------------------------------------------------------------------------
	Command line.
-----------------------------------------------------------------------------*/

// (CmdLine, CmdLineBuf and GCmdLineCut are defined above appInit, which reports a cut line.)

// Set command line from argc/argv.
// A token that does not fit is dropped whole, with the rest of the line; appInit warns about it.
CORE_API void appSetCmdLine( INT Argc, const char** Argv )
{
	guard(appSetCmdLine);

	CmdLine = CmdLineBuf;
	for( INT i = 1; i < Argc; ++i )
	{
		if( appStrlen(CmdLineBuf) + appStrlen(Argv[i]) + 2 >= sizeof(CmdLineBuf) )
		{
			GCmdLineCut = 1;
			break;
		}
		if( i > 1 )
			appStrcat( CmdLineBuf, " " );
		appStrcat( CmdLineBuf, Argv[i] );
	}

	unguard;
}

// Get command line.
CORE_API const char* appCmdLine()
{
	guard(appCmdLine);
#ifdef PLATFORM_WIN32
	if( !CmdLine )
	{
		CmdLine = GetCommandLine();
		if( *CmdLine=='\"' )
		{
			do CmdLine++;
			while( *CmdLine && *CmdLine!='\"' );
			CmdLine++;
		}
		else
		{
			while( *CmdLine && *CmdLine!=' ' )
				CmdLine++;
		}
		while( *CmdLine==' ' )
			CmdLine++;
	}
#endif
	return CmdLine;
	unguard;
}

// Get startup directory.
CORE_API const char* appBaseDir()
{
	static char BaseDir[1024]="";

	if( !BaseDir[0] )
	{
		// Get directory this executable was launched from.
#if defined(PLATFORM_WIN32)
		GetModuleFileName( hInstance, BaseDir, ARRAY_COUNT(BaseDir) );
		INT i;
		for (i = strlen(BaseDir) - 1; i > 0; i--)
			if (BaseDir[i - 1] == '\\' || BaseDir[i - 1] == '/')
				break;
		BaseDir[i] = 0;
#elif defined(PLATFORM_PSVITA) || defined(__EMSCRIPTEN__) || defined(__ANDROID__)
		// main() has changed to the System directory (SDL_GetBasePath() answers "/" under Emscripten and nothing on
		// Android), so config and the package Paths (../System, ../Maps, ...) resolve from the working directory.
		if ( getcwd( BaseDir, sizeof(BaseDir) ) )
			appStrncat( BaseDir, "/", sizeof(BaseDir) - 1 );
#elif defined(PLATFORM_SDL)
		char* BasePath = SDL_GetBasePath();
		appStrncpy( BaseDir, BasePath, sizeof(BaseDir) );
		SDL_free( BasePath );
#endif
		// Fallback to CWD.
		if ( !BaseDir[0] )
			strcpy( BaseDir, "./" );
	}

	return BaseDir;
}

// Get launch package base name.
CORE_API const char* appPackage()
{
	static char AppPackage[256]="";
	if( !AppPackage[0] )
	{
		char Tmp[1024], *End=Tmp;
#ifdef PLATFORM_WIN32
		GetModuleFileName( NULL, Tmp, ARRAY_COUNT(Tmp) );
		while( appStrchr(End,'\\') )
			End = appStrchr(End,'\\')+1;
		while( appStrchr(End,'/') )
			End = appStrchr(End,'/')+1;
		if( appStrchr(End,'.') )
			*appStrchr(End,'.') = 0;
		if( appStricmp(End,"UnrealEd")==0 )
			End="Unreal";
		appStrcpy( AppPackage, End );
#else
		appStrcpy( AppPackage, "Unreal" );
#endif
	}
	return AppPackage;
}

/*-----------------------------------------------------------------------------
	Callback for some platforms to call when the process is being suspended or resumed.
-----------------------------------------------------------------------------*/

CORE_API void appHandleSuspendResume( UBOOL bIsSuspending )
{
	// When suspending, force-write all config changes.
	if( GIsStarted && GSys && bIsSuspending )
	{
		debugf( "App might be suspending, saving configs..." );
		SaveAllConfigs();
	}
}

/*-----------------------------------------------------------------------------
	Pathnames.
-----------------------------------------------------------------------------*/

// Convert pathname to Unix format.
char* appUnixPath( const char* Path )
{
	guard(appUnixPath);
	static char Results[16][1024];
	static INT Count=0;
	char* UnixPath = Results[Count++ & 15];
	char* Cur = UnixPath;
	appStrncpy( UnixPath, Path, 1024 );
	while( Cur = strchr( Cur, '\\' ) )
		*Cur = '/';
	return UnixPath;
	unguard;
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
