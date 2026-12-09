#include "HWBracken.h"

#include "HWBuild.h"
#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/PackageName.h"

namespace
{
	constexpr float WalkSpeed = 340.f;
	constexpr float TrotSpeed = 610.f;
	constexpr float GallopSpeed = 990.f;
	const TCHAR* AssetRoot = TEXT("/Game/HellwalkerRL/Mount/Bracken/Bracken/SkeletalMeshes/");
}

AHWBracken::AHWBracken()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(67.f, 102.f);
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->bOrientRotationToMovement = true;
	Movement->RotationRate = FRotator(0.f, 130.f, 0.f);
	Movement->MaxWalkSpeed = TrotSpeed;
	Movement->MaxStepHeight = 30.f;
	Movement->SetWalkableFloorAngle(38.f);
	Movement->BrakingDecelerationWalking = 1000.f;
	Movement->bCanWalkOffLedges = false;
	Movement->bRunPhysicsWithNoController = true;
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetAnimationMode(EAnimationMode::AnimationSingleNode);

	USpringArmComponent* Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("RidingCameraArm"));
	Arm->SetupAttachment(RootComponent);
	Arm->TargetArmLength = 465.f;
	Arm->TargetOffset = FVector(0.f, 0.f, 105.f);
	Arm->bUsePawnControlRotation = true;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 9.f;
	UCameraComponent* Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("RidingCamera"));
	Camera->SetupAttachment(Arm, USpringArmComponent::SocketName);
	Rider = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("MountedMaren"));
	Rider->SetupAttachment(RootComponent);
	Rider->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Rider->SetVisibility(false);
}

bool AHWBracken::InitializeLook()
{
	if (!FPackageName::DoesPackageExist(FString(AssetRoot) + TEXT("Bracken"))) { return false; }
	USkeletalMesh* Horse = LoadObject<USkeletalMesh>(nullptr, *(FString(AssetRoot) + TEXT("Bracken.Bracken")));
	if (Horse == nullptr) { return false; }
	const FBoxSphereBounds Bounds = Horse->GetBounds();
	const float Scale = 205.f / FMath::Max(2.0 * Bounds.BoxExtent.Z, 1.0);
	const FReferenceSkeleton& Bones = Horse->GetRefSkeleton();
	const int32 Head = Bones.FindBoneIndex(TEXT("Head"));
	const int32 Tail = Bones.FindBoneIndex(TEXT("Tail1"));
	float Facing = 0.f;
	if (Head != INDEX_NONE && Tail != INDEX_NONE)
	{
		const FVector LongAxis = Bones.GetBoneAbsoluteTransform(Head).GetLocation() - Bones.GetBoneAbsoluteTransform(Tail).GetLocation();
		Facing = -LongAxis.Rotation().Yaw;
	}
	GetMesh()->SetSkeletalMeshAsset(Horse);
	GetMesh()->SetRelativeScale3D(FVector(Scale));
	GetMesh()->SetRelativeLocation(FVector(0.f, 0.f, -(Bounds.Origin.Z - Bounds.BoxExtent.Z) * Scale - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()));
	GetMesh()->SetRelativeRotation(FRotator(0.f, Facing, 0.f));
	Idle = LoadObject<UAnimSequence>(nullptr, *(FString(AssetRoot) + TEXT("BrackenIdle.BrackenIdle")));
	Walk = LoadObject<UAnimSequence>(nullptr, *(FString(AssetRoot) + TEXT("BrackenWalk.BrackenWalk")));
	Gallop = LoadObject<UAnimSequence>(nullptr, *(FString(AssetRoot) + TEXT("BrackenGallop.BrackenGallop")));
	if (Idle == nullptr || Walk == nullptr || Gallop == nullptr) { return false; }
	SetRidden(false);

	const FVector Seat(-22.f, 0.f, 49.f);
	Saddle = HWBuild::Part(this, RootComponent, HWBuild::Cube(), Seat, FVector(0.64f, 0.61f, 0.14f),
		FRotator::ZeroRotator, FLinearColor(0.25f, 0.10f, 0.04f), false);
	if (FPackageName::DoesPackageExist(TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedFemale")))
	if (USkeletalMesh* Maren = LoadObject<USkeletalMesh>(nullptr,
		TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedFemale.SKM_StylizedFemale")))
	{
		Rider->SetSkinnedAssetAndUpdate(Maren);
		Rider->SetRelativeLocation(Seat - FVector(0.f, 0.f, 77.f));
		Rider->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		Rider->SetBoneRotationByName(TEXT("thigh_l"), FRotator(0.f, -25.f, -64.f), EBoneSpaces::ComponentSpace);
		Rider->SetBoneRotationByName(TEXT("thigh_r"), FRotator(0.f, 25.f, -64.f), EBoneSpaces::ComponentSpace);
		Rider->SetBoneRotationByName(TEXT("calf_l"), FRotator(0.f, 0.f, -13.f), EBoneSpaces::ComponentSpace);
		Rider->SetBoneRotationByName(TEXT("calf_r"), FRotator(0.f, 0.f, -13.f), EBoneSpaces::ComponentSpace);
	}
	return true;
}

void AHWBracken::SetRidden(bool bRidden)
{
	GetCharacterMovement()->StopMovementImmediately();
	Rider->SetVisibility(bRidden && Rider->GetSkinnedAsset() != nullptr);
}

void AHWBracken::Ride(const FVector2D& Input, bool bGallop)
{
	if (Input.IsNearlyZero()) { return; }
	const FRotator Yaw(0.f, GetControlRotation().Yaw, 0.f);
	const FVector Toward = FRotationMatrix(Yaw).TransformVector(FVector(Input.Y, Input.X, 0.f));
	GetCharacterMovement()->MaxWalkSpeed = bGallop ? GallopSpeed : (Input.SizeSquared() < 0.30 ? WalkSpeed : TrotSpeed);
	AddMovementInput(Toward.GetSafeNormal());
}

void AHWBracken::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Idle == nullptr) { return; }
	const double Speed = GetVelocity().Size2D();
	UAnimSequence* Next = Speed < 30.0 ? Idle.Get() : (Speed > 675.0 ? Gallop.Get() : Walk.Get());
	if (Next != Current)
	{
		Current = Next;
		GetMesh()->PlayAnimation(Current, true);
	}
	const float Rate = Next == Idle ? 1.f : FMath::Clamp(static_cast<float>(Speed / (Next == Walk ? WalkSpeed : GallopSpeed)), 0.55f, 1.7f);
	GetMesh()->SetPlayRate(Rate);
}
