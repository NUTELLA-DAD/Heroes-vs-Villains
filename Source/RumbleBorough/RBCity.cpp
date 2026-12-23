#include "RBCity.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "RBArt.h"
#include "RBBridge.h"
#include "RBBuilding.h"
#include "RBVehicle.h"
#include "RBWorldFx.h"

ARBCity::ARBCity()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

FVector ARBCity::SidewalkSpot(int32 X, int32 Y)
{
	const double EdgeX = RB::BlockX * 0.5 - 150.0, EdgeY = RB::BlockY * 0.5 - 170.0;
	const double Way = FMath::RandBool() ? 1.0 : -1.0;
	// Along the street more often than the avenue, as the block is longer that way.
	return BlockCentre(X, Y) + (FMath::RandRange(0, 2) > 0 ? FVector(FMath::FRandRange(-EdgeX, EdgeX), Way * EdgeY, 110) : FVector(Way * EdgeX, FMath::FRandRange(-EdgeY, EdgeY), 110));
}

void ARBCity::Light()
{
	UDirectionalLightComponent* Sun = NewObject<UDirectionalLightComponent>(this);
	Sun->SetupAttachment(GetRootComponent());
	Sun->SetMobility(EComponentMobility::Movable);
	Sun->SetWorldRotation(FRotator(-46, 58, 0));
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
	Sky->SetIntensity(1.9f);
	// A little light coming back up off the street, so ceilings and the undersides of ledges are not black.
	Sky->LowerHemisphereColor = FLinearColor(0.1f, 0.096f, 0.09f);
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

void ARBCity::Stamp(const FVector& At, const FVector& Size, const FLinearColor& Color, bool bSolid, const FRotator& Turn, RBArt::EShape Shape, bool bShadow)
{
	UInstancedStaticMeshComponent* Comp = nullptr;
	for (const FBatch& One : Batches)
	{
		if (One.Shape == Shape && One.bSolid == bSolid && One.bShadow == bShadow && One.Color.R == Color.R && One.Color.G == Color.G && One.Color.B == Color.B) { Comp = One.Comp.Get(); break; }
	}
	if (!Comp)
	{
		Comp = NewObject<UInstancedStaticMeshComponent>(this);
		Comp->SetupAttachment(GetRootComponent());
		Comp->SetStaticMesh(RBArt::Mesh(Shape));
		Comp->SetMaterial(0, RBArt::Paint(Color));
		Comp->SetCollisionProfileName(bSolid ? TEXT("BlockAll") : TEXT("NoCollision"));
		Comp->SetCastShadow(bShadow);
		Comp->RegisterComponent();
		Batches.Add({ Color, Shape, bSolid, bShadow, Comp });
	}
	Comp->AddInstance(FTransform(Turn, At, Size / 100.0));
}

// Named, so that files built together with this one do not trip over the short names.
namespace RBStreet
{
	const FLinearColor Asphalt(0.085f, 0.09f, 0.105f), Patch(0.065f, 0.068f, 0.08f), Yellow(0.9f, 0.55f, 0.04f), Chalk(0.82f, 0.82f, 0.78f), Crack(0.04f, 0.04f, 0.05f);
	const FLinearColor Concrete(0.5f, 0.49f, 0.47f), Joint(0.36f, 0.355f, 0.35f), Kerb(0.62f, 0.61f, 0.58f), Grass(0.2f, 0.42f, 0.09f), Path(0.66f, 0.56f, 0.4f);
	const FLinearColor Green(0.02f, 0.16f, 0.1f), RedPaint(0.7f, 0.05f, 0.03f), BluePaint(0.02f, 0.12f, 0.42f), Cab(0.98f, 0.6f, 0.02f);
	constexpr double WaterEdge = ARBBridge::WaterLine + 40.0;
	constexpr int32 Outer = 5; // rows of blocks beyond the playable ones, north and south
}

void ARBCity::Roads()
{
	using namespace RBStreet;
	using namespace RBArt;
	USceneComponent* Ground = GetRootComponent();
	// The island between the two rivers, and the far side of the bridge. Both are deep enough to show their banks.
	const double East = 40000.0 - ARBBridge::EastBank;
	Part(this, Ground, EShape::Cube, FVector(0, 0, -400), FVector(RB::Shore * 2.0, 60000, 800), Asphalt, FRotator::ZeroRotator, true);
	Part(this, Ground, EShape::Cube, FVector(ARBBridge::EastBank + East * 0.5, 0, -400), FVector(East, 60000, 800), Asphalt, FRotator::ZeroRotator, true);
	// The road to the bridge, and an island to drive round on the far side.
	for (const double Side : { -14.0, 14.0 })
	{
		Stamp(FVector((RB::HalfX + RB::HalfAvenue + 300.0 + RB::Shore) * 0.5, Side, 1), FVector(RB::Shore - RB::HalfX - RB::HalfAvenue - 300.0, 10, 3), Yellow);
		Stamp(FVector(ARBBridge::EastBank + 600, Side, 1), FVector(1200, 10, 3), Yellow);
	}
	Part(this, Ground, EShape::Cylinder, FVector(RB::FarSide + 60, 0, 8), FVector(560, 560, 16), Kerb, FRotator::ZeroRotator, true);
	Part(this, Ground, EShape::Cylinder, FVector(RB::FarSide + 60, 0, 14), FVector(510, 510, 16), Grass);

	const double LongX = RB::PitchX - 2.0 * (RB::HalfAvenue + 270.0), LongY = RB::PitchY - 2.0 * (RB::HalfStreet + 270.0);
	for (int32 Road = -2; Road <= 2; ++Road)
	{
		// Avenues run on past the last street, as far as the eye can see. They have two lanes each way.
		const double AtX = Road * RB::PitchX;
		for (int32 Row = -Outer; Row < RB::BlocksY + Outer; ++Row)
		{
			const double Mid = RB::BlockMidY(Row);
			for (const double Side : { -14.0, 14.0 }) Stamp(FVector(AtX + Side, Mid, 1), FVector(10, LongY, 3), Yellow);
			for (int32 Dash = 0; Dash < 5; ++Dash) for (const double Side : { -500.0, 500.0 }) Stamp(FVector(AtX + Side, Mid + (Dash - 2) * 360.0, 1), FVector(12, 170, 3), Chalk);
		}
	}
	for (int32 Road = -2 - Outer; Road <= 2 + Outer; ++Road)
	{
		for (int32 Block = 0; Block < RB::BlocksX; ++Block)
		{
			for (const double Side : { -14.0, 14.0 }) Stamp(FVector(RB::BlockMidX(Block), Road * RB::PitchY + Side, 1), FVector(LongX, 10, 3), Yellow);
		}
	}
	for (int32 X = -2; X <= 2; ++X) for (int32 Y = -2; Y <= 2; ++Y)
	{
		const FVector Junction(X * RB::PitchX, Y * RB::PitchY, 1);
		for (const double Side : { -1.0, 1.0 })
		{
			// No road leads into the rivers, except the one to the bridge.
			const bool bOpen = X * Side < 2.0 || (X == 2 && Y == 0);
			for (int32 Bar = -6; Bar <= 6; ++Bar) Stamp(Junction + FVector(Bar * 118.0, Side * (RB::HalfStreet + 150.0), 0), FVector(60, 200, 3), Chalk);
			if (bOpen) for (int32 Bar = -4; Bar <= 4; ++Bar) Stamp(Junction + FVector(Side * (RB::HalfAvenue + 150.0), Bar * 118.0, 0), FVector(200, 60, 3), Chalk);
			// Stop lines, on the side that is driven in on.
			Stamp(Junction + FVector(-Side * 390.0, Side * (RB::HalfStreet + 285.0), 0), FVector(740, 24, 3), Chalk);
			if (bOpen) Stamp(Junction + FVector(Side * (RB::HalfAvenue + 285.0), Side * -270.0, 0), FVector(24, 500, 3), Chalk);
		}
		for (int32 Line = 0; Line < 6; ++Line)
		{
			Stamp(Junction + FVector(FMath::FRandRange(-650.0, 650.0), FMath::FRandRange(-450.0, 450.0), 0), FVector(FMath::FRandRange(90.0, 300.0), 5, 3), Crack, false, FRotator(0, FMath::FRandRange(0.0, 180.0), 0));
		}
		// Mended road and manholes. Some of them steam.
		for (int32 I = 0; I < 3; ++I)
		{
			Stamp(Junction + FVector(FMath::FRandRange(-650.0, 650.0), FMath::FRandRange(900.0, 2400.0) * (I % 2 ? 1 : -1), -0.8 + I * 0.3), FVector(FMath::FRandRange(160.0, 380.0), FMath::FRandRange(200.0, 600.0), 2), Patch);
		}
		const FVector Hole = Junction + FVector(FMath::RandBool() ? 90.0 : -90.0, FMath::FRandRange(-300.0, 300.0), 0);
		Stamp(Hole, FVector(84, 84, 4), Crack, false, FRotator::ZeroRotator, EShape::Cylinder);
		Stamp(Hole, FVector(66, 66, 6), Patch * 1.7f, false, FRotator::ZeroRotator, EShape::Cylinder);
		if (FMath::RandRange(0, 2) == 0) Vents.Add(Hole);
	}
	// A promenade along both shores, with trees and lamps. The one on the east opens for the bridge road.
	for (const double Shore : { -1.0, 1.0 })
	{
		const double From = RB::HalfX + RB::HalfAvenue, Wide = RB::Shore - From;
		for (const double Side : { -1.0, 1.0 })
		{
			const double Long = 29000.0;
			const FVector At(Shore * (From + Wide * 0.5), Side * (RB::HalfStreet + 40.0 + Long * 0.5), 5);
			Stamp(At, FVector(Wide, Long, 20), Concrete, true);
			Stamp(At + FVector(-Shore * (Wide * 0.5 + 4), 0, -2), FVector(26, Long + 16, 20), Kerb);
			for (int32 I = 0; I < 30; ++I) Stamp(At + FVector(0, (I - 14.5) * 300.0 - Side * (Long * 0.5 - 4500.0), 9.4), FVector(Wide, 6, 3), Joint);
			for (int32 I = 0; I < 4; ++I)
			{
				const double Along = Side * (1300.0 + I * 1700.0);
				Prop(ERBProp::Tree, FVector(Shore * (From + 210.0), Along, 15), I * 70.0);
				Prop(ERBProp::Lamp, FVector(Shore * (From + 70.0), Along + Side * 850.0, 15), Shore > 0 ? 180.0 : 0.0, BluePaint);
			}
		}
		if (Shore < 0.0) Stamp(FVector(-(From + Wide * 0.5), 0, 5), FVector(Wide, RB::HalfStreet * 2.0 + 80.0, 20), Concrete, true);
	}
}

void ARBCity::Sidewalk(const FVector& Centre, bool bPark)
{
	using namespace RBStreet;
	const double WideX = RB::BlockX, WideY = RB::BlockY;
	Stamp(Centre - FVector(0, 0, 10), FVector(WideX, WideY, 20), Concrete, true);
	// A granite kerb round the edge.
	for (const double Side : { -1.0, 1.0 })
	{
		Stamp(Centre + FVector(0, Side * (WideY * 0.5 - 4), -10), FVector(WideX + 16, 24, 21), Kerb);
		Stamp(Centre + FVector(Side * (WideX * 0.5 - 4), 0, -10), FVector(24, WideY + 16, 21), Kerb);
	}
	if (bPark) return;
	for (int32 I = 1; I * 200.0 < WideX; ++I)
	{
		for (const double Side : { -1.0, 1.0 }) Stamp(Centre + FVector(I * 200.0 - WideX * 0.5, Side * (WideY * 0.5 - 176), -0.6), FVector(5, 320, 3), Joint);
	}
	for (int32 I = 1; I * 200.0 < WideY; ++I)
	{
		for (const double Side : { -1.0, 1.0 }) Stamp(Centre + FVector(Side * (WideX * 0.5 - 156), I * 200.0 - WideY * 0.5, -0.6), FVector(280, 5, 3), Joint);
	}
	for (const double Side : { -1.0, 1.0 }) Stamp(Centre + FVector(0, Side * (WideY * 0.5 - 180), -0.6), FVector(WideX - 40, 5, 3), Joint);
}

void ARBCity::Prop(ERBProp Kind, const FVector& At, double Yaw, const FLinearColor& Color)
{
	if (ARBProp* Made = GetWorld()->SpawnActor<ARBProp>(At, FRotator(0, Yaw, 0))) Made->Assemble(Kind, Color);
}

// What stands along the kerb. Doors and shopfronts are kept clear.
void ARBCity::Furniture(int32 X, int32 Y)
{
	using namespace RBStreet;
	static const FLinearColor Banners[] = { {0.95f, 0.6f, 0.03f}, {0.08f, 0.3f, 0.85f}, {0.8f, 0.06f, 0.08f}, {0.35f, 0.2f, 0.7f} };
	const FVector Centre = BlockCentre(X, Y);
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const bool bStreet = Side % 2 == 1; // the long sides of the block face the streets
		const double Yaw = Side * 90.0;
		const FVector Out = FRotator(0, Yaw, 0).Vector(), Along = FRotator(0, Yaw + 90.0, 0).Vector();
		const FVector Edge = Centre + Out * ((bStreet ? RB::BlockY : RB::BlockX) * 0.5 - 70.0);
		const double Corner = (bStreet ? RB::BlockX : RB::BlockY) * 0.5 - 70.0;
		Prop(ERBProp::Signal, Edge + Along * Corner, Yaw);
		if (bStreet) Prop(ERBProp::Sign, Edge - Along * (Corner - 10.0) - Out * 90.0, Yaw);
		auto Tree = [&](double At)
		{
			Stamp(Edge + Along * At + FVector(0, 0, -0.2), FVector(130, 130, 3), FLinearColor(0.16f, 0.1f, 0.06f));
			Prop(ERBProp::Tree, Edge + Along * At, Side * 47.0 + At);
		};
		if (bStreet)
		{
			for (const double At : { -1000.0, 1000.0 }) Prop(ERBProp::Lamp, Edge + Along * At, Yaw, Banners[(X + Y + Side) % 4]);
			for (const double At : { -1500.0, -480.0, 480.0, 1500.0 }) Tree(At);
			Prop(ERBProp::Hydrant, Edge + Along * 720.0, Yaw, RedPaint);
			Prop(ERBProp::Bin, Edge - Along * 1780.0, 0);
			Prop(ERBProp::Mailbox, Edge + Along * 1760.0, Yaw, BluePaint);
		}
		else
		{
			Prop(ERBProp::Lamp, Edge, Yaw, Banners[(X + Y + Side) % 4]);
			for (const double At : { -520.0, 520.0 }) Tree(At);
			Prop(ERBProp::Bin, Edge + Along * 820.0, 0);
		}
	}
	// A way down to the subway, on some of the corners.
	if ((X + Y) % 3 != 0 || RB::IsPark(X, Y)) return;
	const FVector Stair = Centre + FVector(RB::BlockX * 0.5 - 520.0, -(RB::BlockY * 0.5 - 130.0), 0);
	Stamp(Stair + FVector(0, 0, 0.5), FVector(330, 110, 3), FLinearColor(0.01f, 0.01f, 0.012f));
	for (int32 I = 0; I < 6; ++I) Stamp(Stair + FVector(120 - I * 42, 0, 1.5 - I * 0.1), FVector(20, 104, 3), Concrete * (0.8f - I * 0.12f));
	for (const double Side : { -58.0, 58.0 })
	{
		Stamp(Stair + FVector(0, Side, 50), FVector(340, 8, 100), Green, true, FRotator::ZeroRotator, RBArt::EShape::Cube, true);
		Stamp(Stair + FVector(172, Side, 90), FVector(12, 12, 180), Green, false, FRotator::ZeroRotator, RBArt::EShape::Cylinder, true);
		Stamp(Stair + FVector(172, Side, 196), FVector(44, 44, 44), FLinearColor(0.1f, 0.75f, 0.3f), false, FRotator::ZeroRotator, RBArt::EShape::Sphere);
	}
	Stamp(Stair + FVector(-170, 0, 50), FVector(8, 124, 100), Green, true, FRotator::ZeroRotator, RBArt::EShape::Cube, true);
	Stamp(Stair + FVector(172, 0, 158), FVector(10, 120, 34), Crack);
	// Shut, or people wander in and cannot find the way out.
	Stamp(Stair + FVector(166, 0, 50), FVector(8, 110, 100), Green, true, FRotator::ZeroRotator, RBArt::EShape::Cube, true);
}

