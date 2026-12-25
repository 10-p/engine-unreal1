/*=============================================================================
	AStatLog.cpp: Stat logging and timedemo results.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Stat Log Implementation.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(ATimeDemo);

//
// Script of a remote server writes no files. Refusals are logged once.
//
static UBOOL RefusedOnClient()
{
	static UBOOL Logged=0;
	if( appServerScript() && !Logged )
	{
		debugf( TEXT("Log files of scripts are not available while playing on a server, or after one has sent a package") );
		Logged = 1;
	}
	return appServerScript();
}

// The open files and checksums. LogAr, Context and FileAr are variables of the script as well: a value that is not in
// these lists is no pointer.
static TArray<FArchive*>    GLogFiles;
static TArray<FMD5Context*> GLogSums;

template<class T> static T* OpenItem( const TArray<T*>& List, void* Var )
{
	return List.FindItemIndex( (T*)Var )!=INDEX_NONE ? (T*)Var : NULL;
}
template<class T> static void CloseItem( TArray<T*>& List, void* Var )
{
	if( List.RemoveItem( (T*)Var ) )
		delete (T*)Var;
}
static FArchive* CreateLogFile( const TCHAR* Filename )
{
	FArchive* File = GFileManager->CreateFileWriter( Filename, FILEWRITE_EvenIfReadOnly );
	if( File )
		GLogFiles.AddItem( File );
	return File;
}

void AStatLog::execGetGMTRef( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execGetGMTRef);
	P_FINISH;

	*(FString*)Result = appGetGMTRef();

	unguardexec;
}

void AStatLog::execGetMapFileName( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLog::execGetMapFileName);
	P_FINISH;

	*(FString*)Result = XLevel->URL.Map;

	unguardexec;
}

// The text as retail hashes and writes it: 16-bit characters.
static void MD5UpdateUnicode( FMD5Context* Context, const FString& Text )
{
	for( INT i=0; i<Text.Len(); i++ )
	{
		BYTE Char[2] = { (BYTE)(*Text)[i], 0 };
		appMD5Update( Context, Char, 2 );
	}
}

// Closes the digest with the shared key; returns it as 32 hex digits.
static FString FinishChecksum( FMD5Context* Context )
{
	BYTE Secret[17] = "M4yfGp69keJdDV1q";
	appMD5Update( Context, Secret, 16 );
	BYTE Digest[16];
	appMD5Final( Digest, Context );
	FString Checksum;
	for( INT i=0; i<16; i++ )
		Checksum += FString::Printf( TEXT("%02x"), Digest[i] );
	return Checksum;
}

//
// The path of a log, with this platform's separators.
//
static FString GetLogPath( const FString& Name )
{
	guard(GetLogPath);
	FString Path = Name;
	for( TCHAR* c=const_cast<TCHAR*>(*Path); *c; c++ )
		if( *c=='\\' )
			*c = PATH_SEPARATOR[0];
	return Path;
	unguard;
}

void AStatLogFile::execOpenLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execOpenLog);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	GFileManager->MakeDirectory( TEXT("..") PATH_SEPARATOR TEXT("Logs") );
	StatLogFile = GetLogPath( StatLogFile );
	LogAr = (PTRINT) CreateLogFile( *StatLogFile );
	if( bWorld )
	{
		FMD5Context* Sum = new FMD5Context;
		appMD5Init( Sum );
		GLogSums.AddItem( Sum );
		Context = (PTRINT) Sum;
	}
	unguardexec;
}

void AStatLogFile::execCloseLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execCloseLog);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	CloseItem( GLogSums, (void*)Context );
	Context = 0;

	CloseItem( GLogFiles, (void*)LogAr );
	LogAr = 0;

	StatLogFile  = GetLogPath( StatLogFile );
	StatLogFinal = GetLogPath( StatLogFinal );
	GFileManager->Move( *StatLogFinal, *StatLogFile, 1, 0, 0 );

	unguardexec;
}

void AStatLogFile::execWatermark( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execWatermark);
	P_GET_STR(EventString);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	// Update the context...
	EventString += TEXT("\r\n");
	if( FMD5Context* Sum = OpenItem( GLogSums, (void*)Context ) )
		MD5UpdateUnicode( Sum, EventString );

	unguardexec;
}

void AStatLogFile::execGetChecksum( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execGetChecksum);
	P_FINISH;

	FMD5Context* Sum = RefusedOnClient() ? NULL : OpenItem( GLogSums, (void*)Context );
	*(FString*)Result = Sum ? FinishChecksum( Sum ) : FString();

	unguardexec;
}

void AStatLogFile::execGetPlayerChecksum( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execGetPlayerChecksum);
	P_GET_STR(PlayerName);
	P_GET_STR(Secret);
	P_FINISH;

	FMD5Context PlayerContext;
	appMD5Init( &PlayerContext );
	MD5UpdateUnicode( &PlayerContext, PlayerName );
	MD5UpdateUnicode( &PlayerContext, Secret );
	*(FString*)Result = FinishChecksum( &PlayerContext );

	unguardexec;
}

void AStatLogFile::execFileFlush( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execFileFlush);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	if( FArchive* File = OpenItem( GLogFiles, (void*)LogAr ) )
		File->Flush();

	unguardexec;
}

void AStatLogFile::execFileLog( FFrame& Stack, RESULT_DECL )
{
	guard(AStatLogFile::execFileLog);
	P_GET_STR(EventString);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	FArchive* File = OpenItem( GLogFiles, (void*)LogAr );
	#if _MSC_VER
	FString LogString = EventString + TEXT("\r\n");
	if( bWorld )
	{
		FString EncodedString;
		for( INT i=0; i<LogString.Len(); i++ )
		{
			TCHAR c = 0;
			BYTE* a = (BYTE*) &(*LogString)[i];
			BYTE* b = (BYTE*) &c;
			for( INT j=0; j<sizeof(TCHAR); j++ )
				b[j] = a[j] ^ 0xa7;
			EncodedString += FString::Printf(TEXT("%c"), c);
		}
		if( File )
			File->Serialize( const_cast<TCHAR*>(*EncodedString), EncodedString.Len()*sizeof(TCHAR) );
	} else {
		if( File )
			File->Serialize( const_cast<TCHAR*>(*LogString), LogString.Len()*sizeof(TCHAR) );
	}
	#else
	// Emulate UNICODE for Linux.
	TCHAR* LogString = (TCHAR*) appMalloc( EventString.Len() * 2 + 4, TEXT("Temporary String Memory") );
	for( INT i=0; i<EventString.Len(); i++ )
	{
		LogString[i*2] = (*EventString)[i];
		LogString[i*2 + 1] = 0;
	}
	LogString[ EventString.Len()*2 ] = '\r';
	LogString[ EventString.Len()*2 + 1 ] = 0;
	LogString[ EventString.Len()*2 + 2 ] = '\n';
	LogString[ EventString.Len()*2 + 3 ] = 0;
	if( bWorld )
	{
		TCHAR* EncodedString = (TCHAR*) appMalloc( EventString.Len() * 2 + 4, TEXT("Temporary String Memory") );
		for( INT i=0; i<EventString.Len()*2 + 4; i++ )
		{
			TCHAR c = 0;
			BYTE* a = (BYTE*) &(LogString[i]);
			BYTE* b = (BYTE*) &c;
			for( INT j=0; j<sizeof(TCHAR); j++ )
				b[j] = a[j] ^ 0xa7;
			EncodedString[i] = c;
		}
		if( File )
			File->Serialize( const_cast<TCHAR*>(EncodedString), EventString.Len() * 2 + 4 );
		appFree( EncodedString );
	} else {
		if( File )
			File->Serialize( const_cast<TCHAR*>(LogString), EventString.Len() * 2 + 4 );
	}
	appFree( LogString );
	#endif

	unguardexec;
}

/*-----------------------------------------------------------------------------
	Timedemo results file.
-----------------------------------------------------------------------------*/

void ATimeDemo::execOpenFile( FFrame& Stack, RESULT_DECL )
{
	guard(ATimeDemo::execOpenFile);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	FileAr = (PTRINT)CreateLogFile( TEXT("fps.txt") );

	unguardexec;
}

void ATimeDemo::execWriteToFile( FFrame& Stack, RESULT_DECL )
{
	guard(ATimeDemo::execWriteToFile);
	P_GET_STR(Text);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	if( FArchive* File = OpenItem( GLogFiles, (void*)FileAr ) )
	{
		File->Serialize( const_cast<ANSICHAR*>(appToAnsi(*Text)), Text.Len() );
		File->Serialize( const_cast<char*>("\r\n"), 2 );
	}

	unguardexec;
}

void ATimeDemo::execCloseFile( FFrame& Stack, RESULT_DECL )
{
	guard(ATimeDemo::execCloseFile);
	P_FINISH;
	if( RefusedOnClient() )
		return;

	CloseItem( GLogFiles, (void*)FileAr );
	FileAr = 0;

	unguardexec;
}

/*-----------------------------------------------------------------------------
	The end.
-----------------------------------------------------------------------------*/
