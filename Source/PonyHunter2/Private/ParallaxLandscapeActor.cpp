// Copyright Sylvain Michel René Nowé 2026

#include "ParallaxLandscapeActor.h"

#include "Async/ParallelFor.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "TextureResource.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/Package.h"

#include "CountrysidePainter.h"

namespace
{
	const TCHAR* const SpriteMaterialPath = TEXT("/Paper2D/TranslucentUnlitSpriteMaterial.TranslucentUnlitSpriteMaterial");
	const FName SpriteTextureParameter(TEXT("SpriteTexture"));

	using FMipChain = std::vector<std::vector<uint8_t>>;

	static_assert(static_cast<int32>(ECountryLayer::FrontTrees) + 1 == static_cast<int32>(CountrysidePainter::ELayer::Count), "ECountryLayer must list the painter's layers, in the same order");

	CountrysidePainter::ELayer ToPainterLayer(ECountryLayer Layer)
	{
		return static_cast<CountrysidePainter::ELayer>(static_cast<int32>(Layer));
	}

	/** Paints a layer and its full mip chain. Safe to call from worker threads. */
	void PaintMipChain(ECountryLayer Layer, uint32 Seed, FMipChain& OutMips)
	{
		const CountrysidePainter::FLayerSpec Spec = CountrysidePainter::GetLayerSpec(ToPainterLayer(Layer));
		OutMips.emplace_back();
		CountrysidePainter::PaintLayer(ToPainterLayer(Layer), Seed, OutMips.back());
		int32 Width = Spec.Width;
		int32 Height = Spec.Height;
		while (Width > 1 || Height > 1)
		{
			std::vector<uint8_t> Next;
			int32 NextWidth = 0;
			int32 NextHeight = 0;
			CountrysidePainter::Downsample(OutMips.back(), Width, Height, Next, NextWidth, NextHeight);
			OutMips.push_back(MoveTemp(Next));
			Width = NextWidth;
			Height = NextHeight;
		}
	}

	UTexture2D* CreateLayerTexture(const CountrysidePainter::FLayerSpec& Spec, const FMipChain& Mips, const FString& Name)
	{
		const FName TextureName = MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), FName(*Name));
		UTexture2D* Texture = UTexture2D::CreateTransient(Spec.Width, Spec.Height, PF_B8G8R8A8, TextureName);
		if (!Texture)
		{
			return nullptr;
		}

		FTexturePlatformData* PlatformData = Texture->GetPlatformData();
		int32 MipWidth = Spec.Width;
		int32 MipHeight = Spec.Height;
		for (int32 MipIndex = 0; MipIndex < static_cast<int32>(Mips.size()); ++MipIndex)
		{
			FTexture2DMipMap* Mip = nullptr;
			if (MipIndex == 0)
			{
				Mip = &PlatformData->Mips[0];
			}
			else
			{
				Mip = new FTexture2DMipMap(MipWidth, MipHeight, 1);
				PlatformData->Mips.Add(Mip);
			}
			const std::vector<uint8_t>& Pixels = Mips[static_cast<size_t>(MipIndex)];
			Mip->BulkData.Lock(LOCK_READ_WRITE);
			void* Dest = Mip->BulkData.Realloc(static_cast<int64>(Pixels.size()));
			FMemory::Memcpy(Dest, Pixels.data(), Pixels.size());
			Mip->BulkData.Unlock();
			MipWidth = FMath::Max(1, MipWidth / 2);
			MipHeight = FMath::Max(1, MipHeight / 2);
		}

		Texture->SRGB = true;
		Texture->Filter = TF_Trilinear;
		Texture->AddressX = Spec.bTileX ? TA_Wrap : TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->NeverStream = true;
		Texture->UpdateResource();
		return Texture;
	}
}

