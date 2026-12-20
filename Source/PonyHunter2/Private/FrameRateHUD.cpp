// Copyright Sylvain Michel René Nowé 2026

#include "FrameRateHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Rendering/SlateRenderer.h"

void AFrameRateHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!bShowFrameRate || !Canvas)
	{
		return;
	}

	// Real time between frames, so neither time dilation nor pausing skews the figure.
	const double Now = FPlatformTime::Seconds();
	if (LastFrameTime > 0.0)
	{
		TimeCounted += Now - LastFrameTime;
		++FramesCounted;
	}
	LastFrameTime = Now;
	if (FramesCounted > 0 && TimeCounted >= RefreshInterval)
	{
		ShownFramesPerSecond = static_cast<float>(FramesCounted / TimeCounted);
		ShownMilliseconds = static_cast<float>(TimeCounted * 1000.0 / FramesCounted);
		FramesCounted = 0;
		TimeCounted = 0.0;
	}
	if (ShownFramesPerSecond <= 0.f)
	{
		return;
	}

	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;
	if (!Font)
	{
		return;
	}
	const FString Text = FString::Printf(TEXT("%.0f FPS  (%.1f ms)"), ShownFramesPerSecond, ShownMilliseconds);
	// Readable whatever the resolution: about 3% of the screen height.
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 1080.f * 2.2f);
	float TextWidth = 0.f;
	float TextHeight = 0.f;
	Canvas->TextSize(Font, Text, TextWidth, TextHeight, Scale, Scale);

	const FVector2D TextPosition((Canvas->ClipX - TextWidth) * 0.5f, Canvas->ClipY - TextHeight - Canvas->ClipY * 0.015f);

	// A dark, see-through plate behind the text, so it reads over the grass.
	const FVector2D Padding(TextHeight * 0.5f, TextHeight * 0.15f);
	FCanvasTileItem Plate(TextPosition - Padding, FVector2D(TextWidth, TextHeight) + Padding * 2.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
	Plate.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Plate);

	DrawSharpText(Font, Text, TextPosition, FLinearColor::White, Scale);
}

FVector2D AFrameRateHUD::DrawSharpText(UFont* SizeFont, const FString& Text, FVector2D Position, const FLinearColor& Color, float Scale, float Align, bool bBold, FVector2D ShadowOffset, float ShadowAlpha)
{
	// The engine's small canvas fonts blur when scaled up, so draw Roboto at the size the scaled font would have.
	float Width = 0.f;
	float Height = 0.f;
	Canvas->TextSize(SizeFont, Text, Width, Height, Scale, Scale);
	FSlateFontInfo FontInfo = SizeFont->GetLegacySlateFontInfo();
	FontInfo.Size = FMath::Max(1.f, FMath::RoundToFloat(Height * 0.64f));
	if (bBold)
	{
		FontInfo.TypefaceFontName = TEXT("Bold");
	}
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const FVector2D Measured = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, FontInfo);
		// Keep the line's height, so layouts made for the canvas font still fit; centre the new glyphs in it.
		Position.Y += (Height - Measured.Y) * 0.5f;
		Width = Measured.X;
	}
	Position.X -= Width * Align;
	FCanvasTextItem Item(Position, FText::FromString(Text), FontInfo, Color);
	Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, ShadowAlpha * Color.A), ShadowOffset);
	Canvas->DrawItem(Item);
	return FVector2D(Width, Height);
}
