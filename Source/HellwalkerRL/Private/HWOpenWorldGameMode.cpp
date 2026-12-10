#include "HWOpenWorldGameMode.h"

#include "HellwalkerRL.h"
#include "HWBossCharacter.h"
#include "HWBracken.h"
#include "HWCharacterBase.h"
#include "HWDuelSubsystem.h"
#include "HWHUD.h"
#include "HWMap.h"
#include "HWOpenWorld.h"
#include "HWPatrolGuard.h"
#include "HWPlayerCharacter.h"
#include "HWPlayerController.h"
#include "HWSaveGame.h"
#include "HWSessionSubsystem.h"
#include "HWSettings.h"
#include "HWSites.h"
#include "HWSlashFX.h"
#include "HWCore/HWSim.h"
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "HWBuild.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "InputAction.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "Components/CapsuleComponent.h"
#include "MoverComponent.h"
#include "Misc/Parse.h"

namespace
{
	// The explorer: the Game Animation Sample's most complete character first. The Mover-based ones add the slide
	// (crouch while running) and, with _Ragdoll, the ragdoll and its get-ups; all of them run, sprint, crouch and
	// traverse (hurdle, vault, mantle, climb). -HWExplorer=ragdoll|mover|cmc picks one.
	struct FExplorerChoice { const TCHAR* Key; const TCHAR* Path; };
	const FExplorerChoice ExplorerChoices[] = {
		{ TEXT("ragdoll"), TEXT("/Game/Blueprints/SandboxCharacter_Mover_Ragdoll.SandboxCharacter_Mover_Ragdoll_C") },
		{ TEXT("mover"), TEXT("/Game/Blueprints/SandboxCharacter_Mover.SandboxCharacter_Mover_C") },
		{ TEXT("cmc"), TEXT("/Game/Blueprints/SandboxCharacter_CMC.SandboxCharacter_CMC_C") },
	};

	/** The pawn's body mesh: ACharacter's Mesh, else the Mover pawns' "SkeletalMesh", else the first one found. */
	USkeletalMeshComponent* BodyMeshOf(APawn* Pawn)
	{
		if (ACharacter* Char = Cast<ACharacter>(Pawn)) { return Char->GetMesh(); }
		TArray<USkeletalMeshComponent*> Meshes;
		Pawn->GetComponents(Meshes);
		for (USkeletalMeshComponent* M : Meshes) { if (M->GetFName() == TEXT("SkeletalMesh")) { return M; } }
		return Meshes.Num() > 0 ? Meshes[0] : nullptr;
	}
	constexpr float BellReach = 520.f;
	constexpr float GateReach = 650.f;
	constexpr float DuelOverSeconds = 4.5f;

	bool ParseBot(const FString& S, HW::EBotKind& Out)
	{
		const FString L = S.ToLower();
		if (L == TEXT("masher"))   { Out = HW::EBotKind::Masher; return true; }
		if (L == TEXT("turtle"))   { Out = HW::EBotKind::Turtle; return true; }
		if (L == TEXT("habitual")) { Out = HW::EBotKind::Habitual; return true; }
		if (L == TEXT("varied"))   { Out = HW::EBotKind::Varied; return true; }
		if (L == TEXT("dodger"))   { Out = HW::EBotKind::DodgerLeft; return true; }
		if (L == TEXT("rhythm"))   { Out = HW::EBotKind::RhythmParrier; return true; }
		return false;
	}

	FString ModeName(EHWPlayMode M) { return PlayModeName(M); }
}

AHWOpenWorldGameMode::AHWOpenWorldGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = AHWPlayerController::StaticClass();
	HUDClass = AHWHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true; // only the scripted checks run while paused (see Tick)
}

void AHWOpenWorldGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("HWWorldSeed="), WorldSeed);
	bNoSave = FParse::Param(Cmd, TEXT("HWNoSave"));
	bSpawnAtBell = !FParse::Param(Cmd, TEXT("HWStartAtShrine")) || FParse::Param(Cmd, TEXT("HWSpawnAtBell"));
	FString Want;
	FParse::Value(Cmd, TEXT("HWExplorer="), Want);
	for (const FExplorerChoice& Choice : ExplorerChoices)
	{
		if (!Want.IsEmpty() && !Want.Equals(Choice.Key, ESearchCase::IgnoreCase)) { continue; }
		ExplorerClass = LoadClass<APawn>(nullptr, Choice.Path);
		if (ExplorerClass != nullptr) { break; }
	}
	if (ExplorerClass == nullptr)
	{
		UE_LOG(LogHellwalkerRL, Warning, TEXT("Game Animation Sample character not found — exploring as Soul instead."));
		ExplorerClass = AHWPlayerCharacter::StaticClass();
	}
	UE_LOG(LogHellwalkerRL, Log, TEXT("Explorer: %s."), *GetNameSafe(ExplorerClass));
	Automation.Init();
	if (FParse::Param(Cmd, TEXT("HWMeshSurvey"))) { HWBuild::SurveyMeshes(); }
}

void AHWOpenWorldGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// No pawn at the title: the title camera looks over the valley until a game begins.
	if (TitleCamera != nullptr && NewPlayer != nullptr) { NewPlayer->SetViewTarget(TitleCamera); }
}

APlayerController* AHWOpenWorldGameMode::PC() const
{
	return GetWorld() != nullptr ? GetWorld()->GetFirstPlayerController() : nullptr;
}

void AHWOpenWorldGameMode::StartPlay()
{
	UWorld* World = GetWorld();
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	OpenWorld = World->SpawnActor<AHWOpenWorld>(FVector::ZeroVector, FRotator::ZeroRotator, P);
	OpenWorld->Build(WorldSeed);
	const FHWWorldGen& G = OpenWorld->Gen();

	// Sites.
	const TArray<FHWSite>& Sites = G.GetSites();
	for (int32 I = 0; I < Sites.Num(); ++I)
	{
		const FHWSite& S = Sites[I];
		if (S.Kind == EHWSiteKind::Bell)
		{
			AHWBell* B = World->SpawnActor<AHWBell>(FVector::ZeroVector, FRotator::ZeroRotator, P);
			B->Setup(S);
			Bells.SetNum(FMath::Max(Bells.Num(), S.Index + 1));
			Bells[S.Index] = B;
			if (S.Id == FName(TEXT("Bell_Crossroads"))) { SpawnCrossroadsCompanion(*B); }
		}
		else if (S.Kind == EHWSiteKind::Shrine)
		{
			// The gate faces the site the path comes from.
			FVector2D GateDir(1.0, 0.0);
			for (const FIntPoint& L : G.GetLinks())
			{
				if (L.X == I || L.Y == I)
				{
					GateDir = (Sites[L.X == I ? L.Y : L.X].Pos - S.Pos).GetSafeNormal();
					break;
				}
			}
			AHWShrine* Sh = World->SpawnActor<AHWShrine>(FVector::ZeroVector, FRotator::ZeroRotator, P);
			Sh->Setup(S, FHWWorldGen::Shrines()[S.Index], GateDir);
			OpenWorld->BuildDistrict(*Sh);
			if (bSpawnAtBell) { SpawnPatrols(*Sh); }
			Shrines.SetNum(FMath::Max(Shrines.Num(), S.Index + 1));
			Shrines[S.Index] = Sh;
		}
	}

	// The title camera: over the first bell, looking up the valley toward the final shrine's mountains.
	if (const FHWSite* First = G.FindSite(TEXT("Bell_AshenGate")))
	{
		const FVector From = OpenWorld->GroundAt(First->Pos - FVector2D(2600.f, 2200.f)) + FVector(0.f, 0.f, 1800.f);
		const FVector To = OpenWorld->GroundAt(First->Pos + FVector2D(4300.f, 3400.f)) + FVector(0.f, 0.f, 350.f);
		TitleCamera = World->SpawnActor<ACameraActor>(From, (To - From).Rotation(), P);
	}

	if (UHWDuelSubsystem* Duel = World->GetSubsystem<UHWDuelSubsystem>())
	{
		Duel->bOpenWorld = true;
		Duel->OnEncounterEnded.AddUObject(this, &AHWOpenWorldGameMode::OnEncounterEnded);
		FString Value;
		const TCHAR* Cmd = FCommandLine::Get();
		if (FParse::Value(Cmd, TEXT("HWAutoplay="), Value))
		{
			HW::EBotKind Kind = HW::EBotKind::Varied;
			float Skill = 0.7f;
			FParse::Value(Cmd, TEXT("HWAutoplaySkill="), Skill);
			if (ParseBot(Value, Kind)) { Duel->SetAutoplay(true, Kind, Skill); }
		}
		Duel->bDebugDraw = FParse::Param(Cmd, TEXT("HWDebug"));
	}

	bSaveExists = UHWSaveGame::LoadOrNull() != nullptr;
	Super::StartPlay();
	if (APlayerController* Controller = PC(); Controller != nullptr && TitleCamera != nullptr && Phase == EHWWorldPhase::Title)
	{
		Controller->SetViewTarget(TitleCamera);
	}

	// ---- command line: skip the title
	const TCHAR* Cmd = FCommandLine::Get();
	FString Value;
	if (FParse::Param(Cmd, TEXT("HWContinue")))
	{
		ContinueGame();
	}
	else if (FParse::Value(Cmd, TEXT("HWWorldMode="), Value))
	{
		const FString L = Value.ToLower();
		if (L.StartsWith(TEXT("66")))
		{
			UE_LOG(LogHellwalkerRL, Warning, TEXT("-HWWorldMode=%s: 66 Days is retired; starting Adaptive AI."), *Value);
		}
		NewGame((L == TEXT("pathbreaker") || L == TEXT("normal")) ? EHWPlayMode::Pathbreaker : EHWPlayMode::Hellwalker);
	}
	if (FParse::Value(Cmd, TEXT("HWGoto="), Value)) { TeleportExplorer(FName(*Value)); }
	if (FParse::Param(Cmd, TEXT("HWTour")) && OpenWorld != nullptr)
	{
		// Along the path network: the first bell, the western watch, the ridge... and back through the ruins.
		const FHWWorldGen& Gw = OpenWorld->Gen();
		for (const TCHAR* Id : { TEXT("Ruin_Wall"), TEXT("Bell_Crossroads"), TEXT("Ruin_Court"), TEXT("Bell_Summit"), TEXT("Ruin_Stair"), TEXT("Ruin_Steps") })
		{
			const FHWSite* S = Gw.FindSite(Id);
			if (S != nullptr) { TourRoute.Add(static_cast<int32>(S - Gw.GetSites().GetData())); }
		}
		TourJumpAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/IA_Jump.IA_Jump"));
		TourMoveAction = LoadObject<UInputAction>(nullptr, TEXT("/Game/Input/IA_Move.IA_Move"));
		bTour = TourRoute.Num() > 0;
	}
	int32 DuelIndex = -1;
	if (FParse::Value(Cmd, TEXT("HWDuel="), DuelIndex))
	{
		PendingDuel = DuelIndex;
		PendingDuelAt = 2.f;
	}
}

