#include "RBBoss.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBGrip.h"
#include "RBPortal.h"
#include "RBWorldFx.h"
#include "Rules/RBMind.h"

ARBBoss::ARBBoss()
{
	Team = ERBTeam::Boss;
	Title = TEXT("THE LANDLORD");
	Stars = 5;
	Hardy = 3.6f;
	MassRatio = 40.f;
	BodyType = ERBBody::Oversize;
	BodySize = 4.9f;
	GetCapsuleComponent()->InitCapsuleSize(260.f, 520.f);
	GetCharacterMovement()->MaxWalkSpeed = 260.f;
	GetCharacterMovement()->RotationRate = FRotator(0, 60, 0);
}

void ARBBoss::BuildBody()
{
	using namespace RBArt;
	const FLinearColor Rust(0.62f, 0.2f, 0.14f), Steel(0.3f, 0.32f, 0.36f), Brass(0.9f, 0.65f, 0.2f);
	Body->SetRelativeLocation(FVector(0, 0, -520));

	Part(this, Body, EShape::Cube, FVector(0, 0, 560), FVector(380, 460, 340), Rust);
	Part(this, Body, EShape::Cube, FVector(196, 0, 540), FVector(20, 260, 150), Brass);
	Part(this, Body, EShape::Cylinder, FVector(-120, -140, 800), FVector(80, 80, 220), Steel);
	Part(this, Body, EShape::Cylinder, FVector(-120, 140, 800), FVector(80, 80, 180), Steel);

	// A top-hatted boiler for a head, with one furnace eye.
	Head = Pivot(this, Body, FVector(60, 0, 830));
	Part(this, Head, EShape::Sphere, FVector::ZeroVector, FVector(250, 270, 230), Steel);
	Part(this, Head, EShape::Sphere, FVector(100, 0, 15), FVector(90, 130, 80), FLinearColor(1.f, 0.35f, 0.05f));
	Part(this, Head, EShape::Cylinder, FVector(0, 0, 90), FVector(340, 340, 22), Rust * 0.5f);
	Part(this, Head, EShape::Cylinder, FVector(0, 0, 180), FVector(210, 210, 170), Rust * 0.5f);

	ArmL = Pivot(this, Body, FVector(0, -290, 680));
	ArmR = Pivot(this, Body, FVector(0, 290, 680));
	Part(this, ArmL, EShape::Cylinder, FVector(0, 0, -150), FVector(90, 90, 320), Steel);
	Part(this, ArmL, EShape::Sphere, FVector(0, 0, -340), FVector(230, 230, 230), Rust); // wrecking ball
	Part(this, ArmR, EShape::Cylinder, FVector(0, 0, -150), FVector(90, 90, 320), Steel);
	Part(this, ArmR, EShape::Cone, FVector(0, 0, -350), FVector(180, 180, 200), Brass, FRotator(180, 0, 0)); // drill
	LegL = Pivot(this, Body, FVector(0, -130, 400));
	LegR = Pivot(this, Body, FVector(0, 130, 400));
	for (USceneComponent* Leg : { LegL.Get(), LegR.Get() })
	{
		Part(this, Leg, EShape::Cylinder, FVector(0, 0, -180), FVector(120, 120, 340), Steel);
		Part(this, Leg, EShape::Cube, FVector(40, 0, -365), FVector(290, 200, 70), Rust);
	}
}

void ARBBoss::TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam)
{
	if (bBouncedBeam && CrackedLeft <= 0.f && !IsOut())
	{
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
		{
			Fx->Popup(TEXT("SHELL CRACKED! HIT IT NOW!"), GetActorLocation() + FVector(0, 0, 600), FLinearColor(0.4f, 1.f, 1.f));
			Fx->AddShake(0.6f);
		}
	}
	if (bBouncedBeam) CrackedLeft = 6.f;
	Super::TakeHit(CrackedLeft > 0.f ? Amount : Amount * 0.12f, FVector::ZeroVector, Source, bBouncedBeam);
}

void ARBBoss::OnKnockedOut(AActor* Source)
{
	Super::OnKnockedOut(Source);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->AddScore(1500, TEXT("LANDLORD EVICTED!"), GetActorLocation());
		for (int32 I = 0; I < 25; ++I)
		{
			const FVector At = GetActorLocation() + FMath::VRand() * 350.0;
			Fx->Rubble(FTransform(FRotator::ZeroRotator, At, FVector(FMath::FRandRange(0.5f, 1.6f))), FLinearColor(0.62f, 0.2f, 0.14f), FMath::VRand() * 900.0 + FVector(0, 0, 900));
		}
		Fx->Dust(GetActorLocation(), 700.f);
	}
}

