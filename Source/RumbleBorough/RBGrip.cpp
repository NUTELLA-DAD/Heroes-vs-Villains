#include "RBGrip.h"
#include "CollisionQueryParams.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RBBuilding.h"
#include "RBCharacter.h"
#include "RBCombat.h"
#include "RBProp.h"
#include "RBWorldFx.h"

URBGrip::URBGrip()
{
	// After animation, so whatever is held sits exactly in this frame's hands.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

ARBCharacter* URBGrip::Me() const { return CastChecked<ARBCharacter>(GetOwner()); }
IRBLiftable* URBGrip::Load() const { return Cast<IRBLiftable>(Thing.Get()); }

float URBGrip::SpeedFactor() const
{
	const IRBLiftable* Held = Load();
	if (!Held) return 1.f;
	return Held->LoadWeight() >= Me()->Strength() ? 0.62f : 0.85f;
}

bool URBGrip::TakeNearest(FString* OutWhy)
{
	const ARBCharacter* Who = Me();
	const float Reach = 170.f * Who->GetBodySize() + 60.f;
	TArray<FOverlapResult> Near;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Who);
	const FVector At = Who->GetActorLocation() + Who->GetActorForwardVector() * Reach * 0.5;
	GetWorld()->OverlapMultiByObjectType(Near, At, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Reach), Params);

	AActor* Best = nullptr;
	double BestScore = 1e9;
	bool bTooHeavy = false;
	for (const FOverlapResult& Overlap : Near)
	{
		AActor* Found = Overlap.GetActor();
		const IRBLiftable* Item = Cast<IRBLiftable>(Found);
		if (!Item || !Item->CanBeLifted()) continue;
		if (!RB::CanLift(Who->Strength(), Item->LoadWeight())) { bTooHeavy = true; continue; }
		const FVector To = Found->GetActorLocation() - Who->GetActorLocation();
		// Prefer what is straight ahead over what is merely close.
		const double Score = To.Size2D() * (1.6 - FVector::DotProduct(To.GetSafeNormal2D(), Who->GetActorForwardVector()));
		if (Score < BestScore) { BestScore = Score; Best = Found; }
	}
	if (!Best && OutWhy && bTooHeavy) *OutWhy = TEXT("Too heavy!");
	return Best && Take(Best);
}

bool URBGrip::Take(AActor* Wanted)
{
	ARBCharacter* Who = Me();
	IRBLiftable* Item = Cast<IRBLiftable>(Wanted);
	if (!Carry.IsIdle() || !Item || !Item->CanBeLifted() || !RB::CanLift(Who->Strength(), Item->LoadWeight())) return false;
	const ARBCharacter* Person = Cast<ARBCharacter>(Wanted);
	const RB::EHold Hold = RB::ChooseHold(Item->LoadKind(), Person && Person->Team == ERBTeam::Civilian && Who->Team != ERBTeam::Boss && Who->Team != ERBTeam::Thug, Who->IsOversize());

	Thing = Wanted;
	Dents = 0;
	Struck.Empty();
	Carry.Take(Hold);
	// Turn to it and step in to arm's length, so the hands meet it instead of it flying to the hands.
	FVector To = (Wanted->GetActorLocation() - Who->GetActorLocation()).GetSafeNormal2D();
	if (To.IsNearlyZero()) To = Who->GetActorForwardVector();
	const double Gap = (Hold == RB::EHold::Bat ? 58.0 : 36.0) * Who->GetBodySize() + (Hold == RB::EHold::Bat ? 0.0 : FMath::Min(Item->LoadExtent().X, Item->LoadExtent().Y));
	StandAt = Wanted->GetActorLocation() - To * Gap;
	StandAt.Z = Who->GetActorLocation().Z;
	Aim = To;
	Who->SetActorRotation(FRotator(0, To.Rotation().Yaw, 0));
	Who->GetCharacterMovement()->StopMovementImmediately();
	return true;
}

void URBGrip::Throw(const FVector& Direction)
{
	Aim = Direction.GetSafeNormal();
	Struck.Empty();
	Carry.Throw();
}

void URBGrip::Drop()
{
	const bool bHad = Carry.bHas;
	Carry.Drop();
	if (bHad) LetGo(Me()->GetActorForwardVector() * 60.0);
	Thing = nullptr;
}

