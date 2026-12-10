// Hellwalker — the Crossroads: a hamlet of mud-brick houses around the central bell, built from the Science
// Fiction Desert City kit (its adobe houses and domes read as an ash-valley village). Everything is placed from
// the world generator's data: the plaza is flat to 36 m, the roads stay open (no house within reach of a path),
// and the placement is a pure function of the seed like the rest of the valley.
//
//   ring 1 (23-31 m)   houses facing the bell; some smoke from their roofs (Niagara Examples' chimney smoke)
//   ring 2 (10-17 m)   market stalls (fabric on poles, a table, stools, crates) and fire pits (Niagara fire)
//   ring 3 (44-52 m)   great desert rocks framing the hamlet, on the slopes outside the plaza

#include "HWOpenWorld.h"

#include "HellwalkerRL.h"
#include "HWBuild.h"
#include "HWSites.h"
#include "Animation/AnimSequence.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

namespace
{
	const TCHAR* Kit = TEXT("/Game/Scifi_desert_city/Meshes/");

	UStaticMesh* KitMesh(const TCHAR* Rel) { return HWBuild::OptionalPackageMesh(*(FString(Kit) + Rel)); }

	FVector2D Dir(double Degrees) { return FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees))); }

	/** Half the footprint's larger side (cm). */
	double HalfSize(const UStaticMesh& M) { const FVector E = M.GetBoundingBox().GetSize(); return 0.5 * FMath::Max(E.X, E.Y); }
}

