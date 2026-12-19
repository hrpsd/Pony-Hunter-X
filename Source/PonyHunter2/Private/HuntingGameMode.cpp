// Copyright Sylvain Michel René Nowé 2026

#include "HuntingGameMode.h"

#include "HorseActor.h"
#include "CountrysidePainter.h"
#include "EngineUtils.h"

AHuntingGameMode::AHuntingGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	LandscapeClass = AParallaxLandscapeActor::StaticClass();
}

void AHuntingGameMode::BeginPlay()
{
	Super::BeginPlay();

	// The backdrop is laid out around the gameplay plane through the world origin, where the horses run.
	TActorIterator<AParallaxLandscapeActor> Existing(GetWorld());
	if (Existing)
	{
		Landscape = *Existing;
	}
	else if (LandscapeClass)
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Landscape = GetWorld()->SpawnActor<AParallaxLandscapeActor>(LandscapeClass, FTransform::Identity, SpawnParams);
	}
}

void AHuntingGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	
	if (ticks++ % 120 == 0)
	{
		AHorseActor *NewHorse = Cast<AHorseActor>(GetWorld()->SpawnActor(BPHorse, NULL, NULL, FActorSpawnParameters()));
		
		if (NewHorse)
		{
			
			// Each row walks on the landscape's ground at its own height: the lower the row, the nearer it is, so the
			// bigger and faster its horses (the middle row keeps the base speed). The scenery is sized the same way.
			namespace Ground = CountrysidePainter::Ground;
			const int row = FMath::RandRange(0, Ground::NumRows - 1);
			const float scale = Ground::ScaleAt(Ground::RowGroundZ[row]);
			// Hooves a little into the grass.
			const float rowY = Ground::RowGroundZ[row] + (Ground::HorseFootDrop - 10.0f) * scale;
			
			bool flipped = (bool)(row % 2);
			
			NewHorse->SetActorLocation(FVector(flipped ? -2000.0f : 2000.0f, 0.0f, rowY));
			// Nearer rows draw over farther ones, each between its own landscape layers; newer horses on top within a row.
			NewHorse->SetSortPriority(Landscape ? Landscape->GetHorseSortPriority(row, numHorses) : numHorses * 2);
			++numHorses;
			
			NewHorse->rowY = rowY;
			NewHorse->scale = scale;
			NewHorse->xSpeed *= scale / Ground::ScaleAt(Ground::RowGroundZ[1]);
			NewHorse->flipped = flipped;
			
			if (flipped)
				NewHorse->xSpeed *= -1.0f;
			
		}
	}
	
	
}

