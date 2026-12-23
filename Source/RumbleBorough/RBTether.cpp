#include "RBTether.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBArt.h"
#include "RBBuilding.h"
#include "RBCharacter.h"
#include "RBCombat.h"
#include "RBWorldFx.h"

ARBTether::ARBTether()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARBTether::Connect(ARBCharacter* InLineOwner, AActor* InTarget)
{
	LineOwner = InLineOwner;
	Target = InTarget;
	Line = RBArt::Part(this, GetRootComponent(), RBArt::EShape::Cylinder, FVector::ZeroVector, FVector(9, 9, 100), FLinearColor(0.8f, 0.12f, 0.2f));
}

bool ARBTether::IsWithinReach(const FVector& At, float Range) const
{
	if (!LineOwner.IsValid()) return false;
	const FVector A = LineOwner->GetActorLocation();
	const FVector B = Target.IsValid() ? Target->GetActorLocation() : A;
	return FMath::PointDistToSegment(At, A, B) < Range;
}

ARBTether* ARBTether::FindNear(const UWorld* World, const FVector& At, float Range)
{
	for (TActorIterator<ARBTether> It(World); It; ++It)
	{
		if (!It->IsSwinging() && It->IsWithinReach(At, Range)) return *It;
	}
	return nullptr;
}

bool ARBTether::TakeHold(ARBCharacter* InHolder)
{
	if (Holder.IsValid() || !LineOwner.IsValid()) return false;
	AActor* Wanted = Target.IsValid() ? Target.Get() : LineOwner.Get();
	ARBCharacter* AsCharacter = Cast<ARBCharacter>(Wanted);
	if (Wanted == InHolder || (AsCharacter && AsCharacter->MassRatio > 6.f)) return false;

	Holder = InHolder;
	Payload = Wanted;
	if (AsCharacter) AsCharacter->SetHeld(true);
	const FVector Out = Wanted->GetActorLocation() - InHolder->GetActorLocation();
	Swing = RB::FSwing();
	Swing.Angle = static_cast<float>(FMath::Atan2(Out.Y, Out.X));
	return true;
}

float ARBTether::Release(const FVector& Aim)
{
	const float Speed = Swing.ReleaseSpeed(SwingLength);
	const FVector Velocity = Aim.GetSafeNormal() * Speed + FVector(0, 0, 350);
	if (ARBCharacter* Thrown = Cast<ARBCharacter>(Payload.Get()))
	{
		Thrown->SetHeld(false);
		Thrown->Hurl(Velocity, Holder.Get());
	}
	else if (Payload.IsValid())
	{
		if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Payload->GetRootComponent())) Root->SetPhysicsLinearVelocity(Velocity);
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->Popup(FString::Printf(TEXT("SLINGSHOT x%.1f"), Speed / 1500.f), GetActorLocation() + FVector(0, 0, 250), FLinearColor(0.2f, 1.f, 0.8f));
	}
	Payload = nullptr;
	Holder = nullptr;
	Destroy();
	return Speed;
}

void ARBTether::Cut()
{
	if (ARBCharacter* Held = Cast<ARBCharacter>(Payload.Get())) Held->SetHeld(false);
	Payload = nullptr;
	Destroy();
}

void ARBTether::DrawLine(const FVector& From, const FVector& To)
{
	const FVector Along = To - From;
	if (Line && !Along.IsNearlyZero())
	{
		Line->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Along).Rotator(), (From + To) * 0.5, FVector(0.09, 0.09, Along.Size() / 100.0)));
	}
}

void ARBTether::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!LineOwner.IsValid() || LineOwner->IsOut()) { Cut(); return; }

	if (!Holder.IsValid() || !Payload.IsValid())
	{
		// Nobody is swinging: the line reels its catch in.
		IdleLeft -= DeltaSeconds;
		if (IdleLeft <= 0.f || Payload.IsValid()) { Cut(); return; }
		const FVector A = LineOwner->GetActorLocation();
		const FVector B = Target.IsValid() ? Target->GetActorLocation() : A + FVector(0, 0, 60);
		SetActorLocation(A);
		DrawLine(LineOwner->LineFrom(), B);
		ARBCharacter* Caught = Cast<ARBCharacter>(Target.Get());
		if (Caught && Caught->MassRatio < 6.f && FVector::Dist(A, B) > 380.0) Caught->AddActorWorldOffset((A - B).GetSafeNormal() * 700.0 * DeltaSeconds, true);
		return;
	}

	Swing.Step(DeltaSeconds, 5.f);
	const FVector Centre = Holder->GetActorLocation() + FVector(0, 0, 60);
	const FVector Goal = Centre + FVector(FMath::Cos(Swing.Angle), FMath::Sin(Swing.Angle), 0.12) * SwingLength;
	SetActorLocation(Centre);

	if (ARBCharacter* Held = Cast<ARBCharacter>(Payload.Get()))
	{
		FHitResult Hit;
		Held->SetActorLocation(Goal, true, &Hit);
		if (Hit.bBlockingHit)
		{
			const float Power = Swing.Omega * 28.f;
			if (ARBBuilding* Building = Cast<ARBBuilding>(Hit.GetActor())) Building->ApplyImpact(Hit.ImpactPoint, Power, 190.f, (Goal - Centre) * 1.5, Holder->Team == ERBTeam::Hero);
			ARBCharacter* Struck = Cast<ARBCharacter>(Hit.GetActor());
			if (Struck && Holder->IsFoe(Struck)) Struck->TakeHit(Swing.Omega * 5.f, (Struck->GetActorLocation() - Centre).GetSafeNormal() * Swing.Omega * 260.0, Holder.Get(), true);
			Swing.Scrub();
			Held->SetActorLocation(Goal, false);
		}
	}
	else if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Payload->GetRootComponent()))
	{
		Root->SetPhysicsLinearVelocity((Goal - Payload->GetActorLocation()) * 12.0);
		RBCombat::Blast(GetWorld(), Payload->GetActorLocation(), Swing.Omega * 4.f, 220.f, Holder.Get());
	}
	const ARBCharacter* End = Cast<ARBCharacter>(Payload.Get());
	DrawLine(Centre, End ? End->LineFrom() : Payload->GetActorLocation());
}
