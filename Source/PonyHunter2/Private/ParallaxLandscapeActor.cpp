// Copyright Sylvain Michel René Nowé 2026

#include "ParallaxLandscapeActor.h"

#include "Async/ParallelFor.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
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
#include "HorseTextureQuality.h"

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

	/** Adds the mip levels below the one already in OutMips. */
	void BuildMips(int32 Width, int32 Height, FMipChain& OutMips)
	{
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

	/** Paints a layer and its full mip chain. Safe to call from worker threads. */
	void PaintMipChain(ECountryLayer Layer, uint32 Seed, FMipChain& OutMips)
	{
		const CountrysidePainter::FLayerSpec Spec = CountrysidePainter::GetLayerSpec(ToPainterLayer(Layer));
		OutMips.emplace_back();
		CountrysidePainter::PaintLayer(ToPainterLayer(Layer), Seed, OutMips.back());
		BuildMips(Spec.Width, Spec.Height, OutMips);
	}

	/** The painter's parallel loops, run on the task graph. */
	void RunParallel(int32_t Count, const std::function<void(int32_t)>& Fn)
	{
		ParallelFor(Count, [&Fn](int32 Index) { Fn(Index); });
	}

	/** Makes a texture of a painted mip chain, leaving out its first SkipMips levels. Width and Height are the first level's. */
	UTexture2D* CreateTexture(int32 Width, int32 Height, bool bTileX, const FMipChain& Mips, int32 SkipMips, const FString& Name)
	{
		SkipMips = FMath::Clamp(SkipMips, 0, static_cast<int32>(Mips.size()) - 1);
		Width = FMath::Max(1, Width >> SkipMips);
		Height = FMath::Max(1, Height >> SkipMips);
		const FName TextureName = MakeUniqueObjectName(GetTransientPackage(), UTexture2D::StaticClass(), FName(*Name));
		UTexture2D* Texture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8, TextureName);
		if (!Texture)
		{
			return nullptr;
		}

		FTexturePlatformData* PlatformData = Texture->GetPlatformData();
		int32 MipWidth = Width;
		int32 MipHeight = Height;
		for (int32 MipIndex = 0; MipIndex < static_cast<int32>(Mips.size()) - SkipMips; ++MipIndex)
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
			const std::vector<uint8_t>& Pixels = Mips[static_cast<size_t>(MipIndex + SkipMips)];
			Mip->BulkData.Lock(LOCK_READ_WRITE);
			void* Dest = Mip->BulkData.Realloc(static_cast<int64>(Pixels.size()));
			FMemory::Memcpy(Dest, Pixels.data(), Pixels.size());
			Mip->BulkData.Unlock();
			MipWidth = FMath::Max(1, MipWidth / 2);
			MipHeight = FMath::Max(1, MipHeight / 2);
		}

		Texture->SRGB = true;
		Texture->Filter = TF_Trilinear;
		Texture->AddressX = bTileX ? TA_Wrap : TA_Clamp;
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
	// The backdrop barely moves: even the hills are farther than the field's far edge.
	AddLayer(ECountryLayer::Sky, 0.f, 0.f, 800.f);
	AddLayer(ECountryLayer::Clouds, 0.01f, 3.f, 700.f);
	AddLayer(ECountryLayer::Mountains, 0.02f, 0.f, 650.f);
	AddLayer(ECountryLayer::FarHills, 0.035f, 0.f, 550.f);
	// The ground only shows its far edge, which moves as what stands there.
	AddLayer(ECountryLayer::FieldGround, CountrysidePainter::Field::ParallaxAt(CountrysidePainter::Field::FarEdgeZ), 0.f, 450.f);
	// Standing far below the bottom of the view, as fast as a scale of about 1.5 gives.
	AddLayer(ECountryLayer::FrontTrees, 1.6f, 0.f, -600.f);
}

int32 AParallaxLandscapeActor::GetLayerSortPriority(ECountryLayer Layer) const
{
	const int32 Index = static_cast<int32>(Layer);
	return LayerPriorities.IsValidIndex(Index) ? LayerPriorities[Index] : BaseSortPriority + Index;
}

