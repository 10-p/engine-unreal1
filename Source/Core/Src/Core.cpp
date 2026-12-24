/*=============================================================================
	Core.cpp: Unreal core.
	Copyright 1997 Epic MegaGames, Inc. This software is a trade secret.
=============================================================================*/

#include "CorePrivate.h"

/*-----------------------------------------------------------------------------
	Global variables.
-----------------------------------------------------------------------------*/

// Global subsystems in the core.
CORE_API FObjectManager GObj;
CORE_API FMemCache GCache;
CORE_API FMemStack GMem;

// Global subsystems outside the core.
CORE_API USystem* GSys=NULL;
CORE_API FGlobalPlatform* GSystem=NULL;
CORE_API FTransactionTracker* GUndo=NULL;
CORE_API FOutputDevice* GLogHook=NULL;
CORE_API FExec* GExecHook=NULL;
CORE_API UProperty* GProperty;
CORE_API DWORD* GBoolAddr;
CORE_API DOUBLE GSecondsPerCycle=1.0;
CORE_API SQWORD GTicks=1;
CORE_API char GErrorHist[4096]="";
CORE_API char GComputerName[32]="";
CORE_API INT GScriptCycles;
CORE_API DWORD GPageSize=4096;
CORE_API DWORD GProcessorCount=1;
CORE_API DWORD GPhysicalMemory=16384*1024;
CORE_API UBOOL GIsEditor=0;
CORE_API UBOOL GIsClient=0;
CORE_API UBOOL GIsRemoteClient=0;	// Whether the level played is a remote server's: see appServerScript.
CORE_API INT GInputCommands=0;		// Above 0 while the commands of a key or an alias run.
CORE_API UBOOL GIsServer=0;
CORE_API UBOOL GIsCriticalError=0;
CORE_API UBOOL GIsStarted=0;
CORE_API UBOOL GIsRunning=0;
CORE_API UBOOL GIsSlowTask=0;
CORE_API UBOOL GIsGuarded=0;
CORE_API UBOOL GIsRequestingExit=0;
CORE_API UBOOL GIsStrict=0;
CORE_API UBOOL GUfrontLog=0;
CORE_API UBOOL GScriptEntryTag=0;
CORE_API UBOOL GNoAutoReplace=0;

// System identification.
#if __INTEL__
CORE_API UBOOL GIsMMX=0;
CORE_API UBOOL GIsPentiumPro=0;
CORE_API UBOOL GIsKatmai=0;
CORE_API UBOOL GIsK6=0;
CORE_API UBOOL GIsK63D=0;
#endif

/*-----------------------------------------------------------------------------
	Script of a remote server.
-----------------------------------------------------------------------------*/

// Whether this run has opened a package a server sent. Stays on until the program exits: an object of the package may
// outlive the visit.
static UBOOL GServerPackageOpened=0;

//
// Whether script of a remote server may be running on this client. Such script starts no program,
// changes no setting that names folders to write and clean, and saves no level of the server.
//
CORE_API UBOOL appServerScript()
{
	return GIsRemoteClient || (GServerPackageOpened && GIsClient);
}

//
// Whether script of a remote server may be behind the command that runs now: beside the above, a key's or an alias's
// command, which such script may have saved on an earlier visit. A server, a local game and what the player installed
// name files and folders as they like.
//
CORE_API UBOOL appServerCommand()
{
	return appServerScript() || GInputCommands>0;
}

//
// Whether a package file about to be opened came from a server. A download keeps one of these two file types, by
// whatever path or setting it is reached.
//
CORE_API UBOOL appServerPackage( const char* Filename )
{
	for( ; *Filename; Filename++ )
		if( !appStrnicmp(Filename,".uxx",4) || !appStrnicmp(Filename,".tmp",4) )
			return GServerPackageOpened = 1;
	return 0;
}

/*-----------------------------------------------------------------------------
	Explicit instantiation.
-----------------------------------------------------------------------------*/



/*-----------------------------------------------------------------------------
	Package implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_PACKAGE(Core);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
