#include "HWOpenWorldGameMode.h"

#include "HellwalkerRL.h"
#include "HWAudio.h"
#include "HWBracken.h"
#include "HWBuild.h"
#include "HWOpenWorld.h"
#include "HWPatrolGuard.h"
#include "HWSaveGame.h"
#include "HWSites.h"
#include "HWSlashFX.h"
#include "Animation/AnimSequence.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

void AHWOpenWorldGameMode::SpawnPatrols(const AHWShrine& Shrine)
{
	const FVector Road = -Shrine.Inward();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Road);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PatrolSpawn), false, &Shrine);
	for (const float Lane : {-1.f, 1.f})
	{
		const FVector Nominal = Shrine.ExitPoint() + Road * (Lane < 0.f ? 2030.f : 2670.f) + Side * (Lane * 510.f);
		for (const float Shift : {0.f, -235.f, 235.f})
		{
			const FVector Candidate = Nominal + Road * Shift;
			const FVector Ground = OpenWorld->GroundAt(FVector2D(Candidate));
			const FVector At = Ground + FVector(0.f, 0.f, 94.f);
			if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
				FCollisionShape::MakeCapsule(36.f, 89.f), Query)) { continue; }
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
			AHWPatrolGuard* Guard = GetWorld()->SpawnActor<AHWPatrolGuard>(At, (-Road).Rotation(), Params);
			if (Guard == nullptr) { continue; }
			if (!Guard->SetUp(Ground + Road * (Lane * 630.f)))
			{
				Guard->Destroy();
				return;
			}
			Patrols.Add(Guard);
			UE_LOG(LogHellwalkerRL, Log, TEXT("Street patrol: %s guard at %s."), *Shrine.Spec.District, *At.ToCompactString());
			break;
		}
	}
}

