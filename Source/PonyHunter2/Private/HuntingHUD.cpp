// Copyright Sylvain Michel René Nowé 2026

#include "HuntingHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "HorseActor.h"
#include "HuntingGameMode.h"

namespace
{
	constexpr float PopupLife = 1.1f;
	constexpr float FlashLife = 0.1f;
	constexpr float WaveBannerLife = 2.2f;
	constexpr float PlaneUnitsOnScreen = 1688.f;

	const FLinearColor Gold(1.f, 0.82f, 0.3f);
	const FLinearColor Dim(0.75f, 0.75f, 0.75f);

	FString WithThousands(int32 Value)
	{
		FString Digits = FString::FromInt(FMath::Abs(Value));
		for (int32 At = Digits.Len() - 3; At > 0; At -= 3)
		{
			Digits.InsertAt(At, TEXT(","));
		}
		return Value < 0 ? TEXT("-") + Digits : Digits;
	}
}

void AHuntingHUD::AddPopup(const FVector2D& ScreenPosition, const FString& Text, const FLinearColor& Color, float Size, float Delay)
{
	FPopup& Popup = Popups.AddDefaulted_GetRef();
	Popup.Position = ScreenPosition;
	Popup.Text = Text;
	Popup.Color = Color;
	Popup.Size = Size;
	Popup.Age = -Delay;
}

void AHuntingHUD::AddPuff(const FVector2D& ScreenPosition, const FLinearColor& Color, int32 Count, float Spread)
{
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FSpeck& Speck = Specks.AddDefaulted_GetRef();
		Speck.Position = ScreenPosition;
		const float Angle = FMath::FRandRange(0.f, UE_TWO_PI);
		const float Speed = FMath::FRandRange(120.f, 420.f) * Spread;
		Speck.Velocity = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle) - 0.4f) * Speed;
		Speck.Color = Color * FMath::FRandRange(0.8f, 1.1f);
		Speck.Color.A = 1.f;
		Speck.Size = FMath::FRandRange(7.f, 15.f);
		Speck.Life = FMath::FRandRange(0.35f, 0.7f);
	}
}

void AHuntingHUD::Flash(const FVector2D& ScreenPosition)
{
	FlashPosition = ScreenPosition;
	FlashAge = 0.f;
}

UTexture2D* AHuntingHUD::GetDisc(bool bPremultiplied)
{
	TObjectPtr<UTexture2D>& Disc = bPremultiplied ? GlowDisc : SoftDisc;
	if (Disc)
	{
		return Disc;
	}
	constexpr int32 Size = 64;
	Disc = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, bPremultiplied ? TEXT("T_HUD_GlowDisc") : TEXT("T_HUD_SoftDisc"));
	if (!Disc)
	{
		return nullptr;
	}
	FTexture2DMipMap& Mip = Disc->GetPlatformData()->Mips[0];
	FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const float DX = (X + 0.5f) / Size * 2.f - 1.f;
			const float DY = (Y + 0.5f) / Size * 2.f - 1.f;
			// A solid core with a soft rim.
			const float Falloff = 1.f - FMath::SmoothStep(0.35f, 1.f, FMath::Sqrt(DX * DX + DY * DY));
			const uint8 Alpha = static_cast<uint8>(Falloff * 255.f);
			const uint8 White = bPremultiplied ? Alpha : 255;
			Pixels[Y * Size + X] = FColor(White, White, White, Alpha);
		}
	}
	Mip.BulkData.Unlock();
	Disc->UpdateResource();
	return Disc;
}

FVector2D AHuntingHUD::DrawLine(UFont* Font, const FString& Text, FVector2D Position, const FLinearColor& Color, float Scale, float Align)
{
	// Titles, scores and banners in bold.
	return DrawSharpText(Font, Text, Position, Color, Scale, Align, Font == GEngine->GetLargeFont(), FVector2D(2.f, 2.f) * UIScale, 0.7f);
}

void AHuntingHUD::DrawPlate(FVector2D Position, FVector2D Size, float Alpha)
{
	FCanvasTileItem Plate(Position, Size, FLinearColor(0.f, 0.f, 0.f, Alpha));
	Plate.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Plate);
}

