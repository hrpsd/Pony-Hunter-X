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
	/** Far wood. */
	Farmland,
	/** Woodland slope. */
	Meadow,
	/** Wooded crest just below the second horse row from the top. */
	Woods,
	/** Grove of bigger trees just below the second horse row from the bottom. */
	Grove,
	/** Grassy strip just below the bottom horse row. */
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
	 * Distance behind the gameplay plane, along the camera's view; negative puts the layer in front of it. Does not
	 * change the layer's size on screen, nor which horses it covers: that is set by HorseRowLayers.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	float DepthBehindPlane = 100.f;
};

/**
 * Procedurally painted 2D countryside that scrolls slowly with parallax. The horse rows are drawn between its
 * layers: each row covers the layer it walks on and is covered by the nearer ones (see HorseRowLayers).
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

	/**
	 * For each horse row, nearest row first, the layer that row walks in front of. The row is drawn over that
	 * layer and the farther ones, and under every nearer layer. Rows past the end of the list use its last entry.
	 */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	TArray<ECountryLayer> HorseRowLayers;

	/**
	 * Translucent sort priority of the farthest layer. Each nearer layer is LayerSortStep higher, leaving room for
	 * the horses of a row between two layers. The engine clamps sort priorities to 16 bits (-32768 to 32767), so
	 * the nearest layer must stay below 32767, where the crosshair ends up.
	 */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	int32 BaseSortPriority = -30000;

	/** Room between two layers: about 3000 horses of a row before their order starts over. */
	static constexpr int32 LayerSortStep = 6000;

	/** Translucent sort priority of a layer. */
	int32 GetLayerSortPriority(ECountryLayer Layer) const;

	/**
	 * Translucent sort priority for a horse of the given row (0 is the nearest); the horse uses it and the next
	 * value. HorseIndex counts the horses as they spawn, so newer horses draw over older ones in the same row.
	 */
	int32 GetHorseSortPriority(int32 Row, int32 HorseIndex) const;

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
