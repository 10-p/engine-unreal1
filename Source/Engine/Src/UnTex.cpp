/*=============================================================================
	UnTex.cpp: Unreal texture loading/saving/processing functions.
	Copyright 1997-1999 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Tim Sweeney
=============================================================================*/

#include "EnginePrivate.h"
#include "UnRender.h"

/*-----------------------------------------------------------------------------
	UBitmap.
-----------------------------------------------------------------------------*/

UBitmap::UBitmap()
{
	guard(UBitmap::UBitmap);

	Format			= TEXF_P8;
	Palette			= NULL;
	UBits			= 0;
	VBits			= 0;
	USize			= 0;
	VSize			= 0;
	MipZero			= FColor(64,128,64,0);
	MaxColor		= FColor(255,255,255,255);
	LastUpdateTime  = appSeconds();

	unguard;
}
UClient* UBitmap::__Client=NULL;
IMPLEMENT_CLASS(UBitmap);

/*-----------------------------------------------------------------------------
	FColor functions.
-----------------------------------------------------------------------------*/

//
// Convert byte hue-saturation-brightness to floating point red-green-blue.
//
FPlane ENGINE_API FGetHSV( BYTE H, BYTE S, BYTE V )
{
	FLOAT Brightness = V * 1.4 / 255.0;
	Brightness *= 0.70/(0.01 + appSqrt(Brightness));
	Brightness  = Clamp(Brightness,(FLOAT)0.0,(FLOAT)1.0);
	FVector Hue = (H<86) ? FVector((85-H)/85.f,(H-0)/85.f,0) : (H<171) ? FVector(0,(170-H)/85.f,(H-85)/85.f) : FVector((H-170)/85.f,0,(255-H)/84.f);
	return FPlane( (Hue + S/255.0 * (FVector(1,1,1) - Hue)) * Brightness, 0 );
}

/*-----------------------------------------------------------------------------
	Texture locking and unlocking.
-----------------------------------------------------------------------------*/

//
// Update texture.
//
void UTexture::Update( DOUBLE CurrentTime )
{
	guard(UTexture::Update);
	if( CurrentTime != LastUpdateTime )
	{
		if( bRealtime )
			bRealtimeChanged = 1;
		Tick( CurrentTime - LastUpdateTime);
		LastUpdateTime = CurrentTime;
	}
	unguard;
}

//
// A masked draw of a texture that has an S3TC copy gets the P8 mips under a cache ID of its own, so a renderer that
// caches the S3TC upload under the texture's usual ID never hands it to a masked draw, or the reverse. MakeCacheID
// puts a texture's object index in bits 8-39, so it never sets this bit.
//
#define MASKED_P8_CACHE_ID ((QWORD)1<<63)

//
// Lock a texture for rendering.
//
void UTexture::Lock( FTextureInfo& TextureInfo, DOUBLE CurrentTime, INT LOD, URenderDevice* RenDev )
{
	guard(UTexture::Lock);
	LockMips( TextureInfo, CurrentTime, LOD, RenDev, bHasComp && RenDev && RenDev->SupportsTC && CompFormat==TEXF_DXT1 );
	unguardobj;
}

//
// Lock a texture for a draw with these PolyFlags.
//
// PF_Masked makes palette index 0 transparent, and only the P8 mips say which texels those are: the S3TC copy is
// DXT1 without alpha (the engine's own encoder writes S3TC_ENCODE_ALPHA_NONE, below; the retail copies are the
// same), so a masked draw of it would show them opaque. A masked draw meets an S3TC copy where a map masks a texture
// that is not bMasked (city.SkylineA1 in front of a sky); it takes the P8 mips, as the software renderer draws it.
//
void UTexture::LockForDraw( FTextureInfo& TextureInfo, DOUBLE CurrentTime, INT LOD, URenderDevice* RenDev, DWORD PolyFlags )
{
	guard(UTexture::LockForDraw);
	UBOOL UseComp = bHasComp && RenDev && RenDev->SupportsTC && CompFormat==TEXF_DXT1;
	if( UseComp && (PolyFlags & PF_Masked) && Mips.Num() )
	{
		LockMips( TextureInfo, CurrentTime, LOD, RenDev, 0 );
		TextureInfo.CacheID |= MASKED_P8_CACHE_ID;
	}
	else Lock( TextureInfo, CurrentTime, LOD, RenDev );
	unguardobj;
}

//
// How many bytes a picture of a format has at least.
//
static INT MipBytes( BYTE Format, INT USize, INT VSize )
{
	switch( Format )
	{
		case TEXF_DXT1:		return ((USize+3)/4)*((VSize+3)/4)*8;
		case TEXF_RGBA7:
		case TEXF_RGBA8:	return USize*VSize*4;
		case TEXF_RGB16:	return USize*VSize*2;
		case TEXF_RGB8:		return USize*VSize*3;
		default:			return USize*VSize;
	}
}

//
// Load a picture, and give it the size that it says it has: what draws it reads that much.
//
static void LoadMip( FMipmap& Mip, BYTE Format )
{
	Mip.DataArray.Load();
	const INT Missing = MipBytes( Format, 1<<Mip.UBits, 1<<Mip.VBits ) - Mip.DataArray.Num();
	if( Missing>0 )
		Mip.DataArray.AddZeroed( Missing );
}

