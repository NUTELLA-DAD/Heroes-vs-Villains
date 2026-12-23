#include "RBLoose.h"
#include "Components/BoxComponent.h"
#include "RBCharacter.h"
#include "RBCombat.h"

ARBLoose::ARBLoose()
{
	PrimaryActorTick.bCanEverTick = true;
	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	SetRootComponent(Hull);
	Hull->SetNotifyRigidBodyCollision(true);
	Hull->OnComponentHit.AddDynamic(this, &ARBLoose::OnBump);
}

FVector ARBLoose::LoadExtent() const { return Hull->GetUnscaledBoxExtent(); }

void ARBLoose::TakenBy(ARBCharacter* By, RB::EHold Hold)
{
	bTaken = true;
	ThrownLeft = 0.f;
	SetLifeSpan(0.f);
	Loosen();
	Hull->SetSimulatePhysics(false);
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ARBLoose::Float()
{
	bTaken = true;
	ThrownLeft = 0.f;
	SetLifeSpan(0.f);
	Loosen();
	Hull->SetSimulatePhysics(true);
	Hull->SetEnableGravity(false);
	// It passes over people instead of shoving its owner about. Shots still hit it.
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
}

void ARBLoose::Steer(const FVector& Velocity)
{
	Hull->SetPhysicsLinearVelocity(Velocity);
	const FVector Spin = Hull->GetPhysicsAngularVelocityInDegrees();
	Hull->SetPhysicsAngularVelocityInDegrees(Spin * 0.94 + FVector(1.2, 0.8, 3.0));
}

void ARBLoose::LetGoBy(ARBCharacter* By, const FVector& Velocity)
{
	bTaken = false;
	Hull->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Hull->SetSimulatePhysics(true);
	Hull->SetEnableGravity(true);
	Hull->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Hull->SetPhysicsLinearVelocity(Velocity);
	// A spin throw is fast enough to skip clean through a wall between two frames.
	Hull->SetUseCCD(Velocity.Size() > 4000.0);
	if (Velocity.IsNearlyZero()) return;
	// Thrown things tumble end over end, except poles, which spin flat like a bat let go mid-swing.
	const FVector Axis = LoadKind() == RB::ELoad::Pole ? FVector::UpVector : FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal());
	Hull->SetPhysicsAngularVelocityInDegrees(Axis * (LoadKind() == RB::ELoad::Pole ? -520.0 : 160.0));
	ThrownBy = By;
	ThrownLeft = 4.f;
	LastVelocity = Velocity;
	SetActorTickEnabled(true);
}

void ARBLoose::GoThrough(ARBCharacter* Caster, const FVector& Velocity)
{
	if (Caster && (!ThrownBy.IsValid() || Caster->IsFoe(ThrownBy.Get()))) ThrownBy = Caster;
	ThrownLeft = 4.f;
	LastVelocity = Velocity;
	SetActorTickEnabled(true);
}

void ARBLoose::OnBump(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (ThrownLeft <= 0.f || LastVelocity.Size() < 900.0 || OtherActor == ThrownBy.Get()) return;
	ThrownLeft = 0.f;
	// A car lands about three times as hard as a trash can.
	const float Heft = 0.4f + 0.2f * LoadWeight();
	RBCombat::Blast(GetWorld(), Hit.ImpactPoint, FMath::Min(760.f, static_cast<float>(LastVelocity.Size()) * 0.11f * Heft), 200.f + 47.f * LoadWeight(), ThrownBy.Get(), LastVelocity * 0.3);
}

void ARBLoose::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ThrownLeft -= DeltaSeconds;
	LastVelocity = GetVelocity();
}
