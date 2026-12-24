/*=============================================================================
	UnModel.cpp: Unreal model functions
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Struct serializers.
-----------------------------------------------------------------------------*/

ENGINE_API FArchive& operator<<( FArchive& Ar, FBspSurf& Surf )
{
	guard(FBspSurf<<);
	Ar << Surf.Texture;
	Ar << Surf.PolyFlags;
#ifdef PLATFORM_DREAMCAST
	INT pBase = 0, vNormal = 0, vTextureU = 0, vTextureV = 0, iLightMap = 0, iBrushPoly = 0;
	if( Ar.IsSaving() )
	{
		pBase = (INT)Surf.pBase;
		vNormal = (INT)Surf.vNormal;
		vTextureU = (INT)Surf.vTextureU;
		vTextureV = (INT)Surf.vTextureV;
		iLightMap = (INT)Surf.iLightMap;
		iBrushPoly = (INT)Surf.iBrushPoly;
	}
	Ar << AR_INDEX(pBase) << AR_INDEX(vNormal);
	Ar << AR_INDEX(vTextureU) << AR_INDEX(vTextureV);
	Ar << AR_INDEX(iLightMap) << AR_INDEX(iBrushPoly);
	if( Ar.IsLoading() )
	{
		Surf.pBase = (SWORD)pBase;
		Surf.vNormal = (SWORD)vNormal;
		Surf.vTextureU = (SWORD)vTextureU;
		Surf.vTextureV = (SWORD)vTextureV;
		Surf.iLightMap = (SWORD)iLightMap;
		Surf.iBrushPoly = (SWORD)iBrushPoly;
	}
#else
	Ar << AR_INDEX(Surf.pBase) << AR_INDEX(Surf.vNormal);
	Ar << AR_INDEX(Surf.vTextureU) << AR_INDEX(Surf.vTextureV);
	Ar << AR_INDEX(Surf.iLightMap) << AR_INDEX(Surf.iBrushPoly);
#endif
	Ar << Surf.PanU << Surf.PanV;
	Ar << Surf.Actor;
	if( Ar.IsLoading() )
		Surf.PolyFlags &= ~PF_Transient;
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<( FArchive& Ar, FPoly& Poly )
{
	guard(FPoly<<);
	Ar << AR_INDEX(Poly.NumVertices);
	Ar << Poly.Base << Poly.Normal << Poly.TextureU << Poly.TextureV;
	for( INT i=0; i<Poly.NumVertices && !Ar.IsError(); i++ )
	{
		// The number comes from the file, there may be more than fit in.
		FVector Extra(0,0,0);
		Ar << (i<FPoly::MAX_VERTICES ? Poly.Vertex[i] : Extra);
	}
	if( Ar.IsLoading() && (Poly.NumVertices<0 || Poly.NumVertices>FPoly::MAX_VERTICES) )
	{
		debugf( NAME_Warning, TEXT("A polygon with %i vertices, the limit is %i"), Poly.NumVertices, (INT)FPoly::MAX_VERTICES );
		Poly.NumVertices = Clamp<INT>( Poly.NumVertices, 0, FPoly::MAX_VERTICES );
	}
	Ar << Poly.PolyFlags;
	Ar << Poly.Actor << Poly.Texture << Poly.ItemName;
	Ar << AR_INDEX(Poly.iLink) << AR_INDEX(Poly.iBrushPoly) << Poly.PanU << Poly.PanV;
	if( Ar.IsLoading() )
		Poly.PolyFlags &= ~PF_Transient;
	return Ar;
	unguard;
}

ENGINE_API FArchive& operator<<( FArchive& Ar, FBspNode& N )
{
#ifdef PLATFORM_DREAMCAST
	guard(FBspNode<<);
	Ar << N.Plane << N.ZoneMask << N.NodeFlags << AR_INDEX(N.iVertPool);
	INT iSurf = 0, iChild0 = 0, iChild1 = 0, iChild2 = 0, iCollisionBound = 0, iRenderBound = 0;
	if( Ar.IsSaving() )
	{
		iSurf = (INT)N.iSurf;
		iChild0 = (INT)N.iChild[0];
		iChild1 = (INT)N.iChild[1];
		iChild2 = (INT)N.iChild[2];
		iCollisionBound = (INT)N.iCollisionBound;
		iRenderBound = (INT)N.iRenderBound;
	}
	Ar << AR_INDEX(iSurf) << AR_INDEX(iChild0) << AR_INDEX(iChild1) << AR_INDEX(iChild2);
	Ar << AR_INDEX(iCollisionBound) << AR_INDEX(iRenderBound);
	if( Ar.IsLoading() )
	{
		N.iSurf = (SWORD)iSurf;
		N.iChild[0] = (SWORD)iChild0;
		N.iChild[1] = (SWORD)iChild1;
		N.iChild[2] = (SWORD)iChild2;
		N.iCollisionBound = (SWORD)iCollisionBound;
		N.iRenderBound = (SWORD)iRenderBound;
	}
	Ar << N.iZone[0] << N.iZone[1];
	Ar << N.NumVertices;
	if( Ar.IsLoading() && N.NumVertices>FBspNode::MAX_NODE_VERTICES )
	{
		// The renderer has room for so many and those that clipping adds.
		debugf( NAME_Warning, TEXT("A BSP node with %i vertices, the limit is %i"), (INT)N.NumVertices, (INT)FBspNode::MAX_NODE_VERTICES );
		N.NumVertices = FBspNode::MAX_NODE_VERTICES;
	}
	// iLeaf was serialized directly as INT in original, now SWORD - convert to INT for serialization
	INT iLeaf0 = 0, iLeaf1 = 0;
	if( Ar.IsSaving() )
	{
		iLeaf0 = (INT)N.iLeaf[0];
		iLeaf1 = (INT)N.iLeaf[1];
	}
	Ar << iLeaf0 << iLeaf1;
	if( Ar.IsLoading() )
	{
		N.iLeaf[0] = (SWORD)iLeaf0;
		N.iLeaf[1] = (SWORD)iLeaf1;
	}
	if( Ar.IsLoading() )
		N.NodeFlags &= ~(NF_IsNew|NF_IsFront|NF_IsBack);
	return Ar;
	unguard;
#else
	guard(FBspNode<<);
	Ar << N.Plane << N.ZoneMask << N.NodeFlags << AR_INDEX(N.iVertPool) << AR_INDEX(N.iSurf);
	Ar << AR_INDEX(N.iChild[0]) << AR_INDEX(N.iChild[1]) << AR_INDEX(N.iChild[2]);
	Ar << AR_INDEX(N.iCollisionBound) << AR_INDEX(N.iRenderBound);
	Ar << N.iZone[0] << N.iZone[1];
	Ar << N.NumVertices;
	if( Ar.IsLoading() && N.NumVertices>FBspNode::MAX_NODE_VERTICES )
	{
		// The renderer has room for so many and those that clipping adds.
		debugf( NAME_Warning, TEXT("A BSP node with %i vertices, the limit is %i"), (INT)N.NumVertices, (INT)FBspNode::MAX_NODE_VERTICES );
		N.NumVertices = FBspNode::MAX_NODE_VERTICES;
	}
	Ar << N.iLeaf[0] << N.iLeaf[1];
	if( Ar.IsLoading() )
		N.NodeFlags &= ~(NF_IsNew|NF_IsFront|NF_IsBack);
	return Ar;
	unguard;
#endif
}

/*---------------------------------------------------------------------------------------
	Old database implementations.
---------------------------------------------------------------------------------------*/

class ENGINE_API UBspNodes : public UObject
{
	DECLARE_CLASS(UBspNodes,UObject,CLASS_RuntimeStatic)
	TTransArray<FBspNode> Element;
	INT _NumZones;
	FZoneProperties	_Zones[FBspNode::MAX_ZONES];
	UBspNodes()
	: Element( this )
	{
		guard(UBspNodes::UBspNodes);
		_NumZones = 0;
		for( INT i=0; i<FBspNode::MAX_ZONES; i++ )
		{
			_Zones[i].ZoneActor    = NULL;
			_Zones[i].Connectivity = ((QWORD)1)<<i;
			_Zones[i].Visibility   = ~(QWORD)0;
		}	
		unguard;
	}
	void Serialize( FArchive& Ar )
	{
		guard(UBspNodes::Serialize);
		Super::Serialize(Ar);
		if( Ar.IsLoading() )
		{
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.ValidCount( DbNum );
			Element.Empty( DbNum );
			Element.AddZeroed( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
			Ar << AR_INDEX(_NumZones);
			_NumZones = Ar.ValidCount( _NumZones, FBspNode::MAX_ZONES );
			for( INT i=0; i<_NumZones; i++ )
				Ar << _Zones[i];
		}
		unguardobj;
	}
};
IMPLEMENT_CLASS(UBspNodes);

class ENGINE_API UBspSurfs : public UObject
{
	DECLARE_CLASS(UBspSurfs,UObject,CLASS_RuntimeStatic)
	TArray<FBspSurf> Element;
	void Serialize( FArchive& Ar )
	{
		guard(FBspSurfs::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			INT DbNum=0, DbMax=0;
			Ar << DbNum << DbMax;
			DbNum = Ar.ValidCount( DbNum );
			Element.Empty( DbNum );
			Element.AddZeroed( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		unguard;
	}
};
IMPLEMENT_CLASS(UBspSurfs);

class ENGINE_API UVectors : public UObject
{
	DECLARE_CLASS(UVectors,UObject,CLASS_RuntimeStatic)
	TArray<FVector> Element;
	void Serialize( FArchive& Ar )
	{
		guard(UVectors::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.ValidCount( DbNum );
			Element.Empty( DbNum );
			Element.Add( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		unguard;
	}
};
IMPLEMENT_CLASS(UVectors);

class ENGINE_API UVerts : public UObject
{
	DECLARE_CLASS(UVerts,UObject,CLASS_RuntimeStatic)
	TArray<FVert> Element;
	INT NumSharedSides;
	void Serialize( FArchive& Ar )
	{
		guard(UVerts::Serialize);
		Super::Serialize( Ar );
		if( Ar.IsLoading() )
		{
			Element.CountBytes( Ar );
			INT DbNum=Element.Num(), DbMax=DbNum;
			Ar << DbNum << DbMax;
			DbNum = Ar.ValidCount( DbNum );
			Element.Empty( DbNum );
			Element.Add( DbNum );
			for( INT i=0; i<Element.Num(); i++ )
				Ar << Element(i);
		}
		Ar << AR_INDEX(NumSharedSides);
		unguardobj;
	}
};
IMPLEMENT_CLASS(UVerts);

/*---------------------------------------------------------------------------------------
	UModel object implementation.
---------------------------------------------------------------------------------------*/

void UModel::Serialize( FArchive& Ar )
{
	guard(UModel::Serialize);
	Super::Serialize( Ar );

	//oldver
	UBspSurfs* _Surfs   = NULL;
	UVectors*  _Vectors = NULL;
	UVectors*  _Points  = NULL;
	UVerts*    _Verts   = NULL;
	UBspNodes* _Nodes   = NULL;
	if( Ar.Ver()<=61 )
	{
		Ar << _Vectors << _Points << _Nodes << _Surfs << _Verts;
	}
	else
	{
		Ar << Vectors << Points << Nodes << Surfs << Verts << NumSharedSides << NumZones;
		for( INT i=0; i<NumZones && !Ar.IsError(); i++ )
		{
			// The number comes from the file, there may be more than fit in.
			FZoneProperties Extra;
			Ar << (i<FBspNode::MAX_ZONES ? Zones[i] : Extra);
		}
	}
	Ar << Polys;
	if( _Vectors )
	{
		Ar.Preload( _Vectors );
		ExchangeArray( _Vectors->Element, Vectors );
	}
	if( _Points )
	{
		Ar.Preload( _Points );
		ExchangeArray( _Points->Element, Points );
	}
	if( _Surfs )
	{
		Ar.Preload( _Surfs );
		ExchangeArray( _Surfs->Element, Surfs );
	}
	if( _Verts )
	{
		Ar.Preload( _Verts );
		ExchangeArray( _Verts->Element, Verts );
		NumSharedSides = _Verts->NumSharedSides;
	}
	if( _Nodes )
	{
		Ar.Preload( _Nodes );
		ExchangeArray( _Nodes->Element, Nodes );
		NumZones = _Nodes->_NumZones;
		for( INT i=0; i<NumZones; i++ )
			Zones[i] = _Nodes->_Zones[i];
	}
	if( Polys && !Ar.IsTrans() )
	{
		Ar.Preload( Polys );
	}

	Ar << LightMap << LightBits << Bounds << LeafHulls << Leaves << Lights;
	if( Ar.Ver()<=61 )//oldver
	{
		UObject* Tmp=NULL;
		Ar << Tmp << Tmp;
	}
	Ar << RootOutside << Linked;
	if( Ar.IsLoading() )
		CheckLoaded();

	unguard;
}

//
// Whether an index is INDEX_NONE or valid. If not it becomes INDEX_NONE, and is counted.
//
template< class T > static inline void CheckIndex( T& Index, INT Num, INT& Bad )
{
	if( Index!=INDEX_NONE && (Index<0 || Index>=Num) )
	{
		Index = INDEX_NONE;
		Bad++;
	}
}

//
// All indices and counts of a model come from a file, and what draws and collides relies on them. Those that are wrong are replaced by one that does no harm.
//
void UModel::CheckLoaded()
{
	guard(UModel::CheckLoaded);
	INT i, Bad=0;
	if( NumZones<0 || NumZones>FBspNode::MAX_ZONES )
	{
		debugf( NAME_Warning, TEXT("%s has %i zones, the limit is %i"), GetFullName(), NumZones, (INT)FBspNode::MAX_ZONES );
		NumZones = Clamp<INT>( NumZones, 0, FBspNode::MAX_ZONES );
	}

	// Each list of lights ends with a NULL.
	if( Lights.Num() && Lights(Lights.Num()-1) )
		Lights.AddZeroed();
	for( i=0; i<Leaves.Num(); i++ )
	{
		FLeaf& Leaf = Leaves(i);
		CheckIndex( Leaf.iPermeating, Lights.Num(), Bad );
		CheckIndex( Leaf.iVolumetric, Lights.Num(), Bad );
		if( Leaf.iZone<0 || Leaf.iZone>=FBspNode::MAX_ZONES )
		{
			Leaf.iZone = 0;
			Bad++;
		}
	}
	for( i=0; i<LightMap.Num(); i++ )
	{
		// The shadows of all lights of the list have to be there.
		FLightMapIndex& Index = LightMap(i);
		CheckIndex( Index.iLightActors, Lights.Num(), Bad );
		if( Index.UClamp<1 || Index.UClamp>MAX_LIGHTMAP_SIZE || Index.VClamp<1 || Index.VClamp>MAX_LIGHTMAP_SIZE )
		{
			Index.UClamp       = Index.VClamp = 2;
			Index.iLightActors = INDEX_NONE;
			Bad++;
		}
		if( Index.iLightActors!=INDEX_NONE )
		{
			INT Size = ((Index.UClamp+7)>>3)*Index.VClamp, Num=0;
			while( Lights(Index.iLightActors+Num) )
				Num++;
			if( Index.DataOffset<0 || Index.DataOffset>LightBits.Num() || Num>(LightBits.Num()-Index.DataOffset)/Size )
			{
				Index.iLightActors = INDEX_NONE;
				Bad++;
			}
		}
		if( Index.DataOffset<0 || Index.DataOffset>=LightBits.Num() )
			Index.DataOffset = 0;
	}
	for( i=0; i<Surfs.Num(); i++ )
	{
		// One without a place or a direction cannot be left out, so it gets the first.
		FBspSurf& Surf = Surfs(i);
		if( !Points .IsValidIndex(Surf.pBase    ) ) { Surf.pBase     = 0; Bad++; }
		if( !Vectors.IsValidIndex(Surf.vNormal  ) ) { Surf.vNormal   = 0; Bad++; }
		if( !Vectors.IsValidIndex(Surf.vTextureU) ) { Surf.vTextureU = 0; Bad++; }
		if( !Vectors.IsValidIndex(Surf.vTextureV) ) { Surf.vTextureV = 0; Bad++; }
		CheckIndex( Surf.iLightMap, LightMap.Num(), Bad );
	}
	if( (Surfs.Num() && (!Points.Num() || !Vectors.Num())) || (Verts.Num() && !Points.Num()) || (Nodes.Num() && !Surfs.Num()) )
	{
		// Nothing to refer to.
		debugf( NAME_Warning, TEXT("%s is damaged, it is left empty"), GetFullName() );
		EmptyModel( 1, 0 );
		return;
	}
	for( i=0; i<Nodes.Num(); i++ )
	{
		FBspNode& Node = Nodes(i);
		CheckIndex( Node.iFront,       Nodes .Num(), Bad );
		CheckIndex( Node.iBack,        Nodes .Num(), Bad );
		CheckIndex( Node.iPlane,       Nodes .Num(), Bad );
		CheckIndex( Node.iRenderBound, Bounds.Num(), Bad );
		CheckIndex( Node.iLeaf[0],     Leaves.Num(), Bad );
		CheckIndex( Node.iLeaf[1],     Leaves.Num(), Bad );
		if( Node.iZone[0]>=FBspNode::MAX_ZONES ) { Node.iZone[0] = 0; Bad++; }
		if( Node.iZone[1]>=FBspNode::MAX_ZONES ) { Node.iZone[1] = 0; Bad++; }
		if( !Surfs.IsValidIndex(Node.iSurf) )
		{
			Node.iSurf       = 0;
			Node.NumVertices = 0;
			Bad++;
		}
		if( Node.NumVertices && (Node.iVertPool<0 || Node.iVertPool>Verts.Num()-Node.NumVertices) )
		{
			Node.NumVertices = 0;
			Bad++;
		}
		for( INT j=0; j<Node.NumVertices; j++ )
		{
			// Places in the list that no node uses can have anything in them.
			if( !Points.IsValidIndex(Verts(Node.iVertPool+j).pVertex) )
			{
				Verts(Node.iVertPool+j).pVertex = 0;
				Bad++;
			}
		}
		if( Node.iCollisionBound!=INDEX_NONE )
		{
			// The planes of a hull, INDEX_NONE, and six numbers for its size.
			INT j = Node.iCollisionBound;
			while( LeafHulls.IsValidIndex(j) && LeafHulls(j)!=INDEX_NONE && Nodes.IsValidIndex(LeafHulls(j) & ~0x40000000) )
				j++;
			if( !LeafHulls.IsValidIndex(j) || LeafHulls(j)!=INDEX_NONE || j+6>=LeafHulls.Num() )
			{
				Node.iCollisionBound = INDEX_NONE;
				Bad++;
			}
		}
	}
	if( Bad )
		debugf( NAME_Warning, TEXT("%s is damaged: %i wrong number(s) were replaced"), GetFullName(), Bad );
	unguardobj;
}
void UModel::ModifySurf( INT Index, INT UpdateMaster )
{
	guard(UModel::ModifySurf);

	Surfs.ModifyItem( Index );
	FBspSurf& Surf = Surfs(Index);
	if( UpdateMaster && Surf.Actor )
		Surf.Actor->Brush->Polys->Element.ModifyItem( Surf.iBrushPoly );

	unguard;
}
void UModel::ModifyAllSurfs( INT UpdateMaster )
{
	guard(UModel::ModifyAllSurfs);

	for( INT i=0; i<Surfs.Num(); i++ )
		ModifySurf( i, UpdateMaster );

	unguard;
}
void UModel::ModifySelectedSurfs( INT UpdateMaster )
{
	guard(UModel::ModifySelectedSurfs);

	for( INT i=0; i<Surfs.Num(); i++ )
		if( Surfs(i).PolyFlags & PF_Selected )
			ModifySurf( i, UpdateMaster );

	unguard;
}
IMPLEMENT_CLASS(UModel);

/*---------------------------------------------------------------------------------------
	UModel implementation.
---------------------------------------------------------------------------------------*/

//
// Lock a model.
//
void UModel::Modify( UBOOL DoTransArrays )
{
	guard(UModel::Modify);

	// Modify all child objects.
	//warning: Don't modify self because model contains a dynamic array.
	if( Polys   ) Polys->Modify();

	unguard;
}

//
// Empty the contents of a model.
//
void UModel::EmptyModel( INT EmptySurfInfo, INT EmptyPolys )
{
	guard(UModel::EmptyModel);

	// Init arrays.
	Nodes		.Empty();
	Bounds		.Empty();
	LeafHulls	.Empty();
	Leaves		.Empty();
	Lights		.Empty();
	LightMap	.Empty();
	LightBits	.Empty();
	Verts		.Empty();
	if( EmptySurfInfo )
	{
		Vectors.Empty();
		Points.Empty();
		Surfs.Empty();
	}
	if( EmptyPolys )
	{
		Polys = new( GetOuter(), NAME_None, RF_Transactional )UPolys;
	}

	// Init variables.
	NumZones		= 0;
	NumSharedSides	= 4;
	NumZones = 0;
	for( INT i=0; i<FBspNode::MAX_ZONES; i++ )
	{
		Zones[i].ZoneActor    = NULL;
		Zones[i].Connectivity = ((QWORD)1)<<i;
		Zones[i].Visibility   = ~(QWORD)0;
	}	

	unguard;
}


//
// Create a new model and allocate all objects needed for it.
//
UModel::UModel( ABrush* Owner, UBOOL InRootOutside )
:	RootOutside	( InRootOutside )
,	Surfs		( this )
,	Vectors		( this )
,	Points		( this )
,	Verts		( this )
,	Nodes		( this )
{
	guard(UModel::UModel);
	SetFlags( RF_Transactional );
	EmptyModel( 1, 1 );
	if( Owner )
	{
		Owner->Brush = this;
		Owner->InitPosRotScale();
	}
	unguard;
}

//
// Build the model's bounds (min and max).
//
void UModel::BuildBound()
{
	guard(UModel::BuildBound);
	if( Polys && Polys->Element.Num() )
	{
		TArray<FVector> Points;
		for( INT i=0; i<Polys->Element.Num(); i++ )
			for( INT j=0; j<Polys->Element(i).NumVertices; j++ )
				Points.AddItem(Polys->Element(i).Vertex[j]);
		BoundingBox    = FBox( &Points(0), Points.Num() );
		BoundingSphere = FSphere( &Points(0), Points.Num() );
	}
	else BoundingBox = FBox(0);
	unguard;
}

//
// Transform this model by its coordinate system.
//
void UModel::Transform( ABrush* Owner )
{
	guard(UModel::Transform);
	check(Owner);

	Polys->Element.ModifyAllItems();

	FModelCoords Coords;
	FLOAT Orientation = Owner->BuildCoords( &Coords, NULL );
	for( INT i=0; i<Polys->Element.Num(); i++ )
		Polys->Element( i ).Transform( Coords, Owner->PrePivot, Owner->Location, Orientation );

	unguard;
}

//
// Returns whether a BSP leaf is potentially visible from another leaf.
//
UBOOL UModel::PotentiallyVisible( INT iLeaf1, INT iLeaf2 )
{
	// This is the amazing superfast patent-pending 1 cpu cycle potential visibility 
	// algorithm programmed by the great Tim Sweeney!
	return 1;
}

/*---------------------------------------------------------------------------------------
	UModel basic implementation.
---------------------------------------------------------------------------------------*/

//
// Shrink all stuff to its minimum size.
//
void UModel::ShrinkModel()
{
	guard(UModel::ShrinkModel);

	Vectors		.Shrink();
	Points		.Shrink();
	Verts		.Shrink();
	Nodes		.Shrink();
	Surfs		.Shrink();
	if( Polys     ) Polys    ->Element.Shrink();
	Bounds		.Shrink();
	LeafHulls	.Shrink();

	unguard;
}

/*---------------------------------------------------------------------------------------
	The End.
---------------------------------------------------------------------------------------*/
