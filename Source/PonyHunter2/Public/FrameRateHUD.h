// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"

#include "FrameRateHUD.generated.h"

/** Shows the frame rate at the bottom centre of the screen. */
UCLASS()
class PONYHUNTER2_API AFrameRateHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Whether the frame rate is shown. */
	UPROPERTY(EditAnywhere, Category = "Frame Rate")
	bool bShowFrameRate = true;

	/** Seconds between two updates of the figure, so it can be read. */
	UPROPERTY(EditAnywhere, Category = "Frame Rate", meta = (ClampMin = "0.05"))
	float RefreshInterval = 0.25f;

protected:
	/**
	 * Draws a line of text as big as SizeFont drawn at Scale would be, but rendered at that size, so it stays sharp.
	 * Align 0 puts Position at the left of the text, 0.5 in its middle, 1 at its right. Returns the text's size.
	 */
	FVector2D DrawSharpText(UFont* SizeFont, const FString& Text, FVector2D Position, const FLinearColor& Color, float Scale, float Align = 0.f, bool bBold = false, FVector2D ShadowOffset = FVector2D(2.f, 2.f), float ShadowAlpha = 0.6f);

private:
	/** Frames and real time counted since the figure was last updated. */
	int32 FramesCounted = 0;
	double TimeCounted = 0.0;
	double LastFrameTime = 0.0;

	/** The figures shown: frames per second, and milliseconds per frame. */
	float ShownFramesPerSecond = 0.f;
	float ShownMilliseconds = 0.f;
};
