#include "RBCombat.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBBridge.h"
#include "RBBuilding.h"
#include "RBCharacter.h"
#include "RBIce.h"
#include "RBPortal.h"
#include "RBProp.h"
#include "RBVehicle.h"
#include "RBWorldFx.h"

void RBCombat::Blast(UWorld* World, const FVector& At, float Power, float Radius, ARBCharacter* Source, const FVector& Push, bool bPeople, bool bShow)
{
	if (Source) Power *= Source->Damage();
	for (TActorIterator<ARBBuilding> It(World); It; ++It) It->ApplyImpact(At, Power, Radius, Push, Source && Source->Team == ERBTeam::Hero);
	for (TActorIterator<ARBBridge> It(World); It; ++It) It->ApplyImpact(At, Power, Radius, Push);

	for (TActorIterator<ARBIce> It(World); It; ++It) if (Power > 60.f && It->Overlaps(At, Radius * 0.7f)) It->Break(Push);

	bool bHurt = false;
	for (TActorIterator<ARBCharacter> It(World); It; ++It)
	{
		ARBCharacter* Other = *It;
		if (Other == Source || !bPeople) continue;
		const FVector Away = Other->GetActorLocation() - At;
		const float Distance = static_cast<float>(Away.Size());
		if (Distance > Radius + 60.f) continue;
		const float Falloff = 1.f - 0.6f * FMath::Min(1.f, Distance / Radius);
		const FVector Launch = Push + (Away.GetSafeNormal() + FVector(0, 0, 0.7)) * Power * 3.0 * Falloff;
		const float Before = Other->Health;
		if (!Source || Source->IsFoe(Other)) Other->TakeHit(Power * 0.35f * Falloff, Launch, Source);
		bHurt |= Other->Health < Before;
	}

	for (TActorIterator<ARBProp> It(World); It; ++It)
	{
		const FVector Away = It->GetActorLocation() - At;
		if (Power > 60.f && Away.Size2D() < Radius && FMath::Abs(Away.Z) < Radius + 300.0) It->KnockLoose(Push + (Away.GetSafeNormal() + FVector(0, 0, 0.8)) * Power * 3.0);
	}

	for (TActorIterator<ARBVehicle> It(World); It; ++It)
	{
		const FVector Away = It->GetActorLocation() - At;
		if (It->IsDriving() && Away.Size() < Radius + 150.0) It->Dent(Power, Push * 0.5 + (Away.GetSafeNormal() + FVector(0, 0, 0.5)) * Power);
	}

	TArray<FOverlapResult> Overlaps;
	World->OverlapMultiByObjectType(Overlaps, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeSphere(Radius));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		UPrimitiveComponent* Comp = Overlap.GetComponent();
		if (Comp && Comp->IsSimulatingPhysics())
		{
			Comp->AddImpulse(Push + ((Comp->GetComponentLocation() - At).GetSafeNormal() + FVector(0, 0, 0.6)) * Power * 3.0, NAME_None, true);
		}
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(World))
	{
		bShow &= bPeople;
		if (bShow) Fx->Ring(At, Radius);
		// Slams and thrown cars: one big bubble, however many people they caught.
		if (bHurt && Power >= 130.f) Fx->Smack(At + FVector(0, 0, 120), RB::EHit::Finish, Source, nullptr, Power >= 260.f ? "KA-BOOM!" : nullptr);
		// A blast close to the street breaks it. Buildings and roofs look after themselves.
		FHitResult Street;
		if (Power >= 130.f && World->LineTraceSingleByObjectType(Street, At + FVector(0, 0, 40), At - FVector(0, 0, 80), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams()) && !Cast<ARBBuilding>(Street.GetActor()) && !Cast<ARBBridge>(Street.GetActor()))
		{
			Fx->Crater(Street.ImpactPoint, Power, Radius);
		}
		if (bShow) Fx->Dust(At, FMath::Min(400.f, Radius * 0.5f));
		if (bShow) Fx->AddShake(FMath::Min(0.8f, Power / 900.f));
	}
}

