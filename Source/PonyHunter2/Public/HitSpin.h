// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"

class AActor;

/** The spin of a flat sprite that was shot: about its vertical axis, slowing down, until it goes as it is seen edge-on. */
struct PONYHUNTER2_API FHitSpin
{
	/** Sets off from the way the actor is turned now. */
	void Start(const AActor& Actor);

	/** Turns the actor. True once it is edge-on and slow, when it should go. */
	bool Advance(AActor& Actor, float DeltaTime);

private:
	/** Degrees per second. */
	float Speed = 0.0f;
	/** Degrees turned since the start, and how the actor was turned then. */
	float Angle = 0.0f;
	FRotator Base = FRotator::ZeroRotator;

	/** The angle, modulo half a turn, at which the actor is seen edge-on from where the camera is. */
	float EdgeOnAngle(const AActor& Actor) const;
};
