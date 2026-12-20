// Copyright Sylvain Michel René Nowé 2026

#include "CrosshairSpriteActor.h"

#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"

ACrosshairSpriteActor::ACrosshairSpriteActor()
{
	PrimaryActorTick.bCanEverTick = true;

}

void ACrosshairSpriteActor::BeginPlay()
{
	Super::BeginPlay();
	BaseScale = GetActorScale3D();
}

void ACrosshairSpriteActor::Kick()
{
	Recoil = 1.f;
}

void ACrosshairSpriteActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	float MouseX = 0.f;
	float MouseY = 0.f;
	if (!PlayerController || !PlayerController->GetMousePosition(MouseX, MouseY))
	{
		return;
	}
	// The recoil lifts the crosshair up to 4% of the screen height; the shot itself still goes where the mouse is.
	int32 ViewWidth = 0;
	int32 ViewHeight = 0;
	PlayerController->GetViewportSize(ViewWidth, ViewHeight);
	const float Lift = FMath::Sin(FMath::Min(1.f, Recoil) * UE_HALF_PI) * ViewHeight * 0.04f;
	FVector Location, Direction;
	if (PlayerController->DeprojectScreenPositionToWorld(MouseX, MouseY - Lift, Location, Direction))
	{
		SetActorLocation(Location);
	}
	SetActorScale3D(BaseScale * (1.f + 0.35f * Recoil));
	Recoil *= FMath::Exp(-DeltaTime * 12.f);
}