void URBGrip::LetGo(const FVector& Velocity)
{
	IRBLiftable* Item = Load();
	if (!Item) return;
	if (Velocity.IsNearlyZero())
	{
		// Stand it just ahead of the feet.
		const ARBCharacter* Who = Me();
		const FVector Extent = Item->LoadExtent();
		const double Ahead = 45.0 * Who->GetBodySize() + FMath::Min(Extent.X, Extent.Y);
		FVector At = Who->GetActorLocation() + Who->GetActorForwardVector() * Ahead;
		At.Z += Extent.Z - Who->GetSimpleCollisionHalfHeight() + 3.0;
		Thing->SetActorLocationAndRotation(At, FRotator(0, Who->GetActorRotation().Yaw + (Item->LoadKind() == RB::ELoad::Vehicle ? 90.0 : 0.0), 0), false, nullptr, ETeleportType::TeleportPhysics);
	}
	Item->LetGoBy(Me(), Velocity);
}

void URBGrip::StepUp()
{
	ARBCharacter* Who = Me();
	const FVector Now = Who->GetActorLocation();
	Who->SetActorLocation(FMath::VInterpTo(Now, FVector(StandAt.X, StandAt.Y, Now.Z), GetWorld()->GetDeltaSeconds(), 14.f), true);
}

// Where the held thing belongs right now, worked out from the animated hands.
FTransform URBGrip::InHand() const
{
	const ARBCharacter* Who = Me();
	const IRBLiftable* Item = Load();
	const FVector Ahead = Who->GetActorForwardVector(), Up = FVector::UpVector;
	const double K = Who->GetBodySize();
	const FVector Extent = Item->LoadExtent();

	if (Carry.Hold == RB::EHold::Bat)
	{
		FVector Fist, Along;
		Who->GetFist(Fist, Along);
		const double Below = FMath::Min(Extent.Z * 0.45, 95.0 * K); // how far up the pole the hands are
		return FTransform(FRotationMatrix::MakeFromZX(Along, Ahead).ToQuat(), Fist + Along * (Extent.Z - Below));
	}

	FVector Chest;
	FVector At = Who->GetPalms(Chest);
	// 0 with the hands at the chest, 1 with them overhead. Big things swing in over the head as they rise.
	const double High = FMath::SmoothStep(12.0 * K, 62.0 * K, At.Z - Chest.Z);
	const bool bPerson = Item->LoadKind() == RB::ELoad::Person;
	const double Deep = FMath::Min(Extent.X, Extent.Y);
	At += Ahead * FMath::Max(0.0, Deep * 0.9 - 12.0 * K) * (1.0 - High);
	if (!bPerson)
	{
		At.Z += Extent.Z + 3.0;
		// The long side goes across the body.
		return FTransform(FRotator(0, Who->GetActorRotation().Yaw + (Extent.X > Extent.Y ? 90.0 : 0.0), 0).Quaternion(), At);
	}
	// People lie on their backs across the arms.
	const bool bCradle = Carry.Hold == RB::EHold::Cradle;
	At += Up * (Deep + 3.0 + (bCradle ? -10.0 : 13.0 * High * K)) - Ahead * (10.0 * High * K);
	const FVector HeadSide = Who->GetActorRightVector() * (bCradle ? -1.0 : 1.0);
	return FTransform(FRotationMatrix::MakeFromXZ(Up, HeadSide).ToQuat(), At);
}

