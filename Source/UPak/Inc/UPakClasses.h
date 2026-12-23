/*===========================================================================
	UPakClasses.h: the native classes of UPak.u (Unreal Gold, 226b).
	Members are in the script's order.
===========================================================================*/
#pragma pack (push,4) /* on every compiler: the script's PROPERTY_ALIGNMENT */

#ifndef UPAK_API
#define UPAK_API DLL_IMPORT
#endif

// The most nodes a path keeps: the dimension of PathNodeIterator.NodePath.
enum { MAX_PATH_LENGTH = 64 };

/*-----------------------------------------------------------------------------
	APathNodeIterator.
-----------------------------------------------------------------------------*/

// Finds the cheapest route over the level's navigation points and walks along it.
class UPAK_API APathNodeIterator : public AActor
{
public:
	class ANavigationPoint* NodePath[MAX_PATH_LENGTH] GCC_PACK(4);
	INT NodeCount;
	INT NodeIndex;
	INT NodeCost;
	FVector NodeStart;
	DECLARE_FUNCTION(execBuildPath);
	DECLARE_FUNCTION(execGetFirst);
	DECLARE_FUNCTION(execGetPrevious);
	DECLARE_FUNCTION(execGetCurrent);
	DECLARE_FUNCTION(execGetNext);
	DECLARE_FUNCTION(execGetLast);
	DECLARE_FUNCTION(execGetLastVisible);
	DECLARE_CLASS(APathNodeIterator,AActor,0|CLASS_Transient)
	NO_DEFAULT_CONSTRUCTOR(APathNodeIterator)

	// APathNodeIterator interface.
	virtual UBOOL IsPathValid( FReachSpec* ReachSpec );
	virtual UBOOL IsPathValid( FVector Start, ANavigationPoint* End );
	virtual UBOOL IsPathValid( ANavigationPoint* Start, FVector End );
	virtual UBOOL IsPathValid( FVector Start, FVector End );
	virtual UBOOL IsPathHeightValid( FVector Start, FVector End );
	virtual INT CalcNodeCost( FReachSpec* ReachSpec );

	void BuildPath( FVector Start, FVector End );
	ANavigationPoint* GetFirst();
	ANavigationPoint* GetPrevious();
	ANavigationPoint* GetCurrent();
	ANavigationPoint* GetNext();
	ANavigationPoint* GetLast();
	ANavigationPoint* GetLastVisible();
};

/*-----------------------------------------------------------------------------
	APawnPathNodeIterator.
-----------------------------------------------------------------------------*/

// A path that one pawn can travel. Without a pawn it is a plain path.
class UPAK_API APawnPathNodeIterator : public APathNodeIterator
{
public:
	class APawn* Pawn GCC_PACK(4);
	DECLARE_FUNCTION(execSetPawn);
	DECLARE_CLASS(APawnPathNodeIterator,APathNodeIterator,0|CLASS_Transient)
	NO_DEFAULT_CONSTRUCTOR(APawnPathNodeIterator)

	// APathNodeIterator interface.
	UBOOL IsPathValid( FReachSpec* ReachSpec );
	UBOOL IsPathValid( FVector Start, ANavigationPoint* End );
	UBOOL IsPathValid( ANavigationPoint* Start, FVector End );
	UBOOL IsPathValid( FVector Start, FVector End );
	UBOOL IsPathHeightValid( FVector Start, FVector End );

	void SetPawn( APawn* NewPawn );

private:
	UBOOL CanReachFrom( FVector Start, AActor* Goal );
};

#pragma pack (pop)

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
