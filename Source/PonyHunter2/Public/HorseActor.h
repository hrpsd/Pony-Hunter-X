// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaperFlipbookComponent.h"

#include "HorseActor.generated.h"

class AParallaxLandscapeActor;

UCLASS()
class PONYHUNTER2_API AHorseActor : public AActor
{
	GENERATED_BODY()
	
public:
	AHorseActor();

protected:
	virtual void BeginPlay() override;

public:
	const int
		PONY = 0, UNICORN = 1,
		BOY = 0, GIRL = 1,
		WALK = 0, JUMP = 1,
		BG = 0, FG = 1;
	
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere)
	UPaperFlipbookComponent *bgFlipbook;
	
	UPROPERTY(EditAnywhere)
	UPaperFlipbookComponent *fgFlipbook;

	double spawnTime;
	
	int horseRace;
	int horseGender;
	
	float scale = 1.0f;
	float rowY = 0.0f;
	bool flipped;
	bool moving = true;
	float xSpeed;
	float rotationSpeed;
	
	/** Share of the horses that jump now and then as they walk. */
	UPROPERTY(EditAnywhere, Category = "Jump")
	float jumperShare = 0.4f;

	/** Walking time before a jumper's first jump, and between its jumps, in seconds (min, max). */
	UPROPERTY(EditAnywhere, Category = "Jump")
	FVector2D jumpInterval = FVector2D(2.0f, 7.0f);

	UPROPERTY(EditAnywhere)
	TArray<UPaperFlipbook*> flipbooks;
	
	/** Sets the translucent sort priority of the body; the foreground layer (mane, outline) gets the next value. */
	void SetSortPriority(int priority);

	/** Spins the horse about the vertical axis until it is gone. */
	void Hit();

	/**
	 * Puts a new horse on a row (0 is the nearest), walking right if bWalkRight, at SpeedFactor times its usual pace.
	 * Its sort priority comes from the landscape, which draws the row's scenery around it.
	 */
	void PlaceOnRow(int32 Row, bool bWalkRight, float SpeedFactor, AParallaxLandscapeActor* Landscape, int32 SortIndex);

	/** After Delay seconds, the horse drifts over to NewRow, growing or shrinking on the way. */
	void PlanRowChange(int32 NewRow, float Delay);

	/** Makes this the golden pony: gilded, and never to be shot. */
	void MakeGolden();

	/** Frightened by a shot nearby: the horse jumps at once and hurries for a while. */
	void Startle();

	bool IsGolden() const { return golden; }
	bool IsJumping() const { return jumping; }
	/** The row the horse walks on, or is heading for once past the middle of a row change. */
	int32 GetRow() const { return rowBlend >= 0.5f ? targetRow : row; }
	/** Height of the ground under its hooves: in front of this, scenery covers the horse. */
	float GetGroundZ() const { return groundZ; }

	/** Base walking speed at the base row, in units per second. */
	UPROPERTY(EditAnywhere, Category = "Walk")
	float walkSpeed = 150.0f;

private:
	int32 row = 0;
	int32 targetRow = 0;
	float rowChangeDelay = 0.0f;
	/** Progress of the row change from 0 to 1; 0 when none is under way. */
	float rowBlend = 0.0f;
	float groundZ = 0.0f;
	float speedFactor = 1.0f;
	/** 1 walking right, -1 walking left. */
	float direction = -1.0f;
	/** Seconds left of hurrying after a startle, and whether it still owes a jump. */
	float startleTime = 0.0f;
	bool startleJump = false;
	float playRate = 0.0f;
	/** Degrees the horse has turned since it was hit, and how it was turned then. */
	float spinAngle = 0.0f;
	FRotator spinBase = FRotator::ZeroRotator;
	/** The spin angle, modulo half a turn, at which the horse is seen edge-on from where the camera is. */
	float EdgeOnSpinAngle() const;
	bool golden = false;
	FLinearColor bodyColor = FLinearColor::White;
	int32 sortIndex = 0;
	TWeakObjectPtr<AParallaxLandscapeActor> landscape;

	/** Speed and scale from the ground the horse walks on, and the play rate from its speed. */
	void UpdateGait(float DeltaTime);

	/** Whether this horse jumps now and then, and the seconds of walking left before its next jump. */
	bool jumper = false;
	float jumpCountdown = 0.0f;
	bool jumping = false;
	/** How far the horse is raised while it jumps, in sprite units, so the jump frames' hooves stay on the ground. */
	float jumpLift = 0.0f;
	/** The walk frame shown on the last tick, to catch the walk cycle coming round to its first frame. */
	int32 lastWalkFrame = 0;

	/** Shows the walk (looping) or jump (played once) flipbooks of this horse's race and gender, from their start. */
	void PlayAnimation(int animation);
};