void AHWOpenWorldGameMode::SetPhase(EHWWorldPhase NewPhase)
{
	if (NewPhase != Phase)
	{
		UE_LOG(LogHellwalkerRL, Log, TEXT("World phase: %s (shrines cleared %d/%d)."), *UEnum::GetValueAsString(NewPhase),
			Shrines.FilterByPredicate([](const AHWShrine* S) { return S != nullptr && S->bCleared; }).Num(), Shrines.Num());
	}
	Phase = NewPhase;
	if (NewPhase == EHWWorldPhase::Duel) { DuelTauntsShown = 0; }
	PhaseSeconds = 0.f;
}

void AHWOpenWorldGameMode::Banner(const FString& Title, const FString& Sub, float Seconds)
{
	BannerTitle = Title;
	BannerSub = Sub;
	BannerLeft = Seconds;
	BannerTotal = Seconds;
}

bool AHWOpenWorldGameMode::GetBanner(FString& OutTitle, FString& OutSub, float& OutAlpha) const
{
	if (BannerLeft <= 0.f) { return false; }
	OutTitle = BannerTitle;
	OutSub = BannerSub;
	const float T = BannerTotal - BannerLeft;
	OutAlpha = FMath::Min(FMath::Clamp(T / 0.6f, 0.f, 1.f), FMath::Clamp(BannerLeft / 1.2f, 0.f, 1.f));
	return true;
}

void AHWOpenWorldGameMode::WriteSave()
{
	if (Save != nullptr && !bNoSave)
	{
		bSaveWriteError = !Save->Write();
		if (!bSaveWriteError) { bSaveExists = true; }
		else { UE_LOG(LogHellwalkerRL, Warning, TEXT("Could not write the world save.")); }
	}
}

bool AHWOpenWorldGameMode::AllOthersCleared(int32 ShrineIndex) const
{
	for (int32 I = 0; I < Shrines.Num(); ++I)
	{
		if (I != ShrineIndex && (Save == nullptr || !Save->IsShrineCleared(I))) { return false; }
	}
	return true;
}

