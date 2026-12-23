/*=============================================================================
	APawnPathNodeIterator.cpp: a route that one pawn can travel.
=============================================================================*/

#include "UPakPrivate.h"

IMPLEMENT_CLASS(APawnPathNodeIterator);

void APawnPathNodeIterator::SetPawn( APawn* NewPawn )
{
	Pawn = NewPawn;
}

//
// Try the walk from Start to Goal with the pawn itself, not blocking anything, and put it back.
//
UBOOL APawnPathNodeIterator::CanReachFrom( FVector Start, AActor* Goal )
{
	guard(APawnPathNodeIterator::CanReachFrom);
	UBOOL OldCollideActors = Pawn->bCollideActors;
	UBOOL OldBlockActors   = Pawn->bBlockActors;
	UBOOL OldBlockPlayers  = Pawn->bBlockPlayers;
	Pawn->SetCollision( OldCollideActors, 0, 0 );

	FVector OldLocation = Pawn->Location;
	Pawn->XLevel->FarMoveActor( Pawn, Start );
	UBOOL Reachable = Pawn->actorReachable( Goal )!=0;
	Pawn->XLevel->FarMoveActor( Pawn, OldLocation );

	Pawn->SetCollision( OldCollideActors, OldBlockActors, OldBlockPlayers );
	return Reachable;
	unguard;
}

// A pawn never takes the straight line: its path always starts and ends at a node.
UBOOL APawnPathNodeIterator::IsPathValid( FVector Start, FVector End )
{
	return !Pawn && APathNodeIterator::IsPathValid( Start, End );
}

UBOOL APawnPathNodeIterator::IsPathValid( ANavigationPoint* Start, FVector End )
{
	if( !Pawn )
		return APathNodeIterator::IsPathValid( Start, End );

	// This actor stands in for the end of the path.
	Location = End;
	return CanReachFrom( Start->Location, this );
}

UBOOL APawnPathNodeIterator::IsPathValid( FVector Start, ANavigationPoint* End )
{
	if( !Pawn )
		return APathNodeIterator::IsPathValid( Start, End );
	return CanReachFrom( Start, End );
}

UBOOL APawnPathNodeIterator::IsPathValid( FReachSpec* ReachSpec )
{
	if( !Pawn )
		return APathNodeIterator::IsPathValid( ReachSpec );
	return Pawn->CanMoveTo( ReachSpec->Start, ReachSpec->End )!=0;
}

UBOOL APawnPathNodeIterator::IsPathHeightValid( FVector Start, FVector End )
{
	return Pawn || APathNodeIterator::IsPathHeightValid( Start, End );
}

void APawnPathNodeIterator::execSetPawn( FFrame& Stack, RESULT_DECL )
{
	guard(APawnPathNodeIterator::execSetPawn);
	P_GET_OBJECT(APawn,NewPawn);
	P_FINISH;

	SetPawn( NewPawn );
	unguardexec;
}
IMPLEMENT_FUNCTION( APawnPathNodeIterator, INDEX_NONE, execSetPawn );

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
