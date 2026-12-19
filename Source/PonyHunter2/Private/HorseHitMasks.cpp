// Copyright Sylvain Michel René Nowé 2026

#include "HorseHitMasks.h"

#include "Paper2DModule.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "PaperSprite.h"

#if WITH_EDITOR
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "Misc/ScopedSlowTask.h"
#endif

bool FSpriteHitMask::IsSolid(FVector2f SpritePoint) const
{
	if (CellSize <= 0.f)
	{
		return false;
	}
	const int32 X = FMath::FloorToInt32((SpritePoint.X - Origin.X) / CellSize);
	const int32 Y = FMath::FloorToInt32((SpritePoint.Y - Origin.Y) / CellSize);
	if (X < 0 || Y < 0 || X >= Width || Y >= Height)
	{
		return false;
	}
	const int32 Index = Y * Width + X;
	return Bits.IsValidIndex(Index >> 3) && ((Bits[Index >> 3] >> (Index & 7)) & 1) != 0;
}

bool UHorseHitMasks::HitsOpaquePixel(UPaperFlipbookComponent* Component, FVector Start, FVector Direction) const
{
	if (!Component || !Component->IsVisible())
	{
		return false;
	}
	const UPaperFlipbook* Flipbook = Component->GetFlipbook();
	UPaperSprite* Sprite = Flipbook ? Flipbook->GetSpriteAtTime(Component->GetPlaybackPosition()) : nullptr;
	if (!Sprite)
	{
		return false;
	}

	// Follow the ray into the component's own space, where the sprite lies flat in the plane of PaperAxisX and
	// PaperAxisY. The component transform already holds the horse's scale, its left/right flip and any spin.
	const FTransform& ToWorld = Component->GetComponentTransform();
	const FVector LocalStart = ToWorld.InverseTransformPosition(Start);
	const FVector LocalDirection = ToWorld.InverseTransformVector(Direction);
	const double Approach = LocalDirection | PaperAxisZ;
	if (FMath::IsNearlyZero(Approach))
	{
		return false; // seen edge-on
	}
	const double Distance = -(LocalStart | PaperAxisZ) / Approach;
	if (Distance < 0.0)
	{
		return false; // behind the shot
	}
	const FVector LocalHit = LocalStart + LocalDirection * Distance;
	const FVector2f SpritePoint(LocalHit | PaperAxisX, LocalHit | PaperAxisY);

	if (const FSpriteHitMask* Mask = Masks.Find(TSoftObjectPtr<UPaperSprite>(Sprite)))
	{
		return Mask->IsSolid(SpritePoint);
	}

	// No mask (the art changed since the last Rebuild): treat the sprite's whole bounding box as solid.
	UE_LOG(LogTemp, Warning, TEXT("%s has no hit mask for %s; rebuild it. Using the sprite's bounds."), *GetName(), *Sprite->GetName());
	const FBox Box = Sprite->GetRenderBounds().GetBox();
	FBox2f Bounds(ForceInit);
	Bounds += FVector2f(Box.Min | PaperAxisX, Box.Min | PaperAxisY);
	Bounds += FVector2f(Box.Max | PaperAxisX, Box.Max | PaperAxisY);
	return Bounds.IsInside(SpritePoint);
}

#if WITH_EDITOR

