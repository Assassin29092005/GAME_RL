#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HWBracken.generated.h"

class UAnimSequence;
class UPoseableMeshComponent;
class UStaticMeshComponent;

/** Bracken uses standard swept character movement so the horse shares the valley's ground and collision. */
UCLASS()
class HELLWALKERRL_API AHWBracken : public ACharacter
{
	GENERATED_BODY()

public:
	AHWBracken();
	bool InitializeLook();
	void SetRidden(bool bRidden);
	void Ride(const FVector2D& Input, bool bGallop);
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UAnimSequence> Gallop;
	UPROPERTY() TObjectPtr<UAnimSequence> Current;
	UPROPERTY() TObjectPtr<UPoseableMeshComponent> Rider;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Saddle;
};
