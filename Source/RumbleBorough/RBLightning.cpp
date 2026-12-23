#include "RBLightning.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBTether.h"
#include "RBWeapon.h"
#include "RBWorldFx.h"

static const FLinearColor Spark(0.45f, 0.9f, 1.f);

ARBLightning::ARBLightning()
{
	Stars = 4;
	BodyType = ERBBody::Medium;
	Title = TEXT("LIGHTNING MAN");
	Blurb = TEXT("Swing the mallet, bring the storm");
	Controls = TEXT("LMB mallet combo | RMB shoot lightning, which jumps between foes | V or hold LMB large strike, calls lightning down | E mallet jump, V in the air to strike the ground below | Q knock Bulk sky-high for a slam");
	MassRatio = 1.4f;
	Look.Bulk = 1.15f;
}

void ARBLightning::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Only seen without the plain bodies: a storm electrician with spiky hair, goggles and coils round his arms.
	const FLinearColor Hair(0.03f, 0.03f, 0.05f), Copper(0.72f, 0.3f, 0.1f), Jacket(0.9f, 0.58f, 0.06f);
	for (int32 I = 0; I < 5; ++I) Part(this, Head, EShape::Cone, FVector(-6, (I - 2) * 14, 36 - FMath::Abs(I - 2) * 5), FVector(24, 24, 34), I == 3 ? FLinearColor::White : Hair, FRotator(0, 0, (I - 2) * 16));
	for (const double Side : { -1.0, 1.0 }) Part(this, Head, EShape::Cylinder, FVector(34, 14 * Side, 18), FVector(20, 20, 8), Copper, FRotator(90, 0, 0));
	Part(this, Body, EShape::Sphere, FVector(0, 0, 80), FVector(56, 72, 60), Jacket);
	for (USceneComponent* Arm : { ArmL.Get(), ArmR.Get() }) for (int32 I = 0; I < 3; ++I) Part(this, Arm, EShape::Cylinder, FVector(0, 0, -20 - I * 7), FVector(34, 34, 4), Copper);

	Weapon = NewObject<URBWeapon>(this);
	Weapon->RegisterComponent();
	Weapon->Equip(ERBWeapon::Mallet);
}

RB::EMove ARBLightning::OwnMove() const
{
	using RB::EMove;
	if (IsDodging() || !CanAct() || !Grip->IsEmpty()) return EMove::Count;
	if (Mallet.IsBusy()) return Mallet.Act != RB::FMallet::EAct::Shoot ? EMove::Upswing : bBackSwing ? EMove::MalletB : EMove::Mallet;
	if (!IsStriking()) return EMove::Count;
	// Every blow is the mallet's. Neighbours in a combo never share a clip, so they flow from side to side.
	switch (Blow().Clip)
	{
	case EMove::Cross: return EMove::MalletB;
	case EMove::Uppercut: return EMove::Upswing;
	case EMove::Kick: return Blow().bHeavy ? EMove::Upswing : EMove::MalletB;
	case EMove::Heavy: return EMove::Smash;
	default: return EMove::Mallet;
	}
}

void ARBLightning::Begin(RB::FMallet::EAct Act)
{
	// The mallet can only be in one place.
	if (!CanAct() || IsDodging() || (IsStriking() && IsWindingUp()) || !Mallet.Begin(Act)) return;
	if (Act == RB::FMallet::EAct::Shoot) { bBackSwing = !bBackSwing; FaceAim(); }
	ReplayMove(OwnMove());
}

void ARBLightning::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	const FRotator Yaw(0, GetControlRotation().Yaw, 0);
	Push = (FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * Input.Move.Y + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * Input.Move.X).GetClampedToMaxSize(1.0);
	if (Input.bSecondaryPressed) Mallet.Ask(RB::FMallet::EAct::Shoot);
	if (Input.bGrabPressed) Mallet.Ask(RB::FMallet::EAct::Leap);
	// Thrown as soon as he is able, so a knock at the wrong moment does not eat it.
	if (Mallet.Wanted == RB::FMallet::EAct::Shoot || (Mallet.Wanted == RB::FMallet::EAct::Leap && !GetCharacterMovement()->IsFalling())) Begin(Mallet.Wanted);
}

