// Copyright Sylvain Michel René Nowé 2026

#include "HuntingGameMode.h"

#include "CountrysidePainter.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HuntingHUD.h"
#include "HorseActor.h"
#include "Kismet/GameplayStatics.h"
#include "PaperFlipbook.h"
#include "PonyHighScores.h"
#include "PonySounds.h"
#include "ShakeCameraManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const TCHAR* HighScoreSlot = TEXT("HighScores");

	/** Seconds between two horses outside a round, while the field just goes by. */
	constexpr float IdleSpawnInterval = 2.0f;
	/** How near to a missed shot, in plane units, horses take fright. */
	constexpr float StartleRadius = 650.0f;
}

AHuntingGameMode::AHuntingGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	LandscapeClass = AParallaxLandscapeActor::StaticClass();
	HUDClass = AHuntingHUD::StaticClass();

	auto AddCritter = [this](const TCHAR* Name, float Height, float Speed, int32 Points, FIntPoint Rows) -> FCritterKind&
	{
		const FString Path = FString::Printf(TEXT("/Game/Critters/Flipbooks/%s.%s"), Name, Name);
		ConstructorHelpers::FObjectFinder<UPaperFlipbook> Finder(*Path);
		FCritterKind& Kind = Critters.AddDefaulted_GetRef();
		Kind.Flipbook = Finder.Object;
		Kind.Height = Height;
		Kind.Speed = Speed;
		Kind.Points = Points;
		Kind.Rows = Rows;
		return Kind;
	};
	// The pictures are 256 texels, a quarter of the horses', so the big ones keep off the nearest rows, where they
	// would look blurred. The small and the fast score the most.
	AddCritter(TEXT("Camel"), 800.f, 160.f, 50, FIntPoint(1, 4));
	AddCritter(TEXT("Sauropod"), 1000.f, 130.f, 50, FIntPoint(2, 4));
	AddCritter(TEXT("ManBiking"), 760.f, 420.f, 150, FIntPoint(1, 4));
	AddCritter(TEXT("ManRunning"), 700.f, 330.f, 150, FIntPoint(1, 4)).bFacesRight = true;
	AddCritter(TEXT("Hedgehog"), 260.f, 110.f, 150, FIntPoint(0, 2));
	AddCritter(TEXT("HedgehogJump"), 480.f, 130.f, 200, FIntPoint(0, 2));
	AddCritter(TEXT("Snail"), 280.f, 80.f, 100, FIntPoint(0, 1));
	{
		FCritterKind& Kangaroo = AddCritter(TEXT("Kangaroo"), 600.f, 380.f, 200, FIntPoint(1, 4));
		Kangaroo.Hop = 170.f;
		Kangaroo.HopLanding = 0.45f;
	}
	{
		FCritterKind& Copter = AddCritter(TEXT("Copter"), 620.f, 380.f, 200, FIntPoint(2, 4));
		Copter.Altitude = FVector2D(900.0, 1400.0);
		Copter.Bob = 40.f;
	}
	{
		FCritterKind& Fairy = AddCritter(TEXT("Fairy"), 460.f, 220.f, 250, FIntPoint(0, 3));
		Fairy.bFacesRight = true;
		Fairy.Altitude = FVector2D(350.0, 900.0);
		Fairy.Bob = 70.f;
	}
	{
		FCritterKind& Wasp = AddCritter(TEXT("Wasp"), 260.f, 330.f, 300, FIntPoint(0, 2));
		Wasp.bFacesRight = true;
		Wasp.Altitude = FVector2D(300.0, 900.0);
		Wasp.Bob = 60.f;
	}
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

	HighScores = Cast<UPonyHighScores>(UGameplayStatics::LoadGameFromSlot(HighScoreSlot, 0));
	if (!HighScores)
	{
		HighScores = Cast<UPonyHighScores>(UGameplayStatics::CreateSaveGameObject(UPonyHighScores::StaticClass()));
	}

	Ambience = PonySounds::StartAmbience(this, 0.6f);
}