namespace
{
	/** Bakes where Sprite is opaque into OutMask, sampling its source texture. False if the texture can't be read. */
	bool BakeSpriteMask(const UPaperSprite& Sprite, int32 CellPixels, float AlphaThreshold, FSpriteHitMask& OutMask)
	{
		UTexture2D* Texture = Sprite.GetSourceTexture();
		if (!Texture || !Texture->Source.IsValid())
		{
			return false;
		}
		FImage SourceImage, Image;
		if (!Texture->Source.GetMipImage(SourceImage, 0, 0, 0))
		{
			return false;
		}
		SourceImage.CopyTo(Image, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		const TArrayView64<FColor> Pixels = Image.AsBGRA8();

		// The sprite's rectangle in the source texture, in pixels.
		const FVector2D SourceUV = Sprite.GetSourceUV();
		const FVector2D SourceSize = Sprite.GetSourceSize();
		const int32 MinX = FMath::Clamp(FMath::FloorToInt32(SourceUV.X), 0, Image.SizeX);
		const int32 MinY = FMath::Clamp(FMath::FloorToInt32(SourceUV.Y), 0, Image.SizeY);
		const int32 MaxX = FMath::Clamp(FMath::CeilToInt32(SourceUV.X + SourceSize.X), MinX, Image.SizeX);
		const int32 MaxY = FMath::Clamp(FMath::CeilToInt32(SourceUV.Y + SourceSize.Y), MinY, Image.SizeY);
		if (MaxX <= MinX || MaxY <= MinY)
		{
			return false;
		}

		// Texture pixels to sprite space is affine (pivot offset, Y flip, maybe a 90 degree turn for packed atlases):
		// sample it at three points with Paper2D's own conversion, the one it uses to place the sprite's vertices.
		const double UnitsPerPixel = 1.0 / Sprite.GetPixelsPerUnrealUnit();
		const FVector2D Base = Sprite.ConvertTextureSpaceToPivotSpace(FVector2D::ZeroVector) * UnitsPerPixel;
		const FVector2D StepX = Sprite.ConvertTextureSpaceToPivotSpace(FVector2D(1.0, 0.0)) * UnitsPerPixel - Base;
		const FVector2D StepY = Sprite.ConvertTextureSpaceToPivotSpace(FVector2D(0.0, 1.0)) * UnitsPerPixel - Base;
		auto ToSprite = [&](double U, double V) { return Base + StepX * U + StepY * V; };

		FBox2D Bounds(ForceInit);
		Bounds += ToSprite(MinX, MinY);
		Bounds += ToSprite(MaxX, MinY);
		Bounds += ToSprite(MinX, MaxY);
		Bounds += ToSprite(MaxX, MaxY);

		const double CellSize = CellPixels * UnitsPerPixel;
		OutMask.Origin = FVector2f(Bounds.Min);
		OutMask.CellSize = static_cast<float>(CellSize);
		OutMask.Width = FMath::Max(1, FMath::CeilToInt32(Bounds.GetSize().X / CellSize - 1e-6));
		OutMask.Height = FMath::Max(1, FMath::CeilToInt32(Bounds.GetSize().Y / CellSize - 1e-6));
		OutMask.Bits.Reset();
		OutMask.Bits.SetNumZeroed((OutMask.Width * OutMask.Height + 7) / 8);

		// Mark the cell under the centre of every opaque pixel.
		const uint8 MinAlpha = static_cast<uint8>(FMath::Clamp(FMath::CeilToInt32(AlphaThreshold * 255.f), 1, 255));
		for (int32 Y = MinY; Y < MaxY; ++Y)
		{
			const FColor* Row = &Pixels[static_cast<int64>(Y) * Image.SizeX];
			for (int32 X = MinX; X < MaxX; ++X)
			{
				if (Row[X].A < MinAlpha)
				{
					continue;
				}
				const FVector2D Cell = (ToSprite(X + 0.5, Y + 0.5) - Bounds.Min) / CellSize;
				const int32 CellX = FMath::Clamp(FMath::FloorToInt32(Cell.X), 0, OutMask.Width - 1);
				const int32 CellY = FMath::Clamp(FMath::FloorToInt32(Cell.Y), 0, OutMask.Height - 1);
				const int32 Index = CellY * OutMask.Width + CellX;
				OutMask.Bits[Index >> 3] |= static_cast<uint8>(1 << (Index & 7));
			}
		}
		return true;
	}
}

void UHorseHitMasks::Rebuild()
{
	TSet<UPaperSprite*> Sprites;
	for (const TSoftObjectPtr<UPaperFlipbook>& FlipbookRef : Flipbooks)
	{
		if (const UPaperFlipbook* Flipbook = FlipbookRef.LoadSynchronous())
		{
			for (int32 Frame = 0; Frame < Flipbook->GetNumKeyFrames(); ++Frame)
			{
				if (UPaperSprite* Sprite = Flipbook->GetKeyFrameChecked(Frame).Sprite)
				{
					Sprites.Add(Sprite);
				}
			}
		}
	}

	Modify();
	Masks.Reset();
	int32 Failed = 0;
	int64 Bytes = 0;
	{
		FScopedSlowTask Progress(Sprites.Num(), NSLOCTEXT("HorseHitMasks", "Rebuild", "Baking the horse hit masks"));
		Progress.MakeDialog();
		for (UPaperSprite* Sprite : Sprites)
		{
			Progress.EnterProgressFrame();
			FSpriteHitMask Mask;
			if (BakeSpriteMask(*Sprite, CellPixels, AlphaThreshold, Mask))
			{
				Bytes += Mask.Bits.Num();
				Masks.Add(Sprite, MoveTemp(Mask));
			}
			else
			{
				++Failed;
				UE_LOG(LogTemp, Warning, TEXT("%s: can't read the source texture of %s"), *GetName(), *Sprite->GetPathName());
			}
		}
	}
	MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("%s: baked %d sprite masks from %d flipbooks (%d failed), %lld KB"),
		*GetName(), Masks.Num(), Flipbooks.Num(), Failed, Bytes / 1024);
}

#else

void UHorseHitMasks::Rebuild()
{
}

#endif
