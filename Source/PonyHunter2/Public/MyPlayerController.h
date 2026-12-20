// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PaperSpriteActor.h"

#include "MyPlayerController.generated.h"

class AHorseActor;
class UHorseHitMasks;
class UInputAction;
class UInputMappingContext;

UCLASS()
class PONYHUNTER2_API AMyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AMyPlayerController();
	
protected:
	virtual void SetupInputComponent() override;
	
	virtual void BeginPlay() override;
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category ="Input", meta = (AllowPrivateAccess = "true"))
	TArray<UInputMappingContext*> DefaultMappingContexts;
	
public:
	void OnLeftMouseButtonClicked();
	
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* fireAction;

	/** Quits the game. Mapped to Escape at runtime; defaults to the ExitAction asset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	UInputAction* exitAction;

	void OnExitPressed();

	/** Reloads the gun. Mapped to R and the right mouse button at runtime. */
	void OnReloadPressed();
	
	/**
	 * Where each horse sprite is opaque, so shots through transparent pixels miss and reach the horse behind.
	 * Defaults to the HorseHitMasks asset; without it, shots trace against the horses' collision instead.
	 */
	UPROPERTY(EditAnywhere, Category="Collision")
	TObjectPtr<UHorseHitMasks> HitMasks;

	/** Channel of the fallback trace, used only when HitMasks is not set. */
	UPROPERTY(EditAnywhere, Category="Collision")
	TEnumAsByte<ECollisionChannel> TraceChannelProperty = ECC_WorldDynamic;

	UPROPERTY(EditAnywhere)
	USoundBase *rifleSound;

private:
	/** The front-most live horse with an opaque pixel under the shot, testing the horses in draw order. */
	AHorseActor* FindHorseUnderShot(const FVector& Start, const FVector& Direction) const;

	/** The horse whose collision the shot's line trace hits first. */
	AHorseActor* TraceHorseUnderShot(const FVector& Start, const FVector& Direction) const;

	/** Runtime mapping of Escape to exitAction, so the key works without editing the input assets. */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ExitMappingContext;

	/** Reload action and its runtime mapping, made in code as no input asset is needed for them. */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> ReloadAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ReloadMappingContext;
};