AParallaxLandscapeActor::AParallaxLandscapeActor()
{
	PrimaryActorTick.bCanEverTick = true;
	// Lay the quads out after the camera has moved this frame.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> SpriteMaterial(SpriteMaterialPath);
	if (SpriteMaterial.Succeeded())
	{
		LayerMaterial = SpriteMaterial.Object;
	}

	auto AddLayer = [this](ECountryLayer Layer, float ParallaxFactor, float Drift, float DepthBehindPlane)
	{
		FCountryParallaxLayer& Config = LandscapeLayers.AddDefaulted_GetRef();
		Config.Layer = Layer;
		Config.ParallaxFactor = ParallaxFactor;
		Config.Drift = Drift;
		Config.DepthBehindPlane = DepthBehindPlane;
	};
	AddLayer(ECountryLayer::Sky, 0.f, 0.f, 800.f);
	AddLayer(ECountryLayer::Clouds, 0.04f, 3.f, 700.f);
	AddLayer(ECountryLayer::Mountains, 0.05f, 0.f, 650.f);
	AddLayer(ECountryLayer::FarHills, 0.15f, 0.f, 550.f);
	AddLayer(ECountryLayer::Farmland, 0.3f, 0.f, 450.f);
	AddLayer(ECountryLayer::Meadow, 0.5f, 0.f, 300.f);
	AddLayer(ECountryLayer::Woods, 0.6f, 0.f, 220.f);
	AddLayer(ECountryLayer::Grove, 0.72f, 0.f, 120.f);
	AddLayer(ECountryLayer::Foreground, 0.85f, 0.f, 40.f);
	AddLayer(ECountryLayer::FrontTrees, 1.6f, 0.f, -600.f);

	// Each row walks on the ground of its layer, just above the crest of the next nearer one (see CountrysidePainter::Ground).
	HorseRowLayers = {ECountryLayer::Grove, ECountryLayer::Woods, ECountryLayer::Meadow};
}

int32 AParallaxLandscapeActor::GetLayerSortPriority(ECountryLayer Layer) const
{
	return BaseSortPriority + static_cast<int32>(Layer) * LayerSortStep;
}

int32 AParallaxLandscapeActor::GetHorseSortPriority(int32 Row, int32 HorseIndex) const
{
	const ECountryLayer Layer = HorseRowLayers.Num() > 0 ? HorseRowLayers[FMath::Clamp(Row, 0, HorseRowLayers.Num() - 1)] : ECountryLayer::Foreground;
	// Two values per horse, kept between this layer and the next one.
	const int32 Slot = FMath::Abs(HorseIndex) % (LayerSortStep / 2 - 1);
	return GetLayerSortPriority(Layer) + 1 + Slot * 2;
}

void AParallaxLandscapeActor::BeginPlay()
{
	Super::BeginPlay();
	BuildLayers();
	UpdateLayerQuads();
}

void AParallaxLandscapeActor::BuildLayers()
{
	// One state per enabled layer kind, ordered far to near.
	LayerStates.Reset();
	for (int32 Kind = 0; Kind <= static_cast<int32>(ECountryLayer::FrontTrees); ++Kind)
	{
		const FCountryParallaxLayer* Config = LandscapeLayers.FindByPredicate([Kind](const FCountryParallaxLayer& Candidate)
		{
			return Candidate.bEnabled && static_cast<int32>(Candidate.Layer) == Kind;
		});
		if (Config)
		{
			FLayerState& State = LayerStates.AddDefaulted_GetRef();
			State.Layer = Config->Layer;
			State.ParallaxFactor = Config->ParallaxFactor;
			State.Drift = Config->Drift;
			State.DepthBehindPlane = Config->DepthBehindPlane;
		}
	}

	UMaterialInterface* Material = LayerMaterial ? LayerMaterial.Get() : LoadObject<UMaterialInterface>(nullptr, SpriteMaterialPath);
	if (!Material)
	{
		UE_LOG(LogTemp, Warning, TEXT("ParallaxLandscapeActor: no layer material, the countryside will not be drawn."));
		LayerStates.Reset();
		return;
	}

	// Painting is pure CPU work on private buffers, so every layer can be painted at once.
	const uint32 PaintSeed = bRandomizeSeed ? static_cast<uint32>(FMath::Rand()) : static_cast<uint32>(Seed);
	const double StartTime = FPlatformTime::Seconds();
	std::vector<FMipChain> Painted(static_cast<size_t>(LayerStates.Num()));
	ParallelFor(LayerStates.Num(), [this, PaintSeed, &Painted](int32 Index)
	{
		PaintMipChain(LayerStates[Index].Layer, PaintSeed, Painted[static_cast<size_t>(Index)]);
	});
	UE_LOG(LogTemp, Log, TEXT("ParallaxLandscapeActor: painted %d layers (seed %u) in %.0f ms"), LayerStates.Num(), PaintSeed, (FPlatformTime::Seconds() - StartTime) * 1000.0);

	for (int32 Index = 0; Index < LayerStates.Num(); ++Index)
	{
		const ECountryLayer Layer = LayerStates[Index].Layer;
		const FString LayerName = UTF8_TO_TCHAR(CountrysidePainter::GetLayerName(ToPainterLayer(Layer)));

		UTexture2D* Texture = CreateLayerTexture(CountrysidePainter::GetLayerSpec(ToPainterLayer(Layer)), Painted[static_cast<size_t>(Index)], FString::Printf(TEXT("T_Countryside_%s"), *LayerName));
		Painted[static_cast<size_t>(Index)] = FMipChain();

		UMaterialInstanceDynamic* LayerMID = UMaterialInstanceDynamic::Create(Material, this);
		LayerMID->SetTextureParameterValue(SpriteTextureParameter, Texture);

		UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, FName(*FString::Printf(TEXT("Countryside_%s"), *LayerName)));
		Mesh->SetupAttachment(GetRootComponent());
		// Vertices are written in world space.
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		Mesh->SetUsingAbsoluteScale(true);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		// Far layers draw first; the horse rows slot in between (GetHorseSortPriority).
		Mesh->SetTranslucentSortPriority(GetLayerSortPriority(Layer));
		Mesh->RegisterComponent();
		Mesh->SetWorldTransform(FTransform::Identity);
		Mesh->SetMaterial(0, LayerMID);
		AddInstanceComponent(Mesh);

		LayerMeshes.Add(Mesh);
		LayerTextures.Add(Texture);
		LayerMaterials.Add(LayerMID);
	}
}

void AParallaxLandscapeActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	for (FLayerState& State : LayerStates)
	{
		const CountrysidePainter::FLayerSpec Spec = CountrysidePainter::GetLayerSpec(ToPainterLayer(State.Layer));
		if (Spec.bTileX)
		{
			const float Period = Spec.WidthUnits();
			State.Offset = FMath::Fmod(State.Offset + (ScrollSpeed * State.ParallaxFactor + State.Drift) * DeltaSeconds, Period);
			if (State.Offset < 0.f)
			{
				State.Offset += Period;
			}
		}
	}
	UpdateLayerQuads();
}

void AParallaxLandscapeActor::UpdateLayerQuads()
{
	UWorld* World = GetWorld();
	APlayerController* PlayerController = World ? World->GetFirstPlayerController() : nullptr;
	if (!PlayerController || !PlayerController->PlayerCameraManager || LayerMeshes.Num() != LayerStates.Num())
	{
		return;
	}
	int32 ViewWidth = 0;
	int32 ViewHeight = 0;
	PlayerController->GetViewportSize(ViewWidth, ViewHeight);
	if (ViewWidth <= 0 || ViewHeight <= 0)
	{
		return;
	}

	const FMinimalViewInfo& View = PlayerController->PlayerCameraManager->GetCameraCacheView();
	const FRotationMatrix CameraAxes(View.Rotation);
	const FVector Forward = CameraAxes.GetUnitAxis(EAxis::X);
	const FVector Right = CameraAxes.GetUnitAxis(EAxis::Y);
	const FVector Up = CameraAxes.GetUnitAxis(EAxis::Z);
	const bool bOrthographic = View.ProjectionMode == ECameraProjectionMode::Orthographic;

	// The gameplay plane faces the camera and goes through this actor.
	const FVector PlaneOrigin = GetActorLocation();
	const double PlaneDistance = FVector::DotProduct(PlaneOrigin - View.Location, Forward);
	if (!bOrthographic && PlaneDistance < 1.0)
	{
		return;
	}

	// The part of the gameplay plane that is on screen, in plane units (X right, Z up).
	double MinX = TNumericLimits<double>::Max();
	double MaxX = TNumericLimits<double>::Lowest();
	double MinZ = TNumericLimits<double>::Max();
	double MaxZ = TNumericLimits<double>::Lowest();
	const float ScreenW = static_cast<float>(ViewWidth);
	const float ScreenH = static_cast<float>(ViewHeight);
	const FVector2f Corners[] = {FVector2f(0.f, 0.f), FVector2f(ScreenW, 0.f), FVector2f(0.f, ScreenH), FVector2f(ScreenW, ScreenH)};
	for (const FVector2f& Corner : Corners)
	{
		FVector RayOrigin;
		FVector RayDirection;
		if (!PlayerController->DeprojectScreenPositionToWorld(Corner.X, Corner.Y, RayOrigin, RayDirection))
		{
			return;
		}
		const double Along = FVector::DotProduct(RayDirection, Forward);
		if (Along <= UE_KINDA_SMALL_NUMBER)
		{
			return;
		}
		const FVector Hit = RayOrigin + RayDirection * (FVector::DotProduct(PlaneOrigin - RayOrigin, Forward) / Along);
		const double X = FVector::DotProduct(Hit - PlaneOrigin, Right);
		const double Z = FVector::DotProduct(Hit - PlaneOrigin, Up);
		MinX = FMath::Min(MinX, X);
		MaxX = FMath::Max(MaxX, X);
		MinZ = FMath::Min(MinZ, Z);
		MaxZ = FMath::Max(MaxZ, Z);
	}
	const double Margin = (MaxX - MinX) * 0.03;

	TArray<FVector> Vertices;
	TArray<FVector2D> UVs;
	const TArray<int32> Triangles = {0, 2, 1, 1, 2, 3};
	const TArray<FVector> Normals = {-Forward, -Forward, -Forward, -Forward};
	const TArray<FColor> Colors = {FColor::White, FColor::White, FColor::White, FColor::White};
	const TArray<FProcMeshTangent> Tangents = {FProcMeshTangent(Right, false), FProcMeshTangent(Right, false), FProcMeshTangent(Right, false), FProcMeshTangent(Right, false)};

	for (int32 Index = 0; Index < LayerStates.Num(); ++Index)
	{
		FLayerState& State = LayerStates[Index];
		UProceduralMeshComponent* Mesh = LayerMeshes[Index];
		if (!Mesh)
		{
			continue;
		}
		const CountrysidePainter::FLayerSpec Spec = CountrysidePainter::GetLayerSpec(ToPainterLayer(State.Layer));

		// Only draw the band the layer has art for, unless it is meant to fill the view on that side.
		const double Left = MinX - Margin;
		const double RightEdge = MaxX + Margin;
		const double Top = Spec.bExtendUp ? MaxZ + Margin : FMath::Min(MaxZ + Margin, static_cast<double>(Spec.TopZ));
		const double Bottom = Spec.bExtendDown ? MinZ - Margin : FMath::Max(MinZ - Margin, static_cast<double>(Spec.BottomZ()));
		const bool bVisible = Top > Bottom;
		if (Mesh->IsVisible() != bVisible)
		{
			Mesh->SetVisibility(bVisible);
		}
		if (!bVisible)
		{
			continue;
		}

		// Layers in front of the plane must stay well clear of the camera's near clipping plane.
		const double Depth = FMath::Max(PlaneDistance + State.DepthBehindPlane, PlaneDistance * 0.1);
		auto ToWorld = [&](double X, double Z)
		{
			const FVector OnPlane = PlaneOrigin + Right * X + Up * Z;
			// Slide the point along its view ray so it keeps the same place on screen.
			return bOrthographic ? OnPlane + Forward * State.DepthBehindPlane : View.Location + (OnPlane - View.Location) * (Depth / PlaneDistance);
		};
		const double Scroll = Spec.bTileX ? State.Offset : 0.0;
		auto ToUV = [&](double X, double Z)
		{
			return FVector2D((X + Scroll - Spec.LeftX) / Spec.WidthUnits(), (Spec.TopZ - Z) / Spec.HeightUnits());
		};

		Vertices = {ToWorld(Left, Top), ToWorld(RightEdge, Top), ToWorld(Left, Bottom), ToWorld(RightEdge, Bottom)};
		UVs = {ToUV(Left, Top), ToUV(RightEdge, Top), ToUV(Left, Bottom), ToUV(RightEdge, Bottom)};
		if (State.bSectionCreated)
		{
			Mesh->UpdateMeshSection(0, Vertices, Normals, UVs, Colors, Tangents);
		}
		else
		{
			Mesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, Colors, Tangents, false);
			State.bSectionCreated = true;
		}
	}
}