void ARBBoss::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Body && !IsOut()) Body->SetRelativeLocation(FVector(0, 0, -520)); // the shared animation assumes a person-sized body
	if (IsOut()) return;
	CrackedLeft -= DeltaSeconds;
	StompIn -= DeltaSeconds;
	BeamIn -= DeltaSeconds;

	// Goes for the player unless someone else is a lot closer.
	LookIn -= DeltaSeconds;
	if (LookIn <= 0.f || !Prey.IsValid() || Prey->IsOut())
	{
		LookIn = 1.5f;
		double Best = 1e9;
		for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsOut() || !IsFoe(*It)) continue;
			const double Cost = RB::TargetCost(FVector::Dist(It->GetActorLocation(), GetActorLocation()), It->IsPlayerControlled(), *It == Prey.Get());
			if (Cost < Best) { Best = Cost; Prey = *It; }
		}
	}
	ARBCharacter* Foe = Prey.Get();
	if (!Foe) return;
	// Hurt, it stops holding back.
	const float Temper = Health < MaxHealth * 0.5f ? 0.65f : 1.f;
	GetCharacterMovement()->MaxWalkSpeed = 260.f / Temper;
	const FVector To = Foe->GetActorLocation() - GetActorLocation();

	if (BeamLeft > 0.f)
	{
		BeamLeft -= DeltaSeconds;
		BeamTick -= DeltaSeconds;
		if (BeamTick <= 0.f)
		{
			BeamTick = 0.08f;
			const FVector Eye = GetActorLocation() + GetActorForwardVector() * 290.0 + FVector(0, 0, 330);
			// The beam sweeps after its target, so anyone quick can outrun it.
			BeamAt = FMath::VInterpTo(BeamAt, Foe->GetActorLocation(), 0.08f, 3.2f);
			RBCombat::FireBeam(GetWorld(), Eye, BeamAt - Eye, 20.f, this, FLinearColor(1.f, 0.3f, 0.05f));
		}
		return;
	}
	// Picks up cars, buses and careless heroes, then throws them.
	ThrowIn -= DeltaSeconds;
	if (Grip->IsRooted()) return;
	if (Grip->IsHolding())
	{
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, To.Rotation().Yaw, 0), DeltaSeconds, 4.f));
		if (Grip->HasBat() && To.Size2D() < 900.0) Grip->Swing();
		else if (Grip->HeldFor() > 1.f) Grip->Throw(Grip->GetThing() == Foe ? GetActorForwardVector() : (To + Foe->GetVelocity() * RB::LeadTime(To.Size(), 2600.0, 0.8)).GetSafeNormal());
		return;
	}
	if (ThrowIn <= 0.f)
	{
		ThrowIn = 7.f * Temper;
		if (Grip->TakeNearest()) return;
	}
	const ARBPortal* Way = ARBPortal::Shortcut(this, Foe->GetActorLocation());
	AddMovementInput((Way ? Way->Doorstep() - GetActorLocation() : To).GetSafeNormal2D(), 1.f);
	if (BeamIn <= 0.f && To.Size() < 5000.0) { BeamIn = 9.f * Temper; BeamLeft = 2.4f; BeamAt = Foe->GetActorLocation() - To.GetSafeNormal2D() * 700.0; }
	// A stomp is only worth it with someone underfoot, and the raised foot is the warning.
	if (WarnLeft <= 0.f && StompIn <= 0.f && To.Size2D() < 1000.0)
	{
		WarnLeft = 0.55f;
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) { Fx->Popup(TEXT("!!"), GetActorLocation() + FVector(0, 0, 620), FLinearColor(1.f, 0.3f, 0.1f)); Fx->Ring(GetActorLocation() + GetActorForwardVector() * 380.0 - FVector(0, 0, 500), 620.f); }
		Swipe();
	}
	else if (WarnLeft > 0.f && (WarnLeft -= DeltaSeconds) <= 0.f)
	{
		StompIn = 3.f * Temper;
		RBCombat::Blast(GetWorld(), GetActorLocation() + GetActorForwardVector() * 380.0 - FVector(0, 0, 500), 155.f, 620.f, this);
	}
}
