#include "RBPower.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RBCharacter.h"
#include "RBCombat.h"
#include "RBGrip.h"
#include "RBIce.h"
#include "RBLoose.h"
#include "RBVehicle.h"
#include "RBWeapon.h"
#include "RBWorldFx.h"
#include "Rules/RBStars.h"

namespace
{
	const FLinearColor FrostTint(0.72f, 0.92f, 1.f);
	const FLinearColor PullTint(0.75f, 0.35f, 1.f);
}

// ---------------------------------------------------------------- Shared

URBPower::URBPower() { PrimaryComponentTick.bCanEverTick = true; }

URBPower* URBPower::Give(ARBCharacter* Who, ERBPower Kind)
{
	URBPower* Made = nullptr;
	switch (Kind)
	{
	case ERBPower::Magnet: Made = NewObject<URBMagnetPower>(Who); break;
	case ERBPower::Ice: Made = NewObject<URBIcePower>(Who); break;
	case ERBPower::Size: Made = NewObject<URBSizePower>(Who); break;
	default: return nullptr;
	}
	Made->RegisterComponent();
	return Made;
}

ARBCharacter* URBPower::Me() const { return Cast<ARBCharacter>(GetOwner()); }

void URBPower::Use(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds)
{
	bUsed = true;
	Act(Input, Aim, DeltaSeconds);
}

void URBPower::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (!bUsed) Rest();
	bUsed = false;
}

void URBPower::Face(const FRBAim& Aim) { Me()->SetActorRotation(FRotator(0, Aim.Dir.Rotation().Yaw, 0)); }

void URBPower::Punch(const FRBAim& Aim) { Me()->Press(false, Aim.Dir); }

void URBPower::Shout(const FString& Text) const
{
	const ARBCharacter* Who = Me();
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(Text, Who->GetActorLocation() + FVector(0, 0, 70.0 + Who->GetSimpleCollisionHalfHeight()), FLinearColor(1.f, 0.95f, 0.8f));
}

// ---------------------------------------------------------------- Magnet

URBMagnetPower::URBMagnetPower()
{
	Blurb = TEXT("Every car on the street is ammunition");
	Controls = TEXT("hold RMB to pull in cars, signs and lamps | LMB fire one, or punch | E pulse: throws metal back and rips guns out of hands | C lift");
}

RB::EMove URBMagnetPower::Arms() const { return Things.Num() > 0 || ArmLeft > 0.f ? RB::EMove::Aim : RB::EMove::Count; }

void URBMagnetPower::Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds)
{
	GrabIn -= DeltaSeconds;
	LaunchIn -= DeltaSeconds;
	PulseIn -= DeltaSeconds;
	ArmLeft -= DeltaSeconds;
	if (Input.bSecondary)
	{
		Face(Aim);
		ArmLeft = 0.2f;
		if (GrabIn <= 0.f) { GrabIn = 0.3f; Grab(Aim); }
	}
	else if (Things.Num() > 0 && Input.bSecondaryReleased) Shout(TEXT("LMB to fire!"));
	Hold(DeltaSeconds);
	if (Input.bPrimaryPressed)
	{
		if (Things.Num() > 0) Launch(Aim);
		else Punch(Aim);
	}
	if (Input.bGrabPressed && PulseIn <= 0.f) Pulse();
}

// Takes hold of the nearest metal thing in the way the owner is facing, if there is strength left for it.
void URBMagnetPower::Grab(const FRBAim& Aim)
{
	ARBCharacter* Who = Me();
	int32 Left = RB::MagnetLimit(Who->Stars);
	for (const TWeakObjectPtr<ARBLoose>& One : Things) if (One.IsValid()) Left -= One->LoadWeight();
	ARBLoose* Best = nullptr;
	double BestScore = 2600.0;
	for (TActorIterator<ARBLoose> It(GetWorld()); It; ++It)
	{
		const FVector To = It->GetActorLocation() - Who->GetActorLocation();
		const double Distance = To.Size();
		if (Distance > 1900.0 || !It->IsMetal()) continue;
		// A runaway is too fast to lift, but the pull slows it down.
		if (ARBVehicle* Bus = Cast<ARBVehicle>(*It); Bus && Bus->IsRunaway())
		{
			if (Distance < 1500.0) Bus->Brake(45.f);
			continue;
		}
		if (!It->CanBeLifted() || It->LoadWeight() > Left) continue;
		const double Facing = To.GetSafeNormal().Dot(Aim.Dir);
		if (Facing < 0.35) continue;
		const double Score = Distance * (2.0 - Facing);
		if (Score < BestScore) { BestScore = Score; Best = *It; }
	}
	if (!Best) return;
	Best->Float();
	Things.Add(Best);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->BeamSegment(Who->GetActorLocation(), Best->GetActorLocation(), 16.f, PullTint);
		Fx->Dust(Best->GetActorLocation(), 90.f);
	}
}