void AHuntingHUD::DrawDisc(const FVector2D& Center, float Radius, const FLinearColor& Color, bool bAdditive)
{
	UTexture2D* Disc = GetDisc(bAdditive);
	if (!Disc || !Disc->GetResource())
	{
		return;
	}
	// Added light has no alpha to fade it: the colour carries the fade instead.
	const FLinearColor Tint = bAdditive ? FLinearColor(Color.R * Color.A, Color.G * Color.A, Color.B * Color.A, 1.f) : Color;
	FCanvasTileItem Item(Center - FVector2D(Radius, Radius), Disc->GetResource(), FVector2D(Radius, Radius) * 2.f, Tint);
	Item.BlendMode = bAdditive ? SE_BLEND_Additive : SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void AHuntingHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine)
	{
		return;
	}
	UIScale = Canvas->ClipY / 1080.f * 1.3f;
	const float DeltaSeconds = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;

	DrawGoldenSparkles();
	DrawEffects(DeltaSeconds);

	const AHuntingGameMode* Game = GetWorld() ? GetWorld()->GetAuthGameMode<AHuntingGameMode>() : nullptr;
	if (!Game)
	{
		return;
	}
	switch (Game->GetState())
	{
	case ERoundState::Ready:
		DrawStartScreen(*Game);
		break;
	case ERoundState::Playing:
		DrawRoundInfo(*Game);
		DrawAmmo(*Game);
		DrawWaveBanner(*Game);
		break;
	case ERoundState::Results:
		DrawResults(*Game);
		break;
	}
}

void AHuntingHUD::DrawRoundInfo(const AHuntingGameMode& Game)
{
	UFont* Large = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	const float Margin = 28.f * UIScale;

	// Score and combo, top left.
	FVector2D Cursor(Margin, Margin);
	DrawPlate(Cursor - FVector2D(14.f, 8.f) * UIScale, FVector2D(380.f, Game.GetCombo() > 0 ? 122.f : 80.f) * UIScale, 0.4f);
	DrawLine(Medium, TEXT("SCORE"), Cursor, Dim, 1.6f * UIScale);
	DrawLine(Large, WithThousands(Game.GetScore()), Cursor + FVector2D(110.f * UIScale, -6.f * UIScale), FLinearColor::White, 2.2f * UIScale);
	if (Game.GetCombo() > 0)
	{
		Cursor.Y += 66.f * UIScale;
		const int32 Multiplier = Game.GetComboMultiplier();
		const FString ComboText = Multiplier > 1 ? FString::Printf(TEXT("COMBO %d   x%d"), Game.GetCombo(), Multiplier) : FString::Printf(TEXT("COMBO %d"), Game.GetCombo());
		DrawLine(Medium, ComboText, Cursor, Multiplier > 1 ? Gold : FLinearColor::White, 1.7f * UIScale);
	}

	// Time and wave, top right; the last ten seconds in red.
	const float TimeLeft = Game.GetTimeLeft();
	const int32 Seconds = FMath::CeilToInt32(TimeLeft);
	const FVector2D Right(Canvas->ClipX - Margin, Margin);
	DrawPlate(Right - FVector2D(260.f, 8.f) * UIScale, FVector2D(274.f, 122.f) * UIScale, 0.4f);
	const FLinearColor TimeColor = TimeLeft < 10.f && FMath::Frac(TimeLeft) > 0.5f ? FLinearColor(1.f, 0.3f, 0.25f) : FLinearColor::White;
	DrawLine(Large, FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60), Right + FVector2D(0.f, -6.f * UIScale), TimeColor, 2.2f * UIScale, 1.f);
	DrawLine(Medium, FString::Printf(TEXT("WAVE %d / %d"), Game.GetWave() + 1, Game.NumWaves), Right + FVector2D(0.f, 66.f * UIScale), Dim, 1.6f * UIScale, 1.f);
}