//
// Lock the S3TC copy (UseComp) or the stored mips. Stored S3TC mips are given to a renderer that cannot use them
// in its DecompFormat.
//
void UTexture::LockMips( FTextureInfo& TextureInfo, DOUBLE CurrentTime, INT LOD, URenderDevice* RenDev, UBOOL UseComp )
{
	guard(UTexture::LockMips);

	// See if format needs translating.
	UBOOL Decomp = !UseComp && Format==TEXF_DXT1 && !GIsEditor && !(RenDev && RenDev->SupportsTC);
	if( Decomp )
		Decompress( (ETextureFormat)(RenDev ? RenDev->DecompFormat : TEXF_P8) );
	TArray<FMipmap>& WhichMips = (UseComp || Decomp) ? CompMips : Mips;
	if( !Mips.Num() )
		new(Mips)FMipmap( 0, 0 );	// A package for a server can come without pictures.
	if( !WhichMips.Num() )
		new(WhichMips)FMipmap( 0, 0 );

	// Adjust LOD.
	if( LOD==-1 )
	{
		LOD = 0;
		if( __Client )
			LOD = __Client->TextureLODSet[LODSet];
		if( RenDev )
			LOD = Max(LOD,RenDev->RecommendedLOD);
	}
	LOD = TextureInfo.LOD = Min<INT>( LOD, Min<INT>(WhichMips.Num()-1,MAX_TEXTURE_LOD-1) );

	// Set locked texture info.
	TextureInfo.Texture         = this;
	TextureInfo.Pan				= FVector( 0, 0, 0 );
	TextureInfo.MaxColor		= &MaxColor;
	FLOAT ScaleFactor           = Mips(0).USize / (FLOAT)WhichMips(LOD).USize;
	TextureInfo.UScale          = Scale * ScaleFactor;
	TextureInfo.VScale          = Scale * ScaleFactor;
	TextureInfo.PaletteCacheID	= MakeCacheID( CID_RenderPalette, Palette );
	TextureInfo.Palette			= GetColors();
	TextureInfo.CacheID			= MakeCacheID( (ECacheIDBase)(CID_RenderTexture+LOD), this );
	TextureInfo.USize			= TextureInfo.UClamp			= WhichMips(LOD).USize;
	TextureInfo.VSize			= TextureInfo.VClamp			= WhichMips(LOD).VSize;
	TextureInfo.NumMips			= WhichMips.Num() - LOD;
	TextureInfo.Format          = (ETextureFormat)((UseComp || Decomp) ? CompFormat : Format);
	if( !bParametric && (!RenDev || !RenDev->PrefersDeferredLoad) )
		for( INT i=LOD; i<WhichMips.Num(); i++ )
			LoadMip( WhichMips(i), (UseComp || Decomp) ? CompFormat : Format );
	for( INT i=LOD; i<WhichMips.Num(); i++ )
	{
		WhichMips(i).DataPtr    = &WhichMips(i).DataArray(0);
		TextureInfo.Mips[i-LOD] = &WhichMips(i);
	}

	// Update the texture if time has passed.
	if( CurrentTime != 0.0 )
		Update( CurrentTime );

	// Reset the texture flags.
	TextureInfo.bHighColorQuality   = bHighColorQuality;
	TextureInfo.bHighTextureQuality = bHighTextureQuality;
	TextureInfo.bRealtime           = bRealtime;
	TextureInfo.bParametric         = bParametric;
	TextureInfo.bRealtimeChanged    = bRealtimeChanged;
	bRealtimeChanged = 0;

	// Success.
	unguardobj;
}
void UTexture::Unlock( FTextureInfo& TextureInfo )
{}
INT UTexture::DefaultLOD()
{
	return __Client ? Min(__Client->TextureLODSet[LODSet],Mips.Num()-1) : 0;
}

/*---------------------------------------------------------------------------------------
	Texture animation.
---------------------------------------------------------------------------------------*/

//
// Continuous time update.
//
// To provide your own continuous-time update, override this and do not call this
// base class function in your child class.
//
void UTexture::Tick( FLOAT DeltaSeconds )
{
	guard(UTexture::Tick);

	// Prime the texture.
	while( PrimeCurrent < PrimeCount )
	{
		PrimeCurrent++;
		ConstantTimeTick();
	}

	// Update.
	if( MaxFrameRate == 0.0 )
	{
		// Constant update.
		ConstantTimeTick();
	}
	else
	{
		// Catch up.
		FLOAT MinTime  = 1.f/Clamp(MaxFrameRate,0.01f,100.0f);
		FLOAT MaxTime  = 1.f/Clamp(MinFrameRate,0.01f,100.0f);
		Accumulator   += DeltaSeconds;
		if( Accumulator < MinTime )
		{
			// Skip update.
		}
		else if( Accumulator < MaxTime )
		{
			// Normal update.
			ConstantTimeTick();
			Accumulator = 0;
		}
		else
		{
			ConstantTimeTick();
			Accumulator -= MaxTime;
			if( Accumulator > MaxTime )
				Accumulator = MaxTime;
		}
	}
	unguardobj;
}

//
// Discrete time update.
//
// To provide your own discrete-time update, override this and do not call this
// base class function in your child class.
//
void UTexture::ConstantTimeTick()
{
	guard(UTexture::ConstantTimeTick);

	// Simple cyclic animation.
	if( !AnimCur ) AnimCur = this;
	AnimCur = AnimCur->AnimNext;
	if( !AnimCur ) AnimCur = this;

	unguardobj;
}

/*---------------------------------------------------------------------------------------
	UTexture object implementation.
---------------------------------------------------------------------------------------*/

