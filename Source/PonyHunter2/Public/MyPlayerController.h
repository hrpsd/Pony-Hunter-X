// Copyright Sylvain Michel René Nowé 2026

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "PaperSpriteActor.h"

#include "MyPlayerController.generated.h"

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
	
	UPROPERTY(EditAnywhere, Category="Collision")
	TEnumAsByte<ECollisionChannel> TraceChannelProperty = ECC_WorldDynamic;

	UPROPERTY(EditAnywhere)
	USoundBase *rifleSound;

private:
	/** Runtime mapping of Escape to exitAction, so the key works without editing the input assets. */
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> ExitMappingContext;
};