void AHuntingHUD::DrawAmmo(const AHuntingGameMode& Game)
{
	UFont* Medium = GEngine->GetMediumFont();
	const float Margin = 28.f * UIScale;
	const FVector2D CartridgeSize(18.f * UIScale, 54.f * UIScale);
	const float Gap = 10.f * UIScale;
	const FVector2D Origin(Margin, Canvas->ClipY - Margin - CartridgeSize.Y);
	const int32 Count = Game.MagazineSize;
	DrawPlate(Origin - FVector2D(12.f, 10.f) * UIScale, FVector2D(Count * (CartridgeSize.X + Gap) + 14.f * UIScale, CartridgeSize.Y + 20.f * UIScale), 0.4f);

	// Loaded rounds in brass, spent ones dark; while reloading they fill up from the left.
	const float Loaded = Game.IsReloading() ? Game.GetReloadProgress() * Count : static_cast<float>(Game.GetAmmo());
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector2D Position = Origin + FVector2D(Index * (CartridgeSize.X + Gap), 0.f);
		const float Fill = FMath::Clamp(Loaded - Index, 0.f, 1.f);
		const bool bFull = Game.IsReloading() ? Fill >= 1.f : Index < Game.GetAmmo();
		FCanvasTileItem Case(Position + FVector2D(0.f, CartridgeSize.Y * 0.3f), FVector2D(CartridgeSize.X, CartridgeSize.Y * 0.7f), bFull ? FLinearColor(0.85f, 0.62f, 0.22f) : FLinearColor(0.18f, 0.16f, 0.14f, 0.8f));
		Case.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Case);
		FCanvasTileItem Bullet(Position + FVector2D(CartridgeSize.X * 0.15f, 0.f), FVector2D(CartridgeSize.X * 0.7f, CartridgeSize.Y * 0.32f), bFull ? FLinearColor(0.7f, 0.42f, 0.25f) : FLinearColor(0.12f, 0.11f, 0.1f, 0.8f));
		Bullet.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(Bullet);
	}

	const FVector2D TextAt(Origin.X + Count * (CartridgeSize.X + Gap) + 16.f * UIScale, Origin.Y + 10.f * UIScale);
	if (Game.IsReloading())
	{
		DrawLine(Medium, TEXT("RELOADING..."), TextAt, Gold, 1.5f * UIScale);
	}
	else if (Game.GetAmmo() == 0)
	{
		const float Blink = FMath::Frac(GetWorld()->GetRealTimeSeconds() * 2.f) < 0.5f ? 1.f : 0.5f;
		DrawLine(Medium, TEXT("RELOAD!  (R or right-click)"), TextAt, FLinearColor(1.f, 0.4f, 0.3f, Blink), 1.5f * UIScale);
	}
}

void AHuntingHUD::DrawWaveBanner(const AHuntingGameMode& Game)
{
	const float Age = Game.GetWaveAge();
	if (Age > WaveBannerLife)
	{
		return;
	}
	const float Alpha = FMath::Clamp(Age / 0.2f, 0.f, 1.f) * FMath::Clamp((WaveBannerLife - Age) / 0.5f, 0.f, 1.f);
	const FString Text = Game.GetWave() == Game.NumWaves - 1 ? TEXT("FINAL WAVE") : FString::Printf(TEXT("WAVE %d"), Game.GetWave() + 1);
	DrawLine(GEngine->GetLargeFont(), Text, FVector2D(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.3f), FLinearColor(1.f, 1.f, 1.f, Alpha), 3.f * UIScale, 0.5f);
}

void AHuntingHUD::DrawHighScores(const AHuntingGameMode& Game, FVector2D& Cursor, int32 Highlight)
{
	const TArray<int32>& Scores = Game.GetHighScores();
	if (Scores.Num() == 0)
	{
		return;
	}
	UFont* Medium = GEngine->GetMediumFont();
	Cursor.Y += 18.f * UIScale;
	DrawLine(Medium, TEXT("BEST SCORES"), Cursor, Dim, 1.5f * UIScale, 0.5f);
	Cursor.Y += 40.f * UIScale;
	for (int32 Place = 0; Place < Scores.Num(); ++Place)
	{
		const bool bMine = Place == Highlight;
		DrawLine(Medium, FString::Printf(TEXT("%d.   %s"), Place + 1, *WithThousands(Scores[Place])), Cursor, bMine ? Gold : FLinearColor::White, (bMine ? 1.7f : 1.5f) * UIScale, 0.5f);
		Cursor.Y += 36.f * UIScale;
	}
}

