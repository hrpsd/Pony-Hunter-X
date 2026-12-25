// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"

class AActor;
/** The game's sound effects, synthesised in code, so no sound assets are needed. A shot itself only sounds the rifle. */
enum class EPonySound : uint8
{
	Empty,
	Reload,
	RoundStart,
	Wave,
	RoundEnd,
	Count
};

namespace PonySounds
{
	/** Plays a sound effect once, not placed in the world. */
	void Play(const UObject* WorldContext, EPonySound Sound, float Volume = 1.f);
}
