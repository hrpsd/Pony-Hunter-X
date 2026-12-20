// Copyright Sylvain Michel René Nowé 2026


#include "HorseActor.h"

#include "CountrysidePainter.h"
#include "ParallaxLandscapeActor.h"

#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"

namespace
{
	namespace Ground = CountrysidePainter::Ground;

	/** Seconds a row change takes. */
	constexpr float RowChangeSeconds = 1.6f;
	/** How fast a hit horse's spin dies away (per second), and the spin speed, in degrees per second, at which it goes. */
	constexpr float SpinSlowdown = 1.5f;
	constexpr float SpinEndSpeed = 150.0f;
	/** How much faster a startled horse goes, and for how long. */
	constexpr float StartleBoost = 1.7f;
	constexpr float StartleSeconds = 2.5f;
}

AHorseActor::AHorseActor()
{
	PrimaryActorTick.bCanEverTick = true;

	rotationSpeed = 0.0f;

	horseRace = FMath::RandRange(0, 1);
	horseGender = FMath::RandRange(0, 1);

	xSpeed = -walkSpeed;

	bgFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("Background Flipbook"));
	SetRootComponent(bgFlipbook);

	fgFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("Foreground Flipbook"));
	fgFlipbook->SetupAttachment(bgFlipbook);

}

void AHorseActor::BeginPlay()
{
	Super::BeginPlay();

	PlayAnimation(WALK);

	jumper = FMath::FRand() < jumperShare;
	jumpCountdown = FMath::FRandRange(jumpInterval.X, jumpInterval.Y);

	spawnTime = GetWorld()->GetTimeSeconds();

	bodyColor = FLinearColor::MakeRandomColor();
	bgFlipbook->SetSpriteColor(bodyColor);

	UpdateGait(0.0f);
}

void AHorseActor::PlaceOnRow(int32 Row, bool bWalkRight, float SpeedFactor, AParallaxLandscapeActor* Landscape, int32 SortIndex)
{
	row = targetRow = FMath::Clamp(Row, 0, Ground::NumRows - 1);
	rowBlend = 0.0f;
	groundZ = Ground::RowGroundZ[row];
	direction = bWalkRight ? 1.0f : -1.0f;
	flipped = bWalkRight;
	speedFactor = SpeedFactor;
	landscape = Landscape;
	sortIndex = SortIndex;
	SetSortPriority(Landscape ? Landscape->GetHorseSortPriority(row, sortIndex) : sortIndex * 2);
	UpdateGait(0.0f);
	SetActorScale3D(FVector(scale * FMath::Sign(-xSpeed), 1.0f, scale));
	SetActorLocation(FVector(bWalkRight ? -2000.0f : 2000.0f, 0.0f, rowY));
}

void AHorseActor::PlanRowChange(int32 NewRow, float Delay)
{
	NewRow = FMath::Clamp(NewRow, 0, Ground::NumRows - 1);
	if (NewRow == row || rowBlend > 0.0f)
	{
		return;
	}
	targetRow = NewRow;
	rowChangeDelay = Delay;
}

void AHorseActor::MakeGolden()
{
	golden = true;
	bodyColor = FLinearColor(1.0f, 0.62f, 0.02f);
	bgFlipbook->SetSpriteColor(bodyColor);
	// The golden pony walks on without jumping, so it is easy to read as one.
	jumper = false;
}

void AHorseActor::Startle()
{
	if (!moving)
	{
		return;
	}
	startleTime = StartleSeconds;
	if (!jumping)
	{
		startleJump = true;
		jumpCountdown = 0.0f;
	}
}