int32 AParallaxLandscapeActor::GetHorseSortPriority(int32 Row, int32 HorseIndex) const
{
	const int32 First = RowPriorities.Num() > 0 ? RowPriorities[FMath::Clamp(Row, 0, RowPriorities.Num() - 1)] : GetLayerSortPriority(ECountryLayer::FieldGround) + 1;
	// Two values per horse, kept within the room left for the row.
	const int32 Slot = FMath::Abs(HorseIndex) % (LayerSortStep / 2 - 1);
	return First + Slot * 2;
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

	// Painting is pure CPU work on private buffers, so every layer, and the field, can be painted at once.
	const uint32 PaintSeed = bRandomizeSeed ? static_cast<uint32>(FMath::Rand()) : static_cast<uint32>(Seed);
	const double StartTime = FPlatformTime::Seconds();
	std::vector<FMipChain> Painted(static_cast<size_t>(LayerStates.Num()));
	CountrysidePainter::FFieldArt FieldArt;
	ParallelFor(LayerStates.Num() + 1, [this, PaintSeed, &Painted, &FieldArt](int32 Index)
	{
		if (Index == LayerStates.Num())
		{
			CountrysidePainter::PaintField(PaintSeed, RunParallel, FieldArt);
			return;
		}
		PaintMipChain(LayerStates[Index].Layer, PaintSeed, Painted[static_cast<size_t>(Index)]);
	});
	std::vector<FMipChain> PageMips(FieldArt.Pages.size());
	CoverMaskWidth = FieldArt.PageWidth >> CoverCellShift;
	CoverMasks.Reset();
	CoverMasks.SetNum(static_cast<int32>(FieldArt.Pages.size()));
	CoverMaskHeights.Reset();
	for (int32 Height : FieldArt.PageHeights)
	{
		CoverMaskHeights.Add(Height >> CoverCellShift);
	}
	ParallelFor(static_cast<int32>(FieldArt.Pages.size()), [this, &FieldArt, &PageMips](int32 Page)
	{
		// A cell is solid where any of its texels is mostly opaque.
		const std::vector<uint8_t>& Pixels = FieldArt.Pages[static_cast<size_t>(Page)];
		const int32 Width = FieldArt.PageWidth;
		TArray<uint8>& Mask = CoverMasks[Page];
		Mask.SetNumZeroed(CoverMaskWidth * CoverMaskHeights[Page]);
		for (int32 Y = 0; Y < (CoverMaskHeights[Page] << CoverCellShift); ++Y)
		{
			const uint8_t* Row = Pixels.data() + static_cast<size_t>(Y) * Width * 4;
			uint8* MaskRow = Mask.GetData() + (Y >> CoverCellShift) * CoverMaskWidth;
			for (int32 X = 0; X < (CoverMaskWidth << CoverCellShift); ++X)
			{
				if (Row[X * 4 + 3] >= 160)
				{
					MaskRow[X >> CoverCellShift] = 1;
				}
			}
		}

		FMipChain& Mips = PageMips[static_cast<size_t>(Page)];
		Mips.push_back(MoveTemp(FieldArt.Pages[static_cast<size_t>(Page)]));
		BuildMips(FieldArt.PageWidth, FieldArt.PageHeights[static_cast<size_t>(Page)], Mips);
	});
	UE_LOG(LogTemp, Log, TEXT("ParallaxLandscapeActor: painted %d layers and %d field things on %d pages (seed %u) in %.0f ms"), LayerStates.Num(), static_cast<int32>(FieldArt.Items.size()), static_cast<int32>(FieldArt.Pages.size()), PaintSeed, (FPlatformTime::Seconds() - StartTime) * 1000.0);

	// The field's things, far to near, cut into runs drawn by one mesh each: a run ends where the page changes and
	// where a horse row goes. Flat patches of turf all come first, under everything that stands.
	FieldThings.Reset();
	FieldRuns.Reset();
	TArray<int32> RunPages;
	TArray<int32> RunRowsInFront;
	{
		int32 LastPage = -1;
		int32 LastRows = -1;
		for (const CountrysidePainter::FFieldItem& Item : FieldArt.Items)
		{
			const CountrysidePainter::FFieldSprite& Sprite = FieldArt.Sprites[static_cast<size_t>(Item.Sprite)];
			const float PageHeight = static_cast<float>(FieldArt.PageHeights[static_cast<size_t>(Sprite.Page)]);
			const float PageWidth = static_cast<float>(FieldArt.PageWidth);
			FFieldThing& Thing = FieldThings.AddDefaulted_GetRef();
			Thing.X = Item.X;
			Thing.Parallax = CountrysidePainter::Field::ParallaxAt(Item.BaseZ);
			const float Units = Item.UnitsPerTexel;
			Thing.Left = (Item.bFlip ? -(Sprite.W - Sprite.FootX) : -Sprite.FootX) * Units;
			Thing.Right = Thing.Left + Sprite.W * Units;
			Thing.Top = Item.BaseZ + Sprite.FootY * Units;
			Thing.Bottom = Thing.Top - Sprite.H * Units;
			const float U0 = Sprite.X / PageWidth;
			const float U1 = (Sprite.X + Sprite.W) / PageWidth;
			Thing.UVTopLeft = FVector2D(Item.bFlip ? U1 : U0, Sprite.Y / PageHeight);
			Thing.UVBottomRight = FVector2D(Item.bFlip ? U0 : U1, (Sprite.Y + Sprite.H) / PageHeight);
			Thing.BaseZ = Item.BaseZ;
			Thing.Page = Sprite.Page;
			// Bushes, ferns and trees stop shots; grass, flowers and turf let them through.
			Thing.bCover = !Item.bFlat && Thing.Top - Thing.Bottom > 110.f;

			// The horse rows this thing stands in front of: it covers their horses.
			int32 Rows = 0;
			if (!Item.bFlat)
			{
				for (float RowZ : CountrysidePainter::Ground::RowGroundZ)
				{
					Rows += Item.BaseZ < RowZ ? 1 : 0;
				}
			}
			if (Sprite.Page != LastPage || Rows != LastRows)
			{
				FFieldRun& Run = FieldRuns.AddDefaulted_GetRef();
				Run.First = FieldThings.Num() - 1;
				RunPages.Add(Sprite.Page);
				RunRowsInFront.Add(Rows);
				LastPage = Sprite.Page;
				LastRows = Rows;
			}
			FieldRuns.Last().End = FieldThings.Num();
		}
	}

	// Sort priorities, far to near: the backdrop and the ground, the field's runs with room for each row's horses
	// before the first run in front of that row, then the front trees.
	LayerPriorities.Init(BaseSortPriority, static_cast<int32>(ECountryLayer::FrontTrees) + 1);
	RowPriorities.Init(0, CountrysidePainter::Ground::NumRows);
	int32 Priority = BaseSortPriority;
	for (int32 Kind = 0; Kind <= static_cast<int32>(ECountryLayer::FieldGround); ++Kind)
	{
		LayerPriorities[Kind] = Priority++;
	}
	TArray<int32> RunPriorities;
	int32 RowsPlaced = 0;
	auto PlaceRowsUpTo = [&](int32 Rows)
	{
		// Rows are counted from the far one: the n-th row in front of which things stand is row NumRows - n.
		for (; RowsPlaced < Rows; ++RowsPlaced)
		{
			RowPriorities[CountrysidePainter::Ground::NumRows - 1 - RowsPlaced] = Priority;
			Priority += LayerSortStep;
		}
	};
	for (int32 Run = 0; Run < FieldRuns.Num(); ++Run)
	{
		PlaceRowsUpTo(RunRowsInFront[Run]);
		RunPriorities.Add(Priority++);
	}
	PlaceRowsUpTo(CountrysidePainter::Ground::NumRows);
	LayerPriorities[static_cast<int32>(ECountryLayer::FrontTrees)] = Priority;
	if (Priority > 32767)
	{
		UE_LOG(LogTemp, Warning, TEXT("ParallaxLandscapeActor: %d field runs leave too little room for the sort priorities."), FieldRuns.Num());
	}

	// The scenery goes with the horses: at half resolution its largest mip level is left out. It is still painted at
	// full size, which keeps the art and the cover masks the same.
	const UHorseTextureQuality* Quality = GEngine ? GEngine->GetEngineSubsystem<UHorseTextureQuality>() : nullptr;
	const int32 SkipMips = Quality && Quality->IsHalfResolution() ? 1 : 0;
	uint64 TextureBytes = 0;
	auto CountBytes = [&TextureBytes, SkipMips](const FMipChain& Mips)
	{
		for (size_t Mip = static_cast<size_t>(SkipMips); Mip < Mips.size(); ++Mip)
		{
			TextureBytes += Mips[Mip].size();
		}
	};

	for (int32 Index = 0; Index < LayerStates.Num(); ++Index)
	{
		const ECountryLayer Layer = LayerStates[Index].Layer;
		const FString LayerName = UTF8_TO_TCHAR(CountrysidePainter::GetLayerName(ToPainterLayer(Layer)));
		const CountrysidePainter::FLayerSpec Spec = CountrysidePainter::GetLayerSpec(ToPainterLayer(Layer));

		UTexture2D* Texture = CreateTexture(Spec.Width, Spec.Height, Spec.bTileX, Painted[static_cast<size_t>(Index)], SkipMips, FString::Printf(TEXT("T_Countryside_%s"), *LayerName));
		CountBytes(Painted[static_cast<size_t>(Index)]);
		Painted[static_cast<size_t>(Index)] = FMipChain();

		UMaterialInstanceDynamic* LayerMID = UMaterialInstanceDynamic::Create(Material, this);
		LayerMID->SetTextureParameterValue(SpriteTextureParameter, Texture);
		LayerMeshes.Add(MakeMesh(FString::Printf(TEXT("Countryside_%s"), *LayerName), LayerMID, GetLayerSortPriority(Layer)));
		LayerTextures.Add(Texture);
		LayerMaterials.Add(LayerMID);
	}

	for (int32 Page = 0; Page < static_cast<int32>(PageMips.size()); ++Page)
	{
		UTexture2D* Texture = CreateTexture(FieldArt.PageWidth, FieldArt.PageHeights[static_cast<size_t>(Page)], false, PageMips[static_cast<size_t>(Page)], SkipMips, FString::Printf(TEXT("T_Field_%d"), Page));
		CountBytes(PageMips[static_cast<size_t>(Page)]);
		PageMips[static_cast<size_t>(Page)] = FMipChain();
		UMaterialInstanceDynamic* PageMID = UMaterialInstanceDynamic::Create(Material, this);
		PageMID->SetTextureParameterValue(SpriteTextureParameter, Texture);
		FieldTextures.Add(Texture);
		FieldMaterials.Add(PageMID);
	}
	UE_LOG(LogTemp, Log, TEXT("ParallaxLandscapeActor: %s resolution scenery, %llu MB of textures"), SkipMips > 0 ? TEXT("half") : TEXT("full"), TextureBytes >> 20);
	for (int32 Run = 0; Run < FieldRuns.Num(); ++Run)
	{
		FieldMeshes.Add(MakeMesh(FString::Printf(TEXT("Field_%d"), Run), FieldMaterials[RunPages[Run]], RunPriorities[Run]));
	}
}