// Everything held circles its owner, and anyone hostile who gets in the way is swatted.
void URBMagnetPower::Hold(float DeltaSeconds)
{
	ARBCharacter* Who = Me();
	const FVector Middle = Who->GetActorLocation();
	Things.RemoveAll([&Middle](const TWeakObjectPtr<ARBLoose>& One)
	{
		if (!One.IsValid()) return true;
		// Snagged on something and left behind.
		if (FVector::Dist(One->GetActorLocation(), Middle) < 2800.0) return false;
		One->LetGoBy(nullptr, FVector::ZeroVector);
		return true;
	});
	BumpIn -= DeltaSeconds;
	const bool bBump = BumpIn <= 0.f;
	if (bBump) BumpIn = 0.3f;
	for (int32 I = 0; I < Things.Num(); ++I)
	{
		ARBLoose* One = Things[I].Get();
		const FVector Extent = One->LoadExtent();
		const RB::FOrbit Spot = RB::OrbitSpot(I, Things.Num(), GetWorld()->GetTimeSeconds(), FMath::Max(Extent.X, Extent.Y), Who->GetBodySize());
		const FVector To = Middle + FVector(Spot.X, Spot.Y, Spot.Z) - One->GetActorLocation();
		One->Steer(Who->GetVelocity() + To.GetSafeNormal() * RB::PullSpeed(To.Size(), One->LoadWeight()));
		if (!bBump) continue;
		for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
		{
			const FVector Away = It->GetActorLocation() - One->GetActorLocation();
			if (Who->IsFoe(*It) && !It->IsOut() && Away.Size() < 110.0 + Extent.GetMax()) It->TakeHit(5.f + 3.f * One->LoadWeight(), Away.GetSafeNormal2D() * 700.0 + FVector(0, 0, 320), Who);
		}
	}
}

void URBMagnetPower::Launch(const FRBAim& Aim)
{
	if (LaunchIn > 0.f) return;
	LaunchIn = 0.3f;
	ArmLeft = 0.4f;
	ARBCharacter* Who = Me();
	Face(Aim);
	// The one with the clearest way to the target goes first.
	int32 Best = 0;
	double BestDistance = 1.0e12;
	for (int32 I = 0; I < Things.Num(); ++I)
	{
		const double Distance = Things[I].IsValid() ? FVector::Dist(Things[I]->GetActorLocation(), Aim.At) : 1.0e11;
		if (Distance < BestDistance) { BestDistance = Distance; Best = I; }
	}
	ARBLoose* One = Things[Best].Get();
	Things.RemoveAt(Best);
	if (!One) return;
	const FVector From = One->GetActorLocation();
	const double Speed = 1.25 * RB::ThrowSpeed(FMath::Max(1, RB::RankOf(Who->Stars).Strength), One->LoadWeight());
	// Aim a little high, by as much as it will drop on the way.
	const double Flight = FVector::Dist(From, Aim.At) / Speed;
	One->LetGoBy(Who, (Aim.At + FVector(0, 0, 490.0 * Flight * Flight) - From).GetSafeNormal() * Speed);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) { Fx->BeamSegment(Who->GetActorLocation(), From, 22.f, PullTint); Fx->AddShake(0.15f); }
}

