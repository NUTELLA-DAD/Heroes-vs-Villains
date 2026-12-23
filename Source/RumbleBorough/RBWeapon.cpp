#include "RBWeapon.h"
#include "CollisionQueryParams.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RBArt.h"
#include "RBBullet.h"
#include "RBCharacter.h"
#include "RBWorldFx.h"

// These match the Swing and Shoot clips.
static constexpr float SwingTime = 0.66f, ShotTime = 0.34f, StrikeFrom = 0.17f, StrikeTo = 0.36f;

URBWeapon::URBWeapon()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

ARBCharacter* URBWeapon::Me() const { return Cast<ARBCharacter>(GetOwner()); }

void URBWeapon::Equip(ERBWeapon InKind)
{
	using namespace RBArt;
	Kind = InKind;
	if (Kind == ERBWeapon::None) return;
	AActor* Mine = GetOwner();
	Prop = Pivot(Mine, Mine->GetRootComponent(), FVector::ZeroVector);
	// Up is along the fist towards the thumb, and forwards is where the knuckles point.
	const FLinearColor Wood(0.62f, 0.36f, 0.15f), Tape(0.06f, 0.06f, 0.07f), Steel(0.42f, 0.45f, 0.5f), Dark(0.09f, 0.1f, 0.13f);
	if (Kind == ERBWeapon::Bat)
	{
		Part(Mine, Prop, EShape::Sphere, FVector(0, 0, -15), FVector(8, 8, 5), Wood);
		Part(Mine, Prop, EShape::Cylinder, FVector(0, 0, 6), FVector(5, 5, 42), Tape);
		Part(Mine, Prop, EShape::Cylinder, FVector(0, 0, 38), FVector(7, 7, 26), Wood);
		Part(Mine, Prop, EShape::Cylinder, FVector(0, 0, 68), FVector(11, 11, 38), Wood);
		Part(Mine, Prop, EShape::Sphere, FVector(0, 0, 87), FVector(11, 11, 9), Wood);
	}
	else if (Kind == ERBWeapon::Pipe)
	{
		Part(Mine, Prop, EShape::Cylinder, FVector(0, 0, 34), FVector(7, 7, 100), Steel);
		Part(Mine, Prop, EShape::Cylinder, FVector(0, 0, 80), FVector(12, 12, 12), Steel * 0.7f);
		Part(Mine, Prop, EShape::Cylinder, FVector(8, 0, 88), FVector(9, 9, 24), Steel * 0.8f, FRotator(90, 0, 0));
	}
	else if (Kind == ERBWeapon::RayGun)
	{
		// A round body, three cooling rings and a glowing bulb where a muzzle would be.
		const FLinearColor Shell(0.42f, 0.1f, 0.6f), Trim(0.95f, 0.32f, 0.04f), Glow(0.35f, 1.f, 0.25f);
		Part(Mine, Prop, EShape::Cube, FVector(0, 0, -2), FVector(9, 7, 20), Tape, FRotator(-14, 0, 0));
		Part(Mine, Prop, EShape::Sphere, FVector(5, 0, 13), FVector(32, 19, 19), Shell);
		Part(Mine, Prop, EShape::Cube, FVector(-3, 0, 25), FVector(18, 3, 10), Trim, FRotator(24, 0, 0));
		Part(Mine, Prop, EShape::Cylinder, FVector(25, 0, 13), FVector(7, 7, 26), Steel, FRotator(90, 0, 0));
		for (int32 Ring = 0; Ring < 3; ++Ring) Part(Mine, Prop, EShape::Cylinder, FVector(20 + Ring * 7, 0, 13), FVector(18 - Ring * 3, 18 - Ring * 3, 2.5), Trim, FRotator(90, 0, 0));
		Part(Mine, Prop, EShape::Sphere, FVector(40, 0, 13), FVector(10, 10, 10), Glow);
	}
	else
	{
		// Chunky and cartoonish, so it reads from across the street.
		Part(Mine, Prop, EShape::Cube, FVector(0, 0, -2), FVector(9, 6, 20), Tape, FRotator(-12, 0, 0));
		Part(Mine, Prop, EShape::Cube, FVector(13, 0, 11), FVector(36, 8, 11), Dark);
		Part(Mine, Prop, EShape::Cylinder, FVector(33, 0, 12), FVector(6, 6, 6), Steel, FRotator(90, 0, 0));
		Part(Mine, Prop, EShape::Cube, FVector(-3, 0, 18), FVector(4, 3, 4), Steel);
	}
}