void AHWOpenWorldGameMode::RefreshSites()
{
	for (int32 I = 0; I < Bells.Num(); ++I)
	{
		if (Bells[I] != nullptr) { Bells[I]->SetLit(Save != nullptr && Save->IsBellLit(I)); }
	}
	for (int32 I = 0; I < Shrines.Num(); ++I)
	{
		if (Shrines[I] == nullptr) { continue; }
		const bool bCleared = Save != nullptr && Save->IsShrineCleared(I);
		const bool bPreviousRequired = bSpawnAtBell && I == 1 && (Save == nullptr || !Save->IsShrineCleared(0));
		Shrines[I]->SetState(bCleared, !bCleared && (bPreviousRequired || (Shrines[I]->Spec.bFinal && !AllOthersCleared(I))));
	}
	RefreshCrownControls();
	const uint8 OpenWays = Save != nullptr ? Save->DistrictWaysOpened : 0;
	if (OpenWorld != nullptr) { OpenWorld->UpdateDistricts(OpenWays); }
	if (OpenWays != 0) { UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: restored district passages (mask %d)."), OpenWays); }
}

APawn* AHWOpenWorldGameMode::SpawnExplorer(const FVector& Where, float Yaw)
{
	APlayerController* Controller = PC();
	if (Controller == nullptr || OpenWorld == nullptr) { return nullptr; }
	const FVector Ground = OpenWorld->GroundAt(FVector2D(Where.X, Where.Y));
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	APawn* Pawn = GetWorld()->SpawnActor<APawn>(ExplorerClass, FVector(Where.X, Where.Y, FMath::Max(Where.Z, Ground.Z) + 110.f), FRotator(0.f, Yaw, 0.f), P);
	if (Pawn == nullptr)
	{
		UE_LOG(LogHellwalkerRL, Error, TEXT("Could not spawn the explorer (%s)."), *GetNameSafe(ExplorerClass));
		return nullptr;
	}
	RetireExplorer();
	Controller->Possess(Pawn);
	Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
	DressExplorerAsSoul(Pawn);
	return Pawn;
}

namespace
{
	/**
	 * The twin blades, sheathed and crossed on the back (hilts over the shoulders) — placed in world terms (actor
	 * axes), then attached to the spine. Dark lacquer scabbards: the pale blades are for the duel.
	 */
	void AttachBackBlades(USkeletalMeshComponent* Look)
	{
		AActor* Char = Look->GetOwner();
		if (Char == nullptr) { return; }
		const FVector F = Char->GetActorForwardVector();
		const FVector R = Char->GetActorRightVector();
		const FVector U = FVector::UpVector;
		const FVector Spine = Look->DoesSocketExist(TEXT("spine_05")) ? Look->GetSocketLocation(TEXT("spine_05")) : Char->GetActorLocation() + U * 50.f;
		auto Piece = [&](UStaticMesh* Mesh, const FVector& At, const FVector& Along, const FVector& Scale, const FLinearColor& Color)
		{
			UStaticMeshComponent* C = HWBuild::Part(Char, Look, Mesh, FVector::ZeroVector, FVector(1.f), FRotator::ZeroRotator, Color, false, 0.35f);
			C->SetWorldLocationAndRotation(At, FRotationMatrix::MakeFromZX(Along, F).Rotator());
			C->SetWorldScale3D(Scale);
			C->AttachToComponent(Look, FAttachmentTransformRules::KeepWorldTransform, TEXT("spine_05"));
		};
		UStaticMesh* Sword = HWBuild::OptionalMesh(TEXT("/Game/Sword/Sword/SM_Sword.SM_Sword"));
		for (int32 I = 0; I < 2; ++I)
		{
			const FVector Along = (U + R * (I == 0 ? 0.32f : -0.32f)).GetSafeNormal();
			const FVector Mid = Spine - F * (15.f + 2.f * I) - U * 14.f;
			if (Sword != nullptr)
			{
				// Pommel over the shoulder, blade down across the back, flat against it.
				const float Length = 95.f;
				const float S = Length / FMath::Max(static_cast<float>(Sword->GetBoundingBox().GetSize().Z), 1.f);
				UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(Char);
				C->SetStaticMesh(Sword);
				C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				C->SetupAttachment(Look);
				C->RegisterComponent();
				C->SetWorldLocationAndRotation(Mid + Along * (Length * 0.5f), FRotationMatrix::MakeFromZX(-Along, R).Rotator());
				C->SetWorldScale3D(FVector(S));
				C->AttachToComponent(Look, FAttachmentTransformRules::KeepWorldTransform, TEXT("spine_05"));
				continue;
			}
			Piece(HWBuild::Cylinder(), Mid, Along, FVector(0.035f, 0.05f, 0.64f), FLinearColor(0.025f, 0.02f, 0.025f));                   // scabbard
			Piece(HWBuild::Cube(), Mid + Along * 32.f, Along, FVector(0.08f, 0.1f, 0.015f), FLinearColor(0.3f, 0.27f, 0.22f));              // guard
			Piece(HWBuild::Cylinder(), Mid + Along * 42.f, Along, FVector(0.028f, 0.028f, 0.2f), FLinearColor(0.09f, 0.015f, 0.015f));      // hilt
		}
	}
}

void AHWOpenWorldGameMode::DressExplorerAsSoul(APawn* Pawn)
{
	APawn* Char = Pawn;
	if (Char == nullptr || Char->IsA<AHWCharacterBase>()) { return; }
	USkeletalMesh* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Fighter_Animations/Demo/Mannequins/Meshes/SKM_Manny.SKM_Manny"));
	UClass* Retarget = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Blueprints/RetargetedCharacters/ABP_GenericRetarget.ABP_GenericRetarget_C"));
	USkeletalMeshComponent* Base = BodyMeshOf(Char);
	if (Manny == nullptr || Retarget == nullptr || Base == nullptr) { return; }

	// The sample's own recipe (BP_Manny): a mesh on the character's mesh, posed by ABP_GenericRetarget from its
	// attach parent. The mannequin underneath keeps animating (motion matching) but is not drawn.
	USkeletalMeshComponent* Look = NewObject<USkeletalMeshComponent>(Char, TEXT("SoulLook"));
	Look->SetSkeletalMeshAsset(Manny);
	Look->ComponentTags.Add(TEXT("RTG_UEFN_to_UE5_Mannequin")); // ABP_GenericRetarget picks its retargeter from the first tag
	Look->SetupAttachment(Base);
	Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look->SetAnimInstanceClass(Retarget);
	Look->RegisterComponent();
	Look->PrimaryComponentTick.AddPrerequisite(Base, Base->PrimaryComponentTick);
	StreetAnimDriver = Look;
	StreetRetargetClass = Retarget;
	Base->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Base->SetVisibility(false);
	ExplorerBody = Base;
	if (USkeletalMeshComponent* Skin = HWBuild::AttachMarenSkin(Look)) { Look = Skin; }
	ExplorerLook = Look;
	HWBuild::MeshEffect(HWFX::TeleportIn, Look, FLinearColor(0.35f, 0.6f, 1.f)); // Soul wakes

	// The blades go on once the retargeted pose is live: fitted to a spine still in its reference pose, they tilt.
	FTimerHandle Blades;
	GetWorldTimerManager().SetTimer(Blades, FTimerDelegate::CreateWeakLambda(Look, [Look]() { AttachBackBlades(Look); }), 0.3f, false);
}

void AHWOpenWorldGameMode::RetireExplorer()
{
	EndTaviScene();
	RestoreExplorerPose();
	if (IsValid(StreetSword)) { StreetSword->DestroyComponent(); }
	StreetSword = nullptr;
	StreetImpact = StreetCooldown = StreetParryLeft = StreetParryRecovery = StreetHurtRecovery = 0.f;
	APlayerController* Controller = PC();
	if (Controller == nullptr) { return; }
	APawn* Old = Controller->GetPawn();
	if (Old != nullptr && Old != Soul)
	{
		Controller->UnPossess();
		if (Old == Bracken) { Bracken->SetRidden(false); }
		else { Old->Destroy(); }
	}
}

void AHWOpenWorldGameMode::NewGame(EHWPlayMode Mode)
{
	if (Mode == EHWPlayMode::SixtySixDays) { Mode = EHWPlayMode::Hellwalker; } // retired: Adaptive AI without the lives
	Save = UHWSaveGame::NewGame(Mode);
	StreetHealth = 100.f;
	for (AHWPatrolGuard* Guard : Patrols) { Guard->ResetPatrol(); }
	PickedKeeper = -1;
	if (Bracken != nullptr) { Bracken->Destroy(); Bracken = nullptr; }
	if (Tavi != nullptr)
	{
		Tavi->SetActorTransform(TaviHome);
		SetTaviWalking(false);
	}
	if (UHWSessionSubsystem* S = GetGameInstance()->GetSubsystem<UHWSessionSubsystem>()) { S->ResetMemory(); }
	WriteSave();
	RefreshSites();
	SetPhase(EHWWorldPhase::Exploring);
	SpawnAtStart(ModeName(Mode));
	if (bSpawnAtBell) { Banner(TEXT("THE ROAD BACK"), TEXT("Follow the red ledges at the Broken Tollhouse, or take the road to the Crossroads."), 6.f); }
	UE_LOG(LogHellwalkerRL, Log, TEXT("New game: %s (%s)."), *ModeName(Mode), Mode == EHWPlayMode::Pathbreaker ? TEXT("every keeper scripted") : TEXT("the keepers learn you"));
}

bool AHWOpenWorldGameMode::ContinueGame()
{
	UHWSaveGame* Loaded = UHWSaveGame::LoadOrNull();
	if (Loaded == nullptr) { return false; }
	Save = Loaded;
	StreetHealth = 100.f;
	for (AHWPatrolGuard* Guard : Patrols) { Guard->ResetPatrol(); }
	PickedKeeper = -1;
	RefreshSites();
	SetPhase(EHWWorldPhase::Exploring);
	if (Save->bFinished)
	{
		SpawnAtStart(TEXT("The lower ward is safe."));
		return true;
	}
	if (Phase == EHWWorldPhase::Exploring)
	{
		const AHWShrine* Crown = Shrines.IsEmpty() ? nullptr : Shrines.Last().Get();
		if (HasCrownControls())
		{
			if (APawn* Player = SpawnExplorer(Crown->ExitPoint(), (-Crown->Inward()).Rotation().Yaw))
			{
				PlaceTaviNear(*Player);
				Banner(TEXT("CROWN LOCK"), ObjectiveText(), 5.f);
				return true;
			}
		}
		SpawnAtStart(ModeName(Save->Mode));
	}
	return true;
}

void AHWOpenWorldGameMode::SpawnCrossroadsCompanion(const AHWBell& Bell)
{
	const TCHAR* MeshPackage = TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedMale");
	if (!FPackageName::DoesPackageExist(MeshPackage)) { return; }
	USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedMale.SKM_StylizedMale"));
	if (Mesh == nullptr) { return; }

	const FVector BellAt = Bell.GetActorLocation();
	const FVector2D Stand(BellAt.X - 730.0, BellAt.Y - 360.0);
	FVector At = OpenWorld->GroundAt(Stand);
	const FBoxSphereBounds Bounds = Mesh->GetBounds();
	TaviFootOffset = Bounds.BoxExtent.Z - Bounds.Origin.Z;
	At.Z += TaviFootOffset;
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	const int32 Left = Bones.FindBoneIndex(TEXT("thigh_l"));
	const int32 Right = Bones.FindBoneIndex(TEXT("thigh_r"));
	if (Left != INDEX_NONE && Right != INDEX_NONE)
	{
		const FVector Hips = Bones.GetBoneAbsoluteTransform(Right).GetLocation() - Bones.GetBoneAbsoluteTransform(Left).GetLocation();
		TaviFacingOffset = -FVector::CrossProduct(Hips, FVector::UpVector).Rotation().Yaw;
	}
	const FRotator Facing(0.f, (BellAt - At).Rotation().Yaw + TaviFacingOffset, 0.f);
	Tavi = GetWorld()->SpawnActor<ASkeletalMeshActor>(At, Facing);
	if (Tavi == nullptr) { return; }
	USkeletalMeshComponent* Model = Tavi->GetSkeletalMeshComponent();
	Model->SetSkeletalMeshAsset(Mesh);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const TCHAR* CoatPath = TEXT("/Game/ST_Characters_JC/Materials/M_StylizedCharacter_Male_02");
	if (FPackageName::DoesPackageExist(CoatPath))
	{
		if (UMaterialInterface* Coat = LoadObject<UMaterialInterface>(nullptr, *(FString(CoatPath) + TEXT(".M_StylizedCharacter_Male_02"))))
		{
			Model->SetMaterial(0, Coat);
		}
	}
	TaviHome = Tavi->GetActorTransform();
	const auto LoadClip = [Mesh](const TCHAR* Path)
	{
		UAnimSequence* Clip = LoadObject<UAnimSequence>(nullptr, Path);
		return Clip != nullptr && Clip->GetSkeleton() == Mesh->GetSkeleton() ? Clip : nullptr;
	};
	TaviIdle = LoadClip(TEXT("/Game/ST_Characters_JC/Animation/Male/MM_Idle.MM_Idle"));
	TaviWalk = LoadClip(TEXT("/Game/ST_Characters_JC/Animation/Male/MM_Walk_InPlace.MM_Walk_InPlace"));
	if (TaviIdle != nullptr) { Model->PlayAnimation(TaviIdle, true); }
	UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Tavi Reed is waiting at the Crossroads."));
}

bool AHWOpenWorldGameMode::CanTalkToTavi(const FVector& PlayerAt) const
{
	if (Tavi == nullptr) { return false; }
	const FVector TaviAt = Tavi->GetActorLocation();
	return FVector::DistSquared2D(TaviAt, PlayerAt) < FMath::Square(250.0)
		&& FMath::Abs(TaviAt.Z - PlayerAt.Z) < 200.0;
}

void AHWOpenWorldGameMode::StartTaviScene(const APawn& Pawn)
{
	APlayerController* Controller = PC();
	if (Controller == nullptr || Tavi == nullptr) { return; }
	const UHWSettingsSubsystem* Settings = GetGameInstance()->GetSubsystem<UHWSettingsSubsystem>();
	if (Settings != nullptr && !Settings->GetStoryCamera()) { return; }
	const FVector PlayerAt = Pawn.GetActorLocation();
	const FVector TaviAt = Tavi->GetActorLocation();
	const FVector Focus((PlayerAt.X + TaviAt.X) * .5, (PlayerAt.Y + TaviAt.Y) * .5, PlayerAt.Z + 30.f);
	const FVector Along = (TaviAt - PlayerAt).GetSafeNormal2D();
	if (Along.IsNearlyZero()) { return; }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Along);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TaviScene), false, &Pawn);
	Query.AddIgnoredActor(Tavi);
	for (const float Sign : {1.f, -1.f})
	{
		const FVector Eye = Focus + Side * (Sign * 380.f) + FVector(0.f, 0.f, 68.f);
		if (GetWorld()->SweepTestByChannel(Focus, Eye, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(24.f), Query)) { continue; }
		TaviCamera = GetWorld()->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation());
		if (TaviCamera == nullptr) { continue; }
		Tavi->SetActorRotation(FRotator(0.f, (-Along).Rotation().Yaw + TaviFacingOffset, 0.f));
		TaviSceneStart = PlayerAt;
		TaviSceneLeft = 4.5f;
		Controller->SetViewTargetWithBlend(TaviCamera, .25f);
		return;
	}
}

void AHWOpenWorldGameMode::EndTaviScene()
{
	if (TaviCamera == nullptr) { return; }
	if (APlayerController* Controller = PC(); Controller != nullptr && Controller->GetPawn() != nullptr)
	{
		Controller->SetViewTarget(Controller->GetPawn());
	}
	TaviCamera->Destroy();
	TaviCamera = nullptr;
}

void AHWOpenWorldGameMode::SetTaviWalking(bool bWalking)
{
	if (Tavi == nullptr || bTaviWalking == bWalking) { return; }
	bTaviWalking = bWalking;
	if (UAnimSequence* Clip = (bWalking && TaviWalk != nullptr) ? TaviWalk.Get() : TaviIdle.Get())
	{
		Tavi->GetSkeletalMeshComponent()->PlayAnimation(Clip, true);
	}
}

bool AHWOpenWorldGameMode::PlaceTaviNear(const APawn& Pawn)
{
	if (Tavi == nullptr || Save == nullptr || !Save->bTaviFollowing) { return false; }
	const FVector At = Pawn.GetActorLocation();
	const FVector Forward = Pawn.GetActorForwardVector().GetSafeNormal2D();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TaviRendezvous), false, &Pawn);
	for (const float Side : { 1.f, -1.f })
	{
		const FVector Candidate = At - Forward * 290.f + FVector::CrossProduct(FVector::UpVector, Forward) * (155.f * Side);
		FVector Ground = OpenWorld->GroundAt(FVector2D(Candidate.X, Candidate.Y));
		if (FMath::Abs(At.Z - Ground.Z) > 240.f || GetWorld()->OverlapBlockingTestByChannel(
			Ground + FVector(0.f, 0.f, 92.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(26.f, 82.f), Query))
		{
			continue;
		}
		Ground.Z += TaviFootOffset;
		Tavi->SetActorLocationAndRotation(Ground, FRotator(0.f, (At - Ground).Rotation().Yaw + TaviFacingOffset, 0.f));
		SetTaviWalking(false);
		return true;
	}
	return false;
}