void ARBLightning::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	BoltIn -= DeltaSeconds;
	if (SeenBlows != GetBlowCount())
	{
		SeenBlows = GetBlowCount();
		// A shot that has not left yet still does.
		if (Mallet.IsBusy() && Mallet.Clock >= RB::FMallet::When(Mallet.Act)) Mallet.Stop();
		if (!Mallet.IsBusy() && OwnMove() != RB::EMove::Count) ReplayMove(OwnMove());
	}
	// Being stunned alone does not stop a swing that is on its way.
	if (IsDodging() || (!CanAct() && (IsOut() || IsHeld() || IsDowned() || IsFrozen() || !Mallet.IsSet()))) Mallet.Stop();
	switch (Mallet.Step(DeltaSeconds))
	{
	case RB::FMallet::EAct::Shoot: Shoot(); break;
	case RB::FMallet::EAct::Leap: Leap(); break;
	case RB::FMallet::EAct::Toss:
		if (Tossed.IsValid() && !Tossed->IsOut() && !Tossed->IsHeld())
		{
			Tossed->RideUpdraft(AimPoint(2500.f));
			Say(TEXT("Bulk: FOOORE!"));
		}
		Tossed = nullptr;
		break;
	default: break;
	}
}

// A zigzag that glows along its middle.
void ARBLightning::Draw(const FVector& From, const FVector& To, float Width) const
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	const FVector Along = To - From;
	if (!Fx || Along.IsNearlyZero()) return;
	FVector Side, Up;
	Along.GetSafeNormal().FindBestAxisVectors(Side, Up);
	const int32 Corners = RB::BoltCorners(Along.Size());
	const uint32 Seed = FMath::Rand(), Other = FMath::Rand();
	const double Wide = FMath::Min(70.0, Along.Size() * 0.09);
	FVector Last = From;
	for (int32 I = 1; I <= Corners; ++I)
	{
		const FVector Next = From + Along * I / Corners + (Side * RB::Stray(I, Corners, Seed) + Up * RB::Stray(I, Corners, Other) * 0.6) * Wide;
		Fx->BeamSegment(Last, Next, Width, Spark);
		Last = Next;
	}
}

void ARBLightning::Shoot()
{
	++Shots;
	FaceAim();
	FHitResult Hit;
	const FVector Chest = GetActorLocation() + FVector(0, 0, 20), At = AimPoint(6000.f, &Hit), Dir = (At - Chest).GetSafeNormal();
	const FVector From = Weapon->MalletHead();
	Draw(From, At, 13.f);
	// Shields turn it and portals carry it, like any beam. It starts at his chest, so nobody close by is behind the mallet.
	ARBCharacter* First = Cast<ARBCharacter>(Hit.GetActor());
	const float Before = First ? First->Health : 0.f;
	RBCombat::FireBeam(GetWorld(), Chest + Dir * 60.0, Dir, RB::ShotPower, this, Spark);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->Dust(From, 40.f, Spark);
		if (First && First->Health < Before) Fx->Smack(First->GetActorLocation() + FVector(0, 0, 60), First->IsOut() ? RB::EHit::Finish : RB::EHit::Heavy, this, First, "KRAK!");
	}
	if (Hit.bBlockingHit) Spread(First ? First->GetActorLocation() : At, First);
}

