#include "RBCity.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "RBArt.h"
#include "RBBridge.h"
#include "RBBuilding.h"
#include "RBVehicle.h"
#include "Rules/RBTraffic.h"

ARBCity::ARBCity()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FVector ARBCity::SidewalkSpot(int32 X, int32 Y)
{
	const double Along = FMath::FRandRange(-1050.0, 1050.0);
	const double Edge = FMath::RandBool() ? 1080.0 : -1080.0;
	return BlockCentre(X, Y) + (FMath::RandBool() ? FVector(Along, Edge, 110) : FVector(Edge, Along, 110));
}

void ARBCity::Light()
{
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->SetupAttachment(GetRootComponent());
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetWorldRotation(FRotator(-48, 35, 0));
	Sun->SetIntensity(6.f);
	Sun->SetLightColor(FLinearColor(1.f, 0.93f, 0.8f));
	Sun->SetAtmosphereSunLight(true);
	Sun->RegisterComponent();

	USkyAtmosphereComponent* Air = NewObject<USkyAtmosphereComponent>(this);
	Air->SetupAttachment(GetRootComponent());
	Air->RegisterComponent();

	USkyLightComponent* Sky = NewObject<USkyLightComponent>(this);
	Sky->SetupAttachment(GetRootComponent());
	Sky->SetMobility(EComponentMobility::Movable);
	Sky->bRealTimeCapture = true;
	Sky->SetIntensity(1.6f);
	Sky->RegisterComponent();

	UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(this);
	Fog->SetupAttachment(GetRootComponent());
	Fog->SetFogDensity(0.012f);
	Fog->RegisterComponent();

	UPostProcessComponent* Post = NewObject<UPostProcessComponent>(this);
	Post->SetupAttachment(GetRootComponent());
	Post->bUnbound = true;
	Post->Settings.bOverride_ColorSaturation = true;
	Post->Settings.ColorSaturation = FVector4(1.2, 1.2, 1.2, 1.0);
	if (FPackageName::DoesPackageExist(TEXT("/Game/RB/M_ToonOutline")))
	{
		if (UMaterialInterface* Outline = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/RB/M_ToonOutline.M_ToonOutline"))) Post->AddOrUpdateBlendable(Outline, 1.f);
	}
	Post->RegisterComponent();
}

void ARBCity::Prop(ERBProp Kind, const FVector& At, double Yaw, const FLinearColor& Color)
{
	if (ARBProp* Made = GetWorld()->SpawnActor<ARBProp>(At, FRotator(0, Yaw, 0))) Made->Assemble(Kind, Color);
}

void ARBCity::Streets()
{
	using namespace RBArt;
	USceneComponent* Ground = GetRootComponent();
	const FLinearColor Asphalt(0.12f, 0.125f, 0.16f), Yellow(0.95f, 0.6f, 0.05f), Chalk(0.88f, 0.84f, 0.74f), Crack(0.05f, 0.05f, 0.07f);
	// Solid ground on both sides of the river, deep enough to show its banks.
	const double West = 30000.0 + ARBBridge::WestBank, East = 30000.0 - ARBBridge::EastBank;
	Part(this, Ground, EShape::Cube, FVector(ARBBridge::WestBank - West * 0.5, 0, -400), FVector(West, 60000, 800), Asphalt, FRotator::ZeroRotator, true);
	Part(this, Ground, EShape::Cube, FVector(ARBBridge::EastBank + East * 0.5, 0, -400), FVector(East, 60000, 800), Asphalt, FRotator::ZeroRotator, true);
	// The road to the bridge, and an island to drive round on the far side.
	for (const double Side : { -14.0, 14.0 })
	{
		Part(this, Ground, EShape::Cube, FVector((HalfCity + 900 + ARBBridge::WestBank) * 0.5, Side, 1), FVector(ARBBridge::WestBank - HalfCity - 900, 10, 3), Yellow);
		Part(this, Ground, EShape::Cube, FVector(ARBBridge::EastBank + 600, Side, 1), FVector(1200, 10, 3), Yellow);
	}
	Part(this, Ground, EShape::Cylinder, FVector(RB::FarSide + 60, 0, 8), FVector(560, 560, 16), Chalk, FRotator::ZeroRotator, true);
	Part(this, Ground, EShape::Cylinder, FVector(RB::FarSide + 60, 0, 14), FVector(510, 510, 16), FLinearColor(0.3f, 0.52f, 0.14f));

	for (int32 Road = -2; Road <= 2; ++Road)
	{
		for (int32 Block = 0; Block < 4; ++Block)
		{
			// Double centre line, broken at the junctions.
			const double Mid = (Block - 1.5) * Pitch;
			for (const double Side : { -14.0, 14.0 })
			{
				Part(this, Ground, EShape::Cube, FVector(Mid, Road * Pitch + Side, 1), FVector(2000, 10, 3), Yellow);
				Part(this, Ground, EShape::Cube, FVector(Road * Pitch + Side, Mid, 1), FVector(10, 2000, 3), Yellow);
			}
		}
		for (int32 Cross = -2; Cross <= 2; ++Cross)
		{
			const FVector Junction(Road * Pitch, Cross * Pitch, 1);
			for (int32 Bar = 0; Bar < 9; ++Bar)
			{
				const double Along = (Bar - 4) * 120.0;
				for (const double Side : { -720.0, 720.0 })
				{
					// Only across roads that are there.
					if (RB::RoadOpen(Road, Cross, Side > 0 ? 0 : 2)) Part(this, Ground, EShape::Cube, Junction + FVector(Side, Along, 0), FVector(200, 62, 3), Chalk);
					if (RB::RoadOpen(Road, Cross, Side > 0 ? 1 : 3)) Part(this, Ground, EShape::Cube, Junction + FVector(Along, Side, 0), FVector(62, 200, 3), Chalk);
				}
			}
			for (int32 Line = 0; Line < 7; ++Line)
			{
				Part(this, Ground, EShape::Cube, Junction + FVector(FMath::FRandRange(-520.0, 520.0), FMath::FRandRange(-520.0, 520.0), 0), FVector(FMath::FRandRange(90.0, 300.0), 5, 3), Crack, FRotator(0, FMath::FRandRange(0.0, 180.0), 0));
			}
		}
	}
}

void ARBCity::Skyline()
{
	using namespace RBArt;
	// Stepped towers fading into the haze, well outside the playable blocks.
	for (int32 I = 0; I < 44; ++I)
	{
		const double Angle = I * 360.0 / 44.0;
		const double Far = I % 2 ? 17000 : 22500;
		const FVector At = FRotator(0, Angle, 0).Vector() * Far;
		if (At.X > ARBBridge::WestBank - 1200 && At.X < ARBBridge::EastBank + 1200) continue; // no towers in the river
		const double Wide = FMath::FRandRange(1300.0, 2100.0), Tall = FMath::FRandRange(3500.0, 7000.0) * (I % 2 ? 1.0 : 1.6);
		const FLinearColor Tint = FMath::Lerp(FLinearColor(0.7f, 0.6f, 0.52f), FLinearColor(0.4f, 0.58f, 0.85f), I % 2 ? 0.35f : 0.75f);
		const FRotator Turn(0, Angle, 0);
		Part(this, GetRootComponent(), EShape::Cube, At + FVector(0, 0, Tall * 0.3), FVector(Wide, Wide, Tall * 0.6), Tint, Turn);
		Part(this, GetRootComponent(), EShape::Cube, At + FVector(0, 0, Tall * 0.45), FVector(Wide * 0.72, Wide * 0.72, Tall * 0.9), Tint * 1.06f, Turn);
		Part(this, GetRootComponent(), EShape::Cube, At + FVector(0, 0, Tall * 0.5), FVector(Wide * 0.42, Wide * 0.42, Tall), Tint * 1.12f, Turn);
		if (I % 5 == 0) Part(this, GetRootComponent(), EShape::Sphere, At + FVector(0, 0, Tall), FVector(Wide * 0.42, Wide * 0.42, Wide * 0.5), Tint, Turn);
		for (int32 Rib = -2; Rib <= 2; ++Rib) Part(this, GetRootComponent(), EShape::Cube, At + Turn.Vector() * (-Wide * 0.37) + FRotator(0, Angle + 90, 0).Vector() * (Rib * Wide * 0.13) + FVector(0, 0, Tall * 0.45), FVector(Wide * 0.04, Wide * 0.05, Tall * 0.86), Tint * 0.72f, Turn);
	}
}

void ARBCity::Raise()
{
	using namespace RBArt;
	Light();
	Streets();
	Skyline();
	GetWorld()->SpawnActor<ARBBridge>()->Raise();
	USceneComponent* Ground = GetRootComponent();

	static const FLinearColor Walls[] = { {0.55f, 0.07f, 0.04f}, {0.72f, 0.42f, 0.12f}, {0.42f, 0.06f, 0.05f}, {0.78f, 0.6f, 0.36f}, {0.62f, 0.16f, 0.07f}, {0.6f, 0.36f, 0.2f} };
	static const FLinearColor Banners[] = { {0.95f, 0.6f, 0.03f}, {0.08f, 0.3f, 0.85f}, {0.8f, 0.06f, 0.08f}, {0.35f, 0.2f, 0.7f} };
	static const TCHAR* Names[] = { TEXT("Noodle bar"), TEXT("Laundromat"), TEXT("Record shop"), TEXT("Apartments"), TEXT("Arcade"), TEXT("Bakery"), TEXT("Library") };
	for (int32 X = 0; X < 4; ++X)
	{
		for (int32 Y = 0; Y < 4; ++Y)
		{
			const FVector Centre = BlockCentre(X, Y);
			const bool bPark = X == 1 && Y == 2;
			Part(this, Ground, EShape::Cube, Centre - FVector(0, 0, 10), FVector(BlockWidth, BlockWidth, 20), bPark ? FLinearColor(0.3f, 0.52f, 0.14f) : FLinearColor(0.62f, 0.56f, 0.48f), FRotator::ZeroRotator, true);
			Part(this, Ground, EShape::Cube, Centre - FVector(0, 0, 14), FVector(BlockWidth + 36, BlockWidth + 36, 20), FLinearColor(0.42f, 0.37f, 0.32f));
			for (int32 Side = 0; Side < 4; ++Side)
			{
				// The same row of street furniture down each side of the block.
				const FRotator Facing(0, Side * 90.0, 0);
				const FVector Out = Facing.Vector(), Along = FRotator(0, Side * 90.0 + 90.0, 0).Vector();
				const FVector Kerb = Centre + Out * 1130.0;
				Prop(ERBProp::Lamp, Kerb - Along * 420.0, Side * 90.0, Banners[(X + Y + Side) % 4]);
				Prop(ERBProp::Tree, Kerb - Along * 100.0, Side * 47.0);
				Prop(ERBProp::Tree, Kerb + Along * 640.0, Side * 81.0);
				Prop(ERBProp::Bin, Kerb + Along * 300.0, 0);
				Prop(ERBProp::Planter, Centre + Out * 930.0 - Along * 760.0, 0);
				Prop(ERBProp::Signal, Kerb + Along * 1130.0, Side * 90.0);
				Prop(ERBProp::Sign, Kerb + Along * 860.0, Side * 90.0);
			}
			if (bPark)
			{
				for (int32 I = 0; I < 9; ++I) Prop(ERBProp::Tree, Centre + FVector(FMath::FRandRange(-800.0, 800.0), FMath::FRandRange(-800.0, 800.0), 0), I * 40.0);
				continue;
			}
			const bool bBank = X == 2 && Y == 1;
			ARBBuilding* Made = GetWorld()->SpawnActor<ARBBuilding>(Centre, FRotator::ZeroRotator);
			if (bBank)
			{
				Made->Construct(8, 7, 2, FLinearColor(0.92f, 0.9f, 0.82f), 1.6f, TEXT("Borough Bank"));
				Bank = Made;
			}
			else
			{
				Made->Construct(FMath::RandRange(5, 8), FMath::RandRange(5, 8), FMath::RandRange(2, 6), Walls[(X * 3 + Y * 5) % 6], 1.f, Names[(X * 4 + Y) % 7]);
			}
			Buildings.Add(Made);
		}
	}

	static const FLinearColor Paints[] = { {0.7f, 0.08f, 0.06f}, {0.12f, 0.3f, 0.55f}, {0.95f, 0.55f, 0.02f}, {0.7f, 0.7f, 0.72f} };
	for (int32 I = 0; I < 20; ++I)
	{
		// Parked along north-south roads, leaving the east-west ones clear for the bus.
		const FVector At(FMath::RandRange(-1, 1) * Pitch + (FMath::RandBool() ? 490 : -490), (I % 4 - 1.5) * Pitch + FMath::FRandRange(-900.0, 900.0), 100);
		ARBVehicle* Car = GetWorld()->SpawnActor<ARBVehicle>(At, FRotator(0, 90, 0));
		if (Car) Car->Assemble(ERBVehicle::Car, Paints[I % 4], I % 4 == 2);
	}
}

ARBBuilding* ARBCity::RandomStandingBuilding(int32 MaxStories) const
{
	TArray<ARBBuilding*> Fit;
	for (const TWeakObjectPtr<ARBBuilding>& Building : Buildings)
	{
		if (Building.IsValid() && Building->Integrity() > 0.9f && Building->Height() <= MaxStories * RB::StoryHeight && Building.Get() != Bank.Get()) Fit.Add(Building.Get());
	}
	return Fit.Num() > 0 ? Fit[FMath::RandRange(0, Fit.Num() - 1)] : nullptr;
}