//
// PCX file header.
//
class FPCXFileHeader
{
public:
	BYTE	Manufacturer;		// Always 10.
	BYTE	Version;			// PCX file version.
	BYTE	Encoding;			// 1=run-length, 0=none.
	BYTE	BitsPerPixel;		// 1,2,4, or 8.
	_WORD	XMin;				// Dimensions of the image.
	_WORD	YMin;				// Dimensions of the image.
	_WORD	XMax;				// Dimensions of the image.
	_WORD	YMax;				// Dimensions of the image.
	_WORD	hdpi;				// Horizontal printer resolution.
	_WORD	vdpi;				// Vertical printer resolution.
	BYTE	OldColorMap[48];	// Old colormap info data.
	BYTE	Reserved1;			// Must be 0.
	BYTE	NumPlanes;			// Number of color planes (1, 3, 4, etc).
	_WORD	BytesPerLine;		// Number of bytes per scanline.
	_WORD	PaletteType;		// How to interpret palette: 1=color, 2=gray.
	_WORD	HScreenSize;		// Horizontal monitor size.
	_WORD	VScreenSize;		// Vertical monitor size.
	BYTE	Reserved2[54];		// Must be 0.
};

// Headers found at the beginning of a ".BMP" file.
#if _MSC_VER
#pragma pack(push,1)
#endif
struct FBitmapFileHeader
{
    _WORD  bfType;          // Always "BM".
    DWORD bfSize;          // Size of file in bytes.
    _WORD  bfReserved1;     // Ignored.
    _WORD  bfReserved2;     // Ignored.
    DWORD bfOffBits;       // Offset of bitmap in file.
};
#if _MSC_VER
#pragma pack(pop)
#endif

#if _MSC_VER
#pragma pack(push,1)
#endif
struct FBitmapInfoHeader
{
    DWORD biSize;          // Size of header in bytes.
    DWORD biWidth;         // Width of bitmap in pixels.
    DWORD biHeight;        // Height of bitmap in pixels.
    _WORD  biPlanes;        // Number of bit planes (always 1).
    _WORD  biBitCount;      // Number of bits per pixel.
    DWORD biCompression;   // Type of compression (ingored).
    DWORD biSizeImage;     // Size of pixel array (usually 0).
    DWORD biXPelsPerMeter; // Ignored.
    DWORD biYPelsPerMeter; // Ignored.
    DWORD biClrUsed;       // Number of colors (usually 0).
    DWORD biClrImportant;  // Important colors (usually 0).
};
#if _MSC_VER
#pragma pack(pop)
#endif

UTexture::UTexture()
{
	guard(UTexture::UTexture);

	Diffuse			= 1.0;
	Specular		= 1.0;
	Alpha           = 0.0;
	Scale			= 1.0;
	Friction		= 1.0;
	MipMult			= 1.0;

	unguardobj;
}
static void SerializeMips( UTexture* Texture, FArchive& Ar, TArray<FMipmap>& Mips )
{
	guard(SerializeMips);
	Mips.CountBytes( Ar );
	if( Ar.IsLoading() )
	{
		// Load array.
		INT NewNum;
		Ar << AR_INDEX(NewNum);
		Mips.Empty( NewNum );
		INT LOD = Min<INT>( UTexture::__Client ? UTexture::__Client->TextureLODSet[Texture->LODSet] : 0, NewNum-1 );
		for( INT i=0; i<NewNum; i++ )
		{
			UBOOL SavedLazyLoad = GLazyLoad;
#ifdef PLATFORM_LOW_MEMORY
			// Force lazy load for all mips on low memory platforms
			GLazyLoad = 1;
#else
			if( i<LOD )
				GLazyLoad = 1;
#endif
			// The number comes from the file: more than a texture can have are read and left out.
			FMipmap  Extra;
			FMipmap* NewMip = i<MAX_MIPS ? new(Mips)FMipmap : &Extra;
			Ar << *NewMip;
			if( NewMip->USize<1 || NewMip->USize>MAX_TEXTURE_SIZE || NewMip->VSize<1 || NewMip->VSize>MAX_TEXTURE_SIZE || NewMip->UBits>MAX_TEXTURE_BITS || NewMip->VBits>MAX_TEXTURE_BITS )
			{
				debugf( NAME_Warning, TEXT("%s has a picture of %i x %i, which is not possible"), Texture ? Texture->GetFullName() : TEXT("A texture"), NewMip->USize, NewMip->VSize );
				NewMip->USize = NewMip->VSize = 1;
				NewMip->UBits = NewMip->VBits = 0;
			}
			if( NewMip->UBits!=appCeilLogTwo(NewMip->USize) || NewMip->VBits!=appCeilLogTwo(NewMip->VSize) )
			{
				// Pixels are found by the bits.
				debugf( NAME_Warning, TEXT("%s has a picture of %i x %i with bits for another size"), Texture ? Texture->GetFullName() : TEXT("A texture"), NewMip->USize, NewMip->VSize );
				NewMip->UBits = appCeilLogTwo(NewMip->USize);
				NewMip->VBits = appCeilLogTwo(NewMip->VSize);
			}

			// On Dreamcast, empty mip data after loading to save RAM
			// Skip scripted textures which need their data for dynamic updates
#ifdef PLATFORM_DREAMCAST
			if( !GLazyLoad && NewMip->DataArray.Num() > 0 && Texture && !Texture->IsA(UScriptedTexture::StaticClass()) )
			{
				NewMip->DataArray.Empty();
				NewMip->DataPtr = NULL;
			}
#endif

			GLazyLoad = SavedLazyLoad;
		}
	}
	else
	{
		// Save array.
		INT Num = Mips.Num();
		Ar << AR_INDEX(Num);
		for( INT i=0; i<Mips.Num(); i++ )
			Ar << Mips( i );
	}
	unguard;
}
void UTexture::Serialize( FArchive& Ar )
{
	guard(UTexture::Serialize);
	Super::Serialize( Ar );

	// Empty algorithmic textures.
	if( (Ar.IsSaving() || Ar.IsLoading()) && bParametric )
		for( INT i=0; i<Mips.Num(); i++ )
			Mips(i).DataArray.Empty();

	// Serialize the mipmaps.
	SerializeMips( this, Ar, Mips );
	if( bHasComp )
		SerializeMips( this, Ar, CompMips );

	// Refill algorithmic textures.
	if( (Ar.IsSaving() || Ar.IsLoading()) && bParametric )
	{
		for( INT i=0; i<Mips.Num(); i++ )
		{
			INT Size = Mips(i).USize * Mips(i).VSize;
			Mips(i).DataArray.Empty    ( Size );
			Mips(i).DataArray.AddZeroed( Size );
		}
	}

	unguard;
}
void UTexture::PostLoad()
{
	guard(UTexture::PostLoad);
	Super::PostLoad();

	// Handle post editing.
	if( !Palette )
	{
		// Make sure the palette is valid.
		Palette = new(GetOuter())UPalette;
		for( INT i=0; i<256; i++ )
			new(Palette->Colors)FColor(i,i,i,0);
	}
	if( Mips.Num() && (USize!=Mips(0).USize || VSize!=Mips(0).VSize || UBits!=Mips(0).UBits || VBits!=Mips(0).VBits) )
	{
		// The size that is drawn and the one of the picture have to be the same.
		debugf( NAME_Warning, TEXT("%s says that it has %i x %i pixels, but it has %i x %i"), GetFullName(), USize, VSize, Mips(0).USize, Mips(0).VSize );
		USize = Mips(0).USize;
		VSize = Mips(0).VSize;
		UBits = Mips(0).UBits;
		VBits = Mips(0).VBits;
	}
	UClamp = Clamp<INT>( UClamp, 0, USize );
	VClamp = Clamp<INT>( VClamp, 0, VSize );

	// Init animation.
	Accumulator = 0;
	LastUpdateTime = appSeconds();

	unguardobj;
}
void UTexture::Destroy()
{
	guard(UTexture::Destroy);
	Super::Destroy();
	unguard;
}
IMPLEMENT_CLASS(UTexture);