// Two blocks of grass with paths, a pond, rocks and plenty of trees.
void ARBCity::Park()
{
	using namespace RBStreet;
	using RBArt::EShape;
	for (int32 X = 0; X < RB::BlocksX; ++X) for (int32 Y = 0; Y < RB::BlocksY; ++Y)
	{
		if (!RB::IsPark(X, Y)) continue;
		const FVector Centre = BlockCentre(X, Y);
		const bool bPond = Y == 2;
		const double GrassX = RB::BlockX - 560.0, GrassY = RB::BlockY - 560.0;
		Stamp(Centre + FVector(0, 0, 0), FVector(GrassX, GrassY, 8), Grass, true);
		for (const double Side : { -1.0, 1.0 })
		{
			// A low stone wall, open in the middle of each side.
			for (const double Half : { -1.0, 1.0 })
			{
				Stamp(Centre + FVector(Half * (GrassX * 0.25 + 90.0), Side * GrassY * 0.5, 34), FVector(GrassX * 0.5 - 180.0, 36, 68), Kerb * 0.8f, true, FRotator::ZeroRotator, EShape::Cube, true);
				Stamp(Centre + FVector(Side * GrassX * 0.5, Half * (GrassY * 0.25 + 90.0), 34), FVector(36, GrassY * 0.5 - 180.0, 68), Kerb * 0.8f, true, FRotator::ZeroRotator, EShape::Cube, true);
			}
		}
		Stamp(Centre + FVector(0, 0, 3.5), FVector(GrassX, 190, 4), Path);
		Stamp(Centre + FVector(0, 0, 3), FVector(190, GrassY, 4), Path);
		Stamp(Centre + FVector(0, 0, 3.8), FVector(820, 820, 4), Path, false, FRotator::ZeroRotator, EShape::Cylinder);
		if (bPond)
		{
			for (const double Off : { 0.0, 420.0 })
			{
				Stamp(Centre + FVector(1050 + Off, -480 + Off * 0.1, 5 + Off * 0.001), FVector(900 - Off * 0.5, 620 - Off * 0.4, 4), Kerb, false, FRotator::ZeroRotator, EShape::Cylinder);
				Stamp(Centre + FVector(1050 + Off, -480 + Off * 0.1, 6.5 + Off * 0.001), FVector(860 - Off * 0.5, 580 - Off * 0.4, 4), FLinearColor(0.05f, 0.33f, 0.45f), false, FRotator::ZeroRotator, EShape::Cylinder);
			}
		}
		else
		{
			// A fountain.
			Stamp(Centre + FVector(0, 0, 25), FVector(420, 420, 50), Kerb, true, FRotator::ZeroRotator, EShape::Cylinder, true);
			Stamp(Centre + FVector(0, 0, 47), FVector(380, 380, 10), FLinearColor(0.1f, 0.5f, 0.65f), false, FRotator::ZeroRotator, EShape::Cylinder);
			Stamp(Centre + FVector(0, 0, 90), FVector(50, 50, 130), Kerb, true, FRotator::ZeroRotator, EShape::Cylinder, true);
			Stamp(Centre + FVector(0, 0, 150), FVector(170, 170, 22), Kerb, false, FRotator::ZeroRotator, EShape::Cylinder, true);
		}
		for (int32 I = 0; I < 7; ++I)
		{
			const FVector Rock(FMath::FRandRange(-1700.0, -500.0), FMath::FRandRange(300.0, 750.0) * (I % 2 ? 1 : -1), 10);
			Stamp(Centre + Rock, FVector(FMath::FRandRange(120.0, 330.0), FMath::FRandRange(120.0, 260.0), FMath::FRandRange(60.0, 170.0)), FLinearColor(0.3f, 0.29f, 0.28f), true, FRotator(0, FMath::FRandRange(0.0, 180.0), 0), EShape::Sphere, true);
		}
		for (int32 I = 0; I < 20; ++I)
		{
			const FVector At(FMath::FRandRange(-GrassX * 0.46, GrassX * 0.46), FMath::FRandRange(-GrassY * 0.44, GrassY * 0.44), 4);
			const bool bOnPath = FMath::Abs(At.X) < 190.0 || FMath::Abs(At.Y) < 190.0 || At.Size2D() < 520.0;
			const bool bInPond = bPond && At.X > 450.0 && At.X < 1950.0 && At.Y < -60.0;
			if (!bOnPath && !bInPond) Prop(ERBProp::Tree, Centre + At, I * 40.0);
		}
		// Benches along the path.
		for (const double Along : { -1500.0, -1050.0, -600.0, 600.0, 1050.0, 1500.0 }) for (const double Side : { -1.0, 1.0 })
		{
			Stamp(Centre + FVector(Along, Side * 135.0, 44), FVector(170, 44, 8), FLinearColor(0.3f, 0.16f, 0.07f), true, FRotator::ZeroRotator, EShape::Cube, true);
			Stamp(Centre + FVector(Along, Side * 156.0, 72), FVector(170, 6, 34), FLinearColor(0.3f, 0.16f, 0.07f), false, FRotator::ZeroRotator, EShape::Cube, true);
			for (const double Leg : { -66.0, 66.0 }) Stamp(Centre + FVector(Along + Leg, Side * 135.0, 22), FVector(8, 42, 44), Crack);
		}
	}
}