void URBGrip::TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaSeconds, TickType, ThisTickFunction);
	if (Carry.IsIdle()) return;
	// Whatever we held may have been destroyed or knocked out of play.
	if (!Thing.IsValid() && (Carry.bHas || Carry.Step == RB::ECarryStep::Taking)) { Carry.Drop(); return; }
	if (Carry.Step == RB::ECarryStep::Taking && !Carry.bHas) StepUp();

	const bool bGently = Carry.Step == RB::ECarryStep::Lowering;
	const RB::ECarryEvent Event = Carry.Update(DeltaSeconds);
	if (Event == RB::ECarryEvent::Grabbed)
	{
		IRBLiftable* Item = Load();
		if (!Item->CanBeLifted()) { Carry.Drop(); Thing = nullptr; return; } // someone else got there first
		From = Thing->GetActorTransform();
		Closing = 0.f;
		Item->TakenBy(Me(), Carry.Hold);
		if (Item->LoadKind() == RB::ELoad::Pole)
		{
			if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(From.GetLocation() - FVector(0, 0, Item->LoadExtent().Z), 90.f);
		}
	}
	else if (Event == RB::ECarryEvent::LetGo)
	{
		const IRBLiftable* Item = Load();
		if (!Item) { Thing = nullptr; return; }
		LetGo(bGently ? FVector::ZeroVector : Aim * RB::ThrowSpeed(Me()->Strength(), Item->LoadWeight()) + FVector(0, 0, 320));
		Thing = nullptr;
		return;
	}
	if (!Carry.bHas || !Thing.IsValid()) return;

	const bool bPerson = Load()->LoadKind() == RB::ELoad::Person;
	Closing = FMath::Min(1.f, Closing + DeltaSeconds / (bPerson ? 0.30f : 0.16f));
	FTransform Where = InHand();
	if (Closing < 1.f)
	{
		const double Ease = FMath::SmoothStep(0.0, 1.0, static_cast<double>(Closing));
		Where = FTransform(FQuat::Slerp(From.GetRotation(), Where.GetRotation(), Ease), FMath::Lerp(From.GetLocation(), Where.GetLocation(), Ease));
	}
	Thing->SetActorLocationAndRotation(Where.GetLocation(), Where.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	if (Carry.IsStriking()) Strike();
}

// The pole sweeps through whatever it reaches. Everything is hit at most once per swing.
void URBGrip::Strike()
{
	ARBCharacter* Who = Me();
	const FVector Extent = Load()->LoadExtent(), Along = Thing->GetActorUpVector();
	const FVector Butt = Thing->GetActorLocation() - Along * Extent.Z, Tip = Thing->GetActorLocation() + Along * Extent.Z;
	const float Heft = static_cast<float>(Load()->LoadWeight());
	const FVector Push = (Who->GetActorForwardVector() * 0.8 - Who->GetActorRightVector() * 0.6).GetSafeNormal();

	TArray<FHitResult> Hits;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Who);
	Params.AddIgnoredActor(Thing.Get());
	GetWorld()->SweepMultiByObjectType(Hits, Butt, Tip, FQuat::Identity, Objects, FCollisionShape::MakeSphere(55.f), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Other = Hit.GetActor();
		if (!Other || Struck.Contains(Other)) continue;
		const FVector At = Hit.bStartPenetrating ? Other->GetActorLocation() : FVector(Hit.ImpactPoint);
		if (ARBCharacter* Victim = Cast<ARBCharacter>(Other))
		{
			if (!Who->IsFoe(Victim)) continue;
			Victim->TakeHit(16.f * Heft, Push * (600.0 + 450.0 * Heft) + FVector(0, 0, 650), Who, true);
		}
		else if (ARBBuilding* Building = Cast<ARBBuilding>(Other))
		{
			if (FMath::Abs(Hit.ImpactNormal.Z) > 0.7) continue;
			Building->ApplyImpact(At, 60.f * Heft, 190.f, Push * 400.0, Who->Team == ERBTeam::Hero);
		}
		else if (ARBProp* Prop = Cast<ARBProp>(Other))
		{
			Prop->KnockLoose(Push * 1100.0 + FVector(0, 0, 400));
		}
		else if (UPrimitiveComponent* Comp = Hit.GetComponent())
		{
			if (!Comp->IsSimulatingPhysics()) continue;
			Comp->AddImpulse(Push * 300.0 * Heft + FVector(0, 0, 250), NAME_None, true);
		}
		Struck.Add(Other);
		++Dents;
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
		{
			Fx->Dust(At, 60.f);
			Fx->AddShake(0.25f);
			if (Struck.Num() == 1) Fx->Popup(TEXT("CLANG!"), At + FVector(0, 0, 90), FLinearColor(1.f, 0.85f, 0.2f));
		}
	}
	// Even a street light bends out of shape in the end.
	if (Dents >= 14)
	{
		Carry.Drop();
		LetGo(Push * 700.0 + FVector(0, 0, 300));
		Thing = nullptr;
	}
}