void ARBLightning::Spread(const FVector& From, ARBCharacter* First)
{
	TArray<ARBCharacter*> Done = { First };
	FVector Last = From;
	for (int32 Jump = 1; Jump <= RB::ArcMost; ++Jump)
	{
		ARBCharacter* Next = nullptr;
		double Best = RB::ArcReach;
		for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsOut() || !IsFoe(*It) || Done.Contains(*It)) continue;
			const double Away = FVector::Dist(It->GetActorLocation(), Last);
			if (Away >= Best) continue;
			// Not through walls. The first jump starts on whatever was hit, so check from the far end.
			FHitResult Wall;
			if (GetWorld()->LineTraceSingleByObjectType(Wall, It->GetActorLocation(), FMath::Lerp(Last, It->GetActorLocation(), 0.08), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
			Best = Away;
			Next = *It;
		}
		if (!Next) return;
		++Arcs;
		Draw(Last, Next->GetActorLocation(), 9.f);
		const FVector Way = (Next->GetActorLocation() - Last).GetSafeNormal2D();
		const float Before = Next->Health;
		Next->TakeHit(RB::ArcPower(Jump) * 0.35f * Damage(), Way * 260.0 + FVector(0, 0, 220), this);
		ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
		if (Fx && Next->Health < Before) Fx->Smack(Next->GetActorLocation() + FVector(0, 0, 60), Next->IsOut() ? RB::EHit::Finish : RB::EHit::Light, this, Next, "ZAP!");
		Last = Next->GetActorLocation();
		Done.Add(Next);
	}
}

void ARBLightning::Leap()
{
	// The swing began on the ground. Someone may have knocked him off it since, which does not matter.
	ForgetJump();
	const FVector Feet = GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight());
	LaunchCharacter(Push * RB::MalletLeapForward + FVector(0, 0, RB::MalletLeap), false, true);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->Dust(Feet, 130.f);
		Fx->Ring(Feet, 200.f);
		Fx->AddShake(0.18f);
	}
	for (int32 I = 0; I < 3; ++I) Draw(Weapon->MalletHead(), Feet + FRotator(0, I * 120.0 + FMath::FRandRange(-30.f, 30.f), 0).Vector() * 170.0, 7.f);
}

// The large strike, on the ground or from the air. Everything else is only the mallet.
void ARBLightning::OnBlowLanded(const RB::FStrike& Landed, int32 Victims)
{
	Super::OnBlowLanded(Landed, Victims);
	if (Landed.Clip != RB::EMove::Heavy || BoltIn > 0.f) return;
	BoltIn = RB::BoltRest;
	const FVector Ahead = GetActorLocation() + GetActorForwardVector() * 150.0 * GetActorScale3D().X;
	FHitResult Ground;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Ground, Ahead, Ahead - FVector(0, 0, 4000), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	CallDown(bGround ? FVector(Ground.ImpactPoint) + FVector(0, 0, 20) : Ahead);
}

void ARBLightning::CallDown(const FVector& At)
{
	++Bolts;
	const FVector Sky = At + FVector(FMath::FRandRange(-250.f, 250.f), FMath::FRandRange(-250.f, 250.f), RB::BoltHeight);
	Draw(Sky, At, 34.f);
	Draw(Sky, At, 16.f);
	// Two forks that die out in the air.
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector Fork = FMath::Lerp(Sky, At, FMath::FRandRange(0.3f, 0.6f));
		Draw(Fork, Fork + FVector(FMath::FRandRange(-420.f, 420.f), FMath::FRandRange(-420.f, 420.f), -500), 9.f);
	}
	RBCombat::Blast(GetWorld(), At, RB::BoltPower, RB::BoltRadius, this);

	// Gecko's tongue carries the charge to whoever is stuck to it, and cracks open heavy shells.
	if (const ARBTether* Line = ARBTether::FindNear(GetWorld(), At, 350.f))
	{
		ARBCharacter* Stuck = Cast<ARBCharacter>(Line->GetTarget());
		if (Stuck && IsFoe(Stuck))
		{
			Draw(At, Stuck->GetActorLocation(), 18.f);
			Stuck->TakeHit(70.f, FVector(0, 0, 700), this, true);
			Say(TEXT("LIVE WIRE!"));
		}
	}
}

void ARBLightning::PartnerMove()
{
	ARBBulk* Bulk = nullptr;
	for (TActorIterator<ARBBulk> It(GetWorld()); It; ++It) Bulk = *It;
	if (!Bulk || Bulk->IsOut() || Bulk->IsHeld() || !CanAct()) return;
	Begin(RB::FMallet::EAct::Toss);
	if (Mallet.Act == RB::FMallet::EAct::Toss) Tossed = Bulk;
}

void ARBLightning::OnKnockedOut(AActor* Source)
{
	Super::OnKnockedOut(Source);
	Mallet.Stop();
	Tossed = nullptr;
}