// Throws all metal nearby outwards. Guns and pipes leave the hands that hold them.
void URBMagnetPower::Pulse()
{
	PulseIn = 3.f;
	ArmLeft = 0.4f;
	ARBCharacter* Who = Me();
	const FVector Middle = Who->GetActorLocation();
	auto Outwards = [&Middle](const AActor* One) { return (One->GetActorLocation() - Middle).GetSafeNormal2D() * 1700.0 + FVector(0, 0, 420); };
	for (const TWeakObjectPtr<ARBLoose>& One : Things) if (One.IsValid()) One->LetGoBy(Who, Outwards(One.Get()));
	Things.Empty();
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (!Who->IsFoe(*It) || It->IsOut() || FVector::Dist(It->GetActorLocation(), Middle) > 1000.0) continue;
		URBWeapon* Weapon = It->GetWeapon();
		if (!Weapon || !Weapon->IsMetal()) continue;
		Weapon->Knock(Outwards(*It));
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("DISARMED!"), It->GetActorLocation() + FVector(0, 0, 130), PullTint);
	}
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It)
	{
		if (It->IsGetaway() && FVector::Dist(It->GetActorLocation(), Middle) < 1000.0) It->Dent(120.f, Outwards(*It) * 0.5);
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) { Fx->Ring(Middle, 1000.f); Fx->AddShake(0.3f); }
}

void URBMagnetPower::Rest()
{
	for (const TWeakObjectPtr<ARBLoose>& One : Things) if (One.IsValid()) One->LetGoBy(nullptr, FVector::ZeroVector);
	Things.Empty();
}

FRBInput URBMagnetPower::Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds)
{
	FRBInput In;
	ThinkClock -= DeltaSeconds;
	if (bCareful)
	{
		// Teammates take guns away and leave the cars alone.
		const URBWeapon* Weapon = Foe->GetWeapon();
		In.bGrabPressed = Weapon && Weapon->IsMetal() && ThinkClock <= 0.f;
		if (In.bGrabPressed) ThinkClock = 5.f;
		return In;
	}
	// Gather for two and a half seconds, then fire until nothing is left.
	if (ThinkClock <= -2.5f && Things.Num() == 0) ThinkClock = 2.5f;
	In.bSecondary = ThinkClock > 0.f;
	In.bPrimaryPressed = !In.bSecondary && (Things.Num() > 0 ? LaunchIn <= -0.6f : FVector::Dist(Foe->GetActorLocation(), Me()->GetActorLocation()) < 220.0);
	return In;
}

// ---------------------------------------------------------------- Ice

URBIcePower::URBIcePower()
{
	Blurb = TEXT("Freeze them, slide past them, wall them in");
	Controls = TEXT("hold LMB to spray frost; hit the frozen for double | hold RMB to slide on ice, aim to steer up or down | E ice wall | C lift");
}

void URBIcePower::Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds)
{
	WallIn -= DeltaSeconds;
	if (Input.bSecondary) Slide(Aim, DeltaSeconds);
	else if (bSliding) Rest();
	bSpraying = false;
	if (Input.bPrimary)
	{
		// Someone already frozen within reach gets smashed instead.
		const ARBCharacter* Near = RBCombat::NearestFoe(Me(), 260.f);
		if (Near && Near->IsFrozen()) { if (Input.bPrimaryPressed) Punch(Aim); }
		else Spray(Aim, DeltaSeconds);
	}
	if (Input.bGrabPressed && WallIn <= 0.f) Wall(Aim);
}

void URBIcePower::Spray(const FRBAim& Aim, float DeltaSeconds)
{
	ARBCharacter* Who = Me();
	bSpraying = true;
	if (!bSliding) Face(Aim);
	const FVector From = Who->GetActorLocation() + FVector(0, 0, 35) + Aim.Dir * 60.0;
	const double Reach = 1100.0;
	const float Dose = 1.1f * Who->Damage() * DeltaSeconds;
	auto Touches = [&](const AActor* One, double Wide)
	{
		const FVector To = One->GetActorLocation() - From;
		const double Along = To.Dot(Aim.Dir);
		if (Along < 0.0 || Along > Reach || (To - Aim.Dir * Along).Size() > Wide + Along * 0.22) return false;
		FHitResult Blocked;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(One);
		return !GetWorld()->LineTraceSingleByObjectType(Blocked, From, One->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	};
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It) if (Who->IsFoe(*It) && !It->IsOut() && Touches(*It, 70.0 * It->GetBodySize())) It->AddCold(Dose);
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It) if (Touches(*It, 220.0)) It->AddCold(Dose);

	MistIn -= DeltaSeconds;
	if (MistIn > 0.f) return;
	MistIn = 0.035f;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Mist(From, Aim.Dir, static_cast<float>(Reach), FrostTint);
}

