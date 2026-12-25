// Copyright Sylvain Michel René Nowé 2026

#include "MyPlayerController.h"

#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputMappingContext.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/ConstructorHelpers.h"
#include "EngineUtils.h"

#include "CritterActor.h"
#include "CrosshairSpriteActor.h"
#include "HorseActor.h"
#include "HorseHitMasks.h"
#include "HuntingGameMode.h"
#include "HuntingHUD.h"
#include "ShakeCameraManager.h"

AMyPlayerController::AMyPlayerController()
{
	PlayerCameraManagerClass = AShakeCameraManager::StaticClass();

	static ConstructorHelpers::FObjectFinder<UInputAction> ExitActionAsset(TEXT("/Game/ExitAction.ExitAction"));
	if (ExitActionAsset.Succeeded())
	{
		exitAction = ExitActionAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UHorseHitMasks> HitMasksAsset(TEXT("/Game/Horses/HorseHitMasks.HorseHitMasks"));
	if (HitMasksAsset.Succeeded())
	{
		HitMasks = HitMasksAsset.Object;
	}

	static ConstructorHelpers::FObjectFinder<UHorseHitMasks> CritterHitMasksAsset(TEXT("/Game/Critters/CritterHitMasks.CritterHitMasks"));
	if (CritterHitMasksAsset.Succeeded())
	{
		CritterHitMasks = CritterHitMasksAsset.Object;
	}
}

void AMyPlayerController::BeginPlay()
{
	Super::BeginPlay();
	
	EnableInput(this);
	
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		for (UInputMappingContext* CurrentContext : DefaultMappingContexts)
		{
			Subsystem->AddMappingContext(CurrentContext, 0);
		}

		if (exitAction)
		{
			ExitMappingContext = NewObject<UInputMappingContext>(this, TEXT("ExitMappingContext"));
			ExitMappingContext->MapKey(exitAction, EKeys::Escape);
			Subsystem->AddMappingContext(ExitMappingContext, 0);
		}

		ReloadAction = NewObject<UInputAction>(this, TEXT("ReloadAction"));
		ReloadMappingContext = NewObject<UInputMappingContext>(this, TEXT("ReloadMappingContext"));
		ReloadMappingContext->MapKey(ReloadAction, EKeys::R);
		ReloadMappingContext->MapKey(ReloadAction, EKeys::RightMouseButton);
		Subsystem->AddMappingContext(ReloadMappingContext, 0);
		if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent))
		{
			EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &AMyPlayerController::OnReloadPressed);
		}
	}
}

void AMyPlayerController::OnReloadPressed()
{
	if (AHuntingGameMode* Game = GetWorld()->GetAuthGameMode<AHuntingGameMode>())
	{
		Game->Reload();
	}
}

void AMyPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	
	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(InputComponent)) {
		EnhancedInputComponent->BindAction(fireAction, ETriggerEvent::Started, this, &AMyPlayerController::OnLeftMouseButtonClicked);
		if (exitAction)
		{
			EnhancedInputComponent->BindAction(exitAction, ETriggerEvent::Started, this, &AMyPlayerController::OnExitPressed);
		}
	}
}

