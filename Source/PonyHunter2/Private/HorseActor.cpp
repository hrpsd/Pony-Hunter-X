// Copyright Sylvain Michel René Nowé 2026


#include "HorseActor.h"

AHorseActor::AHorseActor()
{
	PrimaryActorTick.bCanEverTick = true;

	
	rotationSpeed = 0.0f;
	
	horseRace = FMath::RandRange(0, 1);
	horseGender = FMath::RandRange(0, 1);
	
	//scale = FMath::RandRange(0.4f, 1.0f);
	
	xSpeed = -150.0f;

	bgFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("Background Flipbook"));
	SetRootComponent(bgFlipbook);
	
	fgFlipbook = CreateDefaultSubobject<UPaperFlipbookComponent>(TEXT("Foreground Flipbook"));
	fgFlipbook->SetupAttachment(bgFlipbook);
		
}

void AHorseActor::BeginPlay()
{
	Super::BeginPlay();
	
	
	PlayAnimation(WALK);

	// The walk cycle plays faster in step with xSpeed, so the hooves keep pace with the ground.
	bgFlipbook->SetPlayRate(1.5f);
	fgFlipbook->SetPlayRate(1.5f);

	jumper = FMath::FRand() < jumperShare;
	jumpCountdown = FMath::FRandRange(jumpInterval.X, jumpInterval.Y);
	
	spawnTime = GetWorld()->GetTimeSeconds();
	
	bgFlipbook->SetSpriteColor(FLinearColor::MakeRandomColor());
	
}

void AHorseActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	SetActorScale3D(FVector(scale * FMath::Sign(-xSpeed), 1.0f, scale));
	
	FRotator rotation = GetActorRotation();
	rotation.Yaw += rotationSpeed * 30.0f * DeltaTime;
	SetActorRotation(rotation);
	rotationSpeed *= 0.99f;
	
	if (moving)
	{
		float sin, cos;
		FMath::SinCos(&sin, &cos, (GetWorld()->GetTimeSeconds() - spawnTime) * 3.0f);
		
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
		else if (jumper)
		{
			jumpCountdown -= DeltaTime;
			const int32 walkFrame = bgFlipbook->GetPlaybackPositionInFrames();
			if (jumpCountdown < 0.0f && walkFrame < lastWalkFrame)
			{
				jumping = true;
				PlayAnimation(JUMP);
				location.X -= fit[0].X * spriteToWorldX;
				jumpLift = -fit[0].Y;
			}
			lastWalkFrame = walkFrame;
		}

		location.X += xSpeed * DeltaTime;
		location.Z = rowY + jumpLift * scale; //+sin * scale * 300.0f;
		SetActorLocation(location);
		
		if (!flipped && location.X < -2000.0f || flipped && location.X > 2000.0f)
		{
			Destroy();
		}
	}
	else {
		if (rotationSpeed > -5.0f && ((int)rotation.Yaw % 360 > 90 || (int)rotation.Yaw % 360 > 270))
		{
			Destroy();
		}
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

void AHorseActor::Hit()
{
	rotationSpeed = -60.0f;
	moving = false;
}
