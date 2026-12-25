// Copyright Sylvain Michel René Nowé 2026

#include "CritterActor.h"

#include "CountrysidePainter.h"
#include "PaperFlipbook.h"
#include "PaperFlipbookComponent.h"
#include "ParallaxLandscapeActor.h"

namespace
{
	namespace Ground = CountrysidePainter::Ground;

	/** Half the width of the view on the plane of the horses, with a little room for the camera's shake. */
	constexpr float ViewHalfWidth = 1530.f;
	/** Seconds of one drift up and down in flight. */
	constexpr float BobSeconds = 2.4f;
}

ACritterActor::ACritterActor()
{
	PrimaryActorTick.bCanEverTick = true;

	Flipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("Flipbook"));
	Flipbook->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Flipbook->SetGenerateOverlapEvents(false);
	Flipbook->SetCastShadow(false);
	SetRootComponent(Flipbook);
}

void ACritterActor::Cross(const FCritterKind& InKind, int32 Row, bool bGoRight, AParallaxLandscapeActor* Landscape, int32 SortIndex)
{
	Kind = InKind;
	if (!Kind.Flipbook)
	{
		Destroy();
		return;
	}
	Row = RowIndex = FMath::Clamp(Row, 0, Ground::NumRows - 1);
	const float GroundZ = GetGroundZ();
	GroundScale = Ground::ScaleAt(GroundZ);

	const float Pace = FMath::FRandRange(0.9f, 1.15f);
	XSpeed = (bGoRight ? 1.f : -1.f) * Kind.Speed * Pace * GroundScale / Ground::ScaleAt(Ground::BaseSpeedGroundZ);

	Flipbook->SetFlipbook(Kind.Flipbook);
	Flipbook->SetLooping(true);
	// The steps keep pace with the ground.
	Flipbook->SetPlayRate(Pace);
	Flipbook->PlayFromStart();
	Flipbook->SetTranslucentSortPriority(Landscape ? Landscape->GetHorseSortPriority(Row, SortIndex) : SortIndex * 2);

	const FVector ArtSize = Kind.Flipbook->GetRenderBounds().BoxExtent * 2.0;
	const float Scale = Kind.Height * GroundScale / FMath::Max(1.f, static_cast<float>(ArtSize.Z));
	SetActorScale3D(FVector(bGoRight == Kind.bFacesRight ? Scale : -Scale, 1.f, Scale));

	// Feet a little into the grass, as the horses' hooves.
	BaseZ = GroundZ + (FMath::FRandRange(Kind.Altitude.X, Kind.Altitude.Y) - 10.f) * GroundScale;
	EdgeX = ViewHalfWidth + static_cast<float>(ArtSize.X) * Scale * 0.5f;
	Age = FMath::FRandRange(0.f, BobSeconds);
	SetActorLocation(FVector(bGoRight ? -EdgeX : EdgeX, 0.f, BaseZ + LiftNow()));
}

void ACritterActor::Hit()
{
	if (bLive)
	{
		bLive = false;
		Spin.Start(*this);
		// Frozen in the pose it was hit in while it spins.
		Flipbook->Stop();
	}
}

float ACritterActor::GetGroundZ() const
{
	return Ground::RowGroundZ[RowIndex];
}

float ACritterActor::LiftNow() const
{
	float Lift = Kind.Bob * FMath::Sin(Age * UE_TWO_PI / BobSeconds);
	if (Kind.Hop > 0.f)
	{
		const float Phase = Flipbook->GetPlaybackPosition() / FMath::Max(0.01f, Flipbook->GetFlipbookLength());
		Lift += Kind.Hop * FMath::Square(FMath::Sin((Phase - Kind.HopLanding) * UE_PI));
	}
	return Lift * GroundScale;
}

void ACritterActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bLive)
	{
		if (Spin.Advance(*this, DeltaSeconds))
		{
			Destroy();
		}
		return;
	}

	Age += DeltaSeconds;
	const float X = static_cast<float>(GetActorLocation().X) + XSpeed * DeltaSeconds;
	SetActorLocation(FVector(X, 0.f, BaseZ + LiftNow()));
	if (XSpeed > 0.f ? X > EdgeX : X < -EdgeX)
	{
		Destroy();
	}
}