// Rides forward on ice that is laid just ahead of the feet. The ice stays for a while, so anyone can follow.
void URBIcePower::Slide(const FRBAim& Aim, float DeltaSeconds)
{
	ARBCharacter* Who = Me();
	UCharacterMovementComponent* Move = Who->GetCharacterMovement();
	const FRotator View = Aim.Dir.Rotation();
	const FVector Wanted = FRotator(RB::SlidePitch(View.Pitch), View.Yaw, 0).Vector();
	if (!bSliding)
	{
		bSliding = true;
		Pieces = 0;
		SlideDir = Wanted;
		LastPiece = Who->GetActorLocation() - Wanted * RB::SlidePiece;
	}
	// Turns are rounded, so the ice reads as one ribbon.
	SlideDir = FMath::VInterpTo(SlideDir, Wanted, DeltaSeconds, 4.5f).GetSafeNormal();
	Move->SetMovementMode(MOVE_Flying);
	Move->MaxFlySpeed = 1500.f;
	Move->Velocity = SlideDir * 1500.0;
	// Along the street it rides a little above the ground, so the ice lies on top of the road.
	const FVector Feet = Who->GetActorLocation() - FVector(0, 0, Who->GetSimpleCollisionHalfHeight());
	TArray<FHitResult> Under;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Who);
	GetWorld()->SweepMultiByObjectType(Under, Feet + FVector(0, 0, 60), Feet - FVector(0, 0, 40), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(6.f), Params);
	for (const FHitResult& Hit : Under)
	{
		if (!Cast<ARBIce>(Hit.GetActor())) Move->Velocity.Z = FMath::Max(Move->Velocity.Z, (Hit.ImpactPoint.Z + 32.0 - Feet.Z) * 9.0);
	}
	Who->SetActorRotation(FRotator(0, SlideDir.Rotation().Yaw, 0));

	const FVector Ahead = Who->GetActorLocation() + SlideDir * RB::SlidePiece * 0.6;
	const FVector Step = Ahead - LastPiece;
	if (Step.Size() < RB::SlidePiece) return;
	const FRotator Lie = Step.Rotation();
	const double Below = Who->GetSimpleCollisionHalfHeight() + 14.0;
	const FVector Middle = (Ahead + LastPiece) * 0.5 - FRotationMatrix(Lie).GetUnitAxis(EAxis::Z) * Below;
	ARBIce::Raise(GetWorld(), ERBIce::Ramp, Middle, Lie, FVector(Step.Size() + 24.0, 170, 16), 9.f, Pieces++ % 3 == 0);
	LastPiece = Ahead;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Mist(Middle, SlideDir * -1.0, 200.f, FrostTint);
}

void URBIcePower::Wall(const FRBAim& Aim)
{
	WallIn = 2.5f;
	ARBCharacter* Who = Me();
	Face(Aim);
	Who->Swipe();
	const FVector Ahead = Who->GetActorForwardVector(), Side = Who->GetActorRightVector();
	const double Away = FMath::Clamp(FVector::Dist2D(Aim.At, Who->GetActorLocation()), 260.0, 1000.0);
	for (int32 I = -2; I <= 2; ++I)
	{
		// The ends curl towards its maker, so it also covers from the sides.
		const FVector Spot = Who->GetActorLocation() + Ahead * (Away - 26.0 * I * I) + Side * (I * 150.0);
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 150), Spot - FVector(0, 0, 600), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams())) continue;
		const double High = 330.0 - 35.0 * FMath::Abs(I) + FMath::FRandRange(-20.0, 20.0);
		ARBIce::Raise(GetWorld(), ERBIce::Wall, Ground.ImpactPoint + FVector(0, 0, High * 0.5 - 10.0), FRotator(0, Who->GetActorRotation().Yaw - 14.0 * I, 0), FVector(80, 158, High), 14.f, false);
	}
	Shout(TEXT("ICE WALL!"));
}

void URBIcePower::Rest()
{
	bSpraying = false;
	if (!bSliding) return;
	bSliding = false;
	UCharacterMovementComponent* Move = Me()->GetCharacterMovement();
	if (Move->MovementMode == MOVE_Flying) Move->SetMovementMode(MOVE_Falling);
}

