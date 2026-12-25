// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/EngineSubsystem.h"

#include "HorseTextureQuality.generated.h"

class UWorld;

/**
 * Loads the horse textures at half resolution on displays of 1920x1200 or less, and on graphics cards with little
 * video memory. The nearest horses are drawn about 480 pixels high on a 1200-pixel screen, which half the frames
 * still cover, while they take a quarter of the memory.
 *
 * The horse frames (the Pixels2D texture group) are not streamed, so their size is set as they load: the choice is
 * made at engine start, before the level loads. Override it with -HorseTextures=Full or -HorseTextures=Half.
 * The painted scenery follows the same choice (see AParallaxLandscapeActor). Nothing changes in the editor.
 */
UCLASS()
class PONYHUNTER2_API UHorseTextureQuality : public UEngineSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Largest display that still gets half-resolution horses. */
	static constexpr int32 HalfMaxDisplayWidth = 1920;
	static constexpr int32 HalfMaxDisplayHeight = 1200;

	/** Video memory below which the horses get half resolution, whatever the display. At full resolution they take about 575 MB. */
	static constexpr uint64 HalfBelowVideoMemory = 2ull << 30;

	/**
	 * Largest horse texture side at half resolution: every horse frame is 1024 to 2047 texels, so it drops one mip.
	 * The frames are built at multiples of 8 texels, so that mip is still whole BC7 blocks.
	 */
	static constexpr int32 HalfMaxTextureSize = 512;

	bool IsHalfResolution() const { return bHalfResolution; }

private:
	bool bHalfResolution = false;
	FDelegateHandle PostLoadMapHandle;

	/** Logs the size the horse textures were loaded at, as a check. */
	void OnPostLoadMap(UWorld* World);
};