void AHWOpenWorldGameMode::TickTavi(const APawn& Pawn, float DeltaSeconds)
{
	if (Tavi == nullptr || Save == nullptr || !Save->bTaviFollowing) { return; }
	const FVector At = Pawn.GetActorLocation();
	const FVector Now = Tavi->GetActorLocation();
	const FVector Direction = (At - Now).GetSafeNormal2D();
	const double Distance = FVector::Dist2D(At, Now);
	const FVector PlayerGround = OpenWorld->GroundAt(FVector2D(At.X, At.Y));
	if (Distance > 2400.f && FVector::DotProduct(Pawn.GetControlRotation().Vector().GetSafeNormal2D(), -Direction) < 0.3
		&& At.Z - PlayerGround.Z < 180.f)
	{
		PlaceTaviNear(Pawn);
		return;
	}
	if (Distance < 215.f || At.Z - PlayerGround.Z > 200.f)
	{
		SetTaviWalking(false);
		return;
	}
	const double Speed = FMath::GetMappedRangeValueClamped(FVector2D(215.0, 650.0), FVector2D(160.0, 325.0), Distance);
	const double DistanceStep = FMath::Min(Distance - 205.0, Speed * DeltaSeconds);
	const FVector FootLevel = Now - FVector(0.f, 0.f, TaviFootOffset);
	const FVector Centre(0.f, 0.f, 92.f);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(TaviFollow), false, &Pawn);
	const FVector FacingNow = FRotator(0.f, Tavi->GetActorRotation().Yaw - TaviFacingOffset, 0.f).Vector();
	const float Side = FVector::CrossProduct(Direction, FacingNow).Z > 0.f ? 1.f : -1.f;
	for (const float Turn : {0.f, 45.f * Side, -45.f * Side, 83.f * Side, -83.f * Side})
	{
		const FVector Heading = Direction.RotateAngleAxis(Turn, FVector::UpVector);
		const FVector Step = Now + Heading * DistanceStep;
		FVector Ground = OpenWorld->GroundAt(FVector2D(Step.X, Step.Y));
		if (FMath::Abs(Ground.Z - FootLevel.Z) > DistanceStep * 0.8 + 3.0 || GetWorld()->SweepTestByChannel(
			FootLevel + Centre, Ground + Centre, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(26.f, 82.f), Query))
		{
			continue;
		}
		Ground.Z += TaviFootOffset;
		const FRotator Facing(0.f, Heading.Rotation().Yaw + TaviFacingOffset, 0.f);
		Tavi->SetActorLocationAndRotation(Ground, FMath::RInterpTo(Tavi->GetActorRotation(), Facing, DeltaSeconds, 10.f));
		SetTaviWalking(true);
		Tavi->GetSkeletalMeshComponent()->SetPlayRate(static_cast<float>(Speed / 240.0));
		return;
	}
	SetTaviWalking(false);
}

bool AHWOpenWorldGameMode::PlaceBrackenNear(const APawn& Pawn, bool bPreferStable)
{
	if (!bSpawnAtBell || Save == nullptr || !Save->IsShrineCleared(0) || &Pawn == Bracken) { return false; }
	if (Bracken == nullptr && bBrackenAssetsChecked) { return false; }
	const FVector PlayerAt = Pawn.GetActorLocation();
	const FVector Along = Pawn.GetActorForwardVector();
	const FVector Right = Pawn.GetActorRightVector();
	const TOptional<FTransform>& Stable = OpenWorld->GetBrackenStable();
	const AHWBell* Hub = Bells.IsValidIndex(1) ? Bells[1].Get() : nullptr;
	const bool bAtHub = bPreferStable && Stable.IsSet() && Hub != nullptr && FVector::DistSquared2D(PlayerAt, Hub->GetActorLocation()) < FMath::Square(4500.f);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BrackenParking), false, Bracken);
	const FVector Candidates[] = {
		bAtHub ? Stable->GetLocation() : PlayerAt + Along * 900.f + Right * 460.f,
		PlayerAt + Along * 900.f - Right * 460.f,
		PlayerAt - Along * 460.f + Right * 320.f
	};
	for (const FVector& Nearby : Candidates)
	{
		const FVector At = OpenWorld->GroundAt(FVector2D(Nearby.X, Nearby.Y)) + FVector(0.f, 0.f, 110.f);
		if (!bPreferStable && FMath::Abs(PlayerAt.Z - At.Z) > 120.f) { continue; }
		if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(67.f, 102.f), Params)) { continue; }
		const FRotator Facing = bAtHub && Nearby.Equals(Stable->GetLocation()) ? Stable->Rotator() : Along.Rotation();
		if (Bracken == nullptr)
		{
			Bracken = GetWorld()->SpawnActor<AHWBracken>(At, Facing);
			if (Bracken == nullptr) { continue; }
			if (!Bracken->InitializeLook())
			{
				bBrackenAssetsChecked = true;
				Bracken->Destroy();
				Bracken = nullptr;
				return false;
			}
			UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Bracken is available for riding."));
		}
		else
		{
			if (!Bracken->TeleportTo(At, Facing)) { continue; }
			Bracken->GetCharacterMovement()->StopMovementImmediately();
		}
		return true;
	}
	return false;
}

bool AHWOpenWorldGameMode::CanMountBracken(const FVector& At) const
{
	return Bracken != nullptr && FVector::DistSquared2D(At, Bracken->GetActorLocation()) < FMath::Square(300.0)
		&& FMath::Abs(At.Z - Bracken->GetActorLocation().Z) < 180.f;
}

void AHWOpenWorldGameMode::DismountBracken()
{
	if (Bracken == nullptr || Bracken->GetVelocity().Size2D() > 250.f)
	{
		Banner(TEXT("BRACKEN"), TEXT("Slow down to dismount."), 3.f);
		return;
	}
	const FVector HorseAt = Bracken->GetActorLocation();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(BrackenDismount), false, Bracken);
	for (const float Side : { 1.f, -1.f })
	{
		const FVector Candidate = HorseAt + Bracken->GetActorRightVector() * (Side * 210.f);
		const FVector At = OpenWorld->GroundAt(FVector2D(Candidate.X, Candidate.Y));
		if (FMath::Abs((HorseAt.Z - 102.0) - At.Z) > 85.f || GetWorld()->OverlapBlockingTestByChannel(
			At + FVector(0.f, 0.f, 96.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(35.f, 86.f), Query)) { continue; }
		if (SpawnExplorer(At, Bracken->GetActorRotation().Yaw) == nullptr) { continue; }
		UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: dismounted Bracken."));
		return;
	}
	Banner(TEXT("BRACKEN"), TEXT("Find clear, level ground to dismount."), 3.f);
}

bool AHWOpenWorldGameMode::HasCrownControls() const
{
	return bSpawnAtBell && Save != nullptr && !Save->bFinished && !Shrines.IsEmpty() && Shrines.Last() != nullptr
		&& Save->IsShrineCleared(Shrines.Num() - 1) && AllOthersCleared(Shrines.Num() - 1);
}

FVector AHWOpenWorldGameMode::CrownBrakeLocation(int32 Index) const
{
	const AHWShrine* Crown = Shrines.Last();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Crown->Inward());
	const FVector At = Crown->ExitPoint() - Crown->Inward() * 500.f + Side * (Index == 0 ? -625.f : 625.f);
	return OpenWorld->GroundAt(FVector2D(At.X, At.Y));
}

void AHWOpenWorldGameMode::RefreshCrownControls()
{
	if (OpenWorld == nullptr || Shrines.IsEmpty() || Shrines.Last() == nullptr) { return; }
	if (CrownBrakeHandles.IsEmpty())
	{
		USceneComponent* Anchor = OpenWorld->GetRootComponent();
		const FLinearColor Iron(0.11f, 0.14f, 0.16f);
		const FLinearColor Brass(0.73f, 0.38f, 0.085f);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const FVector At = Anchor->GetComponentTransform().InverseTransformPosition(CrownBrakeLocation(Index));
			HWBuild::Part(OpenWorld, Anchor, HWBuild::Cube(), At + FVector(0.f, 0.f, 41.f),
				FVector(0.85f, 0.85f, 0.82f), FRotator::ZeroRotator, Iron, false);
			CrownBrakeHandles.Add(HWBuild::Part(OpenWorld, Anchor, HWBuild::Cube(), At + FVector(0.f, 0.f, 108.f),
				FVector(0.20f, 0.20f, 0.65f), FRotator::ZeroRotator, Brass, false));
		}
	}
	for (int32 Index = 0; Index < CrownBrakeHandles.Num(); ++Index)
	{
		const bool bReleased = Save != nullptr && (Save->DiversionBrakes & (1 << Index));
		CrownBrakeHandles[Index]->SetRelativeRotation(FRotator(bReleased ? 65.f : -10.f, 0.f, 0.f));
	}
}

int32 AHWOpenWorldGameMode::NearbyCrownBrake(const FVector& At) const
{
	if (!HasCrownControls()) { return INDEX_NONE; }
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FVector Control = CrownBrakeLocation(Index);
		if (!(Save->DiversionBrakes & (1 << Index)) && FVector::DistSquared2D(At, Control) < FMath::Square(280.0)
			&& FMath::Abs(At.Z - Control.Z) < 220.f) { return Index; }
	}
	return INDEX_NONE;
}