int32 RBCombat::FireBeam(UWorld* World, FVector Start, FVector Dir, float Power, ARBCharacter* Source, const FLinearColor& Color)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(World);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);

	const AActor* Ignore = Source;
	// Whoever last turned the beam owns it, so a villain's own beam can be sent back at them.
	ARBCharacter* Shooter = Source;
	int32 Bounces = 0, Passes = 0;
	bool bTurned = false;
	if (Source) Power *= Source->Damage();
	Dir = Dir.GetSafeNormal();
	while (true)
	{
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Ignore);
		FHitResult Hit;
		const FVector End = Start + Dir * 9000.0;
		const bool bHit = World->SweepSingleByObjectType(Hit, Start, End, FQuat::Identity, Objects, FCollisionShape::MakeSphere(18.f), Params);
		FVector Stop = bHit ? Hit.ImpactPoint : End;

		// The beam is as wide as its sweep, so it touches a wall slightly before a portal lying on it.
		double Along = 0.0;
		const ARBPortal* Portal = Passes < 6 ? ARBPortal::FirstHit(World, Start, Dir, FVector::Dist(Start, Stop) + 45.0, Along) : nullptr;
		if (Portal)
		{
			Stop = Start + Dir * Along;
			if (Fx) Fx->BeamSegment(Start, Stop, 14.f + 8.f * Bounces, Color);
			Start = Stop;
			Portal->Bend(Start, Dir, Shooter, bTurned);
			// Nobody is hit by a beam leaving the shield they are holding up.
			Ignore = Portal->GetCaster();
			++Passes;
			continue;
		}
		if (Fx) Fx->BeamSegment(Start, Stop, 14.f + 8.f * Bounces, Color);
		if (!bHit) return Bounces;

		ARBCharacter* Struck = Cast<ARBCharacter>(Hit.GetActor());
		if (Struck && Struck->IsMirrorUp() && Bounces < RB::MaxBeamBounces)
		{
			Dir = Struck->MirrorDirection(Dir);
			Start = Struck->GetActorLocation() + FVector(0, 0, 30) + Dir * 60.0;
			Ignore = Struck;
			Shooter = Struck;
			Power = RB::BouncedBeamPower(Power);
			++Bounces;
			continue;
		}
		if (Struck)
		{
			if (!Shooter || Shooter->IsFoe(Struck)) Struck->TakeHit(Power * 0.35f, Dir * Power * 4.0, Shooter, Bounces > 0 || bTurned);
		}
		else if (ARBBuilding* Building = Cast<ARBBuilding>(Hit.GetActor()))
		{
			Building->ApplyImpact(Stop, Power, 110.f + 40.f * Bounces, Dir * 300.0, Shooter && Shooter->Team == ERBTeam::Hero);
		}
		else if (ARBProp* Prop = Cast<ARBProp>(Hit.GetActor()))
		{
			Prop->KnockLoose(Dir * Power * 12.0);
		}
		else if (ARBIce* Ice = Cast<ARBIce>(Hit.GetActor())) Ice->Break(Dir * 400.0);
		else if (ARBBridge* Bridge = Cast<ARBBridge>(Hit.GetActor()))
		{
			Bridge->ApplyImpact(Stop, Power, 110.f + 40.f * Bounces, Dir * 300.0);
		}
		else if (ARBVehicle* Car = Cast<ARBVehicle>(Hit.GetActor()); Car && Car->IsDriving())
		{
			Car->Dent(Power, Dir * Power * 4.0 + FVector(0, 0, 250));
		}
		else if (UPrimitiveComponent* Comp = Hit.GetComponent())
		{
			if (Comp->IsSimulatingPhysics()) Comp->AddImpulse(Dir * Power * 4.0, NAME_None, true);
		}
		if (Fx) Fx->Dust(Stop, 45.f, Color);
		return Bounces;
	}
}

ARBCharacter* RBCombat::NearestFoe(const ARBCharacter* From, float Range)
{
	ARBCharacter* Best = nullptr;
	double BestDistance = FMath::Square(static_cast<double>(Range));
	for (TActorIterator<ARBCharacter> It(From->GetWorld()); It; ++It)
	{
		if (It->IsOut() || !From->IsFoe(*It)) continue;
		const double Distance = FVector::DistSquared(It->GetActorLocation(), From->GetActorLocation());
		if (Distance > FMath::Square(static_cast<double>(Range) * It->Notice())) continue;
		if (Distance < BestDistance) { BestDistance = Distance; Best = *It; }
	}
	return Best;
}
