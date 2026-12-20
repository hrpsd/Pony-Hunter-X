// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"

class AActor;
class UAudioComponent;

/** The game's sound effects, synthesised in code, so no sound assets are needed. */
enum class EPonySound : uint8
{
	Hit,
	AirHit,
	Miss,
	Blocked,
	Empty,
	Reload,
	Combo,
	Penalty,
	RoundStart,
	Wave,
	RoundEnd,
	Count
};

namespace PonySounds
{
	/** Plays a sound effect once, not placed in the world. */
	void Play(const UObject* WorldContext, EPonySound Sound, float Volume = 1.f);

	/** Starts the endless wind and birdsong of the field, owned by Owner. */
	UAudioComponent* StartAmbience(AActor* Owner, float Volume = 1.f);
}
