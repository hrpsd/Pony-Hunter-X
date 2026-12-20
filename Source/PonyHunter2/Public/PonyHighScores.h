// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"

#include "PonyHighScores.generated.h"

/** The best round scores, kept on this computer, highest first. */
UCLASS()
class PONYHUNTER2_API UPonyHighScores : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxEntries = 5;

	UPROPERTY()
	TArray<int32> Scores;

	/** Adds a score to the table. Returns its place (0 is the best), or -1 if it did not make the table. */
	int32 Add(int32 Score)
	{
		int32 Place = 0;
		while (Place < Scores.Num() && Scores[Place] >= Score)
		{
			++Place;
		}
		if (Place >= MaxEntries || Score <= 0)
		{
			return -1;
		}
		Scores.Insert(Score, Place);
		if (Scores.Num() > MaxEntries)
		{
			Scores.SetNum(MaxEntries);
		}
		return Place;
	}
};
