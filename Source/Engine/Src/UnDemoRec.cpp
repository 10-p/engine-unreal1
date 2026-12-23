/*=============================================================================
	DemoRecDrv.cpp: Unreal demo recording network driver.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

Revision history:
	* Created by Jack Porter.
=============================================================================*/

#include "EnginePrivate.h"
#include "UnNet.h"

#define PACKETSIZE 512

/*-----------------------------------------------------------------------------
	UDemoRecConnection.
-----------------------------------------------------------------------------*/

void UDemoRecConnection::StaticConstructor()
{
	guard(UDemoRecConnection::StaticConstructor);
	unguard;
}
UDemoRecConnection::UDemoRecConnection( UNetDriver* InDriver, const FURL& InURL )
: UNetConnection( InDriver, InURL )
{
	guard(UDemoRecConnection::UDemoRecConnection);
	MaxPacket   = PACKETSIZE;
	InternalAck = 1;
	unguard;
}
UDemoRecDriver* UDemoRecConnection::GetDriver()
{
	return (UDemoRecDriver *)Driver;
}
FString UDemoRecConnection::LowLevelGetRemoteAddress()
{
	guard(UDemoRecConnection::LowLevelGetRemoteAddress);
	return TEXT("");
	unguard;
}
void UDemoRecConnection::LowLevelSend( void* Data, INT Count )
{
	guard(UDemoRecConnection::LowLevelSend);
	if( !GetDriver()->ServerConnection )
	{
		*GetDriver()->FileAr << Driver->Time << Count;
		GetDriver()->FileAr->Serialize( Data, Count );
		//!!if GetDriver()->GetFileAr()->IsError(), print error, cancel demo recording
	}
	unguard;
}
FString UDemoRecConnection::LowLevelDescribe()
{
	guard(UDemoRecConnection::Describe);
	return TEXT("Demo recording driver connection");
	unguard;
}
INT UDemoRecConnection::IsNetReady()
{
	return 1;
}
void UDemoRecConnection::FlushNet()
{
	// in playback, there is no data to send except
	// channel closing if an error occurs.
	if( !GetDriver()->ServerConnection )
		Super::FlushNet();
}
IMPLEMENT_CLASS(UDemoRecConnection);

/*-----------------------------------------------------------------------------
	UDemoRecDriver.
-----------------------------------------------------------------------------*/

