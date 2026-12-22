#include "RBPortal.h"
#include "CollisionQueryParams.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBArt.h"
#include "RBCharacter.h"
#include "RBLoose.h"
#include "RBPortalView.h"
#include "RBWorldFx.h"

namespace
{
	RB::FVec3 ToRule(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector ToWorld(const RB::FVec3& V) { return FVector(V.X, V.Y, V.Z); }
	FRotator GateTurn(const RB::FGate& Gate) { return FRotationMatrix::MakeFromXZ(ToWorld(Gate.Out), ToWorld(Gate.Up)).Rotator(); }
}

ARBPortal::ARBPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ARBPortal* ARBPortal::Open(ARBCharacter* Caster, const FVector& At, const FVector& Out, const FVector& Hint, bool bSecond, bool bOnSurface)
{
	using namespace RBArt;
	ARBPortal* Made = Caster->GetWorld()->SpawnActor<ARBPortal>(At, FRotator::ZeroRotator);
	if (!Made) return nullptr;
	Made->Caster = Caster;
	Made->bOnSurface = bOnSurface;
	Made->Color = bSecond ? FLinearColor(1.f, 0.5f, 0.08f) : FLinearColor(0.1f, 0.6f, 1.f);

	// Built for a radius of 100 and scaled. The first end is blue, the second orange.
	Made->Face = RBArt::Pivot(Made, Made->GetRootComponent(), FVector::ZeroVector);
	Made->Rim = RBArt::Pivot(Made, Made->Face, FVector::ZeroVector);
	const FRotator Flat(90, 0, 0);
	TArray<UStaticMeshComponent*> Swirl;
	Swirl.Add(Part(Made, Made->Face, EShape::Cylinder, FVector(1, 0, 0), FVector(196, 196, 2), FLinearColor(0.02f, 0.02f, 0.07f), Flat));
	Swirl.Add(Part(Made, Made->Face, EShape::Cylinder, FVector(2, 0, 0), FVector(150, 150, 2), Made->Color * 0.22f, Flat));
	Swirl.Add(Part(Made, Made->Face, EShape::Cylinder, FVector(3, 0, 0), FVector(84, 84, 2), Made->Color * 0.5f, Flat));
	// In front of the swirl, and see-through once the other end is open.
	URBPortalView* View = NewObject<URBPortalView>(Made);
	View->RegisterComponent();
	View->Setup(Part(Made, Made->Face, EShape::Cylinder, FVector(5, 0, 0), FVector(192, 192, 2), Made->Color, Flat), Swirl);
	constexpr int32 Stones = 18;
	for (int32 I = 0; I < Stones; ++I)
	{
		const double Angle = 2.0 * UE_DOUBLE_PI * I / Stones;
		const float Size = I % 3 ? 15.f : 25.f;
		Part(Made, Made->Rim, EShape::Cube, FVector(4, FMath::Cos(Angle) * 98.0, FMath::Sin(Angle) * 98.0), FVector(9, Size, 32), I % 3 ? Made->Color : FLinearColor(1.f, 0.95f, 0.8f), FRotator(0, 0, -FMath::RadiansToDegrees(Angle)));
	}
	Made->Move(At, Out, Hint);
	Made->Face->SetRelativeScale3D(FVector(0.01));
	return Made;
}

void ARBPortal::Move(const FVector& At, const FVector& Out, const FVector& Hint)
{
	Gate = RB::FGate::Facing(ToRule(At), ToRule(Out), ToRule(Hint));
	SetActorLocationAndRotation(At, GateTurn(Gate));
}

void ARBPortal::Link(ARBPortal* A, ARBPortal* B)
{
	if (A) A->Twin = B;
	if (B) B->Twin = A;
}

void ARBPortal::Close()
{
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(GetActorLocation(), 90.f, Color);
	Destroy();
}

FVector ARBPortal::Doorstep() const { return ToWorld(Gate.At + Gate.Out * (FMath::Abs(Gate.Out.Z) > 0.7 ? 0.0 : -30.0)); }

void ARBPortal::Bend(FVector& At, FVector& Dir, ARBCharacter*& Shooter, bool& bTurned) const
{
	const RB::FGate& Out = Twin->Gate;
	// Start clear of the far wall, or a glancing exit would hit it at once.
	At = ToWorld(RB::ExitPoint(Gate, Out, ToRule(At), ToRule(Dir), 25.0));
	Dir = ToWorld(RB::Through(Gate, Out, ToRule(Dir)));
	if (Caster.IsValid() && Shooter && Caster->IsFoe(Shooter)) { Shooter = Caster.Get(); bTurned = true; }
}

ARBPortal* ARBPortal::FirstHit(const UWorld* World, const FVector& Start, const FVector& Dir, double Range, double& OutDistance)
{
	ARBPortal* Best = nullptr;
	OutDistance = Range;
	for (TActorIterator<ARBPortal> It(World); It; ++It)
	{
		if (!It->IsLinked()) continue;
		const double Distance = RB::RayHits(It->Gate, It->Radius, ToRule(Start), ToRule(Dir));
		if (Distance >= 0.0 && Distance < OutDistance) { OutDistance = Distance; Best = *It; }
	}
	return Best;
}

ARBPortal* ARBPortal::Shortcut(const ARBCharacter* Who, const FVector& Goal)
{
	const FVector At = Who->GetActorLocation();
	// Portals have to save a good stretch of walking, or everyone would dither around them.
	double Best = FVector::Dist(At, Goal) - 500.0;
	ARBPortal* Found = nullptr;
	for (TActorIterator<ARBPortal> It(Who->GetWorld()); It; ++It)
	{
		if (!It->HasRoomFor(Who)) continue;
		const double Way = FVector::Dist(At, It->GetActorLocation()) + FVector::Dist(It->Twin->GetActorLocation(), Goal);
		if (Way < Best) { Best = Way; Found = *It; }
	}
	return Found;
}

ARBPortal* ARBPortal::WayOut(const ARBCharacter* Who, float Range, const ARBCharacter* Danger)
{
	const FVector At = Who->GetActorLocation();
	double Best = Range;
	ARBPortal* Found = nullptr;
	for (TActorIterator<ARBPortal> It(Who->GetWorld()); It; ++It)
	{
		if (!It->HasRoomFor(Who)) continue;
		const FVector Exit = It->Twin->GetActorLocation();
		const double Way = FVector::Dist(At, It->GetActorLocation());
		// Ordinary people do not jump out of a portal in the sky.
		const bool bSafe = Exit.Z < 260.0 && (!Danger || FVector::Dist(Exit, Danger->GetActorLocation()) > 1500.0);
		if (bSafe && Way < Best) { Best = Way; Found = *It; }
	}
	return Found;
}

bool ARBPortal::HasRoomFor(const ARBCharacter* Who) const
{
	if (!IsLinked() || Gate.Out.Z < -0.7) return false;
	// Reachable on foot: roughly level with whoever is asking.
	const double Feet = Who->GetActorLocation().Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const double Bottom = Gate.Out.Z > 0.7 ? Gate.At.Z : Gate.At.Z - PersonRadius;
	return FMath::Abs(Feet - Bottom) < 120.0;
}

bool ARBPortal::IsSurfaceGone() const
{
	if (!bOnSurface) return false;
	FHitResult Hit;
	const FVector At = ToWorld(Gate.At), Out = ToWorld(Gate.Out);
	return !GetWorld()->LineTraceSingleByObjectType(Hit, At + Out * 30.0, At - Out * 60.0, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams());
}

void ARBPortal::Stretch(float DeltaSeconds)
{
	// Opens wider for giants, and both ends always match.
	float Want = PersonRadius;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		const float Wide = It->GetCapsuleComponent()->GetScaledCapsuleRadius() * 1.7f;
		if (Wide <= Want) continue;
		for (const ARBPortal* End : { static_cast<const ARBPortal*>(this), static_cast<const ARBPortal*>(Twin.Get()) })
		{
			if (End && FVector::Dist2D(It->GetActorLocation(), End->GetActorLocation()) < Wide + 700.f) Want = Wide;
		}
	}
	Radius = FMath::FInterpTo(Radius, Want, DeltaSeconds, 5.f);
	// Pops open past its size, then settles. Dim and small until the other end exists.
	const float Grow = FMath::Min(1.f, Age / 0.28f), Pop = Grow + 0.35f * FMath::Sin(Grow * UE_PI) * Grow;
	Face->SetRelativeScale3D(FVector(1.f, 1.f, 1.f) * FMath::Max(0.01f, Pop * Radius / 100.f * (IsLinked() ? 1.f : 0.7f)));
	Rim->SetRelativeRotation(FRotator(0, 0, FMath::Fmod(Age * 70.f, 360.f)));
}

