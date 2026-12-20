// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "PaperSpriteActor.h"
#include "CrosshairSpriteActor.generated.h"

UCLASS()
class PONYHUNTER2_API ACrosshairSpriteActor : public APaperSpriteActor
{
	GENERATED_BODY()
	
public:
	ACrosshairSpriteActor();

	virtual void Tick(float DeltaTime) override;

	/** Recoil of a shot: the crosshair jumps up and swells, then settles back. */
	void Kick();

protected:
	virtual void BeginPlay() override;

private:
	FVector BaseScale = FVector::OneVector;
	/** 1 just after a shot, easing back to 0. */
	float Recoil = 0.f;
};
