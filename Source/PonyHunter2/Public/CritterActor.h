// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "HitSpin.h"

#include "CritterActor.generated.h"

class AParallaxLandscapeActor;
class UPaperFlipbook;
class UPaperFlipbookComponent;

/** One kind of passer-by: its flipbook, and how it crosses the field. Sizes and speeds are in plane units at scale 1, as the horses'. */
USTRUCT()
struct FCritterKind
{
	GENERATED_BODY()

	/** Its sprites have their pivot at the bottom centre, on the ground. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	TObjectPtr<UPaperFlipbook> Flipbook;

	/** Height of the picture; a horse is 980. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	float Height = 400.f;

	/** Speed on the ground where a horse walks at its base speed, 150. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	float Speed = 150.f;

	/** Points for hitting it on the nearest row; the row and the combo multiply them. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	int32 Points = 100;

	/** The art looks to the right; it is mirrored to go the other way. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	bool bFacesRight = false;

	/** The horse rows it may cross on, 0 being the nearest. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	FIntPoint Rows = FIntPoint(0, 4);

	/** How high it flies over the ground (min, max); 0 for what walks. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	FVector2D Altitude = FVector2D::ZeroVector;

	/** How far it drifts up and down as it flies. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	float Bob = 0.f;

	/** Height of the hop it makes on each loop of its flipbook, and the point of the loop, from 0 to 1, where it lands. */
	UPROPERTY(EditAnywhere, Category = "Critter")
	float Hop = 0.f;

	UPROPERTY(EditAnywhere, Category = "Critter")
	float HopLanding = 0.f;
};

/**
 * A passer-by that crosses the field once, among the scenery of a horse row, and goes when it is out of view.
 * It can be shot for points, and spins away like the horses.
 */
UCLASS()
class PONYHUNTER2_API ACritterActor : public AActor
{
	GENERATED_BODY()

public:
	ACritterActor();

	virtual void Tick(float DeltaSeconds) override;

	/** Sends it across on a row, to the right if bGoRight. SortIndex orders it among the row's horses. */
	void Cross(const FCritterKind& InKind, int32 Row, bool bGoRight, AParallaxLandscapeActor* Landscape, int32 SortIndex);

	/** Stops it and spins it about the vertical axis until it is gone. */
	void Hit();

	/** Not hit yet. */
	bool IsLive() const { return bLive; }
	int32 GetRow() const { return RowIndex; }
	int32 GetPoints() const { return Kind.Points; }
	/** Height of the ground it goes over: in front of this, scenery covers it. */
	float GetGroundZ() const;
	UPaperFlipbookComponent* GetFlipbook() const { return Flipbook; }

private:
	UPROPERTY(VisibleAnywhere, Category = "Critter")
	TObjectPtr<UPaperFlipbookComponent> Flipbook;

	UPROPERTY(Transient)
	FCritterKind Kind;

	bool bLive = true;
	FHitSpin Spin;
	int32 RowIndex = 0;
	/** Units per second, negative to the left. */
	float XSpeed = 0.f;
	/** Scale of the ground it crosses on. */
	float GroundScale = 1.f;
	float BaseZ = 0.f;
	/** Where it goes out of view, either side. */
	float EdgeX = 0.f;
	float Age = 0.f;

	float LiftNow() const;
};