void AHWOpenWorld::BuildSettlement()
{
	const FHWWorldGen& G = *Generator;
	const FHWSite* Site = G.FindSite(TEXT("Bell_Crossroads"));
	if (Site == nullptr) { return; }

	for (int32 Slot = 0; Slot < 12; ++Slot)
	{
		const FVector2D StablePos = Site->Pos + Dir(45.0 + 30.0 * Slot) * 3780.0;
		if (G.PathDistance(StablePos.X, StablePos.Y) < 1250.0) { continue; }
		const FVector Floor = GroundAt(StablePos);
		const FVector Front(Site->Pos.X - StablePos.X, Site->Pos.Y - StablePos.Y, 0.0);
		const FRotator Facing = Front.Rotation();
		const FVector Across = FRotationMatrix(Facing).GetUnitAxis(EAxis::Y);
		const FVector Forward = Facing.Vector();
		const FLinearColor Wood(.27f, .15f, .078f);
		for (const double Side : {-1.0, 1.0})
		{
			for (const double End : {-1.0, 1.0})
			{
				HWBuild::Part(this, Root, HWBuild::Cube(), Floor + Across * (Side * 260.0) + Forward * (End * 370.0)
					+ FVector(0.f, 0.f, 120.f), FVector(.24f, .24f, 3.4f), Facing, Wood, true);
			}
		}
		HWBuild::Part(this, Root, HWBuild::Cube(), Floor + FVector(0.f, 0.f, 295.f),
			FVector(8.1f, 6.1f, .30f), Facing, FLinearColor(.18f, .22f, .23f), true);
		HWBuild::Part(this, Root, HWBuild::Cube(), Floor - Forward * 370.f + FVector(0.f, 0.f, 93.f),
			FVector(.21f, 5.2f, 2.45f), Facing, Wood, true);
		UTextRenderComponent* Sign = NewObject<UTextRenderComponent>(this);
		Sign->SetupAttachment(Root);
		Sign->SetRelativeLocation(Floor + Forward * 416.f + FVector(0.f, 0.f, 275.f));
		Sign->SetRelativeRotation(Facing);
		Sign->SetHorizontalAlignment(EHTA_Center);
		Sign->SetWorldSize(31.f);
		Sign->SetTextRenderColor(FColor(244, 220, 177));
		Sign->SetText(FText::FromString(TEXT("CROSSROADS STABLE")));
		Sign->RegisterComponent();
		BrackenStable.Emplace(Facing, Floor);
		break;
	}

	TArray<UStaticMesh*> Houses;
	for (const TCHAR* Rel : { TEXT("Houses/SM_house_01"), TEXT("Houses/SM_house_02"), TEXT("Houses/SM_house_03"), TEXT("Houses/SM_house_07"),
		TEXT("Houses/SM_house_08"), TEXT("Houses/SM_house_09"), TEXT("Houses/SM_house_10"), TEXT("Houses/SM_house_11"), TEXT("Houses/SM_house_14"),
		TEXT("Houses/SM_house_18"), TEXT("Houses/SM_house_19"), TEXT("Houses/SM_house_21"), TEXT("Round_buildings/SM_round_building_03"),
		TEXT("Round_buildings/SM_high_round_building_02") })
	{
		if (UStaticMesh* M = KitMesh(Rel)) { Houses.Add(M); }
	}
	if (Houses.Num() == 0) { return; } // the kit is optional

	const FVector C(Site->Pos.X, Site->Pos.Y, Site->Height);
	const double Flat = Site->Radius - 100.0;
	auto Place = [this](UStaticMesh* Mesh, const FVector& At, float Yaw, float Scale, bool bCollide)
	{
		if (Mesh == nullptr) { return static_cast<UStaticMeshComponent*>(nullptr); }
		return HWBuild::Fitted(this, Root, Mesh, At, Yaw, FVector(0.f, 0.f, static_cast<float>(Mesh->GetBoundingBox().GetSize().Z) * Scale), bCollide);
	};
	// The kit's houses have their door on the +Y face (the thumbnails' front; checked from the bell): turn it to the bell.
	auto FacingBell = [](double Angle) { return static_cast<float>(Angle + 90.0); };
	int32 NumHouses = 0;

	// Ring 1: houses.
	UStaticMesh* Chimney = KitMesh(TEXT("House_detail/SM_chimney"));
	UStaticMesh* Crates = KitMesh(TEXT("Crates/SM_crates_group_"));
	UStaticMesh* Props = KitMesh(TEXT("Small_props/SM_prop_group"));
	const int32 Slots = 13;
	for (int32 K = 0; K < Slots; ++K)
	{
		const double Angle = K * 360.0 / Slots + G.Hash01(K, 3, 700) * 8.0;
		UStaticMesh* Mesh = Houses[FMath::Min(static_cast<int32>(G.Hash01(K, 3, 701) * Houses.Num()), Houses.Num() - 1)];
		const double Half = HalfSize(*Mesh);
		const double Radius = FMath::Min(2350.0 + G.Hash01(K, 3, 702) * 500.0, Flat - Half);
		const FVector2D P = FVector2D(C.X, C.Y) + Dir(Angle) * Radius;
		if (G.PathDistance(P.X, P.Y) < Half + 450.0) { continue; } // the roads stay open
		if (BrackenStable.IsSet() && FVector2D::Distance(P, FVector2D(BrackenStable->GetLocation())) < Half + 635.0) { continue; }
		Place(Mesh, FVector(P.X, P.Y, C.Z - 10.0), FacingBell(Angle), 1.f, true);
		++NumHouses;
		const FVector Top(P.X, P.Y, C.Z + Mesh->GetBoundingBox().GetSize().Z);
		if (G.Hash01(K, 3, 703) < 0.45)
		{
			// Smoke from the roof: a chimney where the kit has one, the smoke either way.
			const FVector2D Side = FVector2D(C.X, C.Y) + Dir(Angle) * (Radius + Half * 0.35) + Dir(Angle + 90.0) * (Half * 0.3);
			const double RoofZ = C.Z + Mesh->GetBoundingBox().GetSize().Z * 0.72;
			Place(Chimney, FVector(Side.X, Side.Y, RoofZ), FacingBell(Angle), 1.f, false);
			HWBuild::Effect(this, Root, HWFX::Chimney, FVector(Side.X, Side.Y, RoofZ + 180.0), 2.5f, true);
		}
		// Crates or oddments by the door.
		const FVector2D Door = FVector2D(C.X, C.Y) + Dir(Angle) * (Radius - Half - 150.0) + Dir(Angle + 90.0) * (Half * 0.6);
		Place(G.Hash01(K, 3, 704) < 0.5 ? Crates : Props, FVector(Door.X, Door.Y, C.Z), static_cast<float>(Angle + 90.0), 1.f, true);
		(void)Top;
	}

	// Ring 2: the market and its fires.
	UStaticMesh* Cloth = KitMesh(TEXT("Fabric/SM_fabric_cover_02"));
	UStaticMesh* Pole = KitMesh(TEXT("Fabric/SM_fabric_support"));
	UStaticMesh* Table = KitMesh(TEXT("Table/SM_table"));
	UStaticMesh* Stool = KitMesh(TEXT("Stool/SM_stool"));
	UStaticMesh* Stone = KitMesh(TEXT("Rocks/SM_small_rock_01"));
	for (int32 K = 0; K < 4; ++K)
	{
		const double Angle = 45.0 + 90.0 * K + G.Hash01(K, 4, 710) * 20.0;
		const FVector2D P = FVector2D(C.X, C.Y) + Dir(Angle) * 1450.0;
		if (G.PathDistance(P.X, P.Y) < 650.0) { continue; }
		const float Yaw = static_cast<float>(Angle + 90.0); // the stall runs along the ring
		const FQuat Q(FVector::UpVector, FMath::DegreesToRadians(Yaw));
		if (Cloth != nullptr) { HWBuild::Fitted(this, Root, Cloth, FVector(P.X, P.Y, C.Z + 300.0), Yaw, FVector(450.f, 800.f, 0.f), false); }
		for (int32 S = 0; S < 4; ++S)
		{
			const FVector Corner = Q.RotateVector(FVector((S & 1) ? 210.0 : -210.0, (S & 2) ? 390.0 : -390.0, 0.0));
			if (Pole != nullptr) { HWBuild::Fitted(this, Root, Pole, FVector(P.X, P.Y, C.Z) + Corner, Yaw, FVector(0.f, 0.f, 330.f), false); }
		}
		Place(Table, FVector(P.X, P.Y, C.Z), Yaw, 1.f, true);
		for (int32 S = -1; S <= 1; S += 2)
		{
			const FVector Seat = Q.RotateVector(FVector(110.0 * S, 60.0 * S, 0.0));
			Place(Stool, FVector(P.X, P.Y, C.Z) + Seat, Yaw, 1.f, true);
		}
		const FVector Beside = Q.RotateVector(FVector(0.0, 520.0, 0.0));
		Place(Crates, FVector(P.X, P.Y, C.Z) + Beside, Yaw, 1.f, true);
		USkeletalMesh* VendorMesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/ST_Characters_JC/Models/SKM_StylizedMale.SKM_StylizedMale"));
		if (VendorMesh == nullptr) { continue; }
		const FVector Away = FVector(Dir(Angle), 0.0);
		FVector At = GroundAt(P + FVector2D(Away) * 255.f);
		At.Z += VendorMesh->GetBounds().BoxExtent.Z - VendorMesh->GetBounds().Origin.Z;
		ASkeletalMeshActor* Vendor = GetWorld()->SpawnActor<ASkeletalMeshActor>(At, FRotator(0.f, Angle + 90.f, 0.f));
		if (Vendor == nullptr) { continue; }
		USkeletalMeshComponent* Model = Vendor->GetSkeletalMeshComponent();
		Model->SetSkeletalMeshAsset(VendorMesh);
		Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		const TCHAR* Clothes = K % 2 == 0
			? TEXT("/Game/ST_Characters_JC/Materials/M_StylizedCharacter_Male_01.M_StylizedCharacter_Male_01")
			: TEXT("/Game/ST_Characters_JC/Materials/M_StylizedCharacter_Male_03.M_StylizedCharacter_Male_03");
		if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, Clothes)) { Model->SetMaterial(0, Material); }
		if (UAnimSequence* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/ST_Characters_JC/Animation/Male/MM_Idle.MM_Idle")))
		{
			Model->PlayAnimation(Idle, true);
			Model->SetPosition(.7f * K);
		}
		UE_LOG(LogHellwalkerRL, Log, TEXT("Campaign: Crossroads vendor %d."), K + 1);
	}
	for (int32 K = 0; K < 3; ++K)
	{
		const double Angle = 120.0 * K + G.Hash01(K, 5, 720) * 30.0;
		const FVector2D P = FVector2D(C.X, C.Y) + Dir(Angle) * 1000.0;
		if (G.PathDistance(P.X, P.Y) < 350.0) { continue; }
		const FVector Pit(P.X, P.Y, C.Z);
		for (int32 S = 0; S < 7; ++S)
		{
			const FVector2D R = Dir(S * 360.0 / 7.0) * 85.0;
			Place(Stone, Pit + FVector(R.X, R.Y, -8.0), static_cast<float>(S * 51.0), 0.9f, false);
		}
		HWBuild::Fire(this, Root, Pit + FVector(0.0, 0.0, 2.0), 110.f, true, true);
		UPointLightComponent* L = NewObject<UPointLightComponent>(this);
		L->SetupAttachment(Root);
		L->SetMobility(EComponentMobility::Movable);
		L->SetRelativeLocation(Pit + FVector(0.0, 0.0, 120.0));
		L->IntensityUnits = ELightUnits::Candelas;
		L->SetIntensity(40.f);
		L->SetAttenuationRadius(1400.f);
		L->SetLightColor(FColor(255, 140, 60));
		L->SetCastShadows(false);
		L->RegisterComponent();
	}

	// Ring 3: great rocks on the slopes around it.
	UStaticMesh* Rocks[] = { KitMesh(TEXT("Rocks/SM_rock_03")), KitMesh(TEXT("Rocks/SM_rock_05")), KitMesh(TEXT("Rocks/SM_rock_04")) };
	for (int32 K = 0; K < 8; ++K)
	{
		UStaticMesh* Rock = Rocks[K % UE_ARRAY_COUNT(Rocks)];
		if (Rock == nullptr) { continue; }
		const double Angle = K * 45.0 + 20.0 + G.Hash01(K, 6, 730) * 15.0;
		const FVector2D P = FVector2D(C.X, C.Y) + Dir(Angle) * (4400.0 + G.Hash01(K, 6, 731) * 800.0);
		if (G.PathDistance(P.X, P.Y) < HalfSize(*Rock) + 500.0) { continue; }
		if (BrackenStable.IsSet() && FVector2D::Distance(P, FVector2D(BrackenStable->GetLocation())) < HalfSize(*Rock) + 630.0) { continue; }
		Place(Rock, FVector(P.X, P.Y, G.Height(P.X, P.Y) - 150.0), static_cast<float>(G.Hash01(K, 6, 732) * 360.0), 1.f, true);
	}
	UE_LOG(LogHellwalkerRL, Display, TEXT("The Crossroads: %d houses around the bell."), NumHouses);
}