void AHWOpenWorldGameMode::TeleportExplorer(FName SiteId)
{
	if (OpenWorld == nullptr) { return; }
	APlayerController* Controller = PC();
	if (Controller == nullptr || Controller->GetPawn() == nullptr || Phase != EHWWorldPhase::Exploring) { return; }
	if (SiteId == TEXT("Bracken") && Bracken != nullptr && Controller->GetPawn() != Bracken)
	{
		const FVector HorseAt = Bracken->GetActorLocation();
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(BrackenApproach), false, Controller->GetPawn());
		for (const float Side : { -1.f, 1.f })
		{
			const FVector Near = HorseAt + Bracken->GetActorRightVector() * (235.f * Side);
			const FVector At = OpenWorld->GroundAt(FVector2D(Near.X, Near.Y)) + FVector(0.f, 0.f, 110.f);
			if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(45.f, 94.f), Query))
			{
				continue;
			}
			const float Yaw = (HorseAt - At).Rotation().Yaw;
			HWBuild::TeleportPawn(Controller->GetPawn(), At, Yaw);
			Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
			break;
		}
		return;
	}
	if (HasCrownControls() && (SiteId == TEXT("WestBrake") || SiteId == TEXT("EastBrake")))
	{
		const FVector At = CrownBrakeLocation(SiteId == TEXT("WestBrake") ? 0 : 1);
		HWBuild::TeleportPawn(Controller->GetPawn(), At + FVector(0.f, 0.f, 110.f), Controller->GetControlRotation().Yaw);
		return;
	}
	if (const AHWOpenWorld::FDistrictRecord* Record = OpenWorld->GetDistrictRecords().FindByPredicate(
		[SiteId](const AHWOpenWorld::FDistrictRecord& Candidate) { return Candidate.Id == SiteId; }))
	{
		const FVector At = Record->Location + FVector(0.f, 0.f, 113.f);
		HWBuild::TeleportPawn(Controller->GetPawn(), At, Controller->GetControlRotation().Yaw);
		return;
	}
	if (const AHWOpenWorld::FDistrictWork* Work = OpenWorld->GetDistrictWork().FindByPredicate(
		[SiteId](const AHWOpenWorld::FDistrictWork& Candidate) { return Candidate.Id == SiteId; }))
	{
		HWBuild::TeleportPawn(Controller->GetPawn(), Work->Location + FVector(0.f, 0.f, 113.f), Controller->GetControlRotation().Yaw);
		return;
	}
	if (SiteId == FName(TEXT("Tavi")) && Tavi != nullptr)
	{
		const FVector Target = Tavi->GetActorLocation();
		const FVector To = Target + Tavi->GetActorRightVector() * 180.0;
		const FVector Ground = OpenWorld->GroundAt(FVector2D(To.X, To.Y));
		const double Yaw = (Target - To).Rotation().Yaw;
		HWBuild::TeleportPawn(Controller->GetPawn(), Ground + FVector(0.0, 0.0, 120.0), static_cast<float>(Yaw));
		Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
		return;
	}
	const FHWSite* S = OpenWorld->Gen().FindSite(SiteId);
	if (S == nullptr) { return; }
	if (S->Kind == EHWSiteKind::Shrine && Shrines.IsValidIndex(S->Index) && Shrines[S->Index] != nullptr)
	{
		const AHWShrine* Shrine = Shrines[S->Index];
		const FVector Approach = Shrine->GatePoint() - Shrine->Inward() * 395.f;
		const FVector Ground = OpenWorld->GroundAt(FVector2D(Approach.X, Approach.Y));
		const float Yaw = Shrine->ArenaYaw();
		HWBuild::TeleportPawn(Controller->GetPawn(), Ground + FVector(0.f, 0.f, 110.f), Yaw);
		Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
		return;
	}
	if (S->Kind == EHWSiteKind::Bell && Bells.IsValidIndex(S->Index) && Bells[S->Index] != nullptr)
	{
		const AHWBell* Bell = Bells[S->Index];
		const FVector Point = Bell->InteractPoint();
		const FVector Ground = OpenWorld->GroundAt(FVector2D(Point.X, Point.Y));
		const double Yaw = (Bell->GetActorLocation() - Point).Rotation().Yaw;
		HWBuild::TeleportPawn(Controller->GetPawn(), Ground + FVector(0.f, 0.f, 110.f), Yaw);
		Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
		return;
	}
	const FVector2D Off = S->Pos.GetSafeNormal() * -(S->Radius + 900.0);
	const FVector At = OpenWorld->GroundAt(S->Pos + Off) + FVector(0.f, 0.f, 120.f);
	const FRotator Face = (FVector(S->Pos.X, S->Pos.Y, At.Z) - At).Rotation();
	HWBuild::TeleportPawn(Controller->GetPawn(), At, static_cast<float>(Face.Yaw));
	Controller->SetControlRotation(FRotator(-12.f, Face.Yaw, 0.f));
}

bool AHWOpenWorldGameMode::TravelToBell(int32 BellIndex)
{
	if (!CanOpenMap() || PendingDuel >= 0 || Save == nullptr || !Save->IsBellLit(BellIndex)
		|| !Bells.IsValidIndex(BellIndex) || Bells[BellIndex] == nullptr)
	{
		return false;
	}

	const AHWBell* Destination = Bells[BellIndex];
	const FVector Wake = Destination->WakePoint();
	const float Yaw = static_cast<float>((Destination->GetActorLocation() - Wake).Rotation().Yaw);
	// A fresh pawn clears any queued Mover traversal, ragdoll state and velocity before arrival.
	APawn* Player = SpawnExplorer(Wake, Yaw);
	if (Player == nullptr) { return false; }
	PlaceTaviNear(*Player);
	PlaceBrackenNear(*Player);

	Save->CheckpointBell = BellIndex;
	WriteSave();
	Prompt.Reset();
	Banner(Destination->Title, TEXT("Checkpoint reached"), 3.f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Fast travel: arrived at bell %d (%s)."), BellIndex, *Destination->Title);
	return true;
}

void AHWOpenWorldGameMode::Interact()
{
	EndTaviScene();
	if (Phase == EHWWorldPhase::Ending)
	{
		EnterEpilogue();
		return;
	}
	if (Phase != EHWWorldPhase::Exploring || Save == nullptr) { return; }
	APlayerController* Controller = PC();
	const APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr) { return; }
	const FVector At = Pawn->GetActorLocation();
	if (Pawn == Bracken)
	{
		DismountBracken();
		return;
	}

	if (const int32 Brake = NearbyCrownBrake(At); Brake != INDEX_NONE)
	{
		Save->DiversionBrakes |= 1 << Brake;
		RefreshCrownControls();
		UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Crown Lock brake %d released."), Brake + 1);
		if (Save->DiversionBrakes == 3) { FinishCampaign(); }
		else
		{
			WriteSave();
			Banner(TEXT("TAVI REED"), TEXT("Pressure is dropping. Open the other brake."), 5.f);
		}
		return;
	}
	if (const AHWOpenWorld::FDistrictRecord* Record = OpenWorld->NearbyDistrictRecord(At))
	{
		const uint8 Mask = 1 << Record->Index;
		if (!(Save->DistrictRecordsRead & Mask))
		{
			Save->DistrictRecordsRead |= Mask;
			WriteSave();
			UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: read %s."), *Record->Id.ToString());
		}
		Banner(Record->Title, Record->Text, 7.f);
		return;
	}
	if (const AHWOpenWorld::FDistrictWork* Work = OpenWorld->NearbyDistrictWork(At))
	{
		const uint8 Mask = 1 << Work->Index;
		if (!(Save->DistrictRecordsRead & Mask))
		{
			Banner(Work->Action, Work->MissingRecord, 6.f);
			return;
		}
		if (!(Save->DistrictWaysOpened & Mask))
		{
			Save->DistrictWaysOpened |= Mask;
			OpenWorld->UpdateDistricts(Save->DistrictWaysOpened);
			WriteSave();
			UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: opened %s (%d)."), *Work->Id.ToString(), Save->DistrictWaysOpened);
		}
		Banner(Work->Action, Work->Outcome, 7.f);
		return;
	}
	for (AHWBell* B : Bells)
	{
		if (B != nullptr && FVector::Dist2D(At, B->InteractPoint()) < BellReach)
		{
			const bool bNewBell = !Save->IsBellLit(B->BellIndex);
			B->Ring();
			StreetHealth = 100.f;
			Save->BellsLit |= (1 << B->BellIndex);
			Save->CheckpointBell = B->BellIndex;
			WriteSave();
			Banner(B->Title, bNewBell ? TEXT("Fast travel unlocked on the valley map") : TEXT("Checkpoint set"), 3.5f);
			UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: checkpoint set at bell %d (%s)."), B->BellIndex, *B->Title);
			return;
		}
	}
	for (AHWShrine* S : Shrines)
	{
		if (S == nullptr || FVector::Dist2D(At, S->GatePoint()) > GateReach) { continue; }
		if (S->bCleared) { Banner(S->Spec.Title, TEXT("The seal is broken. Nothing waits here now."), 3.f); return; }
		if (S->bSealed)
		{
			Banner(TEXT("SEALED"), S->Spec.bFinal ? TEXT("Restore the Sluice Ward and Lantern Quarter records first.")
				: TEXT("Open the sluice in Sluice Ward first."), 4.f);
			return;
		}
		BeginDuel(S->ShrineIndex);
		return;
	}
	if (CanMountBracken(At))
	{
		const FRotator Camera = Controller->GetControlRotation();
		RetireExplorer();
		Controller->Possess(Bracken);
		Controller->SetControlRotation(Camera);
		Bracken->SetRidden(true);
		Banner(TEXT("BRACKEN"), TEXT("Hold Shift or LB to gallop. Stop to dismount."), 5.f);
		UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: mounted Bracken."));
		return;
	}
	if (CanTalkToTavi(At))
	{
		if (Save->bFinished)
		{
			Banner(TEXT("TAVI REED"), TEXT("Someone from the lower ward left you a delivery. I'll walk with you."), 6.f);
			return;
		}
		const bool bFirstMeeting = !Save->bMetTavi;
		const bool bWaiting = Save->bTaviFollowing;
		const FHWSite* Bell = OpenWorld->Gen().FindSite(TEXT("Bell_Crossroads"));
		const bool bBellRung = Bell != nullptr && Save->IsBellLit(Bell->Index);
		const TCHAR* Line = bFirstMeeting ? TEXT("My mother kept the lower ward's bell. Now it's silent.")
			: bWaiting ? TEXT("I'll wait here. Call me when you're ready.")
			: !bBellRung ? TEXT("Ring this bell. You'll hear where the lower ward falls silent.")
			: Save->IsShrineCleared(1) ? TEXT("Meet me at Crown Lock. I still need a second pair of hands.")
			: Save->IsShrineCleared(0) ? TEXT("Find the old warnings in Lantern Quarter. Someone filed both orders.")
			: TEXT("Take the sluice road. The Warden still guards the wheel.");
		Banner(TEXT("TAVI REED"), Line, 6.f);
		Save->bMetTavi = true;
		Save->bTaviFollowing = !bWaiting;
		SetTaviWalking(false);
		WriteSave();
		if (bFirstMeeting) { StartTaviScene(*Pawn); }
		UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Tavi Reed (%s): %s"),
			bFirstMeeting ? TEXT("introduction") : bWaiting ? TEXT("wait") : TEXT("follow"), Line);
		return;
	}
}