UProceduralMeshComponent* AParallaxLandscapeActor::MakeMesh(const FString& Name, UMaterialInstanceDynamic* Material, int32 SortPriority)
{
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this, FName(*Name));
	Mesh->SetupAttachment(GetRootComponent());
	// Vertices are written in world space.
	Mesh->SetUsingAbsoluteLocation(true);
	Mesh->SetUsingAbsoluteRotation(true);
	Mesh->SetUsingAbsoluteScale(true);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	// Far things draw first; the horse rows slot in between (GetHorseSortPriority).
	Mesh->SetTranslucentSortPriority(SortPriority);
	Mesh->RegisterComponent();
	Mesh->SetWorldTransform(FTransform::Identity);
	Mesh->SetMaterial(0, Material);
	AddInstanceComponent(Mesh);
	return Mesh;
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
	// Each field thing moves at its own fraction of this; kept within a whole number of periods of every speed would
	// need a common multiple, so it simply grows (doubles keep it exact for days).
	Travel += static_cast<double>(ScrollSpeed) * DeltaSeconds;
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
	PlaneOrigin = GetActorLocation();
	PlaneRight = Right;
	PlaneUp = Up;
	PlaneForward = Forward;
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
	TArray<int32> Triangles = {0, 2, 1, 1, 2, 3};
	TArray<FVector> Normals = {-Forward, -Forward, -Forward, -Forward};
	TArray<FColor> Colors = {FColor::White, FColor::White, FColor::White, FColor::White};
	TArray<FProcMeshTangent> Tangents = {FProcMeshTangent(Right, false), FProcMeshTangent(Right, false), FProcMeshTangent(Right, false), FProcMeshTangent(Right, false)};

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

	// The field, on the gameplay plane: each thing where the ground under its foot has scrolled to, brought back by
	// whole periods to the stretch of the field just left of the view's left edge onwards.
	const double ViewLeft = MinX - Margin;
	const TArray<FVector> NoNormals;
	const TArray<FVector2D> NoUVs;
	const TArray<FColor> NoColors;
	const TArray<FProcMeshTangent> NoTangents;
	for (int32 RunIndex = 0; RunIndex < FieldRuns.Num() && RunIndex < FieldMeshes.Num(); ++RunIndex)
	{
		FFieldRun& Run = FieldRuns[RunIndex];
		UProceduralMeshComponent* Mesh = FieldMeshes[RunIndex];
		if (!Mesh)
		{
			continue;
		}
		const int32 Count = Run.End - Run.First;
		Vertices.SetNumUninitialized(Count * 4, EAllowShrinking::No);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FFieldThing& Thing = FieldThings[Run.First + Index];
			const double Start = ViewLeft - Thing.Right;
			double X = Thing.X - Travel * Thing.Parallax - Start;
			X = Start + (X - FMath::FloorToDouble(X / CountrysidePainter::Field::Period) * CountrysidePainter::Field::Period);
			const FVector Left = PlaneOrigin + Right * (X + Thing.Left);
			const FVector RightSide = PlaneOrigin + Right * (X + Thing.Right);
			FVector* Quad = &Vertices[Index * 4];
			Quad[0] = Left + Up * Thing.Top;
			Quad[1] = RightSide + Up * Thing.Top;
			Quad[2] = Left + Up * Thing.Bottom;
			Quad[3] = RightSide + Up * Thing.Bottom;
		}
		if (Run.bSectionCreated)
		{
			Mesh->UpdateMeshSection(0, Vertices, NoNormals, NoUVs, NoColors, NoTangents);
			continue;
		}
		TArray<int32> RunTriangles;
		TArray<FVector> RunNormals;
		TArray<FVector2D> RunUVs;
		TArray<FColor> RunColors;
		TArray<FProcMeshTangent> RunTangents;
		RunTriangles.Reserve(Count * 6);
		RunUVs.Reserve(Count * 4);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FFieldThing& Thing = FieldThings[Run.First + Index];
			const int32 V = Index * 4;
			RunTriangles.Append({V, V + 2, V + 1, V + 1, V + 2, V + 3});
			RunUVs.Append({Thing.UVTopLeft, FVector2D(Thing.UVBottomRight.X, Thing.UVTopLeft.Y), FVector2D(Thing.UVTopLeft.X, Thing.UVBottomRight.Y), Thing.UVBottomRight});
		}
		RunNormals.Init(-Forward, Count * 4);
		RunColors.Init(FColor::White, Count * 4);
		RunTangents.Init(FProcMeshTangent(Right, false), Count * 4);
		Mesh->CreateMeshSection(0, Vertices, RunTriangles, RunNormals, RunUVs, RunColors, RunTangents, false);
		Run.bSectionCreated = true;
	}
}