void AHWOpenWorld::BuildDistrict(const AHWShrine& Shrine)
{
	static const struct
	{
		const TCHAR* Id;
		const TCHAR* Title;
		const TCHAR* Text;
		const TCHAR* WorkId;
		const TCHAR* Action;
		const TCHAR* MissingRecord;
		const TCHAR* Outcome;
		FLinearColor Trim;
	} Records[] = {
		{ TEXT("PumpLedger"), TEXT("PUMP KEEPER'S LEDGER"), TEXT("Four households still below. Keep the north stair lit until the last boat returns."),
			TEXT("NorthStair"), TEXT("Light the north stair"), TEXT("Read the pump keeper's ledger across the street."), TEXT("The stair lamp is lit. The north stair passage is open."), {0.55f, 0.16f, 0.07f} },
		{ TEXT("ArchiveReceipt"), TEXT("ARCHIVE RECEIPT"), TEXT("Two warnings received. Only the upper ward's copy carries a signature."),
			TEXT("PublicArchive"), TEXT("Post both evacuation orders"), TEXT("Find the signed receipt across the street."), TEXT("Both orders are on display. The archive's public passage is open."), {0.12f, 0.43f, 0.37f} },
		{ TEXT("LockSurvey"), TEXT("LOCK SURVEY"), TEXT("The council stores are empty on flood nights. The diversion route was always there."),
			TEXT("FilersPassage"), TEXT("Open the surveyors' passage"), TEXT("Read the diversion survey across the street."), TEXT("The maintenance passage is open. Its lantern marks the way back."), {0.62f, 0.4f, 0.11f} }
	};
	if (Shrine.ShrineIndex < 0 || Shrine.ShrineIndex >= UE_ARRAY_COUNT(Records)) { return; }
	const auto& Record = Records[Shrine.ShrineIndex];
	const FVector Road = -Shrine.Inward();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Road);
	const FRotator Facing = Road.Rotation();
	const FLinearColor Masonry = FMath::Lerp(FLinearColor(.37f, .30f, .23f), Record.Trim, .22f);
	const FLinearColor Slate(0.17f, 0.21f, 0.22f);
	const FLinearColor Timber(0.28f, 0.15f, 0.08f);
	UStaticMesh* House[] = { KitMesh(TEXT("Houses/SM_house_01")), KitMesh(TEXT("Houses/SM_house_14")), KitMesh(TEXT("Houses/SM_house_19")) };
	UStaticMesh* Crates = KitMesh(TEXT("Crates/SM_crates_group_"));
	UStaticMesh* Awning = KitMesh(TEXT("Fabric/SM_fabric_cover_02"));

	// The street is clear through the middle. Doors face the street and both roofs have a climbable service side.
	TArray<FVector, TInlineAllocator<2>> BridgeEnds;
	UClass* Traversable = LoadClass<AActor>(nullptr, TEXT("/Game/Levels/LevelPrototyping/LevelBlock_Traversable.LevelBlock_Traversable_C"));
	for (const int32 Bank : { -1, 1 })
	{
		const FVector Site = Shrine.ExitPoint() + Road * 1850.f + Side * (Bank * 1250.f);
		FVector Ground = GroundAt(FVector2D(Site.X, Site.Y));
		const double CentreHeight = Ground.Z;
		FBox Footprint(ForceInit);
		for (const double Along : {-460.0, 0.0, 460.0})
		{
			for (const double Across : {-360.0, 0.0, 360.0})
			{
				const FVector Sample = Site + Road * Along + Side * Across;
				const FVector Terrain = GroundAt(FVector2D(Sample.X, Sample.Y));
				Ground.Z = FMath::Max(Ground.Z, Terrain.Z);
				Footprint += Terrain - FVector(0.f, 0.f, 30.f);
				Footprint += Terrain + FVector(0.f, 0.f, 325.f);
			}
		}
		for (UHierarchicalInstancedStaticMeshComponent* Instances : Scatter)
		{
			const TArray<int32> Overlaps = Instances->GetInstancesOverlappingBox(Footprint);
			if (!Overlaps.IsEmpty()) { Instances->RemoveInstances(Overlaps); }
		}
		Ground.Z += 18.f;
		const FVector Door = Ground - Side * (Bank * 310.f);
		const auto Beam = [&](double Along, double Across, double Height, double SX, double SY, double SZ, const FLinearColor& Tint)
		{
			return HWBuild::Part(this, Root, HWBuild::Cube(), Ground + Road * Along + Side * Across + FVector(0.f, 0.f, Height),
				FVector(SX, SY, SZ), Facing, Tint, true);
		};

		const double BaseDepth = FMath::Max(60.0, Ground.Z - CentreHeight + 90.0);
		Beam(0, 0, 15.0 - BaseDepth * .5, 8.6, 6.8, BaseDepth / 100.0, Masonry);
		const auto Landing = [&](const FVector& Edge, const FVector& Toward)
		{
			const FVector Outer = Edge - Toward * 310.f;
			const FVector Bottom = GroundAt(FVector2D(Outer.X, Outer.Y)) + FVector(0.f, 0.f, 6.f);
			const FVector Top = Edge + FVector(0.f, 0.f, 14.f);
			const FVector Run = Top - Bottom;
			const FRotator Slope = Run.Rotation();
			const FVector Up = FRotationMatrix(Slope).GetUnitAxis(EAxis::Z);
			HWBuild::Part(this, Root, HWBuild::Cube(), (Top + Bottom) * .5f - Up * 9.f,
				FVector(Run.Size() / 100.0, 2.72f, .18f), Slope, Masonry, true);
		};
		Landing(Ground - Side * (Bank * 322.f), Side * Bank);
		Beam(-430, 0, 126, .25, 6.8, 2.72, Masonry);
		Beam(430, 0, 126, .25, 6.8, 2.72, Masonry);
		if (Bank < 0) { Beam(0, Bank * 330, 126, 8.6, .24, 2.72, Masonry); }
		else
		{
			Beam(-305, 330, 126, 2.48, .24, 2.72, Masonry);
			Beam(305, 330, 126, 2.48, .24, 2.72, Masonry);
			Beam(0, 330, 246, 3.62, .24, .34, Masonry);
			UStaticMeshComponent* Gate = Beam(0, 330, 119, 3.62, .18, 2.2, Timber);
			Landing(Ground + Side * 322.f, -Side);
			UPointLightComponent* Beacon = NewObject<UPointLightComponent>(this);
			Beacon->SetupAttachment(Root);
			Beacon->SetRelativeLocation(Ground + Side * 230.f + FVector(0.f, 0.f, 188.f));
			Beacon->SetLightColor(Record.Trim.Desaturate(.25f));
			Beacon->SetIntensity(3000.f);
			Beacon->SetAttenuationRadius(410.f);
			Beacon->SetCastShadows(false);
			Beacon->SetVisibility(false);
			Beacon->RegisterComponent();
			DistrictWork.Add({FName(Record.WorkId), Ground + Side * 110.f, FString(Record.Action),
				FString(Record.MissingRecord), FString(Record.Outcome), Shrine.ShrineIndex, Gate, Beacon});
		}
		Beam(-285, -Bank * 330, 126, 2.9, .24, 2.72, Masonry);
		Beam(285, -Bank * 330, 126, 2.9, .24, 2.72, Masonry);
		Beam(0, -Bank * 330, 251, 2.75, .30, .22, Record.Trim);
		Beam(0, 0, 273, 9.1, 7.4, .26, Slate);
		for (int32 Row = 0; Row < 8; ++Row)
		{
			const double Across = -320.0 + Row * 91.0;
			const FLinearColor Course = FMath::Lerp(Slate, Masonry, Row % 2 == 0 ? .15f : .29f);
			HWBuild::Part(this, Root, HWBuild::Cube(), Ground + Side * Across + FVector(0.f, 0.f, 286.5f),
				FVector(8.93f, .883f, .022f), Facing, Course, false, .94f);
			for (const double Along : {-300.0, -120.0, 60.0, 240.0})
			{
				const double Stagger = Row % 2 == 0 ? 0.0 : 90.0;
				HWBuild::Part(this, Root, HWBuild::Cube(), Ground + Road * (Along + Stagger) + Side * Across + FVector(0.f, 0.f, 287.8f),
					FVector(.022f, .88f, .009f), Facing, Slate * .6f, false, .97f);
			}
		}
		BridgeEnds.Add(Ground - Road * 165.f - Side * (Bank * 293.f) + FVector(0.f, 0.f, 286.f));
		UStaticMeshComponent* Step = Beam(275, Bank * 527, 26, 2.45, 1.2, .78, Timber);
		UStaticMeshComponent* Ledge = Beam(275, Bank * 427, 67, 2.45, 1.0, 1.64, Masonry);
		const auto AddTraversal = [&](UStaticMeshComponent* Surface, const FVector& Scale, const FVector& Where)
		{
			if (Traversable == nullptr) { return; }
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Block = GetWorld()->SpawnActor<AActor>(Traversable, Where, Facing, Params);
			if (Block == nullptr) { return; }
			Block->SetActorScale3D(Scale);
			FVector Centre;
			FVector Extent;
			Block->GetActorBounds(false, Centre, Extent);
			Block->AddActorWorldOffset(FVector(Where.X - Centre.X, Where.Y - Centre.Y, Where.Z - Centre.Z + Extent.Z));
			Block->SetActorHiddenInGame(true);
			Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			RuinActors.Add(Block);
		};
		AddTraversal(Step, FVector(2.45, 1.2, .78), Ground + Road * 275.f + Side * (Bank * 527.f) - FVector(0.f, 0.f, 13.f));
		AddTraversal(Ledge, FVector(2.45, 1.0, 1.64), Ground + Road * 275.f + Side * (Bank * 427.f) - FVector(0.f, 0.f, 15.f));
		UStaticMeshComponent* Lip = Beam(275, Bank * 345, 229, 2.45, .66, 1.14, Masonry);
		AddTraversal(Lip, FVector(2.45, .66, 1.14), Ground + Road * 275.f + Side * (Bank * 345.f) + FVector(0.f, 0.f, 172.f));
		Beam(-160, Bank * 155, 51, 1.55, 1.1, 1.0, Timber);
		Beam(275, Bank * 427, 147, 2.25, .78, .04, Record.Trim)->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Beam(275, Bank * 341, 287, 2.25, .18, .04, Record.Trim)->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		if (Shrine.ShrineIndex == 0)
		{
			const FVector Pipe = Ground + Road * (-265.f) + Side * (Bank * 240.f) + FVector(0.f, 0.f, 90.f);
			HWBuild::Part(this, Root, HWBuild::Cylinder(), Pipe, FVector(.53f, .53f, 2.45f),
				Facing + FRotator(90.f, 0.f, 0.f), Record.Trim, false);
			HWBuild::Part(this, Root, HWBuild::Cylinder(), Pipe + FVector(0.f, 0.f, 32.f), FVector(.95f, .95f, .21f),
				Facing + FRotator(90.f, 0.f, 0.f), FLinearColor(.39f, .24f, .095f), false);
		}
		else if (Shrine.ShrineIndex == 1)
		{
			for (const float Height : {44.f, 103.f, 159.f})
			{
				Beam(-332, Bank * 190, Height, .75, 2.4, .10, Timber)->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				for (const float Shelf : {100.f, 148.f, 210.f, 251.f})
				{
					Beam(-344, Bank * Shelf, Height + 17.f, .36, .22, .29, Record.Trim)->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				}
			}
		}
		else
		{
			for (const float Along : {-280.f, -208.f})
			{
				HWBuild::Part(this, Root, HWBuild::Cylinder(), Ground + Road * Along + Side * (Bank * 276.f) + FVector(0.f, 0.f, 147.f),
					FVector(.46f, .46f, .12f), (Side * Bank).Rotation() + FRotator(90.f, 0.f, 0.f), Record.Trim, false);
			}
		}
		HWBuild::Fitted(this, Root, Awning, Door - Side * (Bank * 85.f) + FVector(0.f, 0.f, 229.f),
			Facing.Yaw, FVector(310.f, 130.f, 0.f), false);
		HWBuild::Fitted(this, Root, Crates, Door + Road * 250.f - Side * (Bank * 135.f), Facing.Yaw,
			FVector(0.f, 0.f, 107.f), true);
		UTextRenderComponent* Sign = NewObject<UTextRenderComponent>(this);
		Sign->SetupAttachment(Root);
		Sign->SetRelativeLocation(Ground + Road * -277.f - Side * (Bank * 346.f) + FVector(0.f, 0.f, 186.f));
		Sign->SetRelativeRotation((Side * -Bank).Rotation());
		Sign->SetHorizontalAlignment(EHTA_Center);
		Sign->SetWorldSize(25.f);
		Sign->SetTextRenderColor(FColor(238, 222, 185));
		Sign->SetText(FText::FromString(Bank < 0 ? Shrine.Spec.District : FString(Record.Action)));
		Sign->RegisterComponent();
		if (Bank == -1)
		{
			Beam(-160, Bank * 155, 105, .64, .5, .11, FLinearColor(0.85f, 0.63f, 0.36f));
			DistrictRecords.Add({FName(Record.Id), Ground - Road * 30.f + Side * (Bank * 90.f),
				FString(Record.Title), FString(Record.Text), Shrine.ShrineIndex});
		}
	}
	const FVector BridgeRun = BridgeEnds[1] - BridgeEnds[0];
	const float BridgeLength = BridgeRun.Size();
	const FRotator BridgeSlope = BridgeRun.Rotation();
	const FVector BridgeUp = FRotationMatrix(BridgeSlope).GetUnitAxis(EAxis::Z);
	const FVector BridgeRight = FRotationMatrix(BridgeSlope).GetUnitAxis(EAxis::Y);
	const FVector BridgeMid = (BridgeEnds[0] + BridgeEnds[1]) * .5f;
	const FVector BeamScale(BridgeLength / 100.f, 1.86f, .18f);
	HWBuild::Part(this, Root, HWBuild::Cube(), BridgeMid - BridgeUp * 9.f, BeamScale, BridgeSlope, Timber, true);
	constexpr int32 DeckSections = 32;
	for (int32 Index = 0; Index < DeckSections; ++Index)
	{
		const double Along = (Index + .5) / DeckSections;
		const FLinearColor Plank = FMath::Lerp(Timber, Masonry, (Index % 5) * .105f);
		HWBuild::Part(this, Root, HWBuild::Cube(), BridgeEnds[0] + BridgeRun * Along + BridgeUp * 1.0,
			FVector(BeamScale.X / DeckSections - .028f, BeamScale.Y, .04f), BridgeSlope, Plank, false, .92f);
	}
	for (const float Edge : {-1.f, 1.f})
	{
		HWBuild::Part(this, Root, HWBuild::Cube(), BridgeMid + BridgeRight * (Edge * 96.f) + BridgeUp * 18.f,
			FVector(BeamScale.X, .09f, .34f), BridgeSlope, Record.Trim, true);
		for (const float Along : {-.4f, -.2f, 0.f, .2f, .4f})
		{
			HWBuild::Part(this, Root, HWBuild::Cube(), BridgeMid + BridgeRun * Along + BridgeRight * (Edge * 104.f) + BridgeUp * 23.f,
				FVector(.18f, .18f, .85f), BridgeSlope, Timber, false);
		}
	}
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(House); ++Index)
	{
		const FVector Site = Shrine.ExitPoint() + Road * (2910.f + Index * 1180.f)
			+ Side * ((Index == 1 ? -1.f : 1.f) * 1320.f);
		const FVector Ground = GroundAt(FVector2D(Site.X, Site.Y));
		if (Generator->PathDistance(Ground.X, Ground.Y) > 890.f)
		{
			HWBuild::Fitted(this, Root, House[Index], Ground - FVector(0.f, 0.f, 35.f),
				Facing.Yaw + (Index == 1 ? 0.f : 180.f), FVector(680.f, 650.f, 0.f), true);
		}
	}
}

const AHWOpenWorld::FDistrictWork* AHWOpenWorld::NearbyDistrictWork(const FVector& At) const
{
	return DistrictWork.FindByPredicate([&At](const FDistrictWork& Work)
	{
		return FVector::DistSquared2D(At, Work.Location) < FMath::Square(150.0)
			&& FMath::Abs(At.Z - Work.Location.Z) < 180.f;
	});
}

void AHWOpenWorld::UpdateDistricts(uint8 Restored)
{
	for (const FDistrictWork& Work : DistrictWork)
	{
		const bool bOpen = (Restored & (1 << Work.Index)) != 0;
		Work.Gate->SetCollisionEnabled(bOpen ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		Work.Gate->SetVisibility(!bOpen);
		Work.Beacon->SetVisibility(bOpen);
	}
}

const AHWOpenWorld::FDistrictRecord* AHWOpenWorld::NearbyDistrictRecord(const FVector& At) const
{
	return DistrictRecords.FindByPredicate([&At](const FDistrictRecord& Record)
	{
		return FVector::DistSquared2D(At, Record.Location) < FMath::Square(185.0)
			&& FMath::Abs(At.Z - Record.Location.Z) < 180.f;
	});
}