void AHWOpenWorldGameMode::BeginDuel(int32 ShrineIndex, bool bSkipSeal)
{
	if (!Shrines.IsValidIndex(ShrineIndex) || Shrines[ShrineIndex] == nullptr || Save == nullptr) { return; }
	UHWDuelSubsystem* Duel = GetWorld()->GetSubsystem<UHWDuelSubsystem>();
	APlayerController* Controller = PC();
	if (Duel == nullptr || Controller == nullptr || (Bracken != nullptr && Controller->GetPawn() == Bracken)) { return; }
	AHWShrine* Shrine = Shrines[ShrineIndex];
	if ((!bSkipSeal && Shrine->bSealed) || Shrine->bCleared) { return; }
	const FHWShrineSpec& Spec = Shrine->Spec;

	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const float Yaw = Shrine->ArenaYaw();
	Soul = GetWorld()->SpawnActor<AHWPlayerCharacter>(Shrine->PlayerSpawn(), FRotator(0.f, Yaw, 0.f), P);
	const FTransform BossAt(FRotator(0.f, Yaw + 180.f, 0.f), Shrine->BossSpawn());
	Boss = GetWorld()->SpawnActorDeferred<AHWBossCharacter>(AHWBossCharacter::StaticClass(), BossAt, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Soul == nullptr || Boss == nullptr)
	{
		if (Soul != nullptr) { Soul->Destroy(); Soul = nullptr; }
		if (Boss != nullptr) { Boss->Destroy(); Boss = nullptr; }
		Banner(TEXT("THE KEEPER DID NOT ARRIVE"), TEXT("Try the shrine again."), 4.f);
		return;
	}
	Boss->CastOverride = Spec.Cast;
	UGameplayStatics::FinishSpawningActor(Boss, BossAt);
	RetireExplorer();

	// The mode picks the brain for every shrine, the final one too: Normal = the script, Adaptive AI = the RL keeper.
	// Register the duel BEFORE possessing: the controller picks combat input and lock-on from it.
	const EHWTier Tier = Save->Mode == EHWPlayMode::Pathbreaker ? EHWTier::Pathbreaker : EHWTier::Hellwalker;
	Duel->BossTitle = Spec.Title;
	Duel->ConfigureBoss(Spec.Script, Spec.HealthScale, Spec.bFinal ? 2 : (Spec.Script == 1 ? 1 : 0)); // Warden, Sage, the Returned
	Duel->SetArenaSpawns(Shrine->PlayerSpawn(), Shrine->BossSpawn(), Yaw);
	Duel->RegisterFighters(Soul, Boss);
	Duel->StartEncounter(Tier);
	Controller->Possess(Soul);
	Controller->SetControlRotation(FRotator(-12.f, Yaw, 0.f));
	HWBuild::MeshEffect(HWFX::TeleportIn, Soul->GetDrawnMesh(), FLinearColor(0.35f, 0.6f, 1.f));
	HWBuild::MeshEffect(HWFX::TeleportIn, Boss->GetDrawnMesh(), FLinearColor(1.f, 0.25f, 0.08f));
	HWLoadNiagara(HWFX::MeshBurst); // loaded and kept now, not on the killing blow (OnEncounterEnded)
	ActiveShrine = ShrineIndex;
	SetPhase(EHWWorldPhase::Duel);
	Prompt.Reset();
	Banner(Spec.Title.ToUpper(), Spec.Epithet, 3.5f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Duel at %s: %s (%s: %s)."), *Spec.Id.ToString(), *Spec.Title, *ModeName(Save->Mode),
		Tier == EHWTier::Hellwalker ? TEXT("reads you") : TEXT("scripted"));
}

void AHWOpenWorldGameMode::OnEncounterEnded(bool bPlayerWon)
{
	if (Phase != EHWWorldPhase::Duel) { return; }
	bLastWon = bPlayerWon;
	// The loser comes apart: the keeper into embers, or Soul into ash.
	AHWCharacterBase* Fallen = bPlayerWon ? static_cast<AHWCharacterBase*>(Boss.Get()) : static_cast<AHWCharacterBase*>(Soul.Get());
	if (Fallen != nullptr)
	{
		HWBuild::MeshEffect(HWFX::MeshBurst, Fallen->GetDrawnMesh(), bPlayerWon ? FLinearColor(1.f, 0.45f, 0.1f) : FLinearColor(0.4f, 0.45f, 0.6f));
	}
	SetPhase(EHWWorldPhase::DuelOver);
}

void AHWOpenWorldGameMode::FinishDuel()
{
	UHWDuelSubsystem* Duel = GetWorld()->GetSubsystem<UHWDuelSubsystem>();
	APlayerController* Controller = PC();
	AHWShrine* Shrine = Shrines.IsValidIndex(ActiveShrine) ? Shrines[ActiveShrine].Get() : nullptr;
	if (Duel != nullptr) { Duel->ClearFighters(); }
	if (Controller != nullptr) { Controller->UnPossess(); }
	if (Soul != nullptr) { Soul->Destroy(); Soul = nullptr; }
	if (Boss != nullptr) { Boss->Destroy(); Boss = nullptr; }

	if (bLastWon && Shrine != nullptr)
	{
		Save->ShrinesCleared |= (1 << ActiveShrine);
		if (PickedKeeper == ActiveShrine) { PickedKeeper = -1; } // it fell: the tracking follows the objective again
		RefreshSites();
		bool bAll = true;
		for (int32 I = 0; I < Shrines.Num(); ++I) { bAll = bAll && Save->IsShrineCleared(I); }
		if (bAll && !bSpawnAtBell)
		{
			FinishCampaign();
			return;
		}
		WriteSave();
		SetPhase(EHWWorldPhase::Exploring);
		const bool bFinalOpens = Shrines.ContainsByPredicate([](const AHWShrine* S) { return S != nullptr && S->Spec.bFinal && !S->bSealed && !S->bCleared; });
		if (bSpawnAtBell)
		{
			if (APawn* Player = SpawnExplorer(Shrine->ExitPoint(), static_cast<float>((-Shrine->Inward()).Rotation().Yaw)))
			{
				PlaceTaviNear(*Player);
				if (Bracken == nullptr) { PlaceBrackenNear(*Player); }
			}
			Banner(Shrine->Spec.District.ToUpper(), Shrine->Spec.Aftermath, 6.f);
			UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: %s. %s"), *Shrine->Spec.District, *Shrine->Spec.Aftermath);
		}
		else
		{
			SpawnAtStart(bFinalOpens ? TEXT("Seal broken. Something stirs at the Hell Gate.") : TEXT("Seal broken. The next keeper waits."));
		}
		return;
	}

	// Death: you wake at your bell (no lives, no permadeath).
	++Save->Deaths;
	WriteSave();
	SetPhase(EHWWorldPhase::Exploring);
	SpawnAtStart(TEXT("You wake again."));
}

void AHWOpenWorldGameMode::FinishCampaign()
{
	Save->bFinished = true;
	WriteSave();
	SetPhase(EHWWorldPhase::Ending);
	if (APlayerController* Controller = PC(); TitleCamera != nullptr && Controller != nullptr)
	{
		RetireExplorer();
		Controller->SetViewTarget(TitleCamera);
	}
	UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: The valley hears the last bell."));
}

void AHWOpenWorldGameMode::EnterEpilogue()
{
	if (Save == nullptr || !Save->bFinished || OpenWorld == nullptr) { return; }
	const FHWSite* Site = OpenWorld->Gen().FindSite(TEXT("Bell_Crossroads"));
	if (Site == nullptr || !Bells.IsValidIndex(Site->Index) || Bells[Site->Index] == nullptr) { return; }
	AHWBell* Bell = Bells[Site->Index];
	const FVector Wake = Bell->WakePoint();
	const float Yaw = (Bell->GetActorLocation() - Wake).Rotation().Yaw;
	APawn* Player = SpawnExplorer(Wake, Yaw);
	if (Player == nullptr) { return; }
	Bell->Ring();
	Save->BellsLit |= 1 << Site->Index;
	Save->CheckpointBell = Site->Index;
	PlaceTaviNear(*Player);
	PlaceBrackenNear(*Player);
	SetPhase(EHWWorldPhase::Exploring);
	WriteSave();
	Banner(TEXT("THE FIRST ORDINARY BELL"), TEXT("Crossroads, several days later."), 6.f);
	UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: returned to the Crossroads in the epilogue."));
}

int32 AHWOpenWorldGameMode::NextShrine() const
{
	for (int32 I = 0; I < Shrines.Num(); ++I)
	{
		if (Shrines[I] != nullptr && !Shrines[I]->bCleared && !Shrines[I]->bSealed) { return I; }
	}
	return -1;
}

