// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ParallaxLandscapeActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UTexture2D;

/** The painted layers of the countryside, from farthest to nearest. */
UENUM(BlueprintType)
enum class ECountryLayer : uint8
{
	Sky,
	Clouds,
	Mountains,
	FarHills,
	Farmland,
	Meadow,
	Foreground,
	/** Large varied trees right in front of the camera, drawn over the horses. */
	FrontTrees UMETA(DisplayName = "Front Trees")
};

USTRUCT(BlueprintType)
struct FCountryParallaxLayer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	ECountryLayer Layer = ECountryLayer::Sky;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	bool bEnabled = true;

	/** Fraction of ScrollSpeed this layer moves at: 0 stays still, 1 moves at the full speed, above 1 for layers in front of the action. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax", meta = (ClampMin = "0"))
	float ParallaxFactor = 0.f;

	/** Extra movement in plane units per second that ignores ScrollSpeed, e.g. wind pushing clouds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	float Drift = 0.f;

	/**
	 * Distance behind the gameplay plane, along the camera's view. Negative puts the layer in front of the plane,
	 * where it is drawn over the horses (see FrontSortPriority). Does not change the layer's size on screen.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	float DepthBehindPlane = 100.f;
};

/**
 * Procedurally painted 2D countryside that scrolls slowly with parallax: a backdrop behind the gameplay plane
 * and a layer of large trees in front of it.
 *
 * The actor's location marks the gameplay plane (where the horses run). Each layer is a camera-facing
 * quad set behind or in front of that plane and scaled so it always fills the view, whatever the camera,
 * field of view or aspect ratio. The layer art is generated at BeginPlay, so no texture assets are needed.
 */
UCLASS()
class PONYHUNTER2_API AParallaxLandscapeActor : public AActor
{
	GENERATED_BODY()

public:
	AParallaxLandscapeActor();

	virtual void Tick(float DeltaSeconds) override;

	/** Scrolling speed, in plane units per second, of a layer whose ParallaxFactor is 1. Positive moves the scenery towards the left of the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	float ScrollSpeed = 50.f;

	/** Seed of the painted landscape. Each seed gives a different countryside. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	int32 Seed = 1987;

	/** Paint a new countryside every time play starts instead of using Seed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	bool bRandomizeSeed = false;

	UPROPERTY(EditAnywhere, Category = "Parallax")
	TArray<FCountryParallaxLayer> LandscapeLayers;

	/** Unlit translucent material used to draw the layers. Its texture parameter must be named "SpriteTexture" (any Paper2D sprite material works). */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	TObjectPtr<UMaterialInterface> LayerMaterial;

	/** Translucent sort priority of the farthest layer behind the gameplay plane; nearer layers count up from it. Must stay below the horses' priorities. */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	int32 BaseSortPriority = -100;

	/**
	 * Translucent sort priority of the layers in front of the gameplay plane (negative DepthBehindPlane).
	 * Must stay above the horses' priorities, which count up as horses spawn, and below the crosshair's (1,000,000).
	 */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	int32 FrontSortPriority = 900000;

protected:
	virtual void BeginPlay() override;

private:
	struct FLayerState
	{
		ECountryLayer Layer = ECountryLayer::Sky;
		float ParallaxFactor = 0.f;
		float Drift = 0.f;
		float DepthBehindPlane = 100.f;
		float Offset = 0.f;
		bool bSectionCreated = false;
	};

	TArray<FLayerState> LayerStates;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> LayerMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> LayerTextures;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LayerMaterials;

	void BuildLayers();
	void UpdateLayerQuads();
};
