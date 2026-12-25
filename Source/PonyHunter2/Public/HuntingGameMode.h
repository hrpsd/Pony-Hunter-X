// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "CritterActor.h"
#include "HorseActor.h"
#include "ParallaxLandscapeActor.h"

#include "HuntingGameMode.generated.h"

class UAudioComponent;
class USoundBase;
class UPonyHighScores;

/** Where the game is: waiting for the first click, in a timed round, or showing a round's results. */
UENUM()
enum class ERoundState : uint8
{
	Ready,
	Playing,
	Results
};

UCLASS()
class PONYHUNTER2_API AHuntingGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AHuntingGameMode();

	virtual void Tick(float DeltaSeconds) override;

	int numHorses = 0;

	UPROPERTY(EditAnywhere)
	TSubclassOf<AHorseActor> BPHorse;

	/** Scrolling countryside spawned at the start of play, unless the level already has one. Clear it to play without a backdrop. */
	UPROPERTY(EditAnywhere)
	TSubclassOf<AParallaxLandscapeActor> LandscapeClass;

	virtual void BeginPlay() override;

	/** The passers-by that cross the field now and then, in and out of rounds. */
	UPROPERTY(EditAnywhere, Category = "Critters")
	TArray<FCritterKind> Critters;

	/** Seconds from one passer-by to the next (min, max). */
	UPROPERTY(EditAnywhere, Category = "Critters")
	FVector2D CritterInterval = FVector2D(3.0, 8.0);

	/** Plays in the background, on the start screen and in rounds; the asset itself loops. Defaults to BirdsLoop. */
	UPROPERTY(EditAnywhere, Category = "Sound")
	TObjectPtr<USoundBase> AmbienceSound;

	UPROPERTY(EditAnywhere, Category = "Sound", meta = (ClampMin = "0"))
	float AmbienceVolume = 0.4f;

	/** Length of a round, in seconds, split evenly into NumWaves waves that get harder one after the other. */
	UPROPERTY(EditAnywhere, Category = "Round", meta = (ClampMin = "10"))
	float RoundSeconds = 75.f;

	UPROPERTY(EditAnywhere, Category = "Round", meta = (ClampMin = "1"))
	int32 NumWaves = 5;

	/** Shots before reloading, and the seconds a reload takes. */
	UPROPERTY(EditAnywhere, Category = "Ammo", meta = (ClampMin = "1"))
	int32 MagazineSize = 6;

	UPROPERTY(EditAnywhere, Category = "Ammo", meta = (ClampMin = "0.1"))
	float ReloadSeconds = 1.1f;

	/** Points for a hit on the nearest row; farther rows, mid-air hits and combos multiply them. */
	UPROPERTY(EditAnywhere, Category = "Score")
	int32 BasePoints = 100;

	/** Points lost for shooting the golden pony. */
	UPROPERTY(EditAnywhere, Category = "Score")
	int32 GoldenPenalty = 500;

	/** Hits in a row needed for each step of the combo multiplier, and its highest step. */
	UPROPERTY(EditAnywhere, Category = "Score", meta = (ClampMin = "1"))
	int32 HitsPerComboStep = 5;

	UPROPERTY(EditAnywhere, Category = "Score", meta = (ClampMin = "1"))
	int32 MaxComboMultiplier = 5;

	// What the HUD shows.
	ERoundState GetState() const { return State; }
	float GetTimeLeft() const { return FMath::Max(0.f, RoundSeconds - RoundTime); }
	/** The wave under way, from 0. */
	int32 GetWave() const { return Wave; }
	/** Seconds since the wave began (or the round, for the first). */
	float GetWaveAge() const { return RoundTime - WaveStartTime; }
	int32 GetScore() const { return Score; }
	int32 GetCombo() const { return Combo; }
	int32 GetBestCombo() const { return BestCombo; }
	int32 GetComboMultiplier() const { return FMath::Min(MaxComboMultiplier, 1 + Combo / HitsPerComboStep); }
	int32 GetShots() const { return Shots; }
	int32 GetHits() const { return Hits; }
	int32 GetAmmo() const { return Ammo; }
	bool IsReloading() const { return ReloadLeft > 0.f; }
	float GetReloadProgress() const { return 1.f - ReloadLeft / ReloadSeconds; }
	/** Seconds the results have been shown; a click starts a new round once CanRestart. */
	float GetResultsAge() const { return ResultsAge; }
	bool CanRestart() const { return State == ERoundState::Ready || (State == ERoundState::Results && ResultsAge > 1.5f); }
	const TArray<int32>& GetHighScores() const;
	/** Place of the last round's score in the high scores (0 is the best), or -1. */
	int32 GetLastPlace() const { return LastPlace; }
	/** Points multiplier of a row, 0 being the nearest. */
	static float RowMultiplier(int32 Row) { return 1.f + 0.5f * Row; }

	AParallaxLandscapeActor* GetLandscape() const { return Landscape; }

	/** A click while no round is under way: starts one when allowed. */
	void HandleClickOutsideRound();

	/** Takes a cartridge for a shot. False when there is none: the gun clicks and reloads. */
	bool TryFire();

	/** Starts reloading, unless full or already at it. */
	void Reload();

	/** Scores a shot that hit Horse, ScreenPosition being where it was aimed. */
	void ScoreHit(AHorseActor* Horse, const FVector2D& ScreenPosition);

	/** Scores a shot that hit a passer-by. */
	void ScoreCritterHit(const ACritterActor* Critter, const FVector2D& ScreenPosition);

	/** Scores a shot that missed, or that a bush or tree stopped (bBlocked). It startles the horses near PlanePoint. */
	void ScoreMiss(const FVector2D& ScreenPosition, bool bBlocked, const FVector2D* PlanePoint);

private:
	/** The backdrop the horse rows are drawn into. */
	UPROPERTY(Transient)
	TObjectPtr<AParallaxLandscapeActor> Landscape;

	UPROPERTY(Transient)
	TObjectPtr<UPonyHighScores> HighScores;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Ambience;

	ERoundState State = ERoundState::Ready;
	float RoundTime = 0.f;
	int32 Wave = 0;
	float WaveStartTime = 0.f;
	float ResultsAge = 0.f;
	float SpawnTimer = 0.f;
	float CritterTimer = 1.5f;
	/** The last passer-by sent, so that the next is another one. */
	int32 LastCritter = INDEX_NONE;
	int32 Score = 0;
	int32 Combo = 0;
	int32 BestCombo = 0;
	int32 Shots = 0;
	int32 Hits = 0;
	int32 Ammo = 0;
	float ReloadLeft = 0.f;
	int32 LastPlace = -1;

	void StartRound();
	void EndRound();
	void SpawnHorse();
	void SpawnCritter();
	/** Adds a hit worth HitPoints on the nearest row, with the row, mid-air and combo multipliers, and shows it. */
	void AwardHit(int32 HitPoints, int32 Row, bool bAir, const FVector2D& ScreenPosition);
	class AHuntingHUD* GetHuntingHUD() const;
	void ShakeCamera(float Amount) const;
};