void AHWOpenWorldGameMode::SpawnAtStart(const FString& Subtitle)
{
	const int32 Next = bSpawnAtBell ? -1 : NextShrine();
	if (Shrines.IsValidIndex(Next))
	{
		// Build phase: just outside the next keeper's gate, facing in.
		const AHWShrine* S = Shrines[Next];
		const FVector At = S->Center() - S->Inward() * (AHWShrine::WallRadius + 400.f);
		SpawnExplorer(At, S->ArenaYaw());
		Banner(S->Spec.Title, Subtitle, 4.f);
		return;
	}
	const int32 B = (Save != nullptr && Bells.IsValidIndex(Save->CheckpointBell)) ? Save->CheckpointBell : 0;
	if (Bells.IsValidIndex(B) && Bells[B] != nullptr)
	{
		if (APawn* Player = SpawnExplorer(Bells[B]->WakePoint(), static_cast<float>((-Bells[B]->GetActorLocation()).Rotation().Yaw)))
		{
			PlaceTaviNear(*Player);
			PlaceBrackenNear(*Player);
		}
		Banner(Bells[B]->Title, Subtitle, 4.f);
	}
}

void AHWOpenWorldGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Automation.Tick(GetWorld(), DeltaSeconds);
	if (GetWorld() != nullptr && GetWorld()->IsPaused()) { return; } // the pause menu: the walk's own clock stops
	PhaseSeconds += DeltaSeconds;
	if (ExplorerBody.IsValid() && ExplorerLook.IsValid() && (ExplorerBody->IsVisible() || !ExplorerLook->IsVisible()))
	{
		if (!bLoggedLookFix)
		{
			UE_LOG(LogHellwalkerRL, Log, TEXT("Explorer look restored (body visible %d, look visible %d)."), ExplorerBody->IsVisible() ? 1 : 0, ExplorerLook->IsVisible() ? 1 : 0);
			bLoggedLookFix = true;
		}
		ExplorerBody->SetVisibility(false);
		ExplorerLook->SetVisibility(true, true);
	}
	TickPoseDump(DeltaSeconds);
	BannerLeft = FMath::Max(0.f, BannerLeft - DeltaSeconds);
	if (Save != nullptr && (Phase == EHWWorldPhase::Exploring || Phase == EHWWorldPhase::Duel)) { Save->PlaySeconds += DeltaSeconds; }

	if (Phase == EHWWorldPhase::DuelOver && PhaseSeconds > DuelOverSeconds)
	{
		FinishDuel();
		return;
	}
	if (Phase == EHWWorldPhase::Duel && DuelTauntsShown < 2 && Shrines.IsValidIndex(ActiveShrine))
	{
		const UHWDuelSubsystem* Duel = GetWorld()->GetSubsystem<UHWDuelSubsystem>();
		const int32 Frame = DuelTauntsShown == 0 ? HW::FramesPerSecond * 9 : HW::FramesPerSecond * 32;
		if (Duel != nullptr && Duel->GetDuelFrame() >= Frame)
		{
			static const TCHAR* Taunts[][2] = {
				{ TEXT("You'll wear the edge off that blade before I give way."), TEXT("I've stood through worse floods than you.") },
				{ TEXT("The archive has a place for unfinished business."), TEXT("You'll have to do better than a copy.") },
				{ TEXT("The lower ward can wait. It has practice."), TEXT("Were you this sure the last time you brought an order?") }
			};
			if (ActiveShrine < UE_ARRAY_COUNT(Taunts))
			{
				Banner(Shrines[ActiveShrine]->Spec.Title.ToUpper(), Taunts[ActiveShrine][DuelTauntsShown], 3.5f);
				UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: %s taunt %d."), *Shrines[ActiveShrine]->Spec.Title, DuelTauntsShown + 1);
			}
			++DuelTauntsShown;
		}
	}
	if (Phase != EHWWorldPhase::Exploring) { return; }

	if (bTour) { TickTour(DeltaSeconds); }
	if (PendingDuel >= 0 && PhaseSeconds >= PendingDuelAt)
	{
		const int32 D = PendingDuel;
		PendingDuel = -1;
		BeginDuel(D, true);
		return;
	}

	// The prompt under the nearest thing you can use; a place's name the first time you walk into it.
	Prompt.Reset();
	APlayerController* Controller = PC();
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr || OpenWorld == nullptr) { return; }
	const FVector At = Pawn->GetActorLocation();
	TickStreetCombat(*Pawn, DeltaSeconds);
	if (Controller->GetPawn() != Pawn) { return; }
	if (TaviCamera != nullptr)
	{
		TaviSceneLeft -= DeltaSeconds;
		if (TaviSceneLeft <= 0.f || FVector::DistSquared(At, TaviSceneStart) > FMath::Square(90.f)) { EndTaviScene(); }
	}
	for (const AHWBell* B : Bells)
	{
		if (B != nullptr && FVector::Dist2D(At, B->InteractPoint()) < BellReach)
		{
			Prompt = FString::Printf(TEXT("[E]  Ring the %s"), *B->Title);
		}
	}
	for (const AHWShrine* S : Shrines)
	{
		if (S == nullptr || FVector::Dist2D(At, S->GatePoint()) > GateReach) { continue; }
		Prompt = S->bCleared ? FString::Printf(TEXT("%s  -  the seal is broken"), *S->Spec.Title)
			: (S->bSealed ? TEXT("SEALED  -  break the other seals first") : FString::Printf(TEXT("[E]  Challenge %s"), *S->Spec.Title));
	}
	if (TaviCamera == nullptr) { TickTavi(*Pawn, DeltaSeconds); }
	if (Prompt.IsEmpty() && CanTalkToTavi(At) && !CanMountBracken(At))
	{
		Prompt = !Save->bMetTavi || Save->bFinished ? TEXT("[E]  Talk to Tavi") : Save->bTaviFollowing ? TEXT("[E]  Ask Tavi to wait") : TEXT("[E]  Ask Tavi to follow");
	}
	if (OpenWorld->NearbyDistrictRecord(At) != nullptr) { Prompt = TEXT("[E]  Read the district record"); }
	if (const AHWOpenWorld::FDistrictWork* Work = OpenWorld->NearbyDistrictWork(At))
	{
		if (!(Save->DistrictWaysOpened & (1 << Work->Index))) { Prompt = FString::Printf(TEXT("[E]  %s"), *Work->Action); }
	}
	if (NearbyCrownBrake(At) != INDEX_NONE) { Prompt = TEXT("[E]  Release diversion brake"); }
	if (Pawn == Bracken) { Prompt = TEXT("[E]  Dismount Bracken"); }
	else if (Prompt.IsEmpty() && CanMountBracken(At)) { Prompt = TEXT("[E]  Mount Bracken"); }

	// Fell off the world somehow: back to the bell.
	if (At.Z < OpenWorld->GroundAt(FVector2D(At.X, At.Y)).Z - 3000.f && Save != nullptr
		&& Bells.IsValidIndex(Save->CheckpointBell) && Bells[Save->CheckpointBell] != nullptr)
	{
		HWBuild::TeleportPawn(Pawn, Bells[Save->CheckpointBell]->WakePoint() + FVector(0.f, 0.f, 150.f), static_cast<float>(Pawn->GetActorRotation().Yaw));
	}
}

void AHWOpenWorldGameMode::TickPoseDump(float DeltaSeconds)
{
	// Diagnostics (-HWPoseDump=<file>): the explorer's transforms, one line per frame, written straight to a file so it works
	// in Shipping too (no log there). For the packaged-only slide fault: compare a Shipping dump with a Development one.
	if (PoseDumpPath.IsEmpty() && !bPoseDumpChecked)
	{
		bPoseDumpChecked = true;
		FParse::Value(FCommandLine::Get(), TEXT("-HWPoseDump="), PoseDumpPath);
	}
	if (PoseDumpPath.IsEmpty() || !ExplorerBody.IsValid() || !ExplorerLook.IsValid()) { return; }
	const AActor* Explorer = ExplorerBody->GetOwner();
	if (Explorer == nullptr) { return; }
	PoseDumpClock += DeltaSeconds;
	const UCapsuleComponent* Cap = Cast<UCapsuleComponent>(Explorer->GetRootComponent());
	const UMoverComponent* Mover = Explorer->FindComponentByClass<UMoverComponent>();
	const FVector At = Explorer->GetActorLocation();
	auto V = [](const FVector& X) { return FString::Printf(TEXT("(%.1f %.1f %.1f)"), X.X, X.Y, X.Z); };
	auto R = [](const FRotator& X) { return FString::Printf(TEXT("(p%.0f y%.0f r%.0f)"), X.Pitch, X.Yaw, X.Roll); };
	const FTransform BaseRel = ExplorerBody->GetRelativeTransform();
	const FTransform RootCS = ExplorerBody->GetSocketTransform(TEXT("root"), RTS_Component);
	const FTransform PelvisCS = ExplorerBody->GetSocketTransform(TEXT("pelvis"), RTS_Component);
	const FString Line = FString::Printf(TEXT("%7.3f mode %-12s cap %5.1f | baseRel %s %s | root %s %s | pelvis %s %s | pelvisW-actor %s | lookPelvisW-actor %s | lookRel %s %s\n"),
		PoseDumpClock, Mover != nullptr ? *Mover->GetMovementModeName().ToString() : TEXT("-"), Cap != nullptr ? Cap->GetScaledCapsuleHalfHeight() : -1.f,
		*V(BaseRel.GetLocation()), *R(BaseRel.Rotator()), *V(RootCS.GetLocation()), *R(RootCS.Rotator()), *V(PelvisCS.GetLocation()), *R(PelvisCS.Rotator()),
		*V(ExplorerBody->GetSocketLocation(TEXT("pelvis")) - At), *V(ExplorerLook->GetSocketLocation(TEXT("pelvis")) - At),
		*V(ExplorerLook->GetRelativeTransform().GetLocation()), *R(ExplorerLook->GetRelativeTransform().Rotator()));
	FFileHelper::SaveStringToFile(Line, *PoseDumpPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void AHWOpenWorldGameMode::TickTour(float DeltaSeconds)
{
	APlayerController* Controller = PC();
	APawn* Pawn = Controller != nullptr ? Controller->GetPawn() : nullptr;
	if (Pawn == nullptr || OpenWorld == nullptr || !TourRoute.IsValidIndex(TourStep)) { return; }
	const FHWSite& S = OpenWorld->Gen().GetSites()[TourRoute[TourStep]];
	const FVector At = Pawn->GetActorLocation();
	FVector To = FVector(S.Pos.X, S.Pos.Y, At.Z) - At;
	To.Z = 0.0;
	if (To.Size() < 350.0)
	{
		UE_LOG(LogHellwalkerRL, Log, TEXT("Tour: reached %s."), *S.Title);
		TourStep = (TourStep + 1) % TourRoute.Num();
		return;
	}
	const FVector Dir = To.GetSafeNormal();
	Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation(), FRotator(-14.f, Dir.Rotation().Yaw, 0.f), DeltaSeconds, 3.f));
	// Forward on the explorer's own move action (camera-relative: the camera now faces Dir); the direct input
	// is for pawns that read AddMovementInput (the greybox Soul, the CMC character).
	UEnhancedInputLocalPlayerSubsystem* Input = Controller->GetLocalPlayer() != nullptr ? Controller->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (Input != nullptr && TourMoveAction != nullptr) { Input->InjectInputForAction(TourMoveAction, FInputActionValue(FVector2D(0.0, 1.0)), {}, {}); }
	Pawn->AddMovementInput(Dir, 1.f);

	// Something in the way (a ruin's wall, a boulder): press the explorer's own jump — the Game Animation
	// Sample turns it into a vault or a mantle when the obstacle is traversable.
	TourJumpCooldown -= DeltaSeconds;
	TourStuckTime = FVector::Dist2D(At, TourLastPos) < 60.f * DeltaSeconds ? TourStuckTime + DeltaSeconds : 0.f;
	TourLastPos = At;
	FHitResult Hit;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(HWTour), false, Pawn);
	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(Hit, At, At + Dir * 160.f, ECC_Visibility, Q);
	if ((bBlocked || TourStuckTime > 0.4f) && TourJumpCooldown <= 0.f && TourJumpAction != nullptr)
	{
		if (ULocalPlayer* LP = Controller->GetLocalPlayer())
		{
			if (UEnhancedInputLocalPlayerSubsystem* Sub = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
			{
				Sub->InjectInputForAction(TourJumpAction, FInputActionValue(true), {}, {});
				TourJumpCooldown = 1.2f;
			}
		}
	}
	if (TourStuckTime > 6.f)
	{
		// Truly stuck: skip ahead (the tour is a demo, not a pathfinder).
		HWBuild::TeleportPawn(Pawn, FVector(S.Pos.X, S.Pos.Y, OpenWorld->GroundAt(S.Pos).Z + 150.0), static_cast<float>(Pawn->GetActorRotation().Yaw));
		TourStuckTime = 0.f;
	}
}

