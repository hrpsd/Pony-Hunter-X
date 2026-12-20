// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "FrameRateHUD.h"

#include "HuntingHUD.generated.h"

class AHuntingGameMode;
class UFont;
class UTexture2D;

/**
 * The game's screen: score, combo, time and wave, ammunition, the start and results screens, and the short-lived
 * feedback of the shots (score numbers, muzzle flash, puffs). The frame rate stays at the bottom centre.
 */
UCLASS()
class PONYHUNTER2_API AHuntingHUD : public AFrameRateHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** A line of text rising from a screen point and fading, after Delay seconds. Size scales the text. */
	void AddPopup(const FVector2D& ScreenPosition, const FString& Text, const FLinearColor& Color, float Size = 1.f, float Delay = 0.f);

	/** A burst of Count specks flying out from a screen point. Spread scales how far. */
	void AddPuff(const FVector2D& ScreenPosition, const FLinearColor& Color, int32 Count, float Spread = 1.f);

	/** A muzzle flash at a screen point. */
	void Flash(const FVector2D& ScreenPosition);

private:
	struct FPopup
	{
		FVector2D Position;
		FString Text;
		FLinearColor Color;
		float Size = 1.f;
		float Age = 0.f;
	};

	struct FSpeck
	{
		FVector2D Position;
		FVector2D Velocity;
		FLinearColor Color;
		float Size = 1.f;
		float Age = 0.f;
		float Life = 0.5f;
	};

	TArray<FPopup> Popups;
	TArray<FSpeck> Specks;
	FVector2D FlashPosition = FVector2D::ZeroVector;
	float FlashAge = 100.f;

	/**
	 * A soft white disc, drawn tinted: for the specks with its alpha, and for the flash and the golden pony's sparkles
	 * added to the screen. Additive drawing ignores alpha, so that one has the fade in its colour (premultiplied).
	 */
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> SoftDisc;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GlowDisc;

	/** Screen height over 1080: everything is sized from it. */
	float UIScale = 1.f;

	UTexture2D* GetDisc(bool bPremultiplied);

	/** Draws text with a shadow, Align 0 at the left of Position, 0.5 centred, 1 at the right. Returns its size. */
	FVector2D DrawLine(UFont* Font, const FString& Text, FVector2D Position, const FLinearColor& Color, float Scale, float Align = 0.f);
	void DrawPlate(FVector2D Position, FVector2D Size, float Alpha = 0.5f);
	void DrawDisc(const FVector2D& Center, float Radius, const FLinearColor& Color, bool bAdditive);

	void DrawRoundInfo(const AHuntingGameMode& Game);
	void DrawAmmo(const AHuntingGameMode& Game);
	void DrawWaveBanner(const AHuntingGameMode& Game);
	void DrawStartScreen(const AHuntingGameMode& Game);
	void DrawResults(const AHuntingGameMode& Game);
	void DrawHighScores(const AHuntingGameMode& Game, FVector2D& Cursor, int32 Highlight);
	void DrawGoldenSparkles();
	void DrawEffects(float DeltaSeconds);
};
