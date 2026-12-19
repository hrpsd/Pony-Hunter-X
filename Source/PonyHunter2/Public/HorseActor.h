// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaperFlipbookComponent.h"

#include "HorseActor.generated.h"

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
	void Hit();

private:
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