void ARBPortal::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	Stretch(DeltaSeconds);
	CheckIn -= DeltaSeconds;
	if (CheckIn <= 0.f)
	{
		// A portal goes when the wall or road under it does.
		CheckIn = 0.2f;
		if (IsSurfaceGone()) { Close(); return; }
	}
	if (!IsLinked()) return;
	CarryPeople(DeltaSeconds);
	CarryThings(DeltaSeconds);
}

void ARBPortal::CarryPeople(float DeltaSeconds)
{
	const RB::FGate& Other = Twin->Gate;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		ARBCharacter* Who = *It;
		if (Who->IsHeld()) continue; // goes through with whoever is carrying them
		const double Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Wide = Who->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const FVector At = Who->GetActorLocation(), Velocity = Who->GetVelocity();
		// Tall people go in by whichever part of them is level with the opening.
		FVector Part = At;
		if (FMath::Abs(Gate.Out.Z) < 0.7) Part.Z = FMath::Clamp(Gate.At.Z, At.Z - Half, At.Z + Half);
		auto ReachAlong = [&](const RB::FVec3& Out) { return Half * FMath::Abs(Out.Z) + Wide * FMath::Sqrt(FMath::Max(0.0, 1.0 - Out.Z * Out.Z)); };
		if (!RB::IsEntering(Gate, Radius, ToRule(Part), ToRule(Velocity), ReachAlong(Gate.Out), DeltaSeconds)) continue;

		// Come out just clear of the surface, no further off centre than leaves room.
		const RB::FVec3 Offset = ToRule(Part) - Gate.At;
		RB::FVec3 Aside = RB::Through(Gate, Other, Offset - Gate.Out * Offset.Dot(Gate.Out));
		const double Room = FMath::Max(0.0, static_cast<double>(Radius) - (FMath::Abs(Other.Out.Z) > 0.7 ? Wide : Half));
		if (Aside.Size() > Room) Aside = Aside.Unit() * Room;
		FVector Exit = ToWorld(Other.At + Aside + Other.Out * (ReachAlong(Other.Out) + 18.0));
		if (FMath::Abs(Other.Out.Z) < 0.7) Exit.Z = FMath::Max(Exit.Z, Other.At.Z - PersonRadius + Half + 4.0);

		FVector Speed = ToWorld(RB::ExitVelocity(Gate, Other, ToRule(Velocity)));
		const FVector Face3 = ToWorld(RB::Through(Gate, Other, ToRule(Who->GetActorForwardVector())));
		const double Yaw = Face3.Size2D() > 0.3 ? Face3.Rotation().Yaw : Who->GetActorRotation().Yaw;
		// Hop off a portal in the floor, rather than straight back into it.
		if (Other.Out.Z > 0.7 && Speed.Size2D() < 260.0) Speed += FRotator(0, Yaw, 0).Vector() * 320.0;
		if (Who->GoThrough(this, Exit, Yaw, Speed))
		{
			if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(ToWorld(Other.At), 60.f, Twin->Color);
		}
	}
}