/*---------------------------------------------------------------------------------------
	UTexture mipmap generation.
---------------------------------------------------------------------------------------*/

//
// Initialize the texture for a given resolution, single mipmap.
//
void UTexture::Init( INT InUSize, INT InVSize )
{
	guard(UTexture::Init);
	check(!(USize & (USize-1)));
	check(!(VSize & (VSize-1)));

	// Allocate space.
	USize = UClamp = InUSize;
	VSize = VClamp = InVSize;
    UBits = appCeilLogTwo(USize);
    VBits = appCeilLogTwo(VSize);

	// Allocate first mipmap.
	Mips.Empty();
	if( Format==TEXF_RGBA8 )
		new(Mips)FMipmap(UBits,VBits, USize * VSize * 4);
	else
		new(Mips)FMipmap(UBits,VBits);
	Mips(0).Clear();

	unguardobj;
}

//
// Generate all mipmaps for a texture.  Call this after setting the texture's palette.
// Erik changed: converted to simpler 2x2 box filter with 24-bit color intermediates.
//
void UTexture::CreateMips( UBOOL FullMips, UBOOL Downsample )
{
#ifndef PLATFORM_LOW_MEMORY

	guard(UTexture::CreateMips);

	check(Palette!=NULL);
	FColor* Colors = GetColors(); 

	// Create average color.
	FPlane C(0,0,0,0);
	if( Format == TEXF_P8 )
	{
		for( INT i=0; i<Mips(0).DataArray.Num(); i++ )
			C += Colors[Mips(0).DataArray(i)].Plane();
	}
	MipZero = FColor(C/Mips(0).DataArray.Num());

	// Empty any mipmaps.
	if( Mips.Num() > 1 )
		Mips.Remove( 1, Mips.Num()-1 );

	// Allocate mipmaps.
	if( Format == TEXF_RGBA8 )
	{
		// The stored mips become S3TC; CompMips hold them as P8.
		Compress( TEXF_DXT1, FullMips );
		Decompress( TEXF_P8 );
	}
	else if( FullMips )
	{
		// Format == TEXF_P8.
		while( UBits-Mips.Num()>=0 || VBits-Mips.Num()>=0 )
		{
			INT Num = Mips.Num();
			new(Mips)FMipmap( Max(UBits-Num,0), Max(VBits-Num,0) );
		}
		if( Downsample )
		{
			// Build each mip from the next-larger mip.
			FColor* TrueSource = NULL;
			FColor* TrueDest   = NULL;		
			for( INT MipLevel=1; MipLevel<Mips.Num(); MipLevel++ )
			{
				FMipmap&  Src        = Mips(MipLevel-1);
				FMipmap&  Dest       = Mips(MipLevel  );
				INT       ThisUTile  = Src.USize;
				INT       ThisVTile  = Src.VSize;

				// Cascade down the mip sequence with truecolor source and destination textures.			
				TrueSource = TrueDest; // Last destination is current source..
				TrueDest = new(TEXT("FColor"))FColor[Src.USize * Src.VSize];
				if( !(PolyFlags & PF_Masked) )
				{
					// Source coordinate masking important for degenerate mipmap sizes.
					DWORD MaskU = (ThisUTile-1);
					DWORD MaskV = (ThisVTile-1);
					INT   UD    = (1 & MaskU);
					INT   VD    = (1 & MaskV)*ThisUTile;

					// Non-masked mipmap.
					for( INT V=0; V<Dest.VSize; V++ )
					{
						for( INT U=0; U<Dest.USize; U++)
						{
							// Get 4 pixels from a one-higher-level mipmap.
							INT TexCoord = U*2 + V*2*ThisUTile;
							FVector C(0,0,0);
							if( TrueSource )
							{	
								C += TrueSource[ TexCoord +  0 +  0 ].Plane();
								C += TrueSource[ TexCoord + UD +  0 ].Plane();
								C += TrueSource[ TexCoord +  0 + VD ].Plane();
								C += TrueSource[ TexCoord + UD + VD ].Plane();
							}
							else
							{
								C += Colors[ Src.DataArray( TexCoord +  0 +  0 ) ].Plane();
								C += Colors[ Src.DataArray( TexCoord + UD +  0 ) ].Plane();
								C += Colors[ Src.DataArray( TexCoord +  0 + VD ) ].Plane(); 
								C += Colors[ Src.DataArray( TexCoord + UD + VD ) ].Plane();
							}
							FColor MipTexel;
							TrueDest[V*Dest.USize+U] = MipTexel = FColor( C/4.0f );
							Dest.DataArray(V*Dest.USize+U) = Palette->BestMatch( MipTexel, 0 );
						}
					}
				}
				else
				{
					// Masked mipmap.
					DWORD MaskU = (ThisUTile-1);
					DWORD MaskV = (ThisVTile-1);
					for( INT V=0; V<Dest.VSize; V++ )
					{
						for( INT U=0; U<Dest.USize; U++) 
						{
							INT F = 0;
							BYTE B;
							FPlane C(0,0,0,0);
							INT TexCoord = V*2*ThisUTile + U*2;
							for( INT I=0; I<2; I++ )
							{
								for( INT J=0; J<2; J++ )
								{
									B = Src.DataArray(TexCoord + (I&MaskU) + (J&MaskV)*ThisUTile);
									if( B )
									{
										F++;
										if( TrueSource )
											C += TrueSource[TexCoord + (I&MaskU) + (J&MaskV)*ThisUTile].Plane();
										else
											C += Colors[B].Plane();
									}
								}
							}						

							// One masked texel or less becomes a non-masked texel.
							if( F >= 2 )
							{
								FColor MipTexel = TrueDest[V*Dest.USize+U] = FColor( C / F );
								Dest.DataArray(V*Dest.USize+U) = Palette->BestMatch( MipTexel, 1 );
							}
							else
							{
								TrueDest[V*Dest.USize+U] = FColor(0,0,0);
								Dest.DataArray(V*Dest.USize+U) = 0;
							}
						}
					}
				}
				if( TrueSource )
					delete TrueSource; 
			}
			if( TrueDest )
				delete TrueDest;
		}
	}
	unguardobj;
#endif
}