void ARBCity::Buildings()
{
	// Brownstones, red and tan brick, painted iron fronts, limestone towers and glass.
	static const FLinearColor Browns[] = { {0.24f, 0.1f, 0.06f}, {0.32f, 0.15f, 0.09f}, {0.2f, 0.09f, 0.07f}, {0.38f, 0.22f, 0.14f} };
	static const FLinearColor Bricks[] = { {0.42f, 0.09f, 0.05f}, {0.5f, 0.17f, 0.09f}, {0.33f, 0.07f, 0.05f}, {0.55f, 0.33f, 0.19f}, {0.45f, 0.13f, 0.07f} };
	static const FLinearColor Lofts[] = { {0.7f, 0.66f, 0.55f}, {0.36f, 0.42f, 0.44f}, {0.6f, 0.5f, 0.38f}, {0.24f, 0.33f, 0.3f} };
	static const FLinearColor Stones[] = { {0.6f, 0.52f, 0.4f}, {0.5f, 0.45f, 0.39f}, {0.66f, 0.55f, 0.38f}, {0.42f, 0.36f, 0.32f} };
	static const TCHAR* Names[] = { TEXT("Noodle bar"), TEXT("Laundromat"), TEXT("Pizzeria"), TEXT("Record shop"), TEXT("Deli"), TEXT("Arcade"), TEXT("Bakery"), TEXT("Library") };
	int32 Shop = FMath::RandRange(0, 7);
	for (const RB::FLot& Lot : RB::PlanCity([](int A, int B) { return static_cast<int>(FMath::RandRange(A, B)); }))
	{
		ARBBuilding* Made = GetWorld()->SpawnActor<ARBBuilding>(FVector(Lot.X, Lot.Y, 15), FRotator::ZeroRotator);
		if (!Made) continue;
		const int32 Pick = FMath::RandRange(0, 3);
		switch (Lot.Look)
		{
		case RB::ELook::Bank:
			Made->Construct(Lot, FLinearColor(0.82f, 0.79f, 0.7f), 1.6f, TEXT("Borough Bank"));
			Bank = Made;
			break;
		case RB::ELook::Brownstone: Made->Construct(Lot, Browns[Pick], 1.f, TEXT("Apartments")); break;
		case RB::ELook::Deco: Made->Construct(Lot, Stones[Pick], 1.f, TEXT("Offices")); break;
		case RB::ELook::Glass: Made->Construct(Lot, FLinearColor(0.12f, 0.2f, 0.26f), 1.f, TEXT("Offices")); break;
		case RB::ELook::Loft: Made->Construct(Lot, Lofts[Pick], 1.f, Names[Shop++ % 8]); break;
		default: Made->Construct(Lot, Bricks[FMath::RandRange(0, 4)], 1.f, Names[Shop++ % 8]); break;
		}
		Standing.Add(Made);
	}
}