void ARBPortal::CarryThings(float DeltaSeconds)
{
	const RB::FGate& Other = Twin->Gate;
	TArray<FOverlapResult> Overlaps;
	// Wide enough to see something fast coming two frames early.
	const float Look = Radius + 250.f;
	GetWorld()->OverlapMultiByObjectType(Overlaps, ToWorld(Gate.At), FQuat::Identity, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeSphere(Look));
	TArray<UPrimitiveComponent*> Done;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Comp = Overlap.GetComponent();
		if (!Comp || Done.Contains(Comp) || !Comp->IsSimulatingPhysics()) continue;
		Done.Add(Comp);
		const FVector Size = Comp->Bounds.BoxExtent, At = Comp->Bounds.Origin, Velocity = Comp->GetPhysicsLinearVelocity();
		auto ReachAlong = [&](const RB::FVec3& Out) { return FMath::Abs(Out.X) * Size.X + FMath::Abs(Out.Y) * Size.Y + FMath::Abs(Out.Z) * Size.Z; };
		// Things need to be moving to go in, so parked cars and settled rubble stay put.
		if (Velocity.Size() < 60.0 || !RB::IsEntering(Gate, Radius, ToRule(At), ToRule(Velocity), FMath::Min(ReachAlong(Gate.Out), 260.0), DeltaSeconds)) continue;

		const FQuat Turn = GateTurn(Other).Quaternion() * FQuat(FVector::UpVector, UE_DOUBLE_PI) * GateTurn(Gate).Quaternion().Inverse();
		const FVector Exit = ToWorld(RB::ExitPoint(Gate, Other, ToRule(At), ToRule(Velocity), Size.GetMax() + 25.0)), Speed = ToWorld(RB::ExitVelocity(Gate, Other, ToRule(Velocity)));
		const FVector Spin = Turn.RotateVector(Comp->GetPhysicsAngularVelocityInDegrees());
		Comp->SetWorldLocationAndRotation(Exit + Turn.RotateVector(Comp->GetComponentLocation() - At), Turn * Comp->GetComponentQuat(), false, nullptr, ETeleportType::TeleportPhysics);
		Comp->SetPhysicsLinearVelocity(Speed);
		Comp->SetPhysicsAngularVelocityInDegrees(Spin);
		if (ARBLoose* Loose = Cast<ARBLoose>(Comp->GetOwner())) Loose->GoThrough(Caster.Get(), Speed);
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(ToWorld(Other.At), 60.f, Twin->Color);
	}
}