void AHWOpenWorldGameMode::CallTavi()
{
	const APawn* Pawn = PC() != nullptr ? PC()->GetPawn() : nullptr;
	if (Phase != EHWWorldPhase::Exploring || Save == nullptr || Pawn == nullptr || Pawn == Bracken) { return; }
	if (!Save->bMetTavi || Tavi == nullptr)
	{
		Banner(TEXT("TAVI REED"), TEXT("Meet Tavi by the Crossroads Bell first."), 3.f);
		return;
	}
	EndTaviScene();
	const bool bWasFollowing = Save->bTaviFollowing;
	Save->bTaviFollowing = true;
	if (!PlaceTaviNear(*Pawn))
	{
		Save->bTaviFollowing = bWasFollowing;
		Banner(TEXT("TAVI REED"), TEXT("Call from an open spot on the ground."), 3.f);
		return;
	}
	WriteSave();
	Banner(TEXT("TAVI REED"), TEXT("I'm with you."), 3.f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Tavi answered the call."));
}

void AHWOpenWorldGameMode::CallBracken()
{
	const APawn* Pawn = PC() != nullptr ? PC()->GetPawn() : nullptr;
	if (Phase != EHWWorldPhase::Exploring || Save == nullptr || Pawn == nullptr || Pawn == Bracken) { return; }
	if (!Save->IsShrineCleared(0))
	{
		Banner(TEXT("BRACKEN"), TEXT("Defeat the Iron Warden before calling Bracken."), 3.f);
		return;
	}
	if (!PlaceBrackenNear(*Pawn, false))
	{
		Banner(TEXT("BRACKEN"), TEXT("Call from an open stretch of road."), 3.f);
		return;
	}
	Banner(TEXT("BRACKEN"), TEXT("Bracken is waiting nearby."), 3.f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Bracken answered the call."));
}

void AHWOpenWorldGameMode::StartStreetAttack(bool bHeavy)
{
	APlayerController* Controller = PC();
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Phase != EHWWorldPhase::Exploring || Pawn == nullptr || Pawn == Bracken || StreetCooldown > 0.f || StreetHurtRecovery > .23f) { return; }
	EndTaviScene();
	StreetAttackDirection = FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector();
	const FVector At = Pawn->GetActorLocation();
	const AHWPatrolGuard* Nearby = nullptr;
	double BestDistance = FMath::Square(260.f);
	for (const AHWPatrolGuard* Guard : Patrols)
	{
		const double Distance = FVector::DistSquared2D(At, Guard->GetActorLocation());
		if (Distance < BestDistance && Guard->CanBeHitBy(*Pawn, StreetAttackDirection, 260.f))
		{
			BestDistance = Distance;
			Nearby = Guard;
		}
	}
	if (Nearby != nullptr) { StreetAttackDirection = (Nearby->GetActorLocation() - At).GetSafeNormal2D(); }
	Pawn->SetActorRotation(StreetAttackDirection.Rotation());
	bStreetHeavy = bHeavy;
	StreetCooldown = bHeavy ? .80f : .49f;
	StreetImpact = bHeavy ? .34f : .17f;
	if (UHWAudioSubsystem* Audio = GetWorld()->GetSubsystem<UHWAudioSubsystem>())
	{
		Audio->PlayStreetCue(bHeavy ? EHWCue::SwingHeavy : EHWCue::PlayerSwing, At);
	}
	USkeletalMeshComponent* Driver = StreetAnimDriver.Get();
	if (Driver == nullptr) { return; }
	const TCHAR* Path = bHeavy
		? TEXT("/Game/Fighter_Animations/Animation/Sequence2/13_Attack/Attack_03_Seq.Attack_03_Seq")
		: TEXT("/Game/Fighter_Animations/Animation/Sequence2/08_Combo_01/Combo_01-1_Seq.Combo_01-1_Seq");
	if (UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path))
	{
		StreetPoseLeft = StreetCooldown - .05f;
		Driver->PlayAnimation(Clip, false);
		Driver->SetPlayRate(FMath::Max(1.f, Clip->GetPlayLength() / StreetPoseLeft));
		if (!IsValid(StreetSword))
		{
			UStaticMesh* Sword = HWBuild::OptionalMesh(TEXT("/Game/Sword/Sword/SM_Sword.SM_Sword"));
			StreetSword = HWBuild::Part(Pawn, Driver, Sword != nullptr ? Sword : HWBuild::Cube(),
				FVector::ZeroVector, FVector(1.f), FRotator::ZeroRotator, FLinearColor(.52f, .58f, .62f), false, .22f);
			StreetSword->AttachToComponent(Driver, FAttachmentTransformRules::SnapToTargetNotIncludingScale, TEXT("hand_r"));
			StreetSword->SetRelativeLocation(FVector(4.f, 2.f, 32.f));
			StreetSword->SetRelativeScale3D(Sword != nullptr ? FVector(.82f) : FVector(.055f, .035f, .78f));
		}
		StreetSword->SetVisibility(true);
	}
}

void AHWOpenWorldGameMode::RestoreExplorerPose()
{
	if (StreetPoseLeft > 0.f && StreetAnimDriver.IsValid() && StreetRetargetClass != nullptr)
	{
		StreetAnimDriver->SetAnimInstanceClass(StreetRetargetClass);
	}
	StreetPoseLeft = 0.f;
	if (IsValid(StreetSword)) { StreetSword->SetVisibility(false); }
}

void AHWOpenWorldGameMode::StreetParry()
{
	if (Phase != EHWWorldPhase::Exploring || PC() == nullptr || PC()->GetPawn() == nullptr
		|| PC()->GetPawn() == Bracken || StreetParryRecovery > 0.f || StreetCooldown > 0.f) { return; }
	StreetParryLeft = .26f;
	StreetParryRecovery = .65f;
}

