/*=============================================================================
	APathNodeIterator.cpp: a route over the navigation points.
=============================================================================*/

#include "UPakPrivate.h"

IMPLEMENT_CLASS(APathNodeIterator);

// The squared distance in 32 bits. It wraps beyond 46340 units, and Gold's paths on the largest maps depend on it.
static INT IntDistSquared( const FVector& A, const FVector& B )
{
	return (INT)(SQWORD)(A-B).SizeSquared();
}

/*-----------------------------------------------------------------------------
	Building the path.
-----------------------------------------------------------------------------*/

//
// Fill NodePath with the cheapest route from the node nearest Start to the node nearest End.
// When there is none, the previous path stays.
//
void APathNodeIterator::BuildPath( FVector Start, FVector End )
{
	guard(APathNodeIterator::BuildPath);

	NodeStart = Start;

	// Only nodes nearer than the other end of a clear straight line are anchors.
	ANavigationPoint *StartNode=NULL, *EndNode=NULL;
	INT StartDist=-1, EndDist=-1;
	if( IsPathValid( Start, End ) )
		StartDist = EndDist = IntDistSquared( Start, End );

	ANavigationPoint* Node;
	for( Node=Level->NavigationPointList; Node; Node=Node->nextNavigationPoint )
	{
		Node->startPath     = NULL;
		Node->nextOrdered   = NULL;
		Node->prevOrdered   = NULL;
		Node->visitedWeight = -1;
		Node->bEndPoint     = 0;

		INT Dist = IntDistSquared( Start, Node->Location );
		if( (Dist<StartDist || StartDist==-1) && IsPathValid( Start, Node ) )
		{
			StartNode = Node;
			StartDist = Dist;
		}
		Dist = IntDistSquared( End, Node->Location );
		if( (Dist<EndDist || EndDist==-1) && IsPathValid( Node, End ) )
		{
			EndNode = Node;
			EndDist = Dist;
		}
	}
	if( !StartNode || !EndNode )
		return;

	// Relax every reach spec until no node gets cheaper. bEndPoint marks the nodes whose specs are due,
	// startPath the ones that were reached, prevOrdered the node before on the cheapest route.
	StartNode->startPath     = StartNode;
	StartNode->visitedWeight = 0;
	StartNode->bEndPoint     = 1;
	for( UBOOL Changed=1; Changed; )
	{
		Changed = 0;
		for( Node=XLevel->GetLevelInfo()->NavigationPointList; Node; Node=Node->nextNavigationPoint )
		{
			if( !Node->startPath || !Node->bEndPoint )
				continue;
			for( INT i=0; i<ARRAY_COUNT(Node->Paths); i++ )
			{
				if( Node->Paths[i]==-1 )
					continue;
				FReachSpec* Spec = &XLevel->ReachSpecs( Node->Paths[i] );
				if( !IsPathValid( Spec ) )
					continue;
				ANavigationPoint* Next = (ANavigationPoint*)Spec->End;
				INT Cost = CalcNodeCost( Spec );
				if( Cost<Next->visitedWeight || Next->visitedWeight==-1 )
				{
					Next->visitedWeight = Cost;
					Next->startPath     = StartNode;
					Next->bEndPoint     = 1;
					Next->prevOrdered   = Node;
					Changed             = 1;
				}
			}
			Node->bEndPoint = 0;
		}
	}
	if( !EndNode->startPath )
		return;

	for( Node=EndNode; Node; Node=Node->prevOrdered )
		if( Node->prevOrdered )
			Node->prevOrdered->nextOrdered = Node;

	NodeIndex = 0;
	NodeCost  = EndNode->cost;
	NodeCount = 0;
	for( Node=StartNode; Node && NodeCount<MAX_PATH_LENGTH; Node=Node->nextOrdered )
		NodePath[NodeCount++] = Node;

	unguard;
}

/*-----------------------------------------------------------------------------
	Which steps a path may take, and their price.
-----------------------------------------------------------------------------*/

UBOOL APathNodeIterator::IsPathValid( FVector Start, FVector End )
{
	return IsPathHeightValid( Start, End );
}

