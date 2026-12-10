#include "HWPatrolGuard.h"

#include "HWBuild.h"
#include "HWOpenWorldGameMode.h"
#include "HWSlashFX.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"

AHWPatrolGuard::AHWPatrolGuard()
{
	GetCapsuleComponent()->InitCapsuleSize(36.f, 89.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -89.f));
	GetMesh()->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->MaxWalkSpeed = 225.f;
	Tell = CreateDefaultSubobject<UTextRenderComponent>(TEXT("AttackTell"));
	Tell->SetupAttachment(GetRootComponent());
	Tell->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
	Tell->SetHorizontalAlignment(EHTA_Center);
	Tell->SetWorldSize(25.f);
	Tell->SetText(FText::FromString(TEXT("!")));
	Tell->SetTextRenderColor(FColor(255, 156, 51));
	Tell->SetVisibility(false);
}

bool AHWPatrolGuard::SetUp(const FVector& End)
{
	USkeletalMesh* Model = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedMale.SKM_StylizedMale"));
	if (Model == nullptr) { return false; }
	GetMesh()->SetSkeletalMeshAsset(Model);
	if (UMaterialInterface* Coat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/ST_Characters_JC/Materials/M_StylizedCharacter_Male_03.M_StylizedCharacter_Male_03")))
	{
		GetMesh()->SetMaterial(0, Coat);
	}
	Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ST_Characters_JC/Animation/Male/MM_Idle.MM_Idle"));
	Walk = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ST_Characters_JC/Animation/Male/MM_Walk_InPlace.MM_Walk_InPlace"));
	if (Idle != nullptr) { GetMesh()->PlayAnimation(Idle, true); }
	Blade = HWBuild::Part(this, GetMesh(), HWBuild::Cube(), FVector::ZeroVector, FVector(1.f),
		FRotator::ZeroRotator, FLinearColor(.42f, .46f, .50f), false, .24f);
	Blade->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
	Blade->SetRelativeLocation(FVector(0.f, 0.f, 34.f));
	Blade->SetRelativeScale3D(FVector(.055f, .035f, .77f));
	Home = GetActorTransform();
	RouteEnd = End;
	return true;
}

void AHWPatrolGuard::ResetPatrol()
{
	Health = 100.f;
	Recovery = 0.f;
	Windup = 0.f;
	bPatrolOut = true;
	bAlert = false;
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SetActorTransform(Home, false, nullptr, ETeleportType::TeleportPhysics);
	PlayGait(false);
	UpdateTell(false);
}

bool AHWPatrolGuard::ClearLine(const APawn& Player) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PatrolReach), false, this);
	Query.AddIgnoredActor(&Player);
	return !GetWorld()->LineTraceTestByChannel(GetActorLocation(), Player.GetActorLocation(), ECC_Visibility, Query);
}

bool AHWPatrolGuard::CanBeHitBy(const APawn& Player, const FVector& Direction, float Reach) const
{
	const FVector Offset = GetActorLocation() - Player.GetActorLocation();
	return Health > 0.f && FMath::Abs(Offset.Z) < 130.f && Offset.SizeSquared2D() <= FMath::Square(Reach)
		&& FVector::DotProduct(Direction, Offset.GetSafeNormal2D()) >= .35f && ClearLine(Player);
}

void AHWPatrolGuard::PlayGait(bool bNewMoving)
{
	if (bMoving == bNewMoving) { return; }
	bMoving = bNewMoving;
	if (UAnimSequence* Clip = bMoving && Walk != nullptr ? Walk.Get() : Idle.Get()) { GetMesh()->PlayAnimation(Clip, true); }
}

void AHWPatrolGuard::UpdateTell(bool bWinding)
{
	Tell->SetVisibility(bWinding);
	Blade->SetRelativeRotation(FRotator(0.f, bWinding ? -35.f : 10.f, bWinding ? 65.f : 0.f));
}

bool AHWPatrolGuard::TakeSwordHit(float Damage)
{
	if (Health <= 0.f) { return false; }
	Health = FMath::Max(0.f, Health - Damage);
	Windup = 0.f;
	Recovery = .55f;
	UpdateTell(false);
	if (Health > 0.f) { return false; }
	bAlert = false;
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);
	return true;
}

void AHWPatrolGuard::UpdatePatrol(APawn* Player, float Dt, bool bCanAttack)
{
	if (Health <= 0.f) { return; }
	const FVector At = GetActorLocation();
	const FVector ToPlayer = Player == nullptr ? FVector(9000.f, 0.f, 0.f) : Player->GetActorLocation() - At;
	const double Distance = ToPlayer.Size2D();
	const bool bVisible = bCanAttack && Player != nullptr && Distance < (bAlert ? 1150.f : 760.f)
		&& FMath::Abs(ToPlayer.Z) < 145.f && FVector::DistSquared2D(Home.GetLocation(), At) < FMath::Square(1750.f)
		&& ClearLine(*Player);
	bAlert = bVisible;
	Recovery = FMath::Max(0.f, Recovery - Dt);
	if (Windup > 0.f)
	{
		Windup -= Dt;
		if (Windup <= 0.f || !bAlert)
		{
			Windup = 0.f;
			Recovery = 1.0f;
			UpdateTell(false);
			if (bAlert && Distance < 190.f)
			{
				GetWorld()->GetAuthGameMode<AHWOpenWorldGameMode>()->ResolvePatrolStrike(*this);
			}
		}
		return;
	}
	if (bAlert && Distance < 155.f)
	{
		SetActorRotation(ToPlayer.GetSafeNormal2D().Rotation());
		PlayGait(false);
		if (Recovery <= 0.f)
		{
			Windup = .65f;
			UpdateTell(true);
			const FVector Eye = Player->GetActorLocation() - Tell->GetComponentLocation();
			Tell->SetWorldRotation(Eye.Rotation());
		}
		return;
	}
	if (FVector::DistSquared2D(At, bPatrolOut ? RouteEnd : Home.GetLocation()) < FMath::Square(95.f)) { bPatrolOut = !bPatrolOut; }
	const FVector Goal = bAlert ? Player->GetActorLocation() : bPatrolOut ? RouteEnd : Home.GetLocation();
	const FVector Along = (Goal - At).GetSafeNormal2D();
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), Along.Rotation(), Dt, 9.f));
	AddMovementInput(Along, 1.f, true);
	PlayGait(GetVelocity().SizeSquared2D() > FMath::Square(35.f));
}