// Scenery: a tower that cannot be broken, with a band of glass for every story and piers between the windows.
void ARBCity::Tower(const FVector& At, const FVector& Size, const FLinearColor& Wall, const FLinearColor& Glass, bool bSolid)
{
	Stamp(At + FVector(0, 0, Size.Z * 0.5), Size, Wall, bSolid, FRotator::ZeroRotator, RBArt::EShape::Cube, true);
	const int32 Stories = FMath::RoundToInt32(Size.Z / 400.0);
	for (int32 I = 0; I < Stories; ++I) Stamp(At + FVector(0, 0, I * 400.0 + (I == 0 ? 170.0 : 210.0)), FVector(Size.X + 8, Size.Y + 8, I == 0 ? 220.0 : 200.0), Glass);
	const FLinearColor Pier = Wall * 1.12f;
	const int32 AcrossX = FMath::Max(2, FMath::RoundToInt32(Size.X / 260.0)), AcrossY = FMath::Max(2, FMath::RoundToInt32(Size.Y / 260.0));
	for (int32 I = 0; I <= AcrossX; ++I) Stamp(At + FVector((static_cast<double>(I) / AcrossX - 0.5) * (Size.X - 80.0), 0, Size.Z * 0.5), FVector(76, Size.Y + 26, Size.Z + 30), Pier);
	for (int32 I = 0; I <= AcrossY; ++I) Stamp(At + FVector(0, (static_cast<double>(I) / AcrossY - 0.5) * (Size.Y - 80.0), Size.Z * 0.5), FVector(Size.X + 26, 76, Size.Z + 30), Pier);
	Stamp(At + FVector(0, 0, Size.Z + 10), FVector(Size.X + 40, Size.Y + 40, 50), Pier);
}

