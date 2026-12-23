/*=============================================================================
	ATcpLink.h.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.
=============================================================================*/

	ATcpLink();
	void Destroy();
	UBOOL Tick( FLOAT DeltaTime, enum ELevelTick TickType );	

	void CheckConnectionAttempt();
	void CheckConnectionQueue();
	void PollConnections();

	// The socket that data goes over: the accepted client's when there is one.
	SOCKET GetDataSocket()
	{
		return RemoteSocket!=INVALID_SOCKET ? (SOCKET)RemoteSocket : GetSocket();
	}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
