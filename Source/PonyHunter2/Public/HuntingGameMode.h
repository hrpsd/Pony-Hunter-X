// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "HorseActor.h"
#include "ParallaxLandscapeActor.h"

#include "HuntingGameMode.generated.h"

UCLASS()
class PONYHUNTER2_API AHuntingGameMode : public AGameModeBase
{
	GENERATED_BODY()
	
public:
	AHuntingGameMode();
	
	virtual void Tick(float DeltaSeconds) override;
	
	int ticks = 0;
	
	int numHorses = 0;
	
	UPROPERTY(EditAnywhere)
	TSubclassOf<AHorseActor> BPHorse;

	/** Scrolling countryside spawned at the start of play, unless the level already has one. Clear it to play without a backdrop. */
	UPROPERTY(EditAnywhere)
	TSubclassOf<AParallaxLandscapeActor> LandscapeClass;

	virtual void BeginPlay() override;

	void LeftClick();

private:
	/** The backdrop the horse rows are drawn into. */
	UPROPERTY(Transient)
	TObjectPtr<AParallaxLandscapeActor> Landscape;
};