void ARBCity::Beyond()
{
	using namespace RBStreet;
	static const FLinearColor Walls[] = { {0.44f, 0.17f, 0.1f}, {0.58f, 0.48f, 0.36f}, {0.36f, 0.12f, 0.08f}, {0.5f, 0.46f, 0.42f}, {0.6f, 0.38f, 0.24f}, {0.3f, 0.38f, 0.45f}, {0.64f, 0.58f, 0.48f} };
	const FLinearColor Pane(0.07f, 0.15f, 0.24f);
	// The same blocks carry on up and down the island, taller towards the south.
	for (int32 X = 0; X < RB::BlocksX; ++X)
	{
		for (int32 Row = -Outer; Row < RB::BlocksY + Outer; ++Row)
		{
			if (Row >= 0 && Row < RB::BlocksY) continue;
			const FVector Centre = BlockCentre(X, Row);
			Stamp(Centre - FVector(0, 0, 10), FVector(RB::BlockX, RB::BlockY, 20), Concrete, true);
			const int32 Away = Row < 0 ? -Row : Row - RB::BlocksY + 1;
			for (int32 I = 0; I < 3; ++I)
			{
				const double Wide = FMath::FRandRange(1120.0, 1210.0), Deep = RB::BlockY - 640.0;
				const double Tall = 400.0 * FMath::RandRange(Row < 0 ? 7 + Away * 2 : 5 + Away, Row < 0 ? 13 + Away * 3 : 10 + Away);
				const FLinearColor Wall = Walls[FMath::RandRange(0, 6)];
				const FVector At = Centre + FVector((I - 1) * 1230.0, 0, 0);
				if (Tall < 3800.0) { Tower(At, FVector(Wide, Deep, Tall), Wall, Pane, true); continue; }
				const double Low = 400.0 * FMath::RoundToInt32(Tall * 0.55 / 400.0), Mid = 400.0 * FMath::RoundToInt32(Tall * 0.82 / 400.0);
				Tower(At, FVector(Wide, Deep, Low), Wall, Pane, true);
				Tower(At + FVector(0, 0, Low), FVector(Wide * 0.78, Deep * 0.72, Mid - Low), Wall, Pane, true);
				Tower(At + FVector(0, 0, Mid), FVector(Wide * 0.5, Deep * 0.46, Tall - Mid), Wall, Pane, true);
				if (I == 1) Stamp(At + FVector(0, 0, Tall + 350), FVector(26, 26, 700), Wall * 0.6f, false, FRotator::ZeroRotator, RBArt::EShape::Cylinder);
			}
		}
	}
	// The far shores: low brick on the bridge side, and haze-colored towers behind both rivers.
	for (int32 I = 0; I < 44; ++I)
	{
		const double Along = (I / 2 - 10.5) * 1500.0 + (I % 2 ? 0.0 : 400.0);
		if (FMath::Abs(Along) < 1500.0 && I % 2) continue;
		const double Tall = 400.0 * FMath::RandRange(3, 7);
		Tower(FVector(ARBBridge::EastBank + (I % 2 ? 1500.0 : 4600.0), Along, 0), FVector(1300, 1250, I % 2 ? Tall : Tall * 2.0), Walls[FMath::RandRange(0, 4)], Pane, true);
	}
	const FLinearColor Haze(0.36f, 0.47f, 0.62f);
	Stamp(FVector(-RB::Shore - 13500, 0, WaterEdge), FVector(3000, 60000, 60), FLinearColor(0.2f, 0.32f, 0.2f));
	for (int32 I = 0; I < 46; ++I)
	{
		const bool bWest = I % 2 == 0;
		const double Wide = FMath::FRandRange(900.0, 1700.0), Tall = FMath::FRandRange(1200.0, 4200.0) * (bWest ? 1.0 : 1.7);
		const FVector At(bWest ? -RB::Shore - 13500.0 : ARBBridge::EastBank + 9000.0, (I / 2 - 11) * 2100.0 + FMath::FRandRange(-400.0, 400.0), -100);
		const FLinearColor Tint = Haze * FMath::FRandRange(0.85f, 1.15f);
		Stamp(At + FVector(0, 0, Tall * 0.35), FVector(Wide, Wide, Tall * 0.7), Tint);
		Stamp(At + FVector(0, 0, Tall * 0.5), FVector(Wide * 0.62, Wide * 0.62, Tall), Tint * 1.06f);
	}
}