const TArray<int32>& AHuntingGameMode::GetHighScores() const
{
	static const TArray<int32> None;
	return HighScores ? HighScores->Scores : None;
}

void AHuntingGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (State == ERoundState::Playing)
	{
		RoundTime += DeltaSeconds;
		const int32 NewWave = FMath::Min(NumWaves - 1, FMath::FloorToInt32(RoundTime / (RoundSeconds / NumWaves)));
		if (NewWave > Wave)
		{
			Wave = NewWave;
			WaveStartTime = RoundTime;
			PonySounds::Play(this, EPonySound::Wave, 0.8f);
		}
		if (ReloadLeft > 0.f)
		{
			ReloadLeft -= DeltaSeconds;
			if (ReloadLeft <= 0.f)
			{
				ReloadLeft = 0.f;
				Ammo = MagazineSize;
			}
		}
		if (RoundTime >= RoundSeconds)
		{
			EndRound();
		}
	}
	else if (State == ERoundState::Results)
	{
		ResultsAge += DeltaSeconds;
	}

	SpawnTimer -= DeltaSeconds;
	if (SpawnTimer <= 0.f)
	{
		SpawnHorse();
		const float Hardness = State == ERoundState::Playing && NumWaves > 1 ? static_cast<float>(Wave) / (NumWaves - 1) : 0.f;
		SpawnTimer = State == ERoundState::Playing ? FMath::Lerp(1.7f, 0.7f, Hardness) : IdleSpawnInterval;
	}

	CritterTimer -= DeltaSeconds;
	if (CritterTimer <= 0.f && Critters.Num() > 0)
	{
		SpawnCritter();
		CritterTimer = FMath::FRandRange(CritterInterval.X, CritterInterval.Y);
	}
}

void AHuntingGameMode::SpawnCritter()
{
	// Any kind but the last one.
	int32 Index = FMath::RandHelper(Critters.Num());
	if (Index == LastCritter)
	{
		Index = (Index + 1) % Critters.Num();
	}
	LastCritter = Index;
	const FCritterKind& Kind = Critters[Index];
	if (!Kind.Flipbook)
	{
		return;
	}
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ACritterActor* Critter = GetWorld()->SpawnActor<ACritterActor>(ACritterActor::StaticClass(), FTransform::Identity, SpawnParams))
	{
		// Numbered with the horses, so that each draws at a depth of its own.
		Critter->Cross(Kind, FMath::RandRange(Kind.Rows.X, Kind.Rows.Y), FMath::RandBool(), Landscape, numHorses);
		++numHorses;
	}
}

void AHuntingGameMode::SpawnHorse()
{
	if (!BPHorse)
	{
		return;
	}
	namespace Ground = CountrysidePainter::Ground;
	const bool bPlaying = State == ERoundState::Playing;
	// From 0 in the first wave to 1 in the last.
	const float Hardness = bPlaying && NumWaves > 1 ? static_cast<float>(Wave) / (NumWaves - 1) : 0.f;

	// At most one golden pony at a time; it walks the far row, fast.
	bool bGoldenAlive = false;
	for (TActorIterator<AHorseActor> It(GetWorld()); It; ++It)
	{
		bGoldenAlive |= It->IsGolden() && It->moving;
	}
	const bool bGolden = !bGoldenAlive && FMath::FRand() < FMath::Lerp(0.06f, 0.14f, Hardness);

	AHorseActor* NewHorse = GetWorld()->SpawnActorDeferred<AHorseActor>(BPHorse, FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!NewHorse)
	{
		return;
	}
	NewHorse->jumperShare = FMath::Lerp(0.3f, 0.7f, Hardness);
	UGameplayStatics::FinishSpawningActor(NewHorse, FTransform::Identity);

	const int32 Row = bGolden ? Ground::NumRows - 1 : FMath::RandRange(0, Ground::NumRows - 1);
	const float Speed = bGolden ? 2.2f : FMath::Lerp(1.0f, 1.6f, Hardness) * FMath::FRandRange(0.9f, 1.1f);
	// Odd rows walk right, even rows left.
	NewHorse->PlaceOnRow(Row, Row % 2 == 1, Speed, Landscape, numHorses);
	++numHorses;
	if (bGolden)
	{
		NewHorse->MakeGolden();
	}
	else if (FMath::FRand() < FMath::Lerp(0.1f, 0.45f, Hardness))
	{
		// Wander to a neighbouring row a little after coming into view.
		const int32 NewRow = Row == 0 ? 1 : Row == Ground::NumRows - 1 ? Row - 1 : Row + (FMath::RandBool() ? 1 : -1);
		NewHorse->PlanRowChange(NewRow, FMath::FRandRange(1.5f, 6.0f));
	}
}

