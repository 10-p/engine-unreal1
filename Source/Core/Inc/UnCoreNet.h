/*=============================================================================
	UnCoreNet.h: Core networking support.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

//
// Information about a field.
//
class CORE_API FFieldNetCache
{
public:
	UField* Field;
	INT FieldNetIndex;	// Number the field is sent as: its place in the class's NetFields.
	INT ValueIndex;		// First retirement record of a property, one per array element.
	INT ConditionIndex;	// Replication condition of a property.
	FFieldNetCache()
	{}
	FFieldNetCache( UField* InField, INT InFieldNetIndex, INT InValueIndex, INT InConditionIndex )
	: Field(InField), FieldNetIndex(InFieldNetIndex), ValueIndex(InValueIndex), ConditionIndex(InConditionIndex)
	{}
	friend CORE_API FArchive& operator<<( FArchive& Ar, FFieldNetCache& F );
};

//
// Information about a class, cached for network coordination. Holds the inherited fields too.
//
class CORE_API FClassNetCache
{
	friend class UPackageMap;
public:
	FClassNetCache();
	FClassNetCache( UClass* Class );
	INT GetMaxIndex()
	{
		return Fields.Num();
	}
	INT GetMaxPropertyIndex()
	{
		return MaxPropertyIndex;
	}
	INT GetRepValueCount()
	{
		return RepValueCount;
	}
	INT GetRepConditionCount()
	{
		return RepConditionCount;
	}
	FFieldNetCache* GetFromField( UObject* Field )
	{
		INT* Index = FieldIndices.Find( Field );
		return Index ? GetFromIndex( *Index ) : NULL;
	}
	FFieldNetCache* GetFromIndex( INT Index )
	{
		return Fields.IsValidIndex(Index) ? &Fields(Index) : NULL;
	}
	CORE_API friend FArchive& operator<<( FArchive& Ar, FClassNetCache& Cache );
private:
	INT RepValueCount;
	INT RepConditionCount;
	INT MaxPropertyIndex;
	UClass* Class;
	TArray<FFieldNetCache> Fields;
	TMap<UObject*,INT> FieldIndices;
};

//
// Ordered information of linker file requirements.
//
class CORE_API FPackageInfo
{
public:
	// Variables.
	FString			URL;				// URL of the package file we need to request.
	ULinkerLoad*	Linker;				// Pointer to the linker, if loaded.
	UObject*		Parent;				// The parent package.
	FGuid			Guid;				// Package identifier.
	INT				FileSize;			// File size.
	INT				ObjectBase;			// Net index of first object.
	INT				ObjectCount;		// Number of objects, defined by server.
	INT				NameBase;			// Net index of first name.
	INT				NameCount;			// Number of names, defined by server.
	INT				LocalGeneration;	// This machine's generation of the package.
	INT				RemoteGeneration;	// Remote machine's generation of the package.
	DWORD			PackageFlags;		// Package flags.

	// Functions.
	FPackageInfo( ULinkerLoad* InLinker=NULL );
	CORE_API friend FArchive& operator<<( FArchive& Ar, FPackageInfo& I );
};

//
// Maps objects and names to and from indices for network communication.
//
class CORE_API UPackageMap : public UObject
{
	DECLARE_CLASS(UPackageMap,UObject,CLASS_Transient);

	// UObject interface.
	void Serialize( FArchive& Ar );
	void Destroy();

	// UPackageMap interface.
	virtual UBOOL CanSerializeObject( UObject* Obj );
	virtual UBOOL SerializeObject( FArchive& Ar, UClass* Class, UObject*& Obj );
	virtual UBOOL SerializeName( FArchive& Ar, FName& Name );
	virtual INT ObjectToIndex( UObject* Object );
	virtual UObject* IndexToObject( INT Index, UBOOL Load );
	virtual INT AddLinker( ULinkerLoad* Linker );
	virtual void Compute();
	virtual INT GetMaxObjectIndex() {return MaxObjectIndex;}
	virtual FClassNetCache* GetClassNetCache( UClass* Class );
	virtual UBOOL SupportsPackage( UObject* InOuter );
	void Copy( UPackageMap* Other );

	// Variables.
	TArray<FPackageInfo> List;
protected:
	TMap<UObject*,INT> LinkerMap;
	TMap<UObject*,FClassNetCache*> ClassFieldIndices;
	TArray<INT> NameIndices;
	DWORD MaxObjectIndex;
	DWORD MaxNameIndex;
};
inline FArchive& operator<<( FArchive& Ar, FClassNetCache* )
{
	return Ar;
}

//
// Information for tracking retirement and retransmission of a property.
//
struct FPropertyRetirement
{
	INT			InPacketId;		// Packet received on, INDEX_NONE=none.
	INT			OutPacketId;	// Packet sent on, INDEX_NONE=none.
	BYTE		Dirty;			// Whether it was lost and has to be sent again.
	BYTE		Reliable;		// Whether it was sent reliably.
	FPropertyRetirement()
	:	InPacketId	( INDEX_NONE )
	,	OutPacketId	( INDEX_NONE )
	,	Dirty		( 0 )
	,	Reliable	( 0 )
	{}
};

/*----------------------------------------------------------------------------
	The End.
----------------------------------------------------------------------------*/