void AHWOpenWorldGameMode::ResolvePatrolStrike(AHWPatrolGuard& Guard)
{
	const APawn* Pawn = PC() != nullptr ? PC()->GetPawn() : nullptr;
	if (Pawn == nullptr || Pawn == Bracken || StreetHurtRecovery > 0.f) { return; }
	const FVector At = Pawn->GetActorLocation();
	if (StreetParryLeft > 0.f && FVector::DotProduct(PC()->GetControlRotation().Vector().GetSafeNormal2D(),
			(Guard.GetActorLocation() - At).GetSafeNormal2D()) > .1f)
	{
		Guard.TakeSwordHit(12.f);
		if (UHWAudioSubsystem* Audio = GetWorld()->GetSubsystem<UHWAudioSubsystem>()) { Audio->PlayStreetCue(EHWCue::Parry, At); }
		HWSpawnImpactFX(GetWorld(), Guard.GetActorLocation(), FLinearColor(.35f, .65f, 1.f), 65.f);
		UE_LOG(LogHellwalkerRL, Log, TEXT("Street patrol: parried."));
		return;
	}
	StreetHealth = FMath::Max(0.f, StreetHealth - 22.f);
	StreetImpact = 0.f;
	RestoreExplorerPose();
	StreetHurtRecovery = .62f;
	if (UHWAudioSubsystem* Audio = GetWorld()->GetSubsystem<UHWAudioSubsystem>()) { Audio->PlayStreetCue(EHWCue::HitPlayer, At); }
	HWSpawnImpactFX(GetWorld(), At, FLinearColor(1.f, .25f, .1f), 55.f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Street patrol: Maren took damage (%.0f health)."), StreetHealth);
}

int32 AHWOpenWorldGameMode::GetActivePatrolThreats() const
{
	const APawn* Pawn = PC() != nullptr ? PC()->GetPawn() : nullptr;
	int32 Threats = 0;
	if (Pawn == nullptr) { return Threats; }
	for (const AHWPatrolGuard* Guard : Patrols)
	{
		if (Guard->IsThreatening() && FVector::DistSquared2D(Pawn->GetActorLocation(), Guard->GetActorLocation()) < FMath::Square(1200.f))
		{
			++Threats;
		}
	}
	return Threats;
}

void AHWOpenWorldGameMode::TickStreetCombat(APawn& Pawn, float Dt)
{
	StreetCooldown = FMath::Max(0.f, StreetCooldown - Dt);
	StreetParryLeft = FMath::Max(0.f, StreetParryLeft - Dt);
	StreetParryRecovery = FMath::Max(0.f, StreetParryRecovery - Dt);
	StreetHurtRecovery = FMath::Max(0.f, StreetHurtRecovery - Dt);
	if (StreetPoseLeft > 0.f)
	{
		if (StreetPoseLeft <= Dt) { RestoreExplorerPose(); }
		else { StreetPoseLeft -= Dt; }
	}
	if (StreetImpact > 0.f)
	{
		StreetImpact -= Dt;
		if (StreetImpact <= 0.f)
		{
			AHWPatrolGuard* Target = nullptr;
			double Nearest = FMath::Square(bStreetHeavy ? 239.f : 195.f);
			for (AHWPatrolGuard* Guard : Patrols)
			{
				const double Distance = FVector::DistSquared2D(Pawn.GetActorLocation(), Guard->GetActorLocation());
				if (Distance < Nearest && Guard->CanBeHitBy(Pawn, StreetAttackDirection, bStreetHeavy ? 240.f : 196.f))
				{
					Target = Guard;
					Nearest = Distance;
				}
			}
			if (Target != nullptr)
			{
				const bool bDefeated = Target->TakeSwordHit(bStreetHeavy ? 64.f : 38.f);
				if (UHWAudioSubsystem* Audio = GetWorld()->GetSubsystem<UHWAudioSubsystem>())
				{
					Audio->PlayStreetCue(EHWCue::HitBoss, Target->GetActorLocation());
				}
				HWSpawnImpactFX(GetWorld(), Target->GetActorLocation(), FLinearColor(1.f, .62f, .2f), 72.f);
				UE_LOG(LogHellwalkerRL, Log, TEXT("Street patrol: %s."), bDefeated ? TEXT("guard defeated") : TEXT("guard hit"));
			}
		}
	}
	const bool bPatrolsHostile = &Pawn != Bracken && Save != nullptr && !Save->bFinished;
	for (AHWPatrolGuard* Guard : Patrols)
	{
		if (FVector::DistSquared2D(Pawn.GetActorLocation(), Guard->GetActorLocation()) < FMath::Square(5000.f))
		{
			Guard->UpdatePatrol(&Pawn, Dt, bPatrolsHostile);
		}
	}
	if (StreetHealth <= 0.f && Save != nullptr)
	{
		++Save->Deaths;
		StreetHealth = 100.f;
		for (AHWPatrolGuard* Guard : Patrols) { Guard->ResetPatrol(); }
		WriteSave();
		SpawnAtStart(TEXT("The bell calls you back."));
	}
}
