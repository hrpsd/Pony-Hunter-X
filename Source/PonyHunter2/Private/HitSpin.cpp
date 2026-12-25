// Copyright Sylvain Michel René Nowé 2026

#include "HitSpin.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

namespace
{
	/** Spin speed at the hit, and the one at which the sprite goes, in degrees per second. */
	constexpr float StartSpeed = 1800.0f;
	constexpr float EndSpeed = 150.0f;
	/** How fast the spin dies away, per second. */
	constexpr float Slowdown = 1.5f;
}

void FHitSpin::Start(const AActor& Actor)
{
	Speed = StartSpeed;
	Angle = 0.0f;
	Base = Actor.GetActorRotation();
}

bool FHitSpin::Advance(AActor& Actor, float DeltaTime)
{
	// Never slower than EndSpeed. Once that slow, the sprite goes as it turns edge-on, which comes every half turn.
	Speed = FMath::Max(Speed, EndSpeed);
	float Turn = Angle + Speed * DeltaTime;
	bool bGone = false;
	if (Speed <= EndSpeed)
	{
		const float Phase = EdgeOnAngle(Actor);
		const float EdgeOn = Phase + FMath::CeilToFloat((Angle - Phase) / 180.0f) * 180.0f;
		if (Turn >= EdgeOn)
		{
			Turn = EdgeOn;
			bGone = true;
		}
	}
	Angle = Turn;
	Actor.SetActorRotation(FRotator(Base.Pitch, Base.Yaw - Angle, Base.Roll));
	Speed *= FMath::Exp(-Slowdown * DeltaTime);
	return bGone;
}

float FHitSpin::EdgeOnAngle(const AActor& Actor) const
{
	// The sprite is flat in its own XZ plane, and it is seen edge-on when that plane runs through the camera: when its
	// X axis points along the ground to the camera. The perspective camera sees what is off to the side at an angle, so
	// that is only a quarter turn for a sprite right in front of it.
	const APlayerController* PlayerController = Actor.GetWorld()->GetFirstPlayerController();
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return 90.0f;
	}
	const FVector ToCamera = PlayerController->PlayerCameraManager->GetCameraLocation() - Actor.GetActorLocation();
	const float EdgeOnYaw = FMath::RadiansToDegrees(FMath::Atan2(ToCamera.Y, ToCamera.X));
	// The spin turns the yaw down from Base.Yaw.
	return FRotator::NormalizeAxis(Base.Yaw - EdgeOnYaw);
}