void ARBCity::Raise()
{
	using namespace RBStreet;
	Light();
	Roads();
	for (int32 X = 0; X < RB::BlocksX; ++X) for (int32 Y = 0; Y < RB::BlocksY; ++Y)
	{
		Sidewalk(BlockCentre(X, Y), RB::IsPark(X, Y));
		Furniture(X, Y);
	}
	Park();
	Buildings();
	Beyond();
	GetWorld()->SpawnActor<ARBBridge>()->Raise();

	static const FLinearColor Paints[] = { {0.5f, 0.05f, 0.04f}, {0.06f, 0.14f, 0.3f}, {0.55f, 0.56f, 0.58f}, {0.05f, 0.05f, 0.06f}, {0.08f, 0.22f, 0.14f} };
	for (int32 I = 0; I < 34; ++I)
	{
		// Parked along the kerb, leaving the street to the bridge clear for the bus and the getaway trucks.
		const bool bAvenue = I % 3 != 0;
		const double Side = FMath::RandBool() ? 1.0 : -1.0;
		const double Row = FMath::RandBool() ? -1.0 : FMath::RandBool() ? -2.0 : 2.0;
		const FVector At = bAvenue
			? FVector(FMath::RandRange(-2, 2) * RB::PitchX + Side * 660.0, RB::BlockMidY(I % 4) + FMath::FRandRange(-700.0, 700.0), 100)
			: FVector(RB::BlockMidX(I / 3 % 4) + FMath::FRandRange(-1500.0, 1500.0), Row * RB::PitchY + Side * 445.0, 100);
		const bool bCab = I % 4 == 0;
		ARBVehicle* Car = GetWorld()->SpawnActor<ARBVehicle>(At, FRotator(0, bAvenue ? 90 : 0, 0));
		if (Car) Car->Assemble(ERBVehicle::Car, bCab ? Cab : Paints[I % 5], bCab);
	}
}

void ARBCity::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SteamIn -= DeltaSeconds;
	if (SteamIn > 0.f || Vents.Num() == 0) return;
	SteamIn = 0.5f;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Pawn || !Fx) return;
	for (const FVector& Vent : Vents)
	{
		if (FVector::Dist2D(Vent, Pawn->GetActorLocation()) < 5000.0) Fx->Dust(Vent + FVector(0, 0, 40), 70.f, FLinearColor(0.85f, 0.88f, 0.9f));
	}
}

ARBBuilding* ARBCity::RandomStandingBuilding(int32 MaxStories) const
{
	TArray<ARBBuilding*> Fit;
	for (const TWeakObjectPtr<ARBBuilding>& Building : Standing)
	{
		if (Building.IsValid() && Building->Integrity() > 0.9f && Building->Height() <= MaxStories * RB::StoryHeight && Building.Get() != Bank.Get()) Fit.Add(Building.Get());
	}
	return Fit.Num() > 0 ? Fit[FMath::RandRange(0, Fit.Num() - 1)] : nullptr;
}
