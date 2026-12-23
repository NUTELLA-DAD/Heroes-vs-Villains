#include "RBProp.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "RBArt.h"
#include "Rules/RBTraffic.h"

ARBProp::ARBProp()
{
	PrimaryActorTick.bStartWithTickEnabled = false; // hundreds of these stand still all day
	Hull->SetCollisionProfileName(TEXT("BlockAllDynamic"));
}

void ARBProp::Assemble(ERBProp InKind, const FLinearColor& Color)
{
	Kind = InKind;
	using namespace RBArt;
	const FLinearColor Iron(0.05f, 0.2f, 0.17f), Bark(0.3f, 0.17f, 0.09f), Leaf(0.2f, 0.52f, 0.1f), Leaf2(0.38f, 0.68f, 0.14f);
	// Parts are placed relative to the hull's middle; Floor is where the prop meets the ground.
	const double Tall = Kind == ERBProp::Lamp ? 560 : Kind == ERBProp::Signal ? 620 : Kind == ERBProp::Tree ? 300 : Kind == ERBProp::Sign ? 330 : Kind == ERBProp::Mailbox ? 130 : Kind == ERBProp::Slab ? 58 : 90;
	const double Wide = Kind == ERBProp::Slab ? 170 : Kind == ERBProp::Planter ? 110 : Kind == ERBProp::Bin || Kind == ERBProp::Mailbox ? 70 : 40;
	const double Floor = -Tall * 0.5;
	Hull->SetBoxExtent(FVector(Wide * 0.5, Wide * 0.5, Tall * 0.5));
	AddActorWorldOffset(FVector(0, 0, Tall * 0.5));

	switch (Kind)
	{
	case ERBProp::Tree:
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 130), FVector(34, 34, 260), Bark);
		Part(this, Hull, EShape::Sphere, FVector(0, 0, Floor + 330), FVector(270, 270, 210), Leaf);
		Part(this, Hull, EShape::Sphere, FVector(60, 50, Floor + 410), FVector(190, 190, 160), Leaf2);
		Part(this, Hull, EShape::Sphere, FVector(-65, -40, Floor + 400), FVector(180, 180, 150), Leaf2);
		break;
	case ERBProp::Lamp:
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 30), FVector(46, 46, 60), Iron);
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 280), FVector(16, 16, 560), Iron);
		Part(this, Hull, EShape::Cylinder, FVector(50, 0, Floor + 555), FVector(11, 11, 110), Iron, FRotator(90, 0, 0));
		Part(this, Hull, EShape::Cone, FVector(105, 0, Floor + 540), FVector(66, 66, 40), Iron);
		Part(this, Hull, EShape::Sphere, FVector(105, 0, Floor + 514), FVector(40, 40, 40), FLinearColor(1.f, 0.9f, 0.55f));
		Part(this, Hull, EShape::Cube, FVector(0, 42, Floor + 360), FVector(6, 62, 150), Color);
		break;
	case ERBProp::Signal:
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 35), FVector(56, 56, 70), Iron);
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 310), FVector(20, 20, 620), Iron);
		Part(this, Hull, EShape::Cylinder, FVector(190, 0, Floor + 600), FVector(13, 13, 390), Iron, FRotator(90, 0, 0));
		Part(this, Hull, EShape::Cube, FVector(370, 0, Floor + 530), FVector(54, 54, 140), FLinearColor(0.95f, 0.6f, 0.03f));
		for (const double Side : { -1.0, 1.0 })
		{
			Lamps.Add(Part(this, Hull, EShape::Sphere, FVector(370, 26 * Side, Floor + 572), FVector(34, 16, 34), FLinearColor(0.85f, 0.06f, 0.05f)));
			Lamps.Add(Part(this, Hull, EShape::Sphere, FVector(370, 26 * Side, Floor + 530), FVector(34, 16, 34), FLinearColor(0.25f, 0.17f, 0.02f)));
			Lamps.Add(Part(this, Hull, EShape::Sphere, FVector(370, 26 * Side, Floor + 488), FVector(34, 16, 34), FLinearColor(0.05f, 0.5f, 0.14f)));
		}
		break;
	case ERBProp::Sign:
		// Street names: one green blade for each road at the corner.
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 160), FVector(10, 10, 320), FLinearColor(0.5f, 0.52f, 0.55f));
		for (const double Turn : { 0.0, 90.0 })
		{
			const double Up = Floor + (Turn > 0.0 ? 270 : 306);
			Part(this, Hull, EShape::Cube, FVector(0, 0, Up), FVector(5, 156, 32), FLinearColor(0.01f, 0.3f, 0.13f), FRotator(0, Turn, 0));
			Part(this, Hull, EShape::Cube, FVector(0, 0, Up), FVector(8, 118, 10), FLinearColor(0.95f, 0.95f, 0.92f), FRotator(0, Turn, 0));
		}
		break;
	case ERBProp::Planter:
		Part(this, Hull, EShape::Cube, FVector(0, 0, Floor + 30), FVector(110, 110, 60), FLinearColor(0.6f, 0.55f, 0.46f));
		Part(this, Hull, EShape::Sphere, FVector(0, 0, Floor + 80), FVector(120, 120, 84), Leaf2);
		break;
	case ERBProp::Hydrant:
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 5), FVector(44, 44, 10), FLinearColor(0.05f, 0.05f, 0.06f));
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 36), FVector(28, 28, 64), Color);
		Part(this, Hull, EShape::Sphere, FVector(0, 0, Floor + 70), FVector(34, 34, 30), Color);
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 48), FVector(15, 15, 54), FLinearColor(0.7f, 0.7f, 0.72f), FRotator(0, 0, 90));
		break;
	case ERBProp::Mailbox:
		for (const double X : { -22.0, 22.0 }) for (const double Y : { -22.0, 22.0 }) Part(this, Hull, EShape::Cube, FVector(X, Y, Floor + 10), FVector(8, 8, 20), Color * 0.5f);
		Part(this, Hull, EShape::Cube, FVector(0, 0, Floor + 58), FVector(60, 56, 80), Color);
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 98), FVector(60, 60, 56), Color, FRotator(0, 0, 90));
		Part(this, Hull, EShape::Cube, FVector(28, 0, Floor + 104), FVector(12, 42, 8), FLinearColor(0.9f, 0.9f, 0.88f));
		break;
	case ERBProp::Slab:
		// A piece torn out of the ground: paving in the color it came from, on broken concrete and earth.
		Part(this, Hull, EShape::Cube, FVector(0, 0, Floor + 49), FVector(166, 150, 18), Color, FRotator(0, 4, 0));
		Part(this, Hull, EShape::Cube, FVector(12, -8, Floor + 47), FVector(130, 168, 16), Color * 0.92f, FRotator(0, 38, 0));
		Part(this, Hull, EShape::Cube, FVector(-6, 6, Floor + 30), FVector(138, 126, 26), FLinearColor(0.4f, 0.36f, 0.33f), FRotator(5, 20, -4));
		Part(this, Hull, EShape::Cube, FVector(8, 0, Floor + 14), FVector(92, 88, 28), FLinearColor(0.16f, 0.1f, 0.07f), FRotator(-7, 48, 6));
		break;
	default:
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 42), FVector(62, 62, 84), Iron);
		Part(this, Hull, EShape::Cylinder, FVector(0, 0, Floor + 86), FVector(72, 72, 10), Iron);
		break;
	}
}