void AHorseActor::UpdateGait(float DeltaTime)
{
	// Drift towards the new row, once the wait is over; the horse draws among the new row's scenery past halfway.
	if (targetRow != row)
	{
		if (rowChangeDelay > 0.0f)
		{
			rowChangeDelay -= DeltaTime;
		}
		else
		{
			const bool bWasBeforeHalf = rowBlend < 0.5f;
			rowBlend = FMath::Min(1.0f, rowBlend + DeltaTime / RowChangeSeconds);
			groundZ = FMath::Lerp(Ground::RowGroundZ[row], Ground::RowGroundZ[targetRow], FMath::SmoothStep(0.0f, 1.0f, rowBlend));
			if (bWasBeforeHalf && rowBlend >= 0.5f)
			{
				AParallaxLandscapeActor* Landscape = landscape.Get();
				SetSortPriority(Landscape ? Landscape->GetHorseSortPriority(targetRow, sortIndex) : sortIndex * 2);
			}
			if (rowBlend >= 1.0f)
			{
				row = targetRow;
				rowBlend = 0.0f;
			}
		}
	}

	// Each row walks on the landscape's ground at its own height: the lower the row, the nearer it is, so the
	// bigger and faster its horses (see Ground::BaseSpeedGroundZ). The scenery is sized the same way.
	scale = Ground::ScaleAt(groundZ);
	// Hooves a little into the grass.
	rowY = groundZ + (Ground::HorseFootDrop - 10.0f) * scale;

	startleTime = FMath::Max(0.0f, startleTime - DeltaTime);
	const float boost = startleTime > 0.0f ? StartleBoost : 1.0f;
	xSpeed = direction * walkSpeed * speedFactor * boost * scale / Ground::ScaleAt(Ground::BaseSpeedGroundZ);

	// The walk cycle plays faster in step with the speed, so the hooves keep pace with the ground.
	const float rate = 1.5f * speedFactor * boost;
	if (!FMath::IsNearlyEqual(rate, playRate))
	{
		playRate = rate;
		bgFlipbook->SetPlayRate(rate);
		fgFlipbook->SetPlayRate(rate);
	}
}

void AHorseActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!moving)
	{
		// Spin about the vertical axis, slowing down, but never slower than SpinEndSpeed. Once that slow, the horse
		// goes as it turns edge-on, which comes every half turn.
		const float speed = FMath::Max(FMath::Abs(rotationSpeed) * 30.0f, SpinEndSpeed);
		float turn = spinAngle + speed * DeltaTime;
		bool gone = false;
		if (speed <= SpinEndSpeed)
		{
			const float phase = EdgeOnSpinAngle();
			const float edgeOn = phase + FMath::CeilToFloat((spinAngle - phase) / 180.0f) * 180.0f;
			if (turn >= edgeOn)
			{
				turn = edgeOn;
				gone = true;
			}
		}
		spinAngle = turn;
		SetActorRotation(FRotator(spinBase.Pitch, spinBase.Yaw - spinAngle, spinBase.Roll));
		rotationSpeed *= FMath::Exp(-SpinSlowdown * DeltaTime);
		if (gone)
		{
			Destroy();
		}
		return;
	}

	UpdateGait(DeltaTime);
	SetActorScale3D(FVector(scale * FMath::Sign(-xSpeed), 1.0f, scale));

	// Jumpers leap now and then, keeping their pace, and walk on once the jump has played through. A jump starts as
	// the walk comes round to its first frame, the pose closest to the jump's first one, and the walk starts again
	// from there, the pose closest to the jump's last one. The jump frames sit lower and further forward on their
	// bigger canvas, so the horse is moved at each switch to keep its body in place and its hooves on the ground.
	// Where the body sits in the first and last jump frames relative to the walk frames, in sprite units:
	static const FVector2f jumpFits[2][2] = {
		{FVector2f(87.0f, -125.0f), FVector2f(67.0f, -125.0f)}, // boy: first, last
		{FVector2f(89.0f, -104.0f), FVector2f(67.0f, -104.0f)}, // girl: first, last
	};
	const FVector2f* fit = jumpFits[horseGender];
	// Sprite X to world X, as the actor scale maps it: mirrored for the horses walking right.
	const float spriteToWorldX = scale * FMath::Sign(-xSpeed);

	FVector location = GetActorLocation();
	if (jumping)
	{
		if (!bgFlipbook->IsPlaying())
		{
			jumping = false;
			jumpCountdown = FMath::FRandRange(jumpInterval.X, jumpInterval.Y);
			PlayAnimation(WALK);
			location.X += fit[1].X * spriteToWorldX;
			jumpLift = 0.0f;
			lastWalkFrame = 0;
		}
	}
	else if (jumper || startleJump)
	{
		jumpCountdown -= DeltaTime;
		const int32 walkFrame = bgFlipbook->GetPlaybackPositionInFrames();
		if (jumpCountdown < 0.0f && walkFrame < lastWalkFrame)
		{
			jumping = true;
			startleJump = false;
			PlayAnimation(JUMP);
			location.X -= fit[0].X * spriteToWorldX;
			jumpLift = -fit[0].Y;
		}
		lastWalkFrame = walkFrame;
	}

	location.X += xSpeed * DeltaTime;
	location.Z = rowY + jumpLift * scale;
	SetActorLocation(location);

	if (direction < 0.0f && location.X < -2000.0f || direction > 0.0f && location.X > 2000.0f)
	{
		Destroy();
	}
}

