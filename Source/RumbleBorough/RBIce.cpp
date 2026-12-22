#include "RBIce.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBArt.h"
#include "RBWorldFx.h"

namespace
{
	const FLinearColor IcePale(0.72f, 0.92f, 1.f), IceBlue(0.25f, 0.62f, 0.95f), IceDeep(0.1f, 0.38f, 0.8f);
	constexpr int32 IceLimit = 110;
}

ARBIce::ARBIce()
{
	PrimaryActorTick.bCanEverTick = true;
	Solid = CreateDefaultSubobject<UBoxComponent>(TEXT("Solid"));
	SetRootComponent(Solid);
	Solid->SetCollisionProfileName(TEXT("BlockAll"));
	Solid->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}

ARBIce* ARBIce::Raise(UWorld* World, ERBIce InKind, const FVector& Middle, const FRotator& Lie, const FVector& Size, float Seconds, bool bLeg)
{
	using namespace RBArt;
	// The oldest piece makes way once there is too much ice about.
	int32 Count = 0;
	ARBIce* Oldest = nullptr;
	for (TActorIterator<ARBIce> It(World); It; ++It)
	{
		++Count;
		if (!Oldest || It->Age > Oldest->Age) Oldest = *It;
	}
	if (Count >= IceLimit) Oldest->Destroy();

	ARBIce* Made = World->SpawnActor<ARBIce>(Middle, Lie);
	if (!Made) return nullptr;
	Made->Kind = InKind;
	Made->Extent = Size * 0.5;
	Made->Life = Seconds;
	Made->Solid->SetBoxExtent(Size * 0.5);
	Made->Shape = Pivot(Made, Made->Solid, InKind == ERBIce::Wall ? FVector(0, 0, -Size.Z * 0.5) : FVector::ZeroVector);
	USceneComponent* On = Made->Shape;
	if (InKind == ERBIce::Ramp)
	{
		Part(Made, On, EShape::Cube, FVector::ZeroVector, Size, IcePale);
		for (const double Side : { -1.0, 1.0 }) Part(Made, On, EShape::Cube, FVector(0, Side * Size.Y * 0.5, 5), FVector(Size.X, 20, 26), IceBlue);
		// Icicles underneath.
		for (int32 I = 0; I < 3; ++I)
		{
			const double Long = FMath::FRandRange(35.0, 95.0);
			Part(Made, On, EShape::Cone, FVector((I - 1) * Size.X * 0.3, FMath::FRandRange(-60.0, 60.0), -Long * 0.5 - 6.0), FVector(26, 26, Long), IceBlue, FRotator(180, 0, 0));
		}
		FHitResult Ground;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Made);
		if (bLeg && World->LineTraceSingleByObjectType(Ground, Middle - FVector(0, 0, 30), Middle - FVector(0, 0, 2500), FCollisionObjectQueryParams(ECC_WorldStatic), Params) && !Cast<ARBIce>(Ground.GetActor()))
		{
			const double Tall = Middle.Z - Ground.ImpactPoint.Z;
			if (Tall > 60.0)
			{
				// Legs stand straight however the ramp tilts.
				UStaticMeshComponent* Leg = Part(Made, On, EShape::Cylinder, FVector::ZeroVector, FVector(46, 46, Tall), IceBlue);
				Leg->SetWorldTransform(FTransform(FRotator::ZeroRotator, Middle - FVector(0, 0, Tall * 0.5), FVector(0.46, 0.46, Tall / 100.0)));
				UStaticMeshComponent* Foot = Part(Made, On, EShape::Cone, FVector::ZeroVector, FVector(100, 100, 90), IcePale);
				Foot->SetWorldTransform(FTransform(FRotator::ZeroRotator, Ground.ImpactPoint + FVector(0, 0, 45), FVector(1.1, 1.1, 0.9)));
			}
		}
	}
	else
	{
		Part(Made, On, EShape::Cube, FVector(0, 0, Size.Z * 0.42), FVector(Size.X, Size.Y, Size.Z * 0.84), IceBlue);
		Part(Made, On, EShape::Cube, FVector(Size.X * 0.08, 0, Size.Z * 0.45), FVector(Size.X, Size.Y * 0.62, Size.Z * 0.78), IcePale);
		// A jagged top.
		for (int32 I = 0; I < 3; ++I)
		{
			const double High = Size.Z * FMath::FRandRange(0.2, 0.42);
			Part(Made, On, EShape::Cone, FVector(0, (I - 1) * Size.Y * 0.32, Size.Z * 0.8 + High * 0.4), FVector(62, 62, High), I == 1 ? IcePale : IceBlue, FRotator(0, 0, (I - 1) * 9.0));
		}
	}
	On->SetRelativeScale3D(FVector(0.05));
	return Made;
}

USceneComponent* ARBIce::Encrust(AActor* Around, USceneComponent* Parent, const FVector& Foot, double Wide, double High)
{
	using namespace RBArt;
	USceneComponent* On = Pivot(Around, Parent, Foot);
	Part(Around, On, EShape::Cylinder, FVector(0, 0, High * 0.04), FVector(Wide * 2.4, Wide * 2.4, High * 0.1), IcePale);
	// Crystals lean outwards, tall ones close in and short ones further out.
	for (int32 I = 0; I < 9; ++I)
	{
		const bool bInner = I % 3 == 0;
		const double Angle = I * 40.0 + FMath::FRandRange(-9.0, 9.0), Lean = bInner ? 7.0 : 20.0;
		const double Tall = High * (bInner ? FMath::FRandRange(0.62, 0.8) : FMath::FRandRange(0.28, 0.45));
		const FVector Out = FRotator(0, Angle, 0).Vector();
		Part(Around, On, EShape::Cone, Out * Wide * (bInner ? 0.85 : 1.15) + FVector(0, 0, Tall * 0.45), FVector(Wide * 0.75, Wide * 0.75, Tall), bInner ? IcePale : I % 2 ? IceBlue : IceDeep, FRotator(-Lean, Angle, 0));
	}
	return On;
}

void ARBIce::Chips(const UWorld* World, const FVector& At, float Spread, const FVector& Velocity)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(World);
	if (!Fx) return;
	for (int32 I = 0; I < 3; ++I) Fx->Bits(At, Spread, I % 2 ? IceBlue : IcePale, Velocity, true);
	Fx->Dust(At, Spread, IcePale);
}

void ARBIce::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Age > Life) { Destroy(); return; }
	if (!Shape) return;
	// Shoots up, overshoots a touch, and shrinks away in the last second.
	const float Rise = FMath::Min(1.f, Age / 0.22f);
	const float Grown = Age < 0.22f ? Rise * (1.6f - 0.5f * Rise) : FMath::Max(1.f, 1.1f - (Age - 0.22f) * 0.8f);
	const float Melt = FMath::Clamp(Life - Age, 0.02f, 1.f);
	Shape->SetRelativeScale3D(Kind == ERBIce::Wall ? FVector(Melt, 1.0, Grown * Melt) : FVector(1.0, FMath::Min(1.f, Grown) * Melt, FMath::Min(1.f, Grown) * Melt));
}

bool ARBIce::Overlaps(const FVector& At, float Radius) const
{
	const FBox Box(Extent * -1.0, Extent);
	return Box.ComputeSquaredDistanceToPoint(GetActorTransform().InverseTransformPosition(At)) < FMath::Square(static_cast<double>(Radius));
}

void ARBIce::Break(const FVector& Push)
{
	Chips(GetWorld(), GetActorLocation(), static_cast<float>(FMath::Min(120.0, Extent.GetMax())), Push * 0.4 + FVector(0, 0, 150));
	Destroy();
}