void AHuntingGameMode::HandleClickOutsideRound()
{
	if (CanRestart())
	{
		StartRound();
	}
}

void AHuntingGameMode::StartRound()
{
	State = ERoundState::Playing;
	RoundTime = 0.f;
	Wave = 0;
	WaveStartTime = 0.f;
	Score = 0;
	Combo = 0;
	BestCombo = 0;
	Shots = 0;
	Hits = 0;
	Ammo = MagazineSize;
	ReloadLeft = 0.f;
	LastPlace = -1;
	SpawnTimer = 0.f;
	PonySounds::Play(this, EPonySound::RoundStart, 0.8f);
}

void AHuntingGameMode::EndRound()
{
	State = ERoundState::Results;
	ResultsAge = 0.f;
	ReloadLeft = 0.f;
	if (HighScores)
	{
		LastPlace = HighScores->Add(Score);
		if (LastPlace >= 0)
		{
			UGameplayStatics::SaveGameToSlot(HighScores, HighScoreSlot, 0);
		}
	}
	PonySounds::Play(this, EPonySound::RoundEnd, 0.8f);
}

bool AHuntingGameMode::TryFire()
{
	if (State != ERoundState::Playing)
	{
		return false;
	}
	if (Ammo <= 0 || IsReloading())
	{
		PonySounds::Play(this, EPonySound::Empty, 0.9f);
		Reload();
		return false;
	}
	--Ammo;
	++Shots;
	return true;
}

void AHuntingGameMode::Reload()
{
	if (State != ERoundState::Playing || IsReloading() || Ammo >= MagazineSize)
	{
		return;
	}
	ReloadLeft = ReloadSeconds;
	PonySounds::Play(this, EPonySound::Reload, 0.9f);
}

void AHuntingGameMode::ScoreHit(AHorseActor* Horse, const FVector2D& ScreenPosition)
{
	if (!Horse)
	{
		return;
	}
	AHuntingHUD* HUD = GetHuntingHUD();
	if (Horse->IsGolden())
	{
		Score = FMath::Max(0, Score - GoldenPenalty);
		Combo = 0;
		ShakeCamera(10.f);
		PonySounds::Play(this, EPonySound::Penalty);
		if (HUD)
		{
			HUD->AddPopup(ScreenPosition, FString::Printf(TEXT("-%d"), GoldenPenalty), FLinearColor(1.f, 0.25f, 0.2f), 1.5f);
			HUD->AddPopup(ScreenPosition + FVector2D(0.0, 40.0), TEXT("Not the golden pony!"), FLinearColor(1.f, 0.85f, 0.3f), 1.0f, 0.3f);
			HUD->AddPuff(ScreenPosition, FLinearColor(1.f, 0.85f, 0.25f), 18, 1.4f);
		}
		return;
	}
	AwardHit(BasePoints, Horse->GetRow(), Horse->IsJumping(), ScreenPosition);
}

