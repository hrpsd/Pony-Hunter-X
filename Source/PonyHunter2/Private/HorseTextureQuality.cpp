// Copyright Sylvain Michel René Nowé 2026

#include "HorseTextureQuality.h"

#include "DeviceProfiles/DeviceProfile.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureLODSettings.h"
#include "GenericPlatform/GenericApplication.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RHIGlobals.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"
#include "UObject/UObjectGlobals.h"

namespace
{
	/** The horse frames; the crosshair beside them has no mips and keeps its size. */
	bool IsHorseTexture(const UTexture2D* Texture)
	{
		if (!Texture || Texture->LODGroup != TEXTUREGROUP_Pixels2D)
		{
			return false;
		}
		const FString Path = Texture->GetPathName();
		return Path.StartsWith(TEXT("/Game/Horses/Textures/Pony/")) || Path.StartsWith(TEXT("/Game/Horses/Textures/Unicorn/"));
	}
}

void UHorseTextureQuality::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (GIsEditor)
	{
		return;
	}

	FDisplayMetrics Display;
	FDisplayMetrics::RebuildDisplayMetrics(Display);
	const uint64 VideoMemory = GRHIGlobals.GpuInfo.DedicatedVideoMemory;

	const bool bSmallDisplay = Display.PrimaryDisplayWidth > 0 && Display.PrimaryDisplayWidth <= HalfMaxDisplayWidth && Display.PrimaryDisplayHeight <= HalfMaxDisplayHeight;
	const bool bLittleMemory = VideoMemory > 0 && VideoMemory < HalfBelowVideoMemory;
	bHalfResolution = bSmallDisplay || bLittleMemory;
	const TCHAR* Reason = bSmallDisplay ? TEXT("display") : bLittleMemory ? TEXT("video memory") : TEXT("large display and enough video memory");

	FString Override;
	if (FParse::Value(FCommandLine::Get(), TEXT("HorseTextures="), Override))
	{
		bHalfResolution = Override.Equals(TEXT("Half"), ESearchCase::IgnoreCase);
		Reason = TEXT("command line");
	}

	UE_LOG(LogTemp, Log, TEXT("HorseTextureQuality: %s resolution horses (%s; display %dx%d, %llu MB video memory)"),
		bHalfResolution ? TEXT("half") : TEXT("full"), Reason, Display.PrimaryDisplayWidth, Display.PrimaryDisplayHeight, VideoMemory >> 20);

	if (bHalfResolution)
	{
		// Every texture of the group then starts one mip down as it loads. The group holds the horse frames and the
		// crosshair, which has no mips and is left as it is.
		UDeviceProfile* Profile = UDeviceProfileManager::Get().GetActiveProfile();
		UTextureLODSettings* LODSettings = Profile ? Profile->GetTextureLODSettings() : nullptr;
		if (LODSettings)
		{
			FTextureLODGroup& Group = LODSettings->GetTextureLODGroup(TEXTUREGROUP_Pixels2D);
			Group.MaxLODSize = FMath::Min(Group.MaxLODSize, HalfMaxTextureSize);
		}

		// Textures already loaded keep their size: they cannot reload their top mip once they have been uploaded.
		for (TObjectIterator<UTexture2D> It; It; ++It)
		{
			if (IsHorseTexture(*It) && It->GetResource())
			{
				UE_LOG(LogTemp, Warning, TEXT("HorseTextureQuality: %s was loaded before the choice and stays at full resolution"), *It->GetName());
			}
		}
	}

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UHorseTextureQuality::OnPostLoadMap);
}

void UHorseTextureQuality::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
	Super::Deinitialize();
}

void UHorseTextureQuality::OnPostLoadMap(UWorld* World)
{
	int32 Count = 0;
	uint64 Texels = 0;
	FIntPoint Largest(0, 0);
	for (TObjectIterator<UTexture2D> It; It; ++It)
	{
		const FTextureResource* Resource = It->GetResource();
		if (IsHorseTexture(*It) && Resource)
		{
			++Count;
			Texels += static_cast<uint64>(Resource->GetSizeX()) * Resource->GetSizeY();
			if (static_cast<int32>(Resource->GetSizeY()) > Largest.Y)
			{
				Largest = FIntPoint(static_cast<int32>(Resource->GetSizeX()), static_cast<int32>(Resource->GetSizeY()));
			}
		}
	}
	// BC7 takes a byte per texel; the smaller mips add a third.
	UE_LOG(LogTemp, Log, TEXT("HorseTextureQuality: %d horse textures loaded, largest %dx%d, about %llu MB"), Count, Largest.X, Largest.Y, Texels * 4 / 3 >> 20);
}
