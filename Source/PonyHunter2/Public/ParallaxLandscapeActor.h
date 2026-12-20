// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "ParallaxLandscapeActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UProceduralMeshComponent;
class UTexture2D;

/** The painted layers of the countryside, from farthest to nearest. The field's plants and trees are drawn apart, between FieldGround and FrontTrees. */
UENUM(BlueprintType)
enum class ECountryLayer : uint8
{
	Sky,
	Clouds,
	Mountains,
	FarHills,
	/** Bare ground of the field, under its grass, plants, bushes and trees. */
	FieldGround UMETA(DisplayName = "Field Ground"),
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
	 * change the layer's size on screen, nor which horses it covers.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Parallax")
	float DepthBehindPlane = 100.f;
};

/**
 * Procedurally painted 2D countryside that scrolls with parallax: a backdrop of layers (sky, clouds, mountains, hills),
 * then a field of grass, plants, bushes and trees, each scrolling at the speed of the ground under its foot, then a few
 * big trees in front of the camera. The horse rows are drawn among the field's things: each row covers what stands
 * behind its hooves and is covered by what stands in front of them.
 *
 * The actor's location marks the gameplay plane (where the horses run). Everything is drawn on camera-facing quads set
 * behind or in front of that plane and sized so the view is always filled, whatever the camera, field of view or
 * aspect ratio. The art is generated at BeginPlay, so no texture assets are needed.
 */
UCLASS()
class PONYHUNTER2_API AParallaxLandscapeActor : public AActor
{
	GENERATED_BODY()

public:
	AParallaxLandscapeActor();

	virtual void Tick(float DeltaSeconds) override;

	/**
	 * Scrolling speed, in plane units per second, of a layer whose ParallaxFactor is 1. Positive moves the scenery towards
	 * the left of the screen. The field's things move at a fraction of it that grows with their nearness.
	 */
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
	 * Translucent sort priority of the farthest layer. Everything nearer is drawn with higher values, leaving
	 * LayerSortStep values for the horses of each row. The engine clamps sort priorities to 16 bits (-32768 to 32767),
	 * so the front trees must stay below 32767, where the crosshair ends up.
	 */
	UPROPERTY(EditAnywhere, Category = "Parallax")
	int32 BaseSortPriority = -32000;

	/** Room left for the horses of a row: about 3000 horses before their order starts over. */
	static constexpr int32 LayerSortStep = 6000;

	/** Translucent sort priority of a layer. */
	int32 GetLayerSortPriority(ECountryLayer Layer) const;

	/**
	 * Translucent sort priority for a horse of the given row (0 is the nearest); the horse uses it and the next
	 * value. HorseIndex counts the horses as they spawn, so newer horses draw over older ones in the same row.
	 */
	int32 GetHorseSortPriority(int32 Row, int32 HorseIndex) const;

	/** Where a ray (a shot) meets the gameplay plane, in plane units (X right, Z up). False if it runs along the plane. */
	bool RayToPlane(const FVector& Start, const FVector& Direction, FVector2D& OutPlanePoint) const;

	/** A world position in plane units. */
	FVector2D WorldToPlane(const FVector& World) const;

	/**
	 * True if a bush or tree standing nearer than the ground at height GroundZ is opaque at the plane point: there it
	 * hides, and stops shots at, whatever walks on that ground.
	 */
	bool IsCoveredAt(const FVector2D& PlanePoint, float GroundZ) const;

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

	/** One of the field's things, as drawn: plane units around its foot, and its picture's corners in its page. */
	struct FFieldThing
	{
		float X = 0.f;
		float Parallax = 0.f;
		float Left = 0.f;
		float Right = 0.f;
		float Top = 0.f;
		float Bottom = 0.f;
		FVector2D UVTopLeft = FVector2D::ZeroVector;
		FVector2D UVBottomRight = FVector2D::ZeroVector;
		/** Height of its foot, its atlas page, and whether it is big enough to stop a shot. */
		float BaseZ = 0.f;
		int32 Page = 0;
		bool bCover = false;
	};

	/** Consecutive things, far to near, drawn from the same page by one mesh between the same two horse rows. */
	struct FFieldRun
	{
		int32 First = 0;
		int32 End = 0;
		bool bSectionCreated = false;
	};

	TArray<FLayerState> LayerStates;

	/** Sort priority of each layer, by ECountryLayer, and of the first horse slot of each row (nearest row first). */
	TArray<int32> LayerPriorities;
	TArray<int32> RowPriorities;

	TArray<FFieldThing> FieldThings;
	TArray<FFieldRun> FieldRuns;

	/** How far the scenery has scrolled at ScrollSpeed, in plane units. */
	double Travel = 0.0;

	/** Where each atlas page is opaque, one byte per CoverCell x CoverCell texels, for the shots. */
	static constexpr int32 CoverCellShift = 2;
	TArray<TArray<uint8>> CoverMasks;
	int32 CoverMaskWidth = 0;
	TArray<int32> CoverMaskHeights;

	/** The gameplay plane as last laid out: its origin and the camera's axes. */
	FVector PlaneOrigin = FVector::ZeroVector;
	FVector PlaneRight = FVector(1.0, 0.0, 0.0);
	FVector PlaneUp = FVector(0.0, 0.0, 1.0);
	FVector PlaneForward = FVector(0.0, 1.0, 0.0);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> LayerMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> LayerTextures;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> LayerMaterials;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UProceduralMeshComponent>> FieldMeshes;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> FieldTextures;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> FieldMaterials;

	void BuildLayers();
	void UpdateLayerQuads();

	/** Makes a mesh component drawn with the given material at the given sort priority, its vertices in world space. */
	UProceduralMeshComponent* MakeMesh(const FString& Name, UMaterialInstanceDynamic* Material, int32 SortPriority);
};