bool AParallaxLandscapeActor::RayToPlane(const FVector& Start, const FVector& Direction, FVector2D& OutPlanePoint) const
{
	const double Along = FVector::DotProduct(Direction, PlaneForward);
	if (FMath::Abs(Along) <= UE_KINDA_SMALL_NUMBER)
	{
		return false;
	}
	OutPlanePoint = WorldToPlane(Start + Direction * (FVector::DotProduct(PlaneOrigin - Start, PlaneForward) / Along));
	return true;
}

FVector2D AParallaxLandscapeActor::WorldToPlane(const FVector& World) const
{
	return FVector2D(FVector::DotProduct(World - PlaneOrigin, PlaneRight), FVector::DotProduct(World - PlaneOrigin, PlaneUp));
}

bool AParallaxLandscapeActor::IsCoveredAt(const FVector2D& PlanePoint, float GroundZ) const
{
	const double Period = CountrysidePainter::Field::Period;
	for (const FFieldThing& Thing : FieldThings)
	{
		if (!Thing.bCover || Thing.BaseZ >= GroundZ || PlanePoint.Y > Thing.Top || PlanePoint.Y < Thing.Bottom || !CoverMasks.IsValidIndex(Thing.Page))
		{
			continue;
		}
		// Across from the thing's foot, brought back by whole periods to its picture's left edge onwards.
		double Across = PlanePoint.X - (Thing.X - Travel * Thing.Parallax) - Thing.Left;
		Across -= FMath::FloorToDouble(Across / Period) * Period;
		const double Width = Thing.Right - Thing.Left;
		if (Across > Width)
		{
			continue;
		}
		const double U = FMath::Lerp(Thing.UVTopLeft.X, Thing.UVBottomRight.X, Across / Width);
		const double V = FMath::Lerp(Thing.UVTopLeft.Y, Thing.UVBottomRight.Y, (Thing.Top - PlanePoint.Y) / (Thing.Top - Thing.Bottom));
		const int32 X = FMath::Clamp(static_cast<int32>(U * CoverMaskWidth), 0, CoverMaskWidth - 1);
		const int32 Y = FMath::Clamp(static_cast<int32>(V * CoverMaskHeights[Thing.Page]), 0, CoverMaskHeights[Thing.Page] - 1);
		if (CoverMasks[Thing.Page][Y * CoverMaskWidth + X])
		{
			return true;
		}
	}
	return false;
}