const AHWBell* AHWOpenWorldGameMode::OpeningBell() const
{
	if (!bSpawnAtBell || Save == nullptr || OpenWorld == nullptr || Save->IsShrineCleared(0)) { return nullptr; }
	const FHWSite* Crossroads = OpenWorld->Gen().FindSite(TEXT("Bell_Crossroads"));
	if (Crossroads == nullptr || !Bells.IsValidIndex(Crossroads->Index)) { return nullptr; }
	return (!Save->IsBellLit(Crossroads->Index) || (Tavi != nullptr && !Save->bMetTavi)) ? Bells[Crossroads->Index].Get() : nullptr;
}

FString AHWOpenWorldGameMode::ObjectiveText() const
{
	if (Save == nullptr) { return FString(); }
	if (Save->bFinished) { return TEXT("The lower ward is safe"); }
	if (HasCrownControls()) { return Save->DiversionBrakes ? TEXT("Release the remaining diversion brake") : TEXT("Release both diversion brakes at Crown Lock"); }
	if (OpeningBell() != nullptr)
	{
		return Tavi != nullptr && !Save->bMetTavi ? TEXT("Meet Tavi at the Crossroads") : TEXT("Ring the Crossroads Bell");
	}
	if (const int32 Next = NextShrine(); Shrines.IsValidIndex(Next))
	{
		return Shrines[Next]->Spec.Briefing;
	}
	return FString();
}

FLinearColor AHWOpenWorldGameMode::KeeperColor(bool bCleared, bool bSealed)
{
	return bCleared ? FLinearColor(0.4f, 0.6f, 1.f) : (bSealed ? FLinearColor(0.62f, 0.14f, 0.12f) : FLinearColor(0.95f, 0.15f, 0.08f));
}

void AHWOpenWorldGameMode::GetMarkers(TArray<FMarker>& Out) const
{
	if (HasCrownControls())
	{
		for (int32 Index = 0; Index < 2; ++Index)
		{
			if (Save->DiversionBrakes & (1 << Index)) { continue; }
			FMarker M;
			M.Location = CrownBrakeLocation(Index) + FVector(0.f, 0.f, 155.f);
			M.Label = Index == 0 ? TEXT("BRAKE I") : TEXT("BRAKE II");
			M.Color = FLinearColor(1.f, 0.7f, 0.25f);
			M.bPrimary = true;
			M.bTracked = Index == 0 || (Save->DiversionBrakes & 1);
			Out.Add(M);
		}
	}
	const int32 Tracked = GetTrackedKeeper();
	for (const AHWShrine* S : Shrines)
	{
		if (S == nullptr || S->bCleared) { continue; } // a fallen keeper drops off the tracking
		FMarker M;
		M.Location = S->Center() + FVector(0.f, 0.f, 900.f);
		M.Label = S->Spec.Title;
		M.Color = KeeperColor(false, S->bSealed);
		M.bPrimary = !S->bSealed;
		M.bSealed = S->bSealed;
		M.Keeper = S->ShrineIndex;
		M.bTracked = S->ShrineIndex == Tracked;
		Out.Add(M);
	}
	const AHWBell* TrackedBell = Tracked == INDEX_NONE ? OpeningBell() : nullptr;
	for (const AHWBell* B : Bells)
	{
		if (B == nullptr) { continue; }
		FMarker M;
		M.Location = B->GetActorLocation() + FVector(0.f, 0.f, 600.f);
		M.Label = B->Title;
		M.Color = (Save != nullptr && Save->IsBellLit(B->BellIndex)) ? FLinearColor(1.f, 0.7f, 0.25f) : FLinearColor(0.55f, 0.5f, 0.45f);
		M.bTracked = B == TrackedBell;
		if (M.bTracked) { M.Color = FLinearColor(1.f, 0.7f, 0.25f); }
		Out.Add(M);
	}
}

// =================================================================================================
// The valley map and keeper tracking
// =================================================================================================

void AHWOpenWorldGameMode::GetKeepers(TArray<FKeeperView>& Out) const
{
	for (const AHWShrine* S : Shrines)
	{
		if (S == nullptr) { continue; }
		FKeeperView K;
		K.Index = S->ShrineIndex;
		K.Title = S->Spec.Title;
		K.Location = S->Center();
		K.bCleared = S->bCleared;
		K.bSealed = S->bSealed;
		K.bFinal = S->Spec.bFinal;
		Out.Add(K);
	}
}

void AHWOpenWorldGameMode::GetBells(TArray<FBellView>& Out) const
{
	for (const AHWBell* B : Bells)
	{
		if (B == nullptr) { continue; }
		FBellView V;
		V.Index = B->BellIndex;
		V.Title = B->Title;
		V.Location = B->GetActorLocation();
		V.bLit = Save != nullptr && Save->IsBellLit(B->BellIndex);
		V.bCheckpoint = Save != nullptr && Save->CheckpointBell == B->BellIndex;
		Out.Add(V);
	}
}

bool AHWOpenWorldGameMode::GetPlayerSpot(FVector& OutLocation, float& OutYaw) const
{
	const APlayerController* Controller = PC();
	if (Controller == nullptr) { return false; }
	if (const APawn* Pawn = Controller->GetPawn())
	{
		OutLocation = Pawn->GetActorLocation();
		OutYaw = static_cast<float>(Pawn->GetActorRotation().Yaw);
		return true;
	}
	FRotator View;
	Controller->GetPlayerViewPoint(OutLocation, View);
	OutYaw = static_cast<float>(View.Yaw);
	return true;
}

int32 AHWOpenWorldGameMode::GetTrackedKeeper() const
{
	if (PickedKeeper == INDEX_NONE && OpeningBell() != nullptr) { return INDEX_NONE; }
	TArray<HWMap::FKeeperPin> Pins;
	Pins.SetNum(Shrines.Num());
	for (int32 I = 0; I < Shrines.Num(); ++I)
	{
		const AHWShrine* S = Shrines[I];
		if (S == nullptr)
		{
			Pins[I].bCleared = true; // no shrine, nothing to track
			continue;
		}
		Pins[I].Pos = FVector2D(S->Center().X, S->Center().Y);
		Pins[I].bCleared = S->bCleared;
		Pins[I].bSealed = S->bSealed;
	}
	FVector At = FVector::ZeroVector;
	float Yaw = 0.f;
	GetPlayerSpot(At, Yaw);
	return HWMap::ResolveTrackedKeeper(Pins, PickedKeeper, FVector2D(At.X, At.Y));
}

void AHWOpenWorldGameMode::SetTrackedKeeper(int32 ShrineIndex)
{
	const bool bValid = Shrines.IsValidIndex(ShrineIndex) && Shrines[ShrineIndex] != nullptr && !Shrines[ShrineIndex]->bCleared;
	PickedKeeper = bValid ? ShrineIndex : -1;
	const int32 Now = GetTrackedKeeper();
	UE_LOG(LogHellwalkerRL, Log, TEXT("Tracking: %s%s."), Shrines.IsValidIndex(Now) && Shrines[Now] != nullptr ? *Shrines[Now]->Spec.Title : TEXT("nothing"),
		bValid ? TEXT(" (picked on the map)") : TEXT(" (the objective)"));
}