void URBWeapon::Knock(const FVector& Velocity)
{
	if (!IsArmed()) return;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Bits(Prop->GetComponentLocation(), 12.f, FLinearColor(0.2f, 0.22f, 0.26f), Velocity * 0.4, false);
	RBArt::Discard(Prop);
	Prop = nullptr;
	Kind = ERBWeapon::None;
	bAiming = false;
	SwingLeft = ShotLeft = 0.f;
}

bool URBWeapon::Swing()
{
	if (!IsClub() || SwingLeft > 0.f) return false;
	SwingLeft = SwingTime;
	Struck.Empty();
	return true;
}

FVector URBWeapon::Muzzle() const { return Prop->GetComponentLocation() + Prop->GetForwardVector() * 42.0 + Prop->GetUpVector() * 12.0; }

bool URBWeapon::Shoot(const FVector& Target)
{
	if (!IsGun() || ShotLeft > 0.f || !Prop) return false;
	ShotLeft = ShotTime;
	ARBCharacter* Who = Me();
	Who->ReplayMove(RB::EMove::Shoot);
	const FVector From = Muzzle(), Dir = (Target - From).GetSafeNormal();
	const bool bRay = Kind == ERBWeapon::RayGun;
	ARBBullet::Fire(Who, From, Dir, bRay);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->BeamSegment(From, From + Dir * 45.0, 24.f, bRay ? FLinearColor(0.35f, 1.f, 0.25f) : FLinearColor(1.f, 0.8f, 0.2f));
		if (FMath::RandRange(0, 3) == 0) Fx->Popup(bRay ? TEXT("ZAP!") : TEXT("BANG!"), From + FVector(0, 0, 70), bRay ? FLinearColor(0.5f, 1.f, 0.4f) : FLinearColor(1.f, 0.85f, 0.3f));
	}
	return true;
}

RB::EMove URBWeapon::Clip(bool bMoving) const
{
	if (SwingLeft > 0.f) return RB::EMove::Swing;
	if (bMoving) return RB::EMove::Count;
	return IsGun() && bAiming ? RB::EMove::Aim : RB::EMove::Count;
}

RB::EMove URBWeapon::Arms() const
{
	if (SwingLeft > 0.f) return RB::EMove::Count;
	if (IsClub()) return RB::EMove::Bat;
	if (ShotLeft > 0.f) return RB::EMove::Shoot;
	return IsGun() && bAiming ? RB::EMove::Aim : RB::EMove::Count;
}

void URBWeapon::Strike()
{
	ARBCharacter* Who = Me();
	const FVector Butt = Prop->GetComponentLocation(), Tip = Butt + Prop->GetUpVector() * 90.0;
	const bool bPipe = Kind == ERBWeapon::Pipe;
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Who);
	GetWorld()->SweepMultiByObjectType(Hits, Butt, Tip, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(45.f), Params);
	const FVector Push = (Who->GetActorForwardVector() * 0.8 - Who->GetActorRightVector() * 0.6).GetSafeNormal();
	for (const FHitResult& Hit : Hits)
	{
		ARBCharacter* Victim = Cast<ARBCharacter>(Hit.GetActor());
		if (!Victim || Struck.Contains(Victim) || !Who->IsFoe(Victim)) continue;
		Struck.Add(Victim);
		const float Before = Victim->Health;
		Victim->TakeHit((bPipe ? 26.f : 20.f) * Who->Damage(), Push * (bPipe ? 620.0 : 480.0) + FVector(0, 0, 260), Who);
		ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
		if (Fx && Victim->Health < Before) Fx->Smack(Victim->GetActorLocation() + FVector(0, 0, 60), RB::EHit::Heavy, Who, Victim, bPipe ? "CLONK!" : "THWACK!");
	}
}

void URBWeapon::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (!Prop) return;
	const ARBCharacter* Who = Me();
	ShotLeft = FMath::Max(0.f, ShotLeft - DeltaSeconds);
	SwingLeft = FMath::Max(0.f, SwingLeft - DeltaSeconds);
	if (Who->IsHeld() || Who->IsOut()) SwingLeft = 0.f;

	FVector At, Along;
	Who->GetFist(At, Along);
	Prop->SetWorldLocationAndRotation(At, FRotationMatrix::MakeFromZX(Along, Who->GetKnuckles()).Rotator());
	const float Time = SwingTime - SwingLeft;
	if (SwingLeft > 0.f && Time > StrikeFrom && Time < StrikeTo) Strike();
}
