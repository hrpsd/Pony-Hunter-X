// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"

#include "ShakeCameraManager.generated.h"

/** Camera manager that can shake the view for a moment, for the kick of a shot. */
UCLASS()
class PONYHUNTER2_API AShakeCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

public:
	/** Shakes the view by up to Amount world units; the shake dies away by itself. Stronger shakes override weaker ones. */
	void Shake(float Amount);

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

private:
	float ShakeAmount = 0.f;
	float ShakeTime = 0.f;
};