void AHorseActor::PlayAnimation(int animation)
{
	const int first = horseRace * 8 + horseGender * 4 + animation * 2;
	if (!flipbooks.IsValidIndex(first + FG))
	{
		return;
	}
	const bool loop = animation == WALK;
	for (UPaperFlipbookComponent* flipbook : {bgFlipbook, fgFlipbook})
	{
		flipbook->SetFlipbook(flipbooks[first + (flipbook == bgFlipbook ? BG : FG)]);
		flipbook->SetLooping(loop);
		flipbook->PlayFromStart();
	}

	// The unicorn line art and its canvases are bigger than the pony body it covers, so it is shifted onto the body.
	// The offsets were measured by matching its outline to the edge of the body fill, and hold for every frame.
	if (horseRace == UNICORN)
	{
		static const FVector2f unicornOffsets[2][2] = {
			{FVector2f(-49.0f, 38.0f), FVector2f(-65.0f, 48.0f)}, // boy: walk, jump
			{FVector2f(-48.0f, 40.0f), FVector2f(-65.0f, 70.0f)}, // girl: walk, jump
		};
		const FVector2f offset = unicornOffsets[horseGender][animation];
		fgFlipbook->SetRelativeLocation(FVector(offset.X, 0.0f, offset.Y));
	}
}

void AHorseActor::SetSortPriority(int priority)
{
	bgFlipbook->SetTranslucentSortPriority(priority);
	fgFlipbook->SetTranslucentSortPriority(priority + 1);
}

float AHorseActor::EdgeOnSpinAngle() const
{
	// The horse is flat in its own XZ plane, and it is seen edge-on when that plane runs through the camera: when its
	// X axis points along the ground to the camera. The perspective camera sees the horses off to the side at an angle,
	// so that is only a quarter turn for a horse right in front of it.
	const APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return 90.0f;
	}
	const FVector toCamera = PlayerController->PlayerCameraManager->GetCameraLocation() - GetActorLocation();
	const float edgeOnYaw = FMath::RadiansToDegrees(FMath::Atan2(toCamera.Y, toCamera.X));
	// The spin turns the yaw down from spinBase.Yaw.
	return FRotator::NormalizeAxis(spinBase.Yaw - edgeOnYaw);
}

void AHorseActor::Hit()
{
	if (!moving)
	{
		return;
	}
	moving = false;
	rotationSpeed = -60.0f;
	spinAngle = 0.0f;
	spinBase = GetActorRotation();
	// Frozen in the pose it was hit in while it spins.
	bgFlipbook->Stop();
	fgFlipbook->Stop();
}