void AHuntingHUD::DrawStartScreen(const AHuntingGameMode& Game)
{
	UFont* Large = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	const float Width = 900.f * UIScale;
	const float Height = (Game.GetHighScores().Num() > 0 ? 600.f + 36.f * Game.GetHighScores().Num() : 530.f) * UIScale;
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	DrawPlate(Center - FVector2D(Width, Height) * 0.5f, FVector2D(Width, Height), 0.72f);

	FVector2D Cursor(Center.X, Center.Y - Height * 0.5f + 30.f * UIScale);
	DrawLine(Large, TEXT("PONY HUNTER X"), Cursor, Gold, 3.2f * UIScale, 0.5f);
	Cursor.Y += 110.f * UIScale;
	const TCHAR* Lines[] = {
		TEXT("Score as many hits as you can before time runs out."),
		TEXT("Far rows score more, and mid-air hits score double."),
		TEXT("Hits in a row build a combo multiplier; a miss breaks it."),
		TEXT("Trees and bushes stop your shots."),
		TEXT("Six shots: reload with R or right-click."),
	};
	for (const TCHAR* Line : Lines)
	{
		DrawLine(Medium, Line, Cursor, FLinearColor::White, 1.5f * UIScale, 0.5f);
		Cursor.Y += 40.f * UIScale;
	}
	Cursor.Y += 6.f * UIScale;
	DrawLine(Medium, TEXT("Never shoot the golden pony!"), Cursor, Gold, 1.7f * UIScale, 0.5f);
	Cursor.Y += 50.f * UIScale;
	DrawHighScores(Game, Cursor, -1);
	Cursor.Y += 20.f * UIScale;
	const float Blink = 0.8f + 0.2f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 4.f);
	DrawLine(Large, TEXT("CLICK TO START"), Cursor, FLinearColor(1.f, 1.f, 1.f, Blink), 2.f * UIScale, 0.5f);
}

void AHuntingHUD::DrawResults(const AHuntingGameMode& Game)
{
	UFont* Large = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	const float Width = 760.f * UIScale;
	const float Height = (520.f + 36.f * Game.GetHighScores().Num()) * UIScale;
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
	const float Appear = FMath::Clamp(Game.GetResultsAge() / 0.3f, 0.f, 1.f);
	DrawPlate(Center - FVector2D(Width, Height) * 0.5f, FVector2D(Width, Height), 0.75f * Appear);

	FVector2D Cursor(Center.X, Center.Y - Height * 0.5f + 30.f * UIScale);
	DrawLine(Large, TEXT("TIME UP!"), Cursor, Gold, 3.f * UIScale, 0.5f);
	Cursor.Y += 100.f * UIScale;
	DrawLine(Large, FString::Printf(TEXT("Score  %s"), *WithThousands(Game.GetScore())), Cursor, FLinearColor::White, 2.2f * UIScale, 0.5f);
	Cursor.Y += 66.f * UIScale;
	if (Game.GetLastPlace() == 0)
	{
		const float Pulse = 0.7f + 0.3f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 6.f);
		DrawLine(Medium, TEXT("NEW HIGH SCORE!"), Cursor, FLinearColor(1.f, 0.82f * Pulse + 0.1f, 0.3f), 1.8f * UIScale, 0.5f);
		Cursor.Y += 46.f * UIScale;
	}
	const int32 Accuracy = Game.GetShots() > 0 ? FMath::RoundToInt32(100.f * Game.GetHits() / Game.GetShots()) : 0;
	DrawLine(Medium, FString::Printf(TEXT("Hits %d of %d shots   -   accuracy %d%%"), Game.GetHits(), Game.GetShots(), Accuracy), Cursor, FLinearColor::White, 1.5f * UIScale, 0.5f);
	Cursor.Y += 40.f * UIScale;
	DrawLine(Medium, FString::Printf(TEXT("Best combo %d"), Game.GetBestCombo()), Cursor, FLinearColor::White, 1.5f * UIScale, 0.5f);
	Cursor.Y += 46.f * UIScale;
	DrawHighScores(Game, Cursor, Game.GetLastPlace());
	if (Game.CanRestart())
	{
		Cursor.Y += 20.f * UIScale;
		const float Blink = 0.8f + 0.2f * FMath::Sin(GetWorld()->GetRealTimeSeconds() * 4.f);
		DrawLine(Large, TEXT("CLICK TO PLAY AGAIN"), Cursor, FLinearColor(1.f, 1.f, 1.f, Blink), 1.8f * UIScale, 0.5f);
	}
}