void ARBProp::ShowSignal(double Time)
{
	if (Lamps.Num() == 0 || bLoose) return;
	// It hangs over the road it faces, and speaks to the traffic along that road: a quarter turn from its arm.
	const FVector Over = GetActorLocation();
	const int32 Dir = (FMath::RoundToInt32(GetActorRotation().Yaw / 90.0) + 5) % 4;
	const bool bGreen = RB::IsGreen(FMath::RoundToInt32(Over.X / RB::PitchX), FMath::RoundToInt32(Over.Y / RB::PitchY), Dir, Time);
	const int32 Now = bGreen ? 2 : 0;
	if (Now == Lit) return;
	Lit = Now;
	static const FLinearColor Bright[] = { {1.f, 0.05f, 0.03f}, {1.f, 0.6f, 0.05f}, {0.1f, 1.f, 0.25f} };
	for (int32 I = 0; I < Lamps.Num(); ++I) Lamps[I]->SetMaterial(0, RBArt::Paint(I % 3 == Lit ? Bright[I % 3] : Bright[I % 3] * 0.2f));
}

void ARBProp::Loosen()
{
	if (bLoose) return;
	bLoose = true;
	Hull->SetCollisionProfileName(TEXT("PhysicsActor"));
	Hull->SetMassOverrideInKg(NAME_None, 150.f, true);
}

void ARBProp::KnockLoose(const FVector& Velocity)
{
	if (!CanBeLifted()) return; // it is in someone's hands
	Loosen();
	Hull->SetSimulatePhysics(true);
	SetLifeSpan(30.f);
	Hull->SetPhysicsLinearVelocity(Velocity);
	Hull->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 200.0);
}

void ARBProp::LetGoBy(ARBCharacter* By, const FVector& Velocity)
{
	Super::LetGoBy(By, Velocity);
	SetLifeSpan(40.f);
}
