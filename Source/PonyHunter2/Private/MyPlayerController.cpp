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

	AHorseActor* Horse = HitMasks ? FindHorseUnderShot(Location, Direction) : TraceHorseUnderShot(Location, Direction);
	// Scenery in front of the front-most horse under the shot is in front of every horse behind it too.
	const bool bBlocked = Horse && bOnPlane && Landscape->IsCoveredAt(PlanePoint, Horse->GetGroundZ());
	if (Horse && !bBlocked)
	{
		UE_LOG(LogTemp, Log, TEXT("Shot hit %s"), *Horse->GetName());
		Horse->Hit();
		if (Game)
		{
			Game->ScoreHit(Horse, ScreenPosition);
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

AHorseActor* AMyPlayerController::FindHorseUnderShot(const FVector& Start, const FVector& Direction) const
{
	// Horses that are already falling don't stop the shot.
	TArray<AHorseActor*> Horses;
	for (TActorIterator<AHorseActor> It(GetWorld()); It; ++It)
	{
		if (It->moving)
		{
			Horses.Add(*It);
		}
	}

	// All the horses sit at the same depth, so what is in front is what draws last: the highest sort priority.
	Horses.Sort([](const AHorseActor& A, const AHorseActor& B)
	{
		return A.bgFlipbook->TranslucencySortPriority > B.bgFlipbook->TranslucencySortPriority;
	});

	for (AHorseActor* Horse : Horses)
	{
		if (HitMasks->HitsOpaquePixel(Horse->fgFlipbook, Start, Direction) || HitMasks->HitsOpaquePixel(Horse->bgFlipbook, Start, Direction))
		{
			return Horse;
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