//
// Set the texture's MaxColor and MinColor so that the texture can be normalized
// when converting to lower color resolutions like RGB 5-5-5 for hardware
// rendering.
//
void UTexture::CreateColorRange()
{
	guard(UTexture::CreateColorRange);
	if( Palette )
	{
		MaxColor = FColor(0,0,0,0);
		FColor* Colors = GetColors();
		for( INT i=0; i<Mips.Num(); i++ )
		{
			for( INT j=0; j<Mips(i).DataArray.Num(); j++ )
			{
				FColor& Color = Colors[Mips(i).DataArray(j)];
				MaxColor.R    = ::Max(MaxColor.R, Color.R);
				MaxColor.G    = ::Max(MaxColor.G, Color.G);
				MaxColor.B    = ::Max(MaxColor.B, Color.B);
				MaxColor.A    = ::Max(MaxColor.A, Color.A);
			}
		}
	}
	else MaxColor = FColor(255,255,255,255);
	unguardobj;
}

/*---------------------------------------------------------------------------------------
	UTexture functions.
---------------------------------------------------------------------------------------*/

//
// Clear the texture.
//
void UTexture::Clear( DWORD ClearFlags )
{
	guard(UTexture::Clear);
	if( ClearFlags & TCLEAR_Bitmap )
		for( INT i=0; i<Mips.Num(); i++ )	
			Mips(i).Clear();
	unguardobj;
}

/*---------------------------------------------------------------------------------------
	UPalette implementation.
---------------------------------------------------------------------------------------*/

UPalette::UPalette()
{
	guard(UPalette::UPalette);
	unguard;
}
void UPalette::Serialize( FArchive& Ar )
{
	guard(UPalette::Serialize);
	Super::Serialize( Ar );

	Ar << Colors;
	// Any pixel can have any of them. Those that are missing are opaque: the software renderer takes a palette for one of
	// alpha values if its middle color is not, and black letters are invisible then.
	while( Ar.IsLoading() && Colors.Num()<NUM_PAL_COLORS )
		Colors.AddItem( FColor(0,0,0,255) );
	if( Ar.Ver()<66 )
		for( INT i=0; i<Colors.Num(); i++ )
			Colors(i).A = 255;

	unguard;
}
IMPLEMENT_CLASS(UPalette);

/*-----------------------------------------------------------------------------
	UPalette general functions.
-----------------------------------------------------------------------------*/

//
// Adjust a regular (imported) palette.
//
void UPalette::FixPalette()
{
	guard(UPalette::FixPalette);

	FColor TempColors[256];
	for( int i=0; i<256; i++ )
		TempColors[i] = Colors(0);

	for( int iColor=0; iColor<8; iColor++ )
	{
		int iStart = (iColor==0) ? 1 : 32*iColor;
		for( int iShade=0; iShade<28; iShade++ )
			TempColors[16 + iColor + (iShade<<3)] = Colors(iStart + iShade);

	}
	INT i;
	for( i=0; i<256; i++ )
	{
		Colors(i) = TempColors[i];
		Colors(i).A = i+0x10;
	}
	Colors(0).A=0;

	unguardobj;
}