UDemoRecDriver::UDemoRecDriver()
{}
UBOOL UDemoRecDriver::InitBase( UBOOL Connect, FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error )
{
	guard(UDemoRecDriver::Init);

	DemoFilename   = ConnectURL.Map;
	Time           = 0;

	return 1;
	unguard;
}
UBOOL UDemoRecDriver::InitConnect( FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error )
{
	guard(UDemoRecDriver::InitConnect);
	if( !Super::InitConnect( InNotify, ConnectURL, Error ) )
		return 0;
	if( !InitBase( 1, InNotify, ConnectURL, Error ) )
		return 0;

	// Playback, local machine is a client, and the demo stream acts "as if" it's the server.
	ServerConnection = new UDemoRecConnection( this, ConnectURL );
	ServerConnection->CurrentNetSpeed = 1000000;
	ServerConnection->State        = USOCK_Pending;
	NextPacketPlaybackTime         = -1.0;
	FileAr                         = GFileManager->CreateFileReader( *DemoFilename );
	if( !FileAr )
	{
		Error = FString::Printf( TEXT("Couldn't open demo file %s for reading"), *DemoFilename );//!!localize!!
		return 0;
	}
	return 1;
	unguard;
}
UBOOL UDemoRecDriver::InitListen( FNetworkNotify* InNotify, FURL& ConnectURL, FString& Error )
{
	guard(UDemoRecDriver::InitListen);
	if( !Super::InitListen( InNotify, ConnectURL, Error ) )
		return 0;
	if( !InitBase( 0, InNotify, ConnectURL, Error ) )
		return 0;

	// Recording, local machine is server, demo stream acts "as if" it's a client.
	UDemoRecConnection* Connection = new UDemoRecConnection( this, ConnectURL );
	Connection->CurrentNetSpeed   = 1000000;
	Connection->State             = USOCK_Open;
	Connection->InitOut();

	FileAr = GFileManager->CreateFileWriter( *DemoFilename );
	ClientConnections.AddItem( Connection );
	if( !FileAr )
	{
		Error = FString::Printf( TEXT("Couldn't open demo file %s for writing"), *DemoFilename );//localize!!
		return 0;
	}

	// Build package map.
	UGameEngine* GameEngine = CastChecked<UGameEngine>( GetLevel()->Engine );
	GameEngine->BuildServerMasterMap( this, GetLevel() );

	// Create the control channel.
	Connection->CreateChannel( CHTYPE_Control, 1, 0 );

	// Welcome the player to the level.
	GetLevel()->WelcomePlayer( Connection );

	return 1;
	unguard;
}
void UDemoRecDriver::StaticConstructor()
{
	guard(UDemoRecDriver::StaticConstructor);
	new(GetClass(),TEXT("DemoSpectatorClass"), RF_Public)UStrProperty(CPP_PROPERTY(DemoSpectatorClass), TEXT("Client"), CPF_Config);
	unguard;
}
void UDemoRecDriver::LowLevelDestroy()
{
	guard(UDemoRecDriver::LowLevelDestroy);

	debugf( TEXT("Closing down demo driver.") );

	// Shut down file.
	guard(CloseFile);
	if( FileAr )
	{	
		delete FileAr;
		FileAr = NULL;
	}
	unguard;

	unguard;
}
void UDemoRecDriver::TickDispatch( FLOAT DeltaTime )
{
	guard(UDemoRecDriver::TickDispatch);
	Super::TickDispatch( DeltaTime );

	if
	(	!ServerConnection
	||	(ServerConnection->State!=USOCK_Pending && ServerConnection->State!=USOCK_Open) )
		return;
	if( bJustConnected )
	{
		bJustConnected = 0;
		SpawnSpectator();
		ServerConnection->State = USOCK_Open;
	}

	// Play every packet that is due.
	BYTE Data[PACKETSIZE + 8];
	for( ; ; )
	{
		if( FileAr->AtEnd() || FileAr->IsError() )
		{
			ServerConnection->State = USOCK_Closed;
			break;
		}
		if( NextPacketPlaybackTime==-1.0 )
			*FileAr << NextPacketPlaybackTime;
		if( Time < NextPacketPlaybackTime )
			break;
		NextPacketPlaybackTime = -1.0;

		// Read data from file.
		INT PacketBytes=0;
		*FileAr << PacketBytes;
		if( PacketBytes<0 || PacketBytes>(INT)sizeof(Data) )
		{
			debugf( NAME_DevNet, TEXT("Demo file has a bad packet") );
			ServerConnection->State = USOCK_Closed;
			break;
		}
		FileAr->Serialize( Data, PacketBytes );
		if( FileAr->IsError() )
		{
			debugf( NAME_DevNet, TEXT("Failed to read demo file packet") );
			ServerConnection->State = USOCK_Closed;
			break;
		}

		// Process incoming packet.
		ServerConnection->ReceivedRawPacket( Data, PacketBytes );
	}
	unguard;
}
FString UDemoRecDriver::LowLevelGetNetworkNumber()
{
	guard(UDemoRecDriver::LowLevelGetNetworkNumber);
	return TEXT("");
	unguard;
}
INT UDemoRecDriver::Exec( const TCHAR* Cmd, FOutputDevice& Ar )
{
	guard(UDemoRecDriver::Exec);
	if( ParseCommand(&Cmd,TEXT("DEMOREC")) || ParseCommand(&Cmd,TEXT("DEMOPLAY")) )
	{
		if( ServerConnection )
			Ar.Logf( TEXT("Demo playback currently active: %s"), *DemoFilename );//!!localize!!
		else
			Ar.Logf( TEXT("Demo recording currently active: %s"), *DemoFilename );//!!localize!!
		return 1;
	}
	else if( ParseCommand(&Cmd,TEXT("STOPDEMO")) )
	{
		Ar.Logf( TEXT("Demo %s stopped"), *DemoFilename );//!!localize!!
		if( !ServerConnection )
		{
			GetLevel()->DemoRecDriver=NULL;
			delete this;
		}
		else
			ServerConnection->State = USOCK_Closed;
		return 1;
	}
	else return 0;
	unguard;
}
ULevel* UDemoRecDriver::GetLevel()
{
	guard(UDemoRecDriver::GetLevel);
	check(Notify->NotifyGetLevel());
	return Notify->NotifyGetLevel();
	unguard;

}
//
// Give the local player a pawn of the spectator class to watch the demo with.
//
void UDemoRecDriver::SpawnSpectator()
{
	guard(UDemoRecDriver::SpawnSpectator);
	if( DemoSpectatorClass==TEXT("") )
		DemoSpectatorClass = TEXT("Engine.Spectator");
	UClass* SpectatorClass = StaticLoadClass( APlayerPawn::StaticClass(), NULL, *DemoSpectatorClass, NULL, LOAD_NoFail, NULL );
	check(SpectatorClass);

	// Start at the first player start.
	FVector Location(0,0,0);
	FRotator Rotation(0,0,0);
	for( INT i=0; i<GetLevel()->Actors.Num(); i++ )
	{
		AActor* Start = GetLevel()->Actors(i);
		if( Start && Start->IsA(APlayerStart::StaticClass()) )
		{
			Location = Start->Location;
			Rotation = Start->Rotation;
			break;
		}
	}
	APlayerPawn* Spectator = CastChecked<APlayerPawn>(GetLevel()->SpawnActor( SpectatorClass, NAME_None, NULL, NULL, Location, Rotation, NULL, 1, 0 ));
	check(Spectator);

	// Hand it to the viewport.
	check(GetLevel()->Engine->Client);
	check(GetLevel()->Engine->Client->Viewports.Num());
	UViewport* Viewport = GetLevel()->Engine->Client->Viewports(0);
	Viewport->Actor->Player = NULL;
	Spectator->SetPlayer( Viewport );
	Spectator->Role      = ROLE_Authority;
	Spectator->ShowFlags = SHOW_Backdrop | SHOW_Actors | SHOW_PlayerCtrl | SHOW_RealTime;
	Spectator->RendMap   = REN_DynLight;
	Spectator->bAdmin    = 1;
	Spectator->bNetOwner = 1;
	Spectator->Physics   = PHYS_Flying;
	Viewport->Input->ResetInput();
	unguard;
}
IMPLEMENT_CLASS(UDemoRecDriver);

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
