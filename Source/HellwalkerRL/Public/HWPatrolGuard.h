#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "HWPatrolGuard.generated.h"

class UAnimSequence;
class UTextRenderComponent;
class UStaticMeshComponent;

UCLASS()
class HELLWALKERRL_API AHWPatrolGuard : public ACharacter
{
	GENERATED_BODY()

public:
	AHWPatrolGuard();
	bool SetUp(const FVector& RouteEnd);
	void UpdatePatrol(APawn* Player, float DeltaSeconds, bool bCanAttack);
	bool CanBeHitBy(const APawn& Player, const FVector& Direction, float Reach) const;
	bool TakeSwordHit(float Damage);
	void ResetPatrol();
	bool IsThreatening() const { return bAlert; }

private:
	bool ClearLine(const APawn& Player) const;
	void PlayGait(bool bMoving);
	void UpdateTell(bool bWinding);

	UPROPERTY() TObjectPtr<UAnimSequence> Idle;
	UPROPERTY() TObjectPtr<UAnimSequence> Walk;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Blade;
	UPROPERTY() TObjectPtr<UTextRenderComponent> Tell;
	FTransform Home;
	FVector RouteEnd = FVector::ZeroVector;
	float Health = 100.f;
	float Recovery = 0.f;
	float Windup = 0.f;
	bool bPatrolOut = true;
	bool bMoving = false;
	bool bAlert = false;
};
