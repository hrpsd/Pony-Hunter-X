// Copyright Sylvain Michel René Nowé 2026

#include "ShakeCameraManager.h"

void AShakeCameraManager::Shake(float Amount)
{
	ShakeAmount = FMath::Max(ShakeAmount, Amount);
}

void AShakeCameraManager::UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime)
{
	Super::UpdateViewTarget(OutVT, DeltaTime);

	if (ShakeAmount < 0.01f)
	{
		ShakeAmount = 0.f;
		return;
	}
	ShakeTime += DeltaTime;
	// Two unrelated wobbles per axis, so the shake does not look like a circle.
	const float T = ShakeTime;
	const float X = FMath::Sin(T * 71.f) * 0.7f + FMath::Sin(T * 113.f + 1.3f) * 0.3f;
	const float Y = FMath::Sin(T * 89.f + 0.5f) * 0.7f + FMath::Sin(T * 127.f + 2.1f) * 0.3f;
	const FRotationMatrix Axes(OutVT.POV.Rotation);
	OutVT.POV.Location += (Axes.GetUnitAxis(EAxis::Y) * X + Axes.GetUnitAxis(EAxis::Z) * Y) * ShakeAmount;
	// Halves about every 50 ms.
	ShakeAmount *= FMath::Exp(-DeltaTime * 14.f);
}