//
// Find closest palette color matching a given RGB value.
//
BYTE UPalette::BestMatch( FColor Color, INT First )
{
	guard(UPalette::BestMatch);
	INT BestDelta         = MAXINT;
	INT BestUnscaledDelta = MAXINT;
	INT BestColor         = First;
	INT TexRed            = Color.R;
	INT TexBlue           = Color.B;
	INT TexGreen          = Color.G;
	for( INT TestColor=First; TestColor<NUM_PAL_COLORS; TestColor++ )
	{
		// By comparing unscaled green, saves about 4 out of every 5 full comparisons.
		FColor* ColorPtr   = &Colors(TestColor);
		INT     GreenDelta = Square(ColorPtr->G - TexGreen);

		// Same as comparing 8*GreenDelta with BestDelta.
		if( GreenDelta < BestUnscaledDelta )
		{
			INT Delta = 
			(
				8 * GreenDelta                     +
				4 * Square(ColorPtr->R - TexRed  ) +
				1 * Square(ColorPtr->B - TexBlue )
			);
			if( Delta < BestDelta ) 
			{
				BestColor         = TestColor;
				BestDelta         = Delta;
				BestUnscaledDelta = (Delta + 7) >> 3; 
			}
		}
	}
	return BestColor;
	unguardobj;
}

