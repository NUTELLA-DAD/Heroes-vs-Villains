#include "RBBullet.h"
#include "CollisionQueryParams.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "RBArt.h"
#include "RBCharacter.h"
#include "RBPortal.h"
#include "RBWorldFx.h"

ARBBullet::ARBBullet()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	InitialLifeSpan = 2.5f;
}

void ARBBullet::Fire(ARBCharacter* From, const FVector& At, const FVector& Dir, bool bRay)
{
	using namespace RBArt;
	ARBBullet* Made = From->GetWorld()->SpawnActor<ARBBullet>(At, FRotator::ZeroRotator);
	if (!Made) return;
	Made->Shooter = From;
	Made->Ignore = From;
	Made->Heading = Dir;
	if (bRay)
	{
		// A fat glowing bolt with a ring around it.
		const FLinearColor Glow(0.35f, 1.f, 0.25f);
		Made->Puff = Glow;
		Part(Made, Made->GetRootComponent(), EShape::Sphere, FVector::ZeroVector, FVector(78, 17, 17), Glow);
		Part(Made, Made->GetRootComponent(), EShape::Sphere, FVector(6, 0, 0), FVector(60, 9, 24), FLinearColor(0.9f, 1.f, 0.8f));
		Part(Made, Made->GetRootComponent(), EShape::Cylinder, FVector(-14, 0, 0), FVector(34, 34, 3), FLinearColor(0.42f, 0.1f, 0.6f), FRotator(90, 0, 0));
		Made->Face();
		return;
	}
	Part(Made, Made->GetRootComponent(), EShape::Sphere, FVector::ZeroVector, FVector(30, 13, 13), FLinearColor(1.f, 0.72f, 0.12f));
	Part(Made, Made->GetRootComponent(), EShape::Cone, FVector(-34, 0, 0), FVector(9, 9, 52), FLinearColor(1.f, 0.93f, 0.7f), FRotator(90, 0, 0));
	Made->Face();
}

void ARBBullet::Face() { SetActorRotation(Heading.Rotation()); }

void ARBBullet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);

	FVector At = GetActorLocation();
	double Left = Speed * DeltaSeconds;
	// A few turns can fall within one frame.
	for (int32 Turn = 0; Turn < 5 && Left > 0.0; ++Turn)
	{
		FCollisionQueryParams Params;
		if (Ignore.IsValid()) Params.AddIgnoredActor(Ignore.Get());
		FHitResult Hit;
		const FVector End = At + Heading * Left;
		const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, At, End, FQuat::Identity, Objects, FCollisionShape::MakeSphere(7.f), Params);
		const FVector Stop = bHit ? FVector(Hit.ImpactPoint) : End;

		ARBCharacter* Now = Shooter.Get();
		double Along = 0.0;
		if (const ARBPortal* Portal = ARBPortal::FirstHit(GetWorld(), At, Heading, FVector::Dist(At, Stop) + (bHit ? 25.0 : 0.0), Along))
		{
			Left -= Along;
			At += Heading * Along;
			Portal->Bend(At, Heading, Now, bTurned);
			Shooter = Now;
			Ignore = Portal->GetCaster();
			Face();
			continue;
		}
		if (!bHit) { At = End; break; }

		Left -= FVector::Dist(At, Stop);
		if (ARBCharacter* Struck = Cast<ARBCharacter>(Hit.GetActor()))
		{
			if (Struck->IsMirrorUp() && Struck != Now)
			{
				Heading = Struck->MirrorDirection(Heading).GetSafeNormal();
				At = Struck->GetActorLocation() + FVector(0, 0, 30) + Heading * 70.0;
				Shooter = Struck;
				Ignore = Struck;
				bTurned = true;
				Face();
				if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(At, 14.f, FLinearColor(1.f, 0.9f, 0.5f));
				continue;
			}
			// Friends are never hit; the bullet carries on past them.
			if (Now && !Now->IsFoe(Struck)) { Ignore = Struck; continue; }
			Struck->TakeHit(Damage * (Now ? Now->Damage() : 1.f), Heading * 230.0 + FVector(0, 0, 60), Now);
		}
		else if (UPrimitiveComponent* Comp = Hit.GetComponent())
		{
			if (Comp->IsSimulatingPhysics()) Comp->AddImpulse(Heading * 120.0, NAME_None, true);
		}
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(Stop, 16.f, Puff);
		Destroy();
		return;
	}
	SetActorLocation(At);
}