void AHuntingHUD::DrawGoldenSparkles()
{
	const float Time = GetWorld()->GetTimeSeconds();
	for (TActorIterator<AHorseActor> It(GetWorld()); It; ++It)
	{
		if (!It->IsGolden() || !It->moving)
		{
			continue;
		}
		const FVector Screen = Project(It->GetActorLocation(), false);
		if (Screen.Z <= 0.f)
		{
			continue;
		}
		const float HorseHeight = 980.f * It->scale / PlaneUnitsOnScreen * Canvas->ClipY;
		// A few twinkles that come and go around the body, each at its own pace.
		for (int32 Index = 0; Index < 6; ++Index)
		{
			const float Phase = Time * (1.3f + 0.27f * Index) + Index * 1.7f;
			const float Life = FMath::Frac(Phase);
			const float Seed = FMath::FloorToFloat(Phase) * 12.9898f + Index * 78.233f;
			const FVector2D Offset(FMath::Frac(FMath::Sin(Seed) * 43758.5453f) - 0.5f, FMath::Frac(FMath::Sin(Seed * 1.7f) * 24634.6345f) - 0.5f);
			const float Glow = FMath::Sin(Life * UE_PI);
			DrawDisc(FVector2D(Screen.X, Screen.Y) + Offset * HorseHeight * FVector2D(1.1f, 0.7f), HorseHeight * 0.06f * (0.5f + Glow), FLinearColor(1.f, 0.85f, 0.4f, Glow), true);
		}
	}
}

void AHuntingHUD::DrawEffects(float DeltaSeconds)
{
	// Muzzle flash: a hot core in a wider warm glow.
	if (FlashAge < FlashLife)
	{
		const float Strength = 1.f - FlashAge / FlashLife;
		DrawDisc(FlashPosition, 90.f * UIScale * (0.7f + 0.3f * Strength), FLinearColor(1.f, 0.7f, 0.3f, Strength * 0.8f), true);
		DrawDisc(FlashPosition, 34.f * UIScale, FLinearColor(1.f, 1.f, 0.9f, Strength), true);
	}
	FlashAge += DeltaSeconds;

	for (int32 Index = Specks.Num() - 1; Index >= 0; --Index)
	{
		FSpeck& Speck = Specks[Index];
		Speck.Age += DeltaSeconds;
		if (Speck.Age >= Speck.Life)
		{
			Specks.RemoveAtSwap(Index);
			continue;
		}
		Speck.Velocity.Y += 700.f * DeltaSeconds;
		Speck.Velocity *= FMath::Exp(-2.5f * DeltaSeconds);
		Speck.Position += Speck.Velocity * DeltaSeconds * UIScale;
		FLinearColor Color = Speck.Color;
		Color.A = 1.f - Speck.Age / Speck.Life;
		DrawDisc(Speck.Position, Speck.Size * UIScale, Color, false);
	}

	UFont* Large = GEngine->GetLargeFont();
	for (int32 Index = Popups.Num() - 1; Index >= 0; --Index)
	{
		FPopup& Popup = Popups[Index];
		Popup.Age += DeltaSeconds;
		if (Popup.Age >= PopupLife)
		{
			Popups.RemoveAt(Index);
			continue;
		}
		if (Popup.Age < 0.f)
		{
			continue;
		}
		// Pops in a little big, then rises and fades.
		const float Pop = 1.f + 0.35f * FMath::Max(0.f, 1.f - Popup.Age / 0.12f);
		FLinearColor Color = Popup.Color;
		Color.A = FMath::Clamp((PopupLife - Popup.Age) / 0.4f, 0.f, 1.f);
		const FVector2D Position = Popup.Position - FVector2D(0.f, (40.f + 90.f * Popup.Age) * UIScale);
		DrawLine(Large, Popup.Text, Position, Color, 1.6f * Popup.Size * Pop * UIScale, 0.5f);
	}
}