//
// Sees if this palette is a duplicate of an existing palette.
// If it is, deletes this palette and returns the existing one.
// If not, returns this palette.
//
UPalette* UPalette::ReplaceWithExisting()
{
	guard(UPalette::ReplaceWithExisting);
	for( TObjectIterator<UPalette>It; It; ++It )
	{
		if( *It!=this && It->GetOuter()==GetOuter() )
		{
			FColor* C1 = &Colors(0);
			FColor* C2 = &It->Colors(0);
			INT i;
			for( i=0; i<NUM_PAL_COLORS; i++ )
				if( *C1++ != *C2++ ) break;
			if( i == NUM_PAL_COLORS )
			{
				debugf( NAME_Log, TEXT("Replaced palette %s with %s"), GetName(), It->GetName() );
				delete this;
				return *It;
			}
		}
	}
	return this;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	DXT functions.
-----------------------------------------------------------------------------*/

// Size in bytes of a DXT1 image.
static INT SizeDXT1( INT USize, INT VSize )
{
	return ((USize+3)/4) * ((VSize+3)/4) * 8;
}

//
// Decode a DXT1 image. Transparent texels, and those the data does not reach, come out as all zeroes.
//
static void DecodeDXT1( TArray<BYTE>& Src, INT USize, INT VSize, FColor* Dest )
{
	guard(DecodeDXT1);
	INT Pos=0;
	for( INT V=0; V<VSize; V+=4 )
	{
		for( INT U=0; U<USize; U+=4, Pos+=8 )
		{
			FColor Colors[4];
			DWORD  Bits = 0xffffffff;
			for( INT i=0; i<4; i++ )
				Colors[i] = FColor(0,0,0,0);
			if( Pos+8<=Src.Num() )
			{
				INT C[2], RGB[2][3];
				for( INT i=0; i<2; i++ )
				{
					C[i]      = Src(Pos+i*2) + Src(Pos+i*2+1)*256;
					RGB[i][0] = ((C[i]>>11)&31)*255/31;
					RGB[i][1] = ((C[i]>> 5)&63)*255/63;
					RGB[i][2] = ((C[i]    )&31)*255/31;
					Colors[i] = FColor( RGB[i][0], RGB[i][1], RGB[i][2], 255 );
				}
				if( C[0]>C[1] )
				{
					Colors[2] = FColor( (2*RGB[0][0]+RGB[1][0])/3, (2*RGB[0][1]+RGB[1][1])/3, (2*RGB[0][2]+RGB[1][2])/3, 255 );
					Colors[3] = FColor( (RGB[0][0]+2*RGB[1][0])/3, (RGB[0][1]+2*RGB[1][1])/3, (RGB[0][2]+2*RGB[1][2])/3, 255 );
				}
				else Colors[2] = FColor( (RGB[0][0]+RGB[1][0])/2, (RGB[0][1]+RGB[1][1])/2, (RGB[0][2]+RGB[1][2])/2, 255 );
				Bits = Src(Pos+4) + (Src(Pos+5)<<8) + (Src(Pos+6)<<16) + ((DWORD)Src(Pos+7)<<24);
			}
			for( INT y=0; y<4; y++ )
				for( INT x=0; x<4; x++, Bits>>=2 )
					if( U+x<USize && V+y<VSize )
						Dest[(V+y)*USize+U+x] = Colors[Bits&3];
		}
	}
	unguard;
}

//
// Encode an opaque DXT1 image: each block's end points are the corners of its color range.
//
static void EncodeDXT1( const FColor* Src, INT USize, INT VSize, TArray<BYTE>& Dest )
{
	guard(EncodeDXT1);
	INT Pos=0;
	for( INT V=0; V<VSize; V+=4 )
	{
		for( INT U=0; U<USize; U+=4, Pos+=8 )
		{
			// Get the block, repeating the last column and row of an image that is smaller.
			INT Texels[16][3], Lo[3]={255,255,255}, Hi[3]={0,0,0};
			for( INT i=0; i<16; i++ )
			{
				const FColor& Texel = Src[ Min(V+i/4,VSize-1)*USize + Min(U+(i&3),USize-1) ];
				Texels[i][0]=Texel.R; Texels[i][1]=Texel.G; Texels[i][2]=Texel.B;
				for( INT j=0; j<3; j++ )
				{
					Lo[j] = Min( Lo[j], Texels[i][j] );
					Hi[j] = Max( Hi[j], Texels[i][j] );
				}
			}

			// The upper end point has the larger value, which selects the opaque four color mode.
			INT   C0   = ((Hi[0]*31+127)/255<<11) + ((Hi[1]*63+127)/255<<5) + (Hi[2]*31+127)/255;
			INT   C1   = ((Lo[0]*31+127)/255<<11) + ((Lo[1]*63+127)/255<<5) + (Lo[2]*31+127)/255;
			DWORD Bits = 0;
			if( C0!=C1 )
			{
				static const INT Weights[4]={3,0,2,1};
				for( INT i=0; i<16; i++ )
				{
					INT Best=0, BestDelta=MAXINT;
					for( INT k=0; k<4; k++ )
					{
						INT Delta=0;
						for( INT j=0; j<3; j++ )
							Delta += Square( (Hi[j]*Weights[k]+Lo[j]*(3-Weights[k]))/3 - Texels[i][j] );
						if( Delta<BestDelta )
						{
							BestDelta = Delta;
							Best      = k;
						}
					}
					Bits |= (DWORD)Best << (i*2);
				}
			}
			Dest(Pos+0) = C0; Dest(Pos+1) = C0>>8;
			Dest(Pos+2) = C1; Dest(Pos+3) = C1>>8;
			for( INT i=0; i<4; i++ )
				Dest(Pos+4+i) = (BYTE)(Bits>>(i*8));
		}
	}
	unguard;
}

// A set of texels, and the color component that varies most in it.
struct FColorBox
{
	INT First, Num, Part, Lo, Range;
	static BYTE Get( const FColor& C, INT Part )
	{
		return Part==0 ? C.R : Part==1 ? C.G : C.B;
	}
	void Set( TArray<FColor>& Texels, INT InFirst, INT InNum )
	{
		First=InFirst; Num=InNum; Part=0; Lo=0; Range=-1;
		for( INT k=0; k<3; k++ )
		{
			INT Min=255, Max=0;
			for( INT i=First; i<First+Num; i++ )
			{
				INT V = Get( Texels(i), k );
				if( V<Min ) Min = V;
				if( V>Max ) Max = V;
			}
			if( Max-Min>Range )
			{
				Part=k; Lo=Min; Range=Max-Min;
			}
		}
	}
};

//
// Fill a palette's entries 1-255 with colors that represent the image, by median cut. Entry 0 is left for
// transparent texels.
//
static void MakePalette( UPalette* Palette, const TArray<FColor>& Image )
{
	guard(MakePalette);
	FColorBox Boxes[NUM_PAL_COLORS-1];
	INT NumBoxes=0;

	Palette->Colors.Empty( NUM_PAL_COLORS );
	for( INT i=0; i<NUM_PAL_COLORS; i++ )
		new(Palette->Colors)FColor( 0, 0, 0, i ? 255 : 0 );

	TArray<FColor> Texels;
	for( INT i=0; i<Image.Num(); i++ )
		if( Image(i).A )
			Texels.AddItem( Image(i) );
	if( !Texels.Num() )
		return;

	Boxes[NumBoxes++].Set( Texels, 0, Texels.Num() );
	while( NumBoxes<ARRAY_COUNT(Boxes) )
	{
		INT Widest=0;
		for( INT i=1; i<NumBoxes; i++ )
			if( Boxes[i].Range>Boxes[Widest].Range )
				Widest = i;
		FColorBox Box = Boxes[Widest];
		if( Box.Range==0 )
			break;

		// Split it at the median, with a texel at least on either side.
		INT Counts[256];
		appMemzero( Counts, sizeof(Counts) );
		for( INT i=Box.First; i<Box.First+Box.Num; i++ )
			Counts[FColorBox::Get(Texels(i),Box.Part)]++;
		INT Split=Box.Lo, Below=Counts[Split];
		while( Split<Box.Lo+Box.Range-1 && Below<Box.Num/2 )
			Below += Counts[++Split];
		INT Next=Box.First;
		for( INT i=Box.First; i<Box.First+Box.Num; i++ )
			if( FColorBox::Get(Texels(i),Box.Part)<=Split )
				Exchange( Texels(Next++), Texels(i) );
		Boxes[Widest    ].Set( Texels, Box.First, Next-Box.First );
		Boxes[NumBoxes++].Set( Texels, Next, Box.First+Box.Num-Next );
	}

	// Each box gives its average color.
	for( INT i=0; i<NumBoxes; i++ )
	{
		DOUBLE R=0, G=0, B=0;
		for( INT j=Boxes[i].First; j<Boxes[i].First+Boxes[i].Num; j++ )
		{
			R += Texels(j).R;
			G += Texels(j).G;
			B += Texels(j).B;
		}
		Palette->Colors(i+1) = FColor( (BYTE)(R/Boxes[i].Num), (BYTE)(G/Boxes[i].Num), (BYTE)(B/Boxes[i].Num), 255 );
	}
	unguard;
}

//
// Compress the texture, with mip-levels if required. RGBA8 mips are replaced by the S3TC ones; P8 mips stay and
// CompMips get the S3TC copy.
//
UBOOL UTexture::Compress( ETextureFormat InFormat, UBOOL Mipmap )
{
	guard(UTexture::Compress);
	if( InFormat!=TEXF_DXT1 || (Format!=TEXF_RGBA8 && Format!=TEXF_P8) )
		return 0;

	// Get the top mipmap.
	TArray<FColor> Buffer( USize*VSize );
	if( Format==TEXF_RGBA8 )
	{
		GWarn->Logf( TEXT("Texture %s is compressed 24-bit S3TC (is this desired?)"), GetFullName() );
		check(Mips(0).DataArray.Num()>=USize*VSize*4);
		for( INT i=0; i<USize*VSize; i++ )
		{
			BYTE* Src = &Mips(0).DataArray(i*4);
			Buffer(i) = FColor( Src[2], Src[1], Src[0], 255 );
		}
	}
	else for( INT i=0; i<USize*VSize; i++ )
		Buffer(i) = Palette->Colors( Mips(0).DataArray(i) );

	// Encode it and the images filtered down from it.
	TArray<FMipmap>& Dest = Format==TEXF_RGBA8 ? Mips : CompMips;
	Dest.Empty();
	for( INT Width=USize, Height=VSize; ; )
	{
		INT Num = Dest.Num();
		new(Dest)FMipmap( Max(UBits-Num,0), Max(VBits-Num,0), SizeDXT1(Width,Height) );
		EncodeDXT1( &Buffer(0), Width, Height, Dest(Num).DataArray );
		if( !Mipmap || (Width<=1 && Height<=1) )
			break;
		INT Out=0;
		for( INT y=0; y<Height; y+=2 )
		{
			for( INT x=0; x<Width; x+=2 )
			{
				INT x1=Min(x+1,Width-1), y1=Min(y+1,Height-1);
				FColor A=Buffer(y*Width+x), B=Buffer(y*Width+x1), C=Buffer(y1*Width+x), D=Buffer(y1*Width+x1);
				Buffer(Out++) = FColor( (A.R+B.R+C.R+D.R+2)/4, (A.G+B.G+C.G+D.G+2)/4, (A.B+B.B+C.B+D.B+2)/4, 255 );
			}
		}
		Width  = (Width +1)/2;
		Height = (Height+1)/2;
	}
	if( Format==TEXF_RGBA8 )
		Format = TEXF_DXT1;
	else
		CompFormat = TEXF_DXT1;
	return 1;
	unguardobj;
}

//
// Make CompMips hold the stored S3TC mips in another format.
//
UBOOL UTexture::Decompress( ETextureFormat InFormat )
{
	guard(UTexture::Decompress);
	if( CompMips.Num() && CompFormat==InFormat )
		return 1;
	if( Format!=TEXF_DXT1 || (InFormat!=TEXF_P8 && InFormat!=TEXF_RGBA8) )
		return 0;

	// The palette made from the top mipmap serves them all. Its index for a color, by the color's upper bits:
	TArray<INT> Indices;
	if( InFormat==TEXF_P8 )
	{
		Indices.Add( 65536 );
		for( INT i=0; i<Indices.Num(); i++ )
			Indices(i) = INDEX_NONE;
	}
	CompMips.Empty();
	for( INT i=0; i<Mips.Num(); i++ )
	{
		Mips(i).DataArray.Load();
		INT Num = Mips(i).USize * Mips(i).VSize;
		TArray<FColor> Image( Num );
		DecodeDXT1( Mips(i).DataArray, Mips(i).USize, Mips(i).VSize, &Image(0) );
		new(CompMips)FMipmap( Mips(i).UBits, Mips(i).VBits, InFormat==TEXF_P8 ? Num : Num*4 );
		TArray<BYTE>& Dest = CompMips(i).DataArray;
		if( InFormat==TEXF_P8 )
		{
			if( i==0 )
			{
				Palette = new(GetOuter())UPalette;
				MakePalette( Palette, Image );
			}
			for( INT j=0; j<Num; j++ )
			{
				const FColor& C = Image(j);
				INT& Index = Indices( ((C.R>>3)<<11) + ((C.G>>2)<<5) + (C.B>>3) );
				if( C.A && Index==INDEX_NONE )
					Index = Palette->BestMatch( C, 1 );
				Dest(j) = C.A ? Index : 0;
			}
		}
		else for( INT j=0; j<Num; j++ )
		{
			Dest(j*4+0) = Image(j).B;
			Dest(j*4+1) = Image(j).G;
			Dest(j*4+2) = Image(j).R;
			Dest(j*4+3) = Image(j).A;
		}
	}
	CompFormat = InFormat;
	return 1;
	unguardobj;
}

/*-----------------------------------------------------------------------------
	FTextureInfo.
-----------------------------------------------------------------------------*/

void FTextureInfo::Load()
{
	if( Texture && !bParametric )
	{
		guard(FTextureInfo::Load);
		for( INT i=0; i<NumMips; i++ )
		{
			FMipmap* Mip = (FMipmap*)Mips[i];
			check(Mip);
			LoadMip( *Mip, Format );
			Mip->DataPtr = &Mip->DataArray(0);
		}
		unguard;
	}
}
void FTextureInfo::Unload()
{
	if( Texture && !bParametric )
	{
		guard(FTextureInfo::Unload);
		for( INT i=0; i<NumMips; i++ )
		{
			FMipmap* Mip = (FMipmap*)Mips[i];
			Mip->DataArray.Unload();
		}
		unguard;
	}
}
void FTextureInfo::CacheMaxColor()
{
	if( Format==TEXF_RGBA7 && GET_COLOR_DWORD(*MaxColor)==0xffffffff )
	{
		DWORD* Tmp = (DWORD*)Mips[0]->DataPtr;
		DWORD  Max = 0x01010101;
		for( INT i=0; i<VClamp; i++ )
		{
			for( INT j=0; j<UClamp; j++ )
			{
				DWORD Flow = (Max - *Tmp) & 0x80808080;
				if( Flow )
				{
					DWORD MaxMask = Flow - (Flow >> 7);
					Max = (*Tmp & MaxMask) | (Max & (0x7f7f7f7f - MaxMask)) ;
				}
				Tmp++;
			}
			Tmp += USize - UClamp;
		}
		check(!(Max&0x80808080));
		GET_COLOR_DWORD(*MaxColor) = Max;
		*MaxColor = FColor(MaxColor->B*2,MaxColor->G*2,MaxColor->R*2,255);
	}
}

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/
