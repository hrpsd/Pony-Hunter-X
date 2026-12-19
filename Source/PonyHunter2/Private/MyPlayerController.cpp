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

#include "HorseActor.h"
#include "HorseHitMasks.h"

AMyPlayerController::AMyPlayerController()
{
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
	UE_LOG(LogTemp, Display, TEXT("FIRE"));

	FVector Location, Direction;
	if (DeprojectMousePositionToWorld(Location, Direction))
	{
		AHorseActor* Horse = HitMasks ? FindHorseUnderShot(Location, Direction) : TraceHorseUnderShot(Location, Direction);
		if (Horse)
		{
			UE_LOG(LogTemp, Log, TEXT("Shot hit %s"), *Horse->GetName());
			Horse->Hit();
		}
		else
		{
			UE_LOG(LogTemp, Log, TEXT("Shot missed"));
		}
	}

	UGameplayStatics::PlaySoundAtLocation(GetWorld(), rifleSound, FVector::ZeroVector);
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