UBOOL APathNodeIterator::IsPathValid( ANavigationPoint* Start, FVector End )
{
	return IsPathValid( Start->Location, End );
}

UBOOL APathNodeIterator::IsPathValid( FVector Start, ANavigationPoint* End )
{
	return IsPathValid( Start, End->Location );
}

UBOOL APathNodeIterator::IsPathValid( FReachSpec* ReachSpec )
{
	return IsPathHeightValid( ReachSpec->Start->Location, ReachSpec->End->Location );
}

UBOOL APathNodeIterator::IsPathHeightValid( FVector Start, FVector End )
{
	return 1;
}

//
// The price of the spec's end node when it is reached through this spec.
//
INT APathNodeIterator::CalcNodeCost( FReachSpec* ReachSpec )
{
	guard(APathNodeIterator::CalcNodeCost);
	if( !ReachSpec )
		return 0;
	check(ReachSpec->Start->IsA(ANavigationPoint::StaticClass()));
	check(ReachSpec->End->IsA(ANavigationPoint::StaticClass()));
	return ((ANavigationPoint*)ReachSpec->End)->cost
		+	((ANavigationPoint*)ReachSpec->Start)->visitedWeight
		+	ReachSpec->distance;
	unguard;
}

/*-----------------------------------------------------------------------------
	Walking the path.
-----------------------------------------------------------------------------*/

ANavigationPoint* APathNodeIterator::GetFirst()
{
	NodeIndex = 0;
	return GetCurrent();
}

// NodeIndex runs from -1, before the first node, to NodeCount, after the last.
ANavigationPoint* APathNodeIterator::GetPrevious()
{
	if( NodeIndex > -1 )
		NodeIndex--;
	return GetCurrent();
}

ANavigationPoint* APathNodeIterator::GetCurrent()
{
	// The bounds also cover a NodeIndex that a script wrote.
	return NodeIndex>=0 && NodeIndex<Min<INT>(NodeCount,MAX_PATH_LENGTH) ? NodePath[NodeIndex] : NULL;
}

ANavigationPoint* APathNodeIterator::GetNext()
{
	if( NodeIndex < NodeCount )
		NodeIndex++;
	return GetCurrent();
}

ANavigationPoint* APathNodeIterator::GetLast()
{
	NodeIndex = NodeCount - 1;
	return GetCurrent();
}

//
// The last node with a valid straight line from the path's start.
//
ANavigationPoint* APathNodeIterator::GetLastVisible()
{
	guard(APathNodeIterator::GetLastVisible);
	ANavigationPoint* Node = GetLast();
	while( Node && !IsPathValid( NodeStart, Node->Location ) )
		Node = GetPrevious();
	return Node;
	unguard;
}

/*-----------------------------------------------------------------------------
	Script natives.
-----------------------------------------------------------------------------*/

void APathNodeIterator::execBuildPath( FFrame& Stack, RESULT_DECL )
{
	guard(APathNodeIterator::execBuildPath);
	P_GET_VECTOR(Start);
	P_GET_VECTOR(End);
	P_FINISH;

	BuildPath( Start, End );
	unguardexec;
}
IMPLEMENT_FUNCTION( APathNodeIterator, INDEX_NONE, execBuildPath );

#define IMPLEMENT_NODE_GETTER(func) \
	void APathNodeIterator::exec##func( FFrame& Stack, RESULT_DECL ) \
	{ \
		guard(APathNodeIterator::exec##func); \
		P_FINISH; \
		*(ANavigationPoint**)Result = func(); \
		unguardexec; \
	} \
	IMPLEMENT_FUNCTION( APathNodeIterator, INDEX_NONE, exec##func );

IMPLEMENT_NODE_GETTER(GetFirst)
IMPLEMENT_NODE_GETTER(GetPrevious)
IMPLEMENT_NODE_GETTER(GetCurrent)
IMPLEMENT_NODE_GETTER(GetNext)
IMPLEMENT_NODE_GETTER(GetLast)
IMPLEMENT_NODE_GETTER(GetLastVisible)

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