void AMyPlayerController::OnLeftMouseButtonClicked()
{
	AHuntingGameMode* Game = GetWorld()->GetAuthGameMode<AHuntingGameMode>();
	if (Game && Game->GetState() != ERoundState::Playing)
	{
		Game->HandleClickOutsideRound();
		return;
	}
	if (Game && !Game->TryFire())
	{
		return;
	}

	UE_LOG(LogTemp, Display, TEXT("FIRE"));
	UGameplayStatics::PlaySoundAtLocation(GetWorld(), rifleSound, FVector::ZeroVector);

	// The kick of the gun: muzzle flash, crosshair recoil and a little shake.
	FVector2D ScreenPosition = FVector2D::ZeroVector;
	{
		float MouseX = 0.f;
		float MouseY = 0.f;
		GetMousePosition(MouseX, MouseY);
		ScreenPosition = FVector2D(MouseX, MouseY);
	}
	if (AHuntingHUD* HUD = Cast<AHuntingHUD>(GetHUD()))
	{
		HUD->Flash(ScreenPosition);
	}
	for (TActorIterator<ACrosshairSpriteActor> It(GetWorld()); It; ++It)
	{
		It->Kick();
	}
	if (AShakeCameraManager* Camera = Cast<AShakeCameraManager>(PlayerCameraManager))
	{
		Camera->Shake(4.f);
	}

	FVector Location, Direction;
	if (!DeprojectMousePositionToWorld(Location, Direction))
	{
		return;
	}
	AParallaxLandscapeActor* Landscape = Game ? Game->GetLandscape() : nullptr;
	FVector2D PlanePoint;
	const bool bOnPlane = Landscape && Landscape->RayToPlane(Location, Direction, PlanePoint);

	AActor* Target = HitMasks ? FindTargetUnderShot(Location, Direction) : TraceHorseUnderShot(Location, Direction);
	AHorseActor* Horse = Cast<AHorseActor>(Target);
	ACritterActor* Critter = Cast<ACritterActor>(Target);
	// Scenery in front of the front-most target under the shot is in front of all those behind it too.
	const bool bBlocked = Target && bOnPlane && Landscape->IsCoveredAt(PlanePoint, Horse ? Horse->GetGroundZ() : Critter->GetGroundZ());
	if (Target && !bBlocked)
	{
		UE_LOG(LogTemp, Log, TEXT("Shot hit %s"), *Target->GetName());
		if (Horse)
		{
			Horse->Hit();
		}
		else
		{
			Critter->Hit();
		}
		if (Game)
		{
			if (Horse)
			{
				Game->ScoreHit(Horse, ScreenPosition);
			}
			else
			{
				Game->ScoreCritterHit(Critter, ScreenPosition);
			}
		}
	}
	else
	{
		UE_LOG(LogTemp, Log, TEXT("Shot %s"), bBlocked ? TEXT("blocked") : TEXT("missed"));
		if (Game)
		{
			Game->ScoreMiss(ScreenPosition, bBlocked, bOnPlane ? &PlanePoint : nullptr);
		}
	}
}

AActor* AMyPlayerController::FindTargetUnderShot(const FVector& Start, const FVector& Direction) const
{
	struct FTarget
	{
		AActor* Actor;
		const UHorseHitMasks* Masks;
		/** The pictures it is drawn with; the horses have two. */
		UPaperFlipbookComponent* Front;
		UPaperFlipbookComponent* Back;
	};
	// Those already hit, spinning away, don't stop the shot.
	TArray<FTarget> Targets;
	for (TActorIterator<AHorseActor> It(GetWorld()); It; ++It)
	{
		if (It->moving)
		{
			Targets.Add({*It, HitMasks, It->fgFlipbook, It->bgFlipbook});
		}
	}
	if (CritterHitMasks)
	{
		for (TActorIterator<ACritterActor> It(GetWorld()); It; ++It)
		{
			if (It->IsLive())
			{
				Targets.Add({*It, CritterHitMasks, It->GetFlipbook(), nullptr});
			}
		}
	}

	// They all sit at the same depth, so what is in front is what draws last: the highest sort priority.
	Targets.Sort([](const FTarget& A, const FTarget& B)
	{
		return A.Front->TranslucencySortPriority > B.Front->TranslucencySortPriority;
	});

	for (const FTarget& Target : Targets)
	{
		if (Target.Masks->HitsOpaquePixel(Target.Front, Start, Direction) || (Target.Back && Target.Masks->HitsOpaquePixel(Target.Back, Start, Direction)))
		{
			return Target.Actor;
		}
	}
	return nullptr;
}

AHorseActor* AMyPlayerController::TraceHorseUnderShot(const FVector& Start, const FVector& Direction) const
{
	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(this);

	FHitResult Hit;
	GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * 10000.0f, TraceChannelProperty, QueryParams);
	return Hit.bBlockingHit ? Cast<AHorseActor>(Hit.GetActor()) : nullptr;
}

void AMyPlayerController::OnExitPressed()
{
	UE_LOG(LogTemp, Display, TEXT("EXIT"));
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}