FRBInput URBIcePower::Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds)
{
	FRBInput In;
	ThinkClock -= DeltaSeconds;
	const double Distance = FVector::Dist(Foe->GetActorLocation(), Me()->GetActorLocation());
	In.bPrimary = Distance < 1000.0;
	In.bPrimaryPressed = In.bPrimary && Foe->IsFrozen();
	if (!bCareful && ThinkClock <= 0.f && Distance < 900.0 && !Foe->IsFrozen()) { ThinkClock = 9.f; In.bGrabPressed = true; }
	return In;
}

// ---------------------------------------------------------------- Size

URBSizePower::URBSizePower()
{
	Blurb = TEXT("Big enough to kick down a building, small enough to miss");
	Controls = TEXT("RMB grow, again to return | E shrink, again to return | LMB punch: bigger hits harder | growing shoves foes away | land while big to slam | C lift");
}

void URBSizePower::Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds)
{
	if (Input.bSecondaryPressed) Ask(RB::FSize::Giant);
	if (Input.bGrabPressed) Ask(RB::FSize::Tiny);
	if (Input.bPrimaryPressed) Punch(Aim);
}

void URBSizePower::Ask(float Wanted)
{
	Size.Toggle(Wanted);
	StartedAt = Size.Scale;
	Shout(Size.Goal > Size.Scale ? TEXT("BIGGER!") : TEXT("smaller..."));
}

bool URBSizePower::HasRoom(float Scale) const
{
	// The new body, a little slimmer than it will be, stood on the same spot.
	const ARBCharacter* Who = Me();
	const double Half = 90.0 * Scale, Feet = Who->GetActorLocation().Z - Who->GetSimpleCollisionHalfHeight();
	const FVector At(Who->GetActorLocation().X, Who->GetActorLocation().Y, Feet + Half + 12.0);
	const double Wide = 42.0 * Scale * 0.8;
	TArray<FOverlapResult> Walls;
	GetWorld()->OverlapMultiByObjectType(Walls, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(Wide, Wide, Half - 8.0)));
	return Walls.Num() == 0;
}

void URBSizePower::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	ARBCharacter* Who = Me();
	BurstIn -= DeltaSeconds;
	if (Size.Scale == Size.Goal || Who->IsHeld() || Who->IsFrozen()) return;
	const float Next = Size.Next(DeltaSeconds);
	if (Next > Size.Scale && !HasRoom(Next))
	{
		if (Size.Goal <= RB::FSize::Usual)
		{
			// Coming back to normal under a car or in a gap: wait until there is room.
			return;
		}
		// Growing on purpose: whatever is in the way breaks.
		if (BurstIn > 0.f) return;
		BurstIn = 0.12f;
		RBCombat::Blast(GetWorld(), Who->GetActorLocation() + FVector(0, 0, 60.0 * Size.Scale), 150.f, 150.f + 90.f * Size.Scale, Who, FVector(0, 0, 250));
		return;
	}
	const bool bWasBelow = Size.Scale < Size.Goal;
	Size.Scale = Next;
	Who->SetSize(Next, Size.Mass());
	if (Size.Scale != Size.Goal || !bWasBelow) return;
	// Fully grown: everyone too close is shoved back.
	const float Shove = Size.GrowShove(StartedAt);
	RBCombat::Blast(GetWorld(), Who->GetActorLocation() - FVector(0, 0, Who->GetSimpleCollisionHalfHeight() * 0.6), Shove, 170.f * Size.Scale, Who);
}

void URBSizePower::OnLanded(float Fall)
{
	if (Size.Scale < 1.8f || Fall < 150.f) return;
	const ARBCharacter* Who = Me();
	RBCombat::Blast(GetWorld(), Who->GetActorLocation() - FVector(0, 0, Who->GetSimpleCollisionHalfHeight()), FMath::Min(420.f, 110.f + Fall * 0.25f), 420.f, Me());
}

FRBInput URBSizePower::Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds)
{
	FRBInput In;
	ThinkClock -= DeltaSeconds;
	const double Distance = FVector::Dist(Foe->GetActorLocation(), Me()->GetActorLocation());
	// Villains turn giant for the fight and shrink to run in the next time.
	if (!bCareful && ThinkClock <= 0.f)
	{
		if (Size.Goal < 1.5f && Distance < 700.0) { In.bSecondaryPressed = true; ThinkClock = 9.f; }
		else if (Size.Goal > 1.5f) { In.bGrabPressed = true; ThinkClock = 5.f; }
	}
	In.bPrimaryPressed = Distance < Reach() + 60.0;
	return In;
}
