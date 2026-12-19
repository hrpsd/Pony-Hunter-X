// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"

#include "HorseHitMasks.generated.h"

class UPaperFlipbook;
class UPaperFlipbookComponent;
class UPaperSprite;

/** Where one sprite is opaque, as a grid of bits laid out in the sprite's own space (X right, Z up). */
USTRUCT()
struct FSpriteHitMask
{
	GENERATED_BODY()

	/** Sprite-space position (X, Z) of the lower-left corner of the grid, in Unreal units. */
	UPROPERTY(VisibleAnywhere, Category = "Hit Mask")
	FVector2f Origin = FVector2f::ZeroVector;

	/** Width and height of one cell, in Unreal units. */
	UPROPERTY(VisibleAnywhere, Category = "Hit Mask")
	float CellSize = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Hit Mask")
	int32 Width = 0;

	UPROPERTY(VisibleAnywhere, Category = "Hit Mask")
	int32 Height = 0;

	/** One bit per cell, row by row from the bottom, set where the sprite is opaque. */
	UPROPERTY()
	TArray<uint8> Bits;

	/** True if the sprite-space point (X, Z) falls on an opaque cell. */
	bool IsSolid(FVector2f SpritePoint) const;
};

/**
 * Pixel-accurate hit testing for the horses: for each sprite of the listed flipbooks, a mask of where it is opaque.
 *
 * The masks are baked in the editor from the sprites' source textures (Rebuild), since the game cannot read the
 * compressed textures back from the GPU. Click Rebuild again whenever the horse art changes. The sprites are held
 * as soft references, so loading this asset does not load the horse textures.
 */
UCLASS(BlueprintType)
class PONYHUNTER2_API UHorseHitMasks : public UDataAsset
{
	GENERATED_BODY()

public:
	/** The flipbooks whose sprites get a mask. */
	UPROPERTY(EditAnywhere, Category = "Hit Mask")
	TArray<TSoftObjectPtr<UPaperFlipbook>> Flipbooks;

	/** Size of one mask cell, in source texture pixels. */
	UPROPERTY(EditAnywhere, Category = "Hit Mask", meta = (ClampMin = "1", ClampMax = "64"))
	int32 CellPixels = 4;

	/** A cell is opaque when any of its pixels has at least this alpha. */
	UPROPERTY(EditAnywhere, Category = "Hit Mask", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float AlphaThreshold = 0.5f;

	/** The baked masks, one per sprite. */
	UPROPERTY(VisibleAnywhere, Category = "Hit Mask")
	TMap<TSoftObjectPtr<UPaperSprite>, FSpriteHitMask> Masks;

	/**
	 * True if the ray from Start along Direction crosses an opaque pixel of the frame the component shows now.
	 * A sprite without a mask counts as solid over its whole bounding box.
	 */
	UFUNCTION(BlueprintCallable, Category = "Hit Mask")
	bool HitsOpaquePixel(UPaperFlipbookComponent* Component, FVector Start, FVector Direction) const;

	/** Bakes the masks again from the flipbooks' sprites. Editor only; does nothing in a packaged game. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Hit Mask")
	void Rebuild();
};