void AHuntingGameMode::ScoreCritterHit(const ACritterActor* Critter, const FVector2D& ScreenPosition)
{
	if (Critter)
	{
		AwardHit(Critter->GetPoints(), Critter->GetRow(), false, ScreenPosition);
	}
}

void AHuntingGameMode::AwardHit(int32 HitPoints, int32 Row, bool bAir, const FVector2D& ScreenPosition)
{
	AHuntingHUD* HUD = GetHuntingHUD();
	const int32 OldMultiplier = GetComboMultiplier();
	++Hits;
	++Combo;
	BestCombo = FMath::Max(BestCombo, Combo);
	const int32 Multiplier = GetComboMultiplier();
	const int32 Points = FMath::RoundToInt32(HitPoints * RowMultiplier(Row) * (bAir ? 2.f : 1.f)) * Multiplier;
	Score += Points;

	PonySounds::Play(this, EPonySound::Hit);
	if (bAir)
	{
		PonySounds::Play(this, EPonySound::AirHit, 0.8f);
	}
	if (Multiplier > OldMultiplier)
	{
		PonySounds::Play(this, EPonySound::Combo, 0.8f);
	}
	if (HUD)
	{
		HUD->AddPopup(ScreenPosition, FString::Printf(TEXT("+%d"), Points), FLinearColor(1.f, 1.f, 1.f), 1.2f + 0.1f * Row);
		float Below = 40.f;
		if (bAir)
		{
			HUD->AddPopup(ScreenPosition + FVector2D(0.0, Below), TEXT("MID-AIR x2"), FLinearColor(0.45f, 0.85f, 1.f), 0.9f, 0.08f);
			Below += 32.f;
		}
		if (Multiplier > OldMultiplier)
		{
			HUD->AddPopup(ScreenPosition + FVector2D(0.0, Below), FString::Printf(TEXT("COMBO x%d"), Multiplier), FLinearColor(1.f, 0.7f, 0.2f), 1.0f, 0.16f);
		}
		HUD->AddPuff(ScreenPosition, FLinearColor(1.f, 0.97f, 0.9f), 12, 1.f);
	}
}

void AHuntingGameMode::ScoreMiss(const FVector2D& ScreenPosition, bool bBlocked, const FVector2D* PlanePoint)
{
	Combo = 0;
	PonySounds::Play(this, bBlocked ? EPonySound::Blocked : EPonySound::Miss, 0.8f);
	if (AHuntingHUD* HUD = GetHuntingHUD())
	{
		if (bBlocked)
		{
			HUD->AddPopup(ScreenPosition, TEXT("BLOCKED"), FLinearColor(0.75f, 0.85f, 0.6f), 0.9f);
			HUD->AddPuff(ScreenPosition, FLinearColor(0.35f, 0.55f, 0.2f), 10, 0.8f);
		}
		else
		{
			HUD->AddPuff(ScreenPosition, FLinearColor(0.5f, 0.38f, 0.22f), 12, 0.7f);
		}
	}

	// The shot frightens the horses near where it landed.
	if (PlanePoint && Landscape)
	{
		for (TActorIterator<AHorseActor> It(GetWorld()); It; ++It)
		{
			if (It->moving && FVector2D::Distance(Landscape->WorldToPlane(It->GetActorLocation()), *PlanePoint) < StartleRadius)
			{
				It->Startle();
			}
		}
	}
}

AHuntingHUD* AHuntingGameMode::GetHuntingHUD() const
{
	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	return PlayerController ? Cast<AHuntingHUD>(PlayerController->GetHUD()) : nullptr;
}

void AHuntingGameMode::ShakeCamera(float Amount) const
{
	APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (AShakeCameraManager* Camera = PlayerController ? Cast<AShakeCameraManager>(PlayerController->PlayerCameraManager) : nullptr)
	{
		Camera->Shake(Amount);
	}
}
