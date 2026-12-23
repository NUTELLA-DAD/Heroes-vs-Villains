#include "RBHero.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Misc/PackageName.h"
#include "RBArt.h"
#include "RBBridge.h"
#include "RBBuilding.h"
#include "RBCombat.h"
#include "RBGameMode.h"
#include "RBGrip.h"
#include "RBIce.h"
#include "RBNpc.h"
#include "RBPortal.h"
#include "RBProp.h"
#include "RBTether.h"
#include "RBVehicle.h"
#include "RBWorldFx.h"
#include "Rules/RBRules.h"
#include "Rules/RBSquad.h"
#include "Rules/RBStars.h"
#include "Rules/RBView.h"

// ---------------------------------------------------------------- Shared

ARBHero::ARBHero()
{
	Team = ERBTeam::Hero;
	Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("Boom"));
	Boom->SetupAttachment(GetCapsuleComponent());
	Boom->TargetArmLength = 540.f;
	Boom->SocketOffset = FVector(0, 55, 110);
	// Look after walls in Follow instead: the built-in check jumps in and out at every lamp post and passing car.
	Boom->bDoCollisionTest = false;
	Boom->bUsePawnControlRotation = true;
	Boom->bEnableCameraLag = true;
	Boom->CameraLagSpeed = 18.f;
	Boom->CameraLagMaxDistance = 140.f;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Boom);
	Camera->SetFieldOfView(85.f);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->JumpZVelocity = 1000.f;
	// Starts, stops and turns at once, and can still be steered in the air.
	Move->MaxAcceleration = 7500.f;
	Move->GroundFriction = 11.f;
	Move->BrakingFrictionFactor = 1.f;
	Move->BrakingDecelerationWalking = 3800.f;
	Move->AirControl = 0.9f;
	Move->RotationRate = FRotator(0, 1300, 0);
	Hardy = 1.25f;
}

template <class T> T* ARBHero::Teammate() const
{
	for (TActorIterator<T> It(GetWorld()); It; ++It) return *It;
	return nullptr;
}

bool ARBHero::IsPlayed() const { return Cast<APlayerController>(GetController()) != nullptr; }

FVector ARBHero::AimDirection() const { return IsPlayed() ? GetControlRotation().Vector() : GetActorForwardVector(); }

FVector ARBHero::AimPoint(float Range, FHitResult* OutHit, bool bPeople) const
{
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	if (bPeople) Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	const FVector Dir = AimDirection();
	// Start level with the hero so nothing between the camera and the hero is picked.
	const FVector Eye = IsPlayed() ? Camera->GetComponentLocation() + Dir * FMath::Max(0.0, Dir.Dot(GetActorLocation() - Camera->GetComponentLocation())) : GetActorLocation();
	const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, Eye, Eye + Dir * Range, FQuat::Identity, Objects, FCollisionShape::MakeSphere(25.f), Params);
	if (OutHit) *OutHit = Hit;
	return bHit ? FVector(Hit.ImpactPoint) : Eye + Dir * Range;
}

ARBCharacter* ARBHero::AtCrosshair(float Range, double Cone, double Slack, TFunctionRef<bool(const ARBCharacter*)> Fits) const
{
	const FVector Eye = IsPlayed() ? Camera->GetComponentLocation() : GetActorLocation(), Way = AimDirection();
	ARBCharacter* Best = nullptr;
	double Straightest = 0.0;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsOut() || !Fits(*It) || FVector::Dist(It->GetActorLocation(), GetActorLocation()) > Range) continue;
		const FVector At = It->GetActorLocation();
		const double Straight = (At - Eye).GetSafeNormal().Dot(Way);
		// Not those between the camera and him.
		if ((At - GetActorLocation()).Dot(Way) < 0.0) continue;
		if (Straight <= Straightest || (Straight < Cone && FMath::PointDistToLine(At, Way, Eye) > Slack)) continue;
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, Eye, At + FVector(0, 0, 40), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams())) continue;
		Straightest = Straight;
		Best = *It;
	}
	return Best;
}

void ARBHero::FaceAim() { SetActorRotation(FRotator(0, AimDirection().Rotation().Yaw, 0)); }

void ARBHero::Say(const FString& Text)
{
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(Text, GetActorLocation() + FVector(0, 0, 160), FLinearColor(1.f, 0.95f, 0.8f));
}

// Light on a tap, heavy on its own button or by holding the punch button through a blow.
void ARBHero::FightWith(const FRBInput& Input, float DeltaSeconds)
{
	const FRotator Yaw(0, GetControlRotation().Yaw, 0);
	const FVector Push = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * Input.Move.Y + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * Input.Move.X;
	const FVector Towards = Push.IsNearlyZero() ? AimDirection().GetSafeNormal2D() : Push.GetSafeNormal2D();
	const bool bAloft = GetCharacterMovement()->IsFlying();

	// Shift with a direction dodges that way at once. Keeping it held, or pressing it standing still, blocks.
	if (Input.bGuardPressed && !Push.IsNearlyZero() && !bAloft) Dodge(Push);
	HoldGuard(Input.bGuard && !bAloft);
	if (IsGuarding()) FaceAim();

	// A power that lives on the punch button decides for itself when to punch.
	if (!Talent && PunchPressed(Input)) Press(false, Towards);
	if (Input.bHeavyPressed) Press(true, Towards);
	const bool bStillDown = !Talent && PunchHeld(Input);
	if (bStillDown && PunchHeldFor < 0.26f && PunchHeldFor + DeltaSeconds >= 0.26f) Press(true, Towards);
	PunchHeldFor = bStillDown ? PunchHeldFor + DeltaSeconds : 0.f;
}

// Forgiving jumps: pressing a touch early or just after running off an edge still counts, and letting go early jumps lower.
void ARBHero::JumpWith(const FRBInput& Input, float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bAir = Move->IsFalling();
	OffGround = bAir ? OffGround + DeltaSeconds : 0.f;
	JumpWanted = Input.bJumpPressed ? 0.16f : JumpWanted - DeltaSeconds;
	if (JumpWanted > 0.f && !Move->IsFlying() && (!bAir || (OffGround < 0.13f && !bRising)))
	{
		JumpWanted = 0.f;
		bRising = true;
		OffGround = 1.f;
		LaunchCharacter(FVector(0, 0, Move->JumpZVelocity), false, true);
	}
	else if (bRising)
	{
		if (Move->Velocity.Z <= 0.0 || (!bAir && OffGround == 0.f)) bRising = false;
		else if (!Input.bJump) { bRising = false; Move->Velocity.Z *= 0.5; }
	}
}

void ARBHero::OnKnockedOut(AActor* Source)
{
	// Heroes get back up.
	ReviveIn = 5.f;
	for (TWeakObjectPtr<ARBNpc>& Rider : Riders) if (Rider.IsValid()) Rider->SetSafe();
	Riders.Empty();
	Say(TEXT("DOWN! Back in 5..."));
}

bool ARBHero::GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity)
{
	const double Turn = Yaw - GetActorRotation().Yaw;
	if (!Super::GoThrough(In, Exit, Yaw, Velocity)) return false;
	if (AController* Mine = GetController())
	{
		FRotator View = Mine->GetControlRotation();
		View.Yaw += Turn;
		Mine->SetControlRotation(View);
	}
	// Jump the camera across instead of dragging it through the city. Tick turns the lag back on.
	Boom->bEnableCameraLag = false;
	CameraCut = 2;
	return true;
}

void ARBHero::HelpNearby(float DeltaSeconds)
{
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It)
	{
		if ((It->IsRunaway() || It->IsGetaway()) && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 650.0)
		{
			It->Brake(70.f * MassRatio * DeltaSeconds);
			return;
		}
	}
	for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
	{
		if (!It->IsTrapped() || FVector::Dist(It->GetActorLocation(), GetActorLocation()) > 220.0 || Riders.Num() >= 4) continue;
		HelpProgress += DeltaSeconds;
		if (HelpProgress > 0.6f)
		{
			HelpProgress = 0.f;
			It->RideOn(this, Riders.Num());
			Riders.Add(*It);
			Say(TEXT("Hold on tight!"));
		}
		return;
	}
	HelpProgress = 0.f;
}

void ARBHero::Drive(const FRBInput& Input, float DeltaSeconds)
{
	if (AController* Mine = GetController())
	{
		FRotator View = Mine->GetControlRotation();
		View.Yaw += Input.Turn.X;
		View.Pitch = RB::TurnPitch(View.Pitch, Input.Turn.Y);
		Mine->SetControlRotation(View);
	}
	if (IsOut()) return;
	if (IsHeld() && Input.bJumpPressed) Struggle(0.8f);
	if (Input.bJumpPressed) BreakIce(0.5f);
	if (CanAct() && !Grip->IsRooted())
	{
		FightWith(Input, DeltaSeconds);
		const FRotator Yaw(0, GetControlRotation().Yaw, 0);
		// Feet stay planted while a blow is thrown, and are free again straight after it lands.
		const float Free = IsStriking() ? (Blow().Cancel > 0.f && !IsWindingUp() ? 0.45f : 0.1f) : 1.f;
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), static_cast<float>(Input.Move.Y) * Free);
		AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y), static_cast<float>(Input.Move.X) * Free);
		JumpWith(Input, DeltaSeconds);
		if (Input.bHelp) HelpNearby(DeltaSeconds);
	}
	else if (!IsHeld() && Grip->IsEmpty() && !Talent && PunchPressed(Input)) Press(false, AimDirection()); // thrown as soon as they are able
	Travel(Input);
	if (Input.bLiftPressed && !IsHeld())
	{
		FString Why;
		if (!Grip->IsEmpty()) Grip->SetDown();
		else if (!Grip->TakeNearest(&Why) && !FindLoad() && !Why.IsEmpty()) Say(Why);
	}
	if (!Grip->IsEmpty())
	{
		UseLoad(Input);
		return;
	}
	if (!Talent) UsePowers(Input, DeltaSeconds);
	else if (!IsHeld() && StunTime <= 0.f) Talent->Use(Input, { AimDirection(), AimPoint(4500.f) }, DeltaSeconds);
	if (Input.bPartnerPressed) PartnerMove();
}

void ARBHero::UseLoad(const FRBInput& Input)
{
	if (!Grip->IsHolding() || !(Input.bPrimaryPressed || Input.bSecondaryPressed)) return;
	FaceAim();
	if (Grip->HasBat() && Input.bPrimaryPressed) Grip->Swing();
	else Grip->Throw(AimPoint(6000.f) - GetActorLocation());
}

void ARBHero::Companion(float DeltaSeconds)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const APawn* Leader = PC ? PC->GetPawn() : nullptr;
	if (!Leader || IsHeld() || StunTime > 0.f) return;
	if (!Grip->IsEmpty()) { Grip->SetDown(); return; }
	HoldGuard(false);
	const FVector ToLeader = Leader->GetActorLocation() - GetActorLocation();
	if (ToLeader.Size() > 4500.0)
	{
		// Catch up once the leader is back on their feet, and from behind, so nobody appears in the way of a swing.
		if (Cast<ARBCharacter>(Leader) && (Cast<ARBCharacter>(Leader)->GetCharacterMovement()->IsFalling() || Leader->GetVelocity().Size() > 1400.0)) return;
		const FVector Behind = -Leader->GetActorForwardVector() * FMath::FRandRange(180.f, 380.f) + Leader->GetActorRightVector() * FMath::FRandRange(-250.f, 250.f);
		SetActorLocation(Leader->GetActorLocation() + Behind + FVector(0, 0, 100), false, nullptr, ETeleportType::TeleportPhysics);
		return;
	}
	AssistIn -= DeltaSeconds;
	if (AssistIn <= 0.f)
	{
		AssistIn = 0.5f;
		ARBCharacter* Near = RBCombat::NearestFoe(this, 1300.f);
		Assisting = Near && ShouldAssist(Near) ? Near : nullptr;
	}
	ARBCharacter* Foe = Assisting.IsValid() && !Assisting->IsOut() ? Assisting.Get() : nullptr;
	const FVector Goal = Foe ? Foe->GetActorLocation() : Leader->GetActorLocation();
	const FVector To = Goal - GetActorLocation();
	GetCharacterMovement()->MaxWalkSpeed = RunSpeed * 0.85f;
	if (Foe && Talent && To.Size() < Talent->Reach())
	{
		SetActorRotation(FRotator(0, To.Rotation().Yaw, 0));
		Talent->Use(Talent->Think(Foe, true, DeltaSeconds), { To.GetSafeNormal(), Foe->GetActorLocation() }, DeltaSeconds);
	}
	if (To.Size2D() > (Foe ? 150.0 : 450.0)) AddMovementInput(To.GetSafeNormal2D(), 1.f);
	else if (Foe && !Foe->IsDowned()) Press(false, To);
}

// The two teammates nearest the fight join in. The rest stay close and leave it to the player.
bool ARBHero::ShouldAssist(const ARBCharacter* Foe) const
{
	const double Mine = FVector::DistSquared(Foe->GetActorLocation(), GetActorLocation());
	int32 Closer = 0;
	for (TActorIterator<ARBHero> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsPlayed() || It->IsOut()) continue;
		const bool bAlready = It->Assisting.IsValid() && !It->Assisting->IsOut();
		if (bAlready || (!Assisting.IsValid() && FVector::DistSquared(Foe->GetActorLocation(), It->GetActorLocation()) < Mine)) ++Closer;
	}
	return Closer < 2;
}

// Keeps the camera at the distance the player chose, unless a wall or ceiling is closer than that.
void ARBHero::Follow(float DeltaSeconds)
{
	const ARBPlayerController* PC = Cast<ARBPlayerController>(GetController());
	if (!PC) return;
	// It backs away from a giant and leans in on someone tiny.
	const float Scale = static_cast<float>(GetActorScale3D().X), Far = FMath::Pow(Scale, 0.75f);
	const bool bClose = bIndoors && Scale < 1.5f;
	const float Wanted = (bClose ? FMath::Min(320.f, PC->View.Distance) : PC->View.Distance) * Far;
	ShoulderUp = FMath::FInterpTo(ShoulderUp, (bClose ? 60.f : 110.f) * Far, DeltaSeconds, 5.f);
	const FVector Shoulder(0, 55.0 * Far, ShoulderUp);

	const FVector From = GetActorLocation() + FVector(0, 0, 45.0 * Scale);
	const FVector To = GetActorLocation() + GetControlRotation().RotateVector(FVector(-Wanted, 0, 0) + Shoulder);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(18.f), FCollisionQueryParams());
	double Free = FVector::Dist(From, To);
	const double Full = FMath::Max(1.0, Free);
	// People, cars and ice never get in the way of the view; only the city does.
	for (const FHitResult& Hit : Hits) if (!Cast<ARBIce>(Hit.GetActor())) Free = FMath::Min(Free, static_cast<double>(Hit.Distance));
	const float Share = static_cast<float>(FMath::Max(0.12, Free / Full));
	Nearness = RB::FollowDistance(Nearness, Share, DeltaSeconds);
	Boom->TargetArmLength = FMath::FInterpTo(Boom->TargetArmLength / FMath::Max(0.01f, LastNearness), Wanted, DeltaSeconds, 6.f) * Nearness;
	LastNearness = Nearness;

	FVector Rumble = FVector::ZeroVector;
	if (const ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		const double Now = GetWorld()->GetTimeSeconds();
		Rumble = FVector(0, RB::Rumble(Now, Fx->Shake, 0), RB::Rumble(Now, Fx->Shake, 1));
	}
	Boom->SocketOffset = Shoulder * Nearness + Rumble;
	// The view opens up a little at speed.
	ZoomOut = FMath::FInterpTo(ZoomOut, static_cast<float>(FMath::Clamp((GetVelocity().Size() - 1100.0) / 1900.0, 0.0, 1.0)), DeltaSeconds, 3.f);
	Camera->SetFieldOfView(85.f + 13.f * ZoomOut);
}

void ARBHero::Recover()
{
	bOut = false;
	Health = MaxHealth;
	Grip->Drop();
}

FString ARBHero::Condition() const
{
	return FString::Printf(TEXT("health %.0f, knocked out %s (back in %.1f s), held %s, hands %s, stunned for %.1f s"), Health, IsOut() ? TEXT("yes") : TEXT("no"), IsOut() ? ReviveIn : 0.f,
		IsHeld() ? TEXT("yes") : TEXT("no"), Grip->IsEmpty() ? TEXT("empty") : TEXT("full"), StunTime);
}

void ARBHero::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Indoors the camera comes in close, under the ceiling.
	RoomCheckIn -= DeltaSeconds;
	if (RoomCheckIn <= 0.f)
	{
		RoomCheckIn = 0.2f;
		bIndoors = false;
		for (TActorIterator<ARBBuilding> It(GetWorld()); It && !bIndoors; ++It) bIndoors = It->IsInside(GetActorLocation());
	}
	if (CameraCut > 0) --CameraCut;
	else Boom->bEnableCameraLag = true;
	if (IsOut())
	{
		ReviveIn -= DeltaSeconds;
		if (ReviveIn <= 0.f) { Recover(); Say(TEXT("Back in it!")); }
		return;
	}
	Health = FMath::Min(MaxHealth, Health + 3.f * DeltaSeconds);
	if (IsPlayed())
	{
		GetCharacterMovement()->MaxWalkSpeed = RunSpeed * Grip->SpeedFactor() * (Talent ? Talent->Pace() : 1.f) * (IsGuarding() ? 0.42f : 1.f);
		Follow(DeltaSeconds);
	}
	else
	{
		Companion(DeltaSeconds);
	}
	if (Riders.Num() > 0 && GetActorLocation().Z < 160.0 && !GetCharacterMovement()->IsFalling())
	{
		for (TWeakObjectPtr<ARBNpc>& Rider : Riders) if (Rider.IsValid()) Rider->SetSafe();
		Riders.Empty();
	}
}

// ---------------------------------------------------------------- Bulk

ARBBulk::ARBBulk()
{
	Stars = 4;
	BodyType = ERBBody::Oversize;
	Title = TEXT("BULK");
	Blurb = TEXT("The higher the drop, the harder the slam. Throws anything, even the street");
	Controls = TEXT("LMB combo | RMB super leap, hold it to leap higher, RMB again in the air to slam where you aim | R charge | E or C grab anything, or tear up the street | with something in hand: LMB baseball throw, hold RMB to spin it and let go to launch | Q ask Latch for a line");
	MassRatio = 5.f;
	RunSpeed = 640.f;
	Look.Suit = FLinearColor(0.02f, 0.16f, 0.28f);
	Look.Accent = FLinearColor(0.1f, 0.11f, 0.15f);
	Look.Skin = FLinearColor(0.85f, 0.3f, 0.06f);
	Look.Bulk = 1.9f;
}

void ARBBulk::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Only seen until his own design is imported: swept blue hair, big fists and glowing cuffs.
	const FLinearColor Hair(0.02f, 0.08f, 0.3f), Glow(0.05f, 0.85f, 1.f);
	Part(this, Head, EShape::Sphere, FVector(-8, 0, 20), FVector(78, 80, 50), Hair);
	Part(this, Head, EShape::Cone, FVector(18, 0, 38), FVector(40, 50, 36), Hair, FRotator(-35, 0, 0));
	for (USceneComponent* Arm : { ArmL.Get(), ArmR.Get() })
	{
		Part(this, Arm, EShape::Sphere, FVector(0, 0, -54), FVector(60, 60, 60), Look.Suit);
		Part(this, Arm, EShape::Cylinder, FVector(0, 0, -30), FVector(64, 64, 20), Look.Accent);
		Part(this, Arm, EShape::Cube, FVector(30, 0, -30), FVector(8, 24, 8), Glow);
	}
}

void ARBBulk::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	const bool bAir = GetCharacterMovement()->IsFalling();
	if (Input.bSecondaryPressed)
	{
		if (bAir) Slam();
		else if (CanAct()) Crouched = 0.f;
	}
	if (Crouched >= 0.f)
	{
		Crouched += DeltaSeconds;
		if (bAir || !CanAct()) Crouched = -1.f;
		else if (!Input.bSecondary)
		{
			LaunchCharacter(AimDirection().GetSafeNormal2D() * 700.0 + FVector(0, 0, RB::LeapSpeed(Crouched)), true, true);
			if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
			{
				Fx->Dust(GetActorLocation() - FVector(0, 0, 70), 150.f);
				Fx->AddShake(0.15f + 0.25f * RB::LeapCharge(Crouched));
			}
			Crouched = -1.f;
		}
	}
	if (Input.bGrabPressed && !Tether.IsValid())
	{
		ARBTether* Line = ARBTether::FindNear(GetWorld(), GetActorLocation(), 420.f);
		if (Line && Line->TakeHold(this)) { Tether = Line; Say(TEXT("Round and round!")); }
		else if (!Grip->TakeNearest()) FindLoad();
	}
	bArmsUp = Tether.IsValid();
	if (Input.bGrabReleased)
	{
		FaceAim();
		if (Tether.IsValid()) Tether->Release(AimDirection());
		Tether = nullptr;
	}
	if (Input.bCommandPressed && ChargeLeft <= 0.f && ChargeIn <= 0.f && !bAir && CanAct() && !Tether.IsValid())
	{
		ChargeLeft = RB::ChargeLasts;
		ChargeIn = RB::ChargeLasts + RB::ChargeRest;
		NextHit = Blocked = 0.f;
		Crouched = -1.f;
		FaceAim();
		Say(TEXT("COMING THROUGH!"));
	}
}

// Straight down is quickest, but he drifts towards whatever is being looked at.
void ARBBulk::Slam()
{
	bSlamming = true;
	const FVector To = AimPoint(6000.f) - GetActorLocation();
	const double Seconds = FMath::Max(0.12, -To.Z / RB::SlamSpeed);
	const FVector Drift = To.Z < -150.0 ? FVector(To.X, To.Y, 0) / Seconds : GetVelocity() * FVector(0.5, 0.5, 0);
	LaunchCharacter(Drift.GetClampedToMaxSize(2400.0) + FVector(0, 0, -RB::SlamSpeed), true, true);
}

void ARBBulk::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ChargeIn -= DeltaSeconds;
	// Sinks down gathering himself for a big leap. A quick tap does not break his stride.
	Coil = Crouched >= 0.f ? FMath::Min(1.f, Crouched / 0.25f) : -1.f;
	if (Crouched > 0.12f) GetCharacterMovement()->MaxWalkSpeed = 0.f;
	if (ChargeLeft > 0.f) Charge(DeltaSeconds);
}

// Head down and straight on, through people, cars and walls, steered by looking.
void ARBBulk::Charge(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	ChargeLeft -= DeltaSeconds;
	if (!CanAct() || !IsPlayed() || !Grip->IsEmpty()) { ChargeLeft = 0.f; return; }
	const FVector Now = GetActorForwardVector(), Want = AimDirection().GetSafeNormal2D();
	const FVector Way = FMath::VInterpNormalRotationTo(Now, Want, DeltaSeconds, 110.f).GetSafeNormal2D();
	// Stopped dead for a moment, there is something here even he can not get through.
	Blocked = GetVelocity().Size2D() < 300.0 ? Blocked + DeltaSeconds : 0.f;
	NextHit -= DeltaSeconds;
	if (NextHit <= 0.f)
	{
		NextHit = 0.12f;
		RBCombat::Blast(GetWorld(), GetActorLocation() + Way * 120.0 + FVector(0, 0, 45), RB::ChargePower, 190.f, this, Way * 900.0, true, false);
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
		{
			Fx->Dust(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() - 15.0), 80.f);
			Fx->AddShake(0.05f);
		}
	}
	if (Blocked > 0.5f) { ChargeLeft = 0.f; return; }
	SetActorRotation(FRotator(0, Way.Rotation().Yaw, 0));
	Move->MaxWalkSpeed = RB::ChargeSpeed;
	Move->Velocity = FVector(Way.X * RB::ChargeSpeed, Way.Y * RB::ChargeSpeed, Move->Velocity.Z);
}

void ARBBulk::UseLoad(const FRBInput& Input)
{
	Crouched = -1.f;
	if (Grip->IsSpinning())
	{
		if (!Input.bSecondary) Grip->Fling(AimPoint(6000.f));
		return;
	}
	// Someone being rescued is not a baseball.
	const bool bThrowable = Grip->IsHolding() && !Grip->IsCradling();
	if (bThrowable && Input.bSecondaryPressed) Grip->Spin();
	else if (bThrowable && Input.bPrimaryPressed && !Grip->HasBat())
	{
		FaceAim();
		Grip->Pitch(AimPoint(6000.f));
	}
	else Super::UseLoad(Input);
}

// Nothing to throw, so he makes something: a slab of whatever he is standing on, as long as it is the ground.
bool ARBBulk::FindLoad()
{
	if (!CanAct() || !Grip->IsEmpty() || GetCharacterMovement()->IsFalling()) return false;
	const FVector Ahead = GetActorLocation() + GetActorForwardVector() * 170.0;
	FHitResult Ground;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (!GetWorld()->LineTraceSingleByObjectType(Ground, Ahead, Ahead - FVector(0, 0, 160), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return false;
	if (Ground.ImpactNormal.Z < 0.9 || Cast<ARBBuilding>(Ground.GetActor()) || Cast<ARBBridge>(Ground.GetActor())) return false;
	const FVector At = Ground.ImpactPoint;
	ARBProp* Slab = GetWorld()->SpawnActor<ARBProp>(At - FVector(0, 0, 50), FRotator(0, GetActorRotation().Yaw, 0));
	if (!Slab) return false;
	// Pavements stand a step above the road and are paler.
	Slab->Assemble(ERBProp::Slab, At.Z > 6.0 ? FLinearColor(0.62f, 0.57f, 0.5f) : FLinearColor(0.12f, 0.125f, 0.16f));
	if (!Grip->Take(Slab)) { Slab->Destroy(); return false; }
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->Crater(At, 240.f, 280.f);
		Fx->AddShake(0.3f);
	}
	Say(TEXT("This'll do!"));
	return true;
}

void ARBBulk::Companion(float DeltaSeconds)
{
	Crouched = -1.f;
	// Someone else was picked in the middle of a spin.
	if (Grip->IsSpinning()) { Grip->Fling(GetActorLocation() + GetActorForwardVector() * 2500.0); return; }
	Super::Companion(DeltaSeconds);
}

void ARBBulk::SwingLine(ARBTether* Line) { Tether = Line; }

void ARBBulk::PartnerMove()
{
	// Latch hooks the nearest foe if there is one, otherwise she offers herself as the payload.
	ARBLatch* Latch = Teammate<ARBLatch>();
	if (!Latch || Latch->IsOut() || Tether.IsValid()) return;
	Latch->SetActorLocation(GetActorLocation() + GetActorRightVector() * 220.0 + FVector(0, 0, 40), false, nullptr, ETeleportType::TeleportPhysics);
	ARBCharacter* Foe = RBCombat::NearestFoe(this, 1600.f);
	Latch->FireLine(Foe && Foe->MassRatio < 6.f ? Foe : nullptr);
	Say(TEXT("Latch: line's yours! (hold E)"));
}

void ARBBulk::RideUpdraft(const FVector& Target)
{
	SetActorLocation(Target + FVector(0, 0, 2400), false, nullptr, ETeleportType::TeleportPhysics);
	bSlamming = true;
	LaunchCharacter(FVector(0, 0, -1500), true, true);
}

void ARBBulk::OnHeavyLanding(float FallHeight)
{
	if (!bSlamming && FallHeight < 500.f) return;
	const RB::FSlam Quake = RB::SlamFromFall(bSlamming ? RB::SlamPower : RB::DropPower, MassRatio, FallHeight);
	bSlamming = false;
	RBCombat::Blast(GetWorld(), GetActorLocation() - FVector(0, 0, 80), Quake.Power, Quake.Radius, this);
	Say(FString::Printf(TEXT("KRA-DOOM x%.1f"), Quake.Multiplier));
}

// ---------------------------------------------------------------- Latch

ARBLatch::ARBLatch()
{
	Stars = 2;
	BodyType = ERBBody::Small;
	Title = TEXT("LATCH");
	Blurb = TEXT("Hook anything, swing from everything");
	Controls = TEXT("LMB combo | hold RMB to swing, let go to fly, hold again to catch the next one | Space jump off higher | E hook a person or car | Q have Bulk spin you, Space to let go");
	RunSpeed = 900.f;
	Look.Suit = FLinearColor(0.08f, 0.5f, 0.45f);
	Look.Accent = FLinearColor(0.95f, 0.92f, 0.3f);
	Look.Skin = FLinearColor(0.5f, 0.3f, 0.18f);
	Look.Bulk = 0.9f;
}

void ARBLatch::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Courier cap worn backwards, goggles, and a cable drum on her back.
	Part(this, Head, EShape::Sphere, FVector(-6, 0, 14), FVector(74, 78, 56), Look.Accent);
	Part(this, Head, EShape::Cylinder, FVector(-40, 0, 14), FVector(44, 48, 5), Look.Accent);
	Part(this, Head, EShape::Cube, FVector(30, 0, 17), FVector(12, 60, 16), FLinearColor(0.12f, 0.14f, 0.2f));
	Part(this, Body, EShape::Cylinder, FVector(-34, 0, 84), FVector(58, 58, 24), FLinearColor(0.2f, 0.22f, 0.28f), FRotator(0, 0, 90));
	Part(this, Body, EShape::Cylinder, FVector(-34, 0, 84), FVector(36, 36, 34), FLinearColor(0.1f, 0.95f, 0.75f), FRotator(0, 0, 90));
	Cable = Part(this, Body, EShape::Cylinder, FVector::ZeroVector, FVector(1.0), FLinearColor(0.1f, 0.95f, 0.75f));
	Cable->SetVisibility(false);
}

ARBTether* ARBLatch::FireLine(AActor* Target)
{
	if (Tether.IsValid()) Tether->Cut();
	LetGo(false);
	ARBTether* Made = GetWorld()->SpawnActor<ARBTether>(GetActorLocation(), FRotator::ZeroRotator);
	Made->Connect(this, Target);
	Tether = Made;
	Swipe();
	return Made;
}

void ARBLatch::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	if (IsHeld())
	{
		LetGo(false);
		Cable->SetVisibility(false);
		// Being spun by Bulk: choose the moment to let go.
		if (Input.bJumpPressed && Tether.IsValid()) { Tether->Release(AimDirection()); Tether = nullptr; }
		return;
	}
	if (Input.bGrabPressed && !bHooked)
	{
		FHitResult Hit;
		AimPoint(3200.f, &Hit);
		AActor* Target = Hit.GetActor();
		if (Cast<ARBCharacter>(Target) || Cast<ARBVehicle>(Target)) FireLine(Target);
		else Say(TEXT("Nothing to hook"));
	}
	Swing(Input, DeltaSeconds);
	Cable->SetVisibility(bHooked);
}

bool ARBLatch::FindHook(const FVector& Ahead, FVector& OutHook) const
{
	auto Plain = [](const FVector& V) { return RB::FVec3{ V.X, V.Y, V.Z }; };
	const FVector From = GetActorLocation() + FVector(0, 0, 60), Aim = AimDirection();
	const RB::FVec3 Way = Plain(Ahead), View = Plain(Aim);
	double Best = 0.0;
	auto Try = [&](const FVector& Dir)
	{
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Dir * RB::FLine::Longest, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return;
		const double Score = RB::HookScore(Plain(FVector(Hit.ImpactPoint) - From), Way, View);
		if (Score > Best) { Best = Score; OutHook = Hit.ImpactPoint; }
	};
	Try(Aim);
	// The steepest one is for someone standing right up against a wall.
	for (const double Climb : { 22.0, 34.0, 46.0, 58.0, 70.0, 86.0 })
	{
		for (const double Side : { 0.0, 14.0, -14.0, 28.0, -28.0, 45.0, -45.0, 65.0, -65.0 }) Try(FRotator(Climb, Ahead.Rotation().Yaw + Side, 0).Vector());
	}
	return Best > 0.0;
}

void ARBLatch::Hang(const FVector& At)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Hook = At;
	bHooked = true;
	LineOut = 0.f;
	double Ground = At.Z - RB::FLine::Longest;
	FHitResult Floor;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	const FVector Under = (GetActorLocation() + At) * 0.5;
	if (GetWorld()->LineTraceSingleByObjectType(Floor, Under, Under - FVector(0, 0, 6000), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Ground = Floor.ImpactPoint.Z;

	// Someone standing still gets a running start, so a swing from the pavement goes somewhere.
	FVector Start = Move->Velocity;
	const FVector Ahead = AimDirection().GetSafeNormal2D();
	if (!Move->IsFalling()) { SetActorLocation(GetActorLocation() + FVector(0, 0, 25), true); Start.Z = 480.0; }
	if (Start.Dot(Ahead) < 650.0) Start += Ahead * (650.0 - Start.Dot(Ahead));

	// Hooks on a wall beside the street pull towards the middle of it, or every swing would end against the wall.
	const FVector To = At - GetActorLocation(), Aside(-Ahead.Y, Ahead.X, 0);
	const FVector Pivot = At - Aside * (To.Dot(Aside) * 0.6);
	const FVector Here = GetActorLocation();
	Line.Attach({ Pivot.X, Pivot.Y, Pivot.Z }, { Here.X, Here.Y, Here.Z }, { Start.X, Start.Y, Start.Z }, Ground);
	Move->SetMovementMode(MOVE_Falling);
	Move->GravityScale = 0.f;
	Move->AirControl = 0.f;
	Asked = FVector(Line.Velocity.X, Line.Velocity.Y, Line.Velocity.Z);
	Move->Velocity = Asked;
}

void ARBLatch::LetGo(bool bJump)
{
	if (!bHooked) return;
	bHooked = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const ARBCharacter* Usual = GetClass()->GetDefaultObject<ARBCharacter>();
	Move->GravityScale = Usual->GetCharacterMovement()->GravityScale;
	Move->AirControl = Usual->GetCharacterMovement()->AirControl;
	if (IsHeld()) return;
	// No higher than a little above the hook, where the next one can still be found.
	const double Rise = FMath::Max(bJump ? 450.0 : 250.0, Hook.Z - GetActorLocation().Z + (bJump ? 500.0 : 250.0));
	const RB::FVec3 V = RB::FLine::Level(Line.Release(bJump), Rise, FMath::Abs(Move->GetGravityZ()));
	// At the top of a short, fast swing the line can already be pulling back. Carry on the way they were really going.
	const FVector Real = Move->Velocity;
	const bool bBack = Real.X * V.X + Real.Y * V.Y < 0.0;
	Move->Velocity = FVector(bBack ? Real.X : V.X, bBack ? Real.Y : V.Y, V.Z);
}

void ARBLatch::Swing(const FRBInput& Input, float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	SearchIn -= DeltaSeconds;
	SlipPastProps();
	const FRotator Yaw(0, GetControlRotation().Yaw, 0);
	const FVector Fore = FRotationMatrix(Yaw).GetUnitAxis(EAxis::X), Side = FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y);
	if (bHooked && (!Input.bSecondary || Input.bJumpPressed || !CanAct())) { LetGo(Input.bJumpPressed); SearchIn = Input.bJumpPressed ? 0.25f : 0.f; }
	if (!bHooked)
	{
		// Above the rooftops there is nothing to catch, so holding on drops them back between the buildings sooner.
		if (Input.bSecondary && CanAct() && Move->IsFalling() && Move->Velocity.Z < 0.0 && Move->Velocity.Z > -2200.0) Move->Velocity.Z -= 1400.0 * DeltaSeconds;
		// Held down, it keeps looking, so the next building is caught the moment it comes into reach.
		if (!Input.bSecondary || SearchIn > 0.f || !CanAct()) return;
		FVector At;
		if (FindHook(Fore, At)) Hang(At);
		else
		{
			SearchIn = 0.08f;
			if (Input.Move.Y > 0.3 && Vault(Fore)) return;
			if (Input.bSecondaryPressed) Say(TEXT("Nothing high enough to swing from"));
			return;
		}
	}
	// If something was in the way last frame, carry on with the speed that is left.
	const FVector Now = Move->Velocity;
	if (FVector::Dist(Now, Asked) > 120.0) Line.Velocity = { Now.X, Now.Y, Now.Z };
	const FVector Push = (Fore * FMath::Max(0.35, Input.Move.Y) + Side * Input.Move.X * 0.8).GetClampedToMaxSize(1.0);
	const FVector Here = GetActorLocation();
	// Held back by a wall or the street, the line must not reel in without them, or it would yank them along to catch up.
	Line.Length = FMath::Max(Line.Length, FVector::Dist(Here, FVector(Line.Pivot.X, Line.Pivot.Y, Line.Pivot.Z)));
	// After a stutter, swing on as if it had been an ordinary frame, or the line would haul them back.
	const float Beat = FMath::Clamp(DeltaSeconds, 0.001f, 0.04f);
	const RB::FVec3 Next = Line.Step({ Here.X, Here.Y, Here.Z }, { Push.X, Push.Y, 0 }, Beat);
	Asked = ((FVector(Next.X, Next.Y, Next.Z) - Here) / Beat).GetClampedToMaxSize(RB::FLine::TopSpeed);
	// Skim along the street and run up walls, instead of stopping dead against them.
	FHitResult Block;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	// Slimmer than the body, or pressed against a wall the sweep would start inside it and see nothing.
	const float Slim = GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.8f;
	auto Meets = [&](const FVector& Way) { return GetWorld()->SweepSingleByObjectType(Block, Here, Here + Way, FQuat::Identity, Solid, FCollisionShape::MakeSphere(Slim), Params) && !Block.bStartPenetrating; };
	// Going straight up a wall no longer runs into it, so also feel for one just ahead.
	bool bMet = Meets(Asked * 0.12);
	if (!bMet && Meets(Fore * 90.0) && FMath::Abs(Block.ImpactNormal.Z) < 0.5) { bMet = true; Asked += Fore * FMath::Max(0.0, 120.0 - Asked.Dot(Fore)); }
	if (bMet)
	{
		const double Into = -Asked.Dot(Block.ImpactNormal);
		if (Into > 0.0)
		{
			const bool bWall = FMath::Abs(Block.ImpactNormal.Z) < 0.5;
			const FVector Along = Asked + Block.ImpactNormal * Into + (bWall ? FVector(0, 0, Into * 0.7) : FVector::ZeroVector);
			// Never faster than before, or a glance off a ledge could turn a climb into a shot backwards.
			const double Before = Asked.Size2D();
			Asked = (Along * 1.1).GetClampedToMaxSize(Asked.Size());
			// Enough to get up a wall, not enough to be fired over the rooftops.
			if (bWall) Asked.Z = FMath::Min(Asked.Z, 1400.0);
			if (bWall && -Fore.Dot(Block.ImpactNormal) > 0.6)
			{
				// Facing the wall, keep climbing for as long as the line is held, so there is always a way over it.
				Asked.Z = FMath::Max(Asked.Z, 1200.0);
				// Still some way off, close in on it smoothly.
				const FVector In = -Block.ImpactNormal.GetSafeNormal2D();
				const double Gap = Block.Distance;
				Asked += In * FMath::Min(Into, Gap * 6.0);
				// Only up against the wall can it be told whether it ends here. Look straight at it, so a corner is not taken for the top.
				const bool bClose = Gap < 150.0;
				FHitResult Edge;
				const FVector Over = Here + FVector(0, 0, 170);
				const bool bTop = bClose && !GetWorld()->SweepSingleByObjectType(Edge, Over, Over + In * (Gap + 260.0), FQuat::Identity, Solid, FCollisionShape::MakeSphere(Slim), Params);
				if (bTop || (bClose && Here.Z > Line.Pivot.Z - 260.0))
				{
					// Over the edge of the roof, or as high as this hook goes: hop off, and catch the next one from up there.
					LetGo(false);
					Move->Velocity = Fore * (bTop ? FMath::Clamp(Before, 750.0, 1800.0) : 150.0) + FVector(0, 0, bTop ? 900.0 : 1250.0);
					SearchIn = bTop ? 0.45f : 0.12f;
					return;
				}
			}
			Line.Velocity = { Asked.X, Asked.Y, Asked.Z };
		}
	}
	Move->Velocity = Asked;
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, Asked.Rotation().Yaw, 0), DeltaSeconds, 9.f));
	// Past the top of the arc there is nothing left to gain, so the line lets go by itself.
	const FVector FromPivot = Here - FVector(Line.Pivot.X, Line.Pivot.Y, Line.Pivot.Z);
	const double Past = FromPivot.Dot(Fore);
	// Well up the far side is far enough too: from there the line would only pull them back.
	const bool bSpent = Asked.Z > 0.0 && FromPivot.Z > -0.6 * FromPivot.Size();
	if (Past > 0.0 && (FromPivot.Z > -150.0 || bSpent)) { LetGo(false); SearchIn = 0.3f; return; }
	LineOut = FMath::Min(1.f, LineOut + DeltaSeconds / 0.09f);
	DrawCable();
}

bool ARBLatch::Vault(const FVector& Fore)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Here = GetActorLocation();
	const FCollisionShape Ball = FCollisionShape::MakeSphere(GetCapsuleComponent()->GetScaledCapsuleRadius() * 0.8f);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	auto Meets = [&](FHitResult& Hit, const FVector& From, const FVector& To) { return GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Solid, Ball, Params); };
	FHitResult Wall;
	if (!Meets(Wall, Here, Here + Fore * 80.0) || Wall.bStartPenetrating || FMath::Abs(Wall.ImpactNormal.Z) > 0.5) return false;
	const FVector In = -Wall.ImpactNormal.GetSafeNormal2D();
	if (Fore.Dot(In) < 0.4) return false;
	for (double Up = 20.0; Up <= 420.0; Up += 40.0)
	{
		FHitResult Hit;
		const FVector Over = Here + FVector(0, 0, Up);
		if (Meets(Hit, Here, Over)) return false; // a ceiling
		if (Meets(Hit, Over, Over + In * (Wall.Distance + 120.0))) continue;
		// Just enough to bring the feet over the top.
		const double Needed = FMath::Sqrt(2.0 * FMath::Abs(Move->GetGravityZ()) * (Up + 90.0));
		Move->SetMovementMode(MOVE_Falling);
		Move->Velocity = In * 550.0 + FVector(0, 0, FMath::Max(Move->Velocity.Z, Needed));
		return true;
	}
	return false;
}

void ARBLatch::SlipPastProps()
{
	UCapsuleComponent* Hull = GetCapsuleComponent();
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const FVector Here = GetActorLocation();
	for (int32 I = Passing.Num() - 1; I >= 0; --I)
	{
		AActor* Prop = Passing[I].Get();
		// Solid again once they are clear of it.
		if (Prop && (Move->IsFalling() || FVector::Dist2D(Prop->GetActorLocation(), Here) < 260.0)) continue;
		if (Prop) Hull->IgnoreActorWhenMoving(Prop, false);
		Passing.RemoveAt(I);
	}
	if (!Move->IsFalling() || Move->Velocity.Size() < 900.0) return;
	TArray<FHitResult> Hits;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	FCollisionObjectQueryParams Kinds(ECC_WorldDynamic);
	Kinds.AddObjectTypesToQuery(ECC_PhysicsBody);
	Kinds.AddObjectTypesToQuery(ECC_Pawn);
	GetWorld()->SweepMultiByObjectType(Hits, Here, Here + Move->Velocity * 0.15, FQuat::Identity, Kinds, FCollisionShape::MakeSphere(100.f), Params);
	for (const FHitResult& Hit : Hits)
	{
		AActor* Prop = Hit.GetActor();
		const ARBCharacter* Who = Cast<ARBCharacter>(Prop);
		// Foes, cars and buildings still get in the way.
		if (!(Cast<ARBProp>(Prop) || (Who && !IsFoe(Who))) || Passing.Contains(Prop)) continue;
		Hull->IgnoreActorWhenMoving(Prop, true);
		Passing.Add(Prop);
	}
}

void ARBLatch::DrawCable()
{
	FVector Hand, Along;
	GetFist(Hand, Along);
	const FVector End = Hand + (Hook - Hand) * LineOut;
	Cable->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Hook - Hand).Rotator(), (End + Hand) * 0.5, FVector(0.06, 0.06, FVector::Dist(End, Hand) / 100.0)));
}

void ARBLatch::Companion(float DeltaSeconds)
{
	LetGo(false);
	Cable->SetVisibility(false);
	Super::Companion(DeltaSeconds);
}

void ARBLatch::OnKnockedOut(AActor* Source)
{
	LetGo(false);
	Super::OnKnockedOut(Source);
}

bool ARBLatch::GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity)
{
	LetGo(false);
	return Super::GoThrough(In, Exit, Yaw, Velocity);
}

void ARBLatch::PartnerMove()
{
	ARBBulk* Bulk = Teammate<ARBBulk>();
	if (!Bulk || Bulk->IsOut() || IsHeld()) return;
	Bulk->SetActorLocation(GetActorLocation() - GetActorRightVector() * 240.0 + FVector(0, 0, 40), false, nullptr, ETeleportType::TeleportPhysics);
	ARBTether* Rope = FireLine(nullptr);
	if (Rope->TakeHold(Bulk)) Bulk->SwingLine(Rope);
	Say(TEXT("Bulk: hang on! (Space to let go)"));
}

// ---------------------------------------------------------------- Captain Eagle (Hero1)

ARBHero1::ARBHero1()
{
	Stars = 3;
	BodyType = ERBBody::Medium;
	Title = TEXT("CAPTAIN EAGLE");
	Blurb = TEXT("Point, and the police attack or hold. Hold R to rally them");
	Controls = TEXT("LMB combo | hold RMB to raise the shield | E throw it and it bounces between villains, or dive with it in the air | R send police where you aim | hold R to rally them to you | Q call Kite's beam");
	MassRatio = 1.3f;
	Look.Suit = FLinearColor(0.42f, 0.14f, 0.45f);
	Look.Accent = FLinearColor(0.95f, 0.78f, 0.5f);
	Look.Skin = FLinearColor(0.36f, 0.21f, 0.14f);
	Look.Bulk = 1.15f;
}

void ARBHero1::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// A shield, on his back until it is needed. It hangs from the capsule so it shows on any body.
	Mirror = Pivot(this, GetCapsuleComponent(), FVector::ZeroVector);
	const TCHAR* Finished = TEXT("/Game/Custom/Hero1_Shield");
	if (UStaticMesh* Star = FPackageName::DoesPackageExist(Finished) ? LoadObject<UStaticMesh>(nullptr, *(FString(Finished) + TEXT(".Hero1_Shield"))) : nullptr)
	{
		// The finished one is a star, and faces Unreal's +Y like the designs do.
		UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(this);
		Made->SetupAttachment(Mirror);
		Made->SetStaticMesh(Star);
		Made->SetCollisionProfileName(TEXT("NoCollision"));
		Made->SetRelativeRotation(FRotator(0, -90, 0));
		Made->RegisterComponent();
		OnBack = 32.f;
		return;
	}
	Part(this, Mirror, EShape::Cube, FVector(0, 0, 0), FVector(8, 92, 122), FLinearColor(0.02f, 0.07f, 0.4f));
	Part(this, Mirror, EShape::Cube, FVector(3, 0, 0), FVector(8, 78, 108), FLinearColor(0.75f, 0.9f, 1.f));
	Part(this, Mirror, EShape::Cube, FVector(6, 0, 0), FVector(6, 24, 108), FLinearColor(0.02f, 0.13f, 0.72f));
	Part(this, Mirror, EShape::Sphere, FVector(8, 0, 0), FVector(18, 40, 40), FLinearColor(1.f, 0.7f, 0.12f));
}

FVector ARBHero1::MirrorDirection(const FVector& Incoming) const
{
	if (IsPlayed())
	{
		const FVector From = GetActorLocation() + FVector(0, 0, 30);
		return (AimPoint(9000.f) - From).GetSafeNormal();
	}
	if (const ARBCharacter* Foe = RBCombat::NearestFoe(this, 5000.f)) return (Foe->GetActorLocation() - GetActorLocation()).GetSafeNormal();
	return GetActorForwardVector();
}

void ARBHero1::TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam)
{
	const bool bBlocked = IsMirrorUp();
	Super::TakeHit(bBlocked ? Amount * 0.2f : Amount, bBlocked ? Launch * 0.1 : Launch, Source, bBouncedBeam);
}

void ARBHero1::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Mirror) return;
	if (Flight.bOut) FlyMirror(DeltaSeconds);
	else
	{
		// Swings round his left side between back and front.
		Raised = FMath::FInterpTo(Raised, IsMirrorUp() ? 1.f : 0.f, DeltaSeconds, 16.f);
		const FRotator Around(0, -180.0 * (1.0 - Raised), 0);
		Mirror->SetRelativeLocation(Around.Vector() * FMath::Lerp(static_cast<double>(OnBack), 64.0, static_cast<double>(Raised)) + FVector(0, 0, 6));
		Mirror->SetRelativeRotation(Around);
	}
	if (bDiving && !GetCharacterMovement()->IsFalling()) bDiving = false;
	if (Flag)
	{
		FlagLeft -= DeltaSeconds;
		if (FlagLeft <= 0.f) { RBArt::Discard(Flag); Flag = nullptr; }
	}
}

void ARBHero1::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	AssistLeft -= DeltaSeconds;
	bMirror = !Flight.bOut && (Input.bSecondary || IsGuarding());
	if (bMirror) { FaceAim(); GetCharacterMovement()->MaxWalkSpeed = 340.f; }
	if (Input.bGrabPressed && GetCharacterMovement()->IsFalling()) Dive();
	else if (Input.bGrabPressed) ThrowMirror();
	// A tap points, so it counts when the button comes up. Held, it rallies instead.
	RallyIn -= DeltaSeconds;
	if (Input.bCommandPressed) CommandHeld = 0.0001f;
	else if (CommandHeld > 0.f)
	{
		if (!Input.bCommand) { CommandHeld = 0.f; PointWhereAiming(); }
		else if ((CommandHeld += DeltaSeconds) >= RB::RallyHold) { CommandHeld = 0.f; Rally(); }
	}
}

void ARBHero1::Dive()
{
	if (bDiving || Flight.bOut || !CanAct()) return;
	bDiving = true;
	FaceAim();
	FVector Dir = AimDirection();
	// Always down, however high he is looking.
	Dir.Z = FMath::Min(Dir.Z, -0.45);
	LaunchCharacter(Dir.GetSafeNormal() * 2600.0, true, true);
	Say(TEXT("EAGLE DIVE!"));
}

void ARBHero1::OnHeavyLanding(float FallHeight)
{
	if (!bDiving) return;
	bDiving = false;
	RBCombat::Blast(GetWorld(), GetActorLocation() - FVector(0, 0, 60), 70.f, 280.f, this);
}

void ARBHero1::ThrowMirror(ARBCharacter* Foe)
{
	if (!CanAct() || !Flight.Throw()) return;
	Smacked.Reset();
	if (IsPlayed()) FaceAim();
	Swipe();
	FlyTo = Foe;
	if (!Foe)
	{
		// Pointing nearly at someone is good enough. Friends in the way do not matter.
		FlyPoint = AimPoint(RB::FShieldFlight::Reach, nullptr, false);
		FlyTo = AtCrosshair(RB::FShieldFlight::Reach, 0.985, 150.0, [this](const ARBCharacter* Who) { return IsFoe(Who); });
	}
	WindUp = 0.13f;
	// From here on it moves through the city by itself.
	Mirror->SetUsingAbsoluteLocation(true);
	Mirror->SetUsingAbsoluteRotation(true);
	// A touch bigger in the air, where it is small and quick.
	Mirror->SetRelativeScale3D(FVector(1.3));
}

void ARBHero1::FlyMirror(float DeltaSeconds)
{
	if (WindUp > 0.f)
	{
		WindUp -= DeltaSeconds;
		FVector Fist, Along;
		GetFist(Fist, Along);
		Mirror->SetWorldLocationAndRotation(Fist, GetActorRotation());
		return;
	}
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	const FVector Hand = GetActorLocation() + FVector(0, 0, 30), From = Mirror->GetComponentLocation();
	const double Far = Flight.Step(DeltaSeconds);
	// Whoever it was after may have been beaten by someone else on the way.
	if (!Flight.bBack && FlyTo.IsValid() && FlyTo->IsOut()) Bounce();
	if (!Flight.bBack && FlyTo.IsValid()) FlyPoint = FlyTo->GetActorLocation() + FVector(0, 0, 20);
	const FVector Goal = Flight.bBack ? Hand : FlyPoint;
	const FVector Way = (Goal - From).GetSafeNormal();
	const bool bThere = FVector::Dist(From, Goal) <= Far + 40.0;
	FVector To = bThere ? Goal : From + Way * Far;

	bool bWall = false;
	if (!Flight.bBack)
	{
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
		Solid.AddObjectTypesToQuery(ECC_PhysicsBody);
		// A little past the end, so a wall he aimed at counts as hit.
		bWall = GetWorld()->SweepSingleByObjectType(Hit, From, To + Way * 30.0, FQuat::Identity, Solid, FCollisionShape::MakeSphere(20.f), Params);
		if (bWall) To = Hit.Location;
	}

	// Anyone in the way gets it too, going out or coming home.
	const int32 Before = Flight.Hits;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || !IsFoe(*It) || Smacked.Contains(*It)) continue;
		if (FMath::PointDistToSegment(It->GetActorLocation(), From, To) < RB::FShieldFlight::Width + It->GetSimpleCollisionRadius()) SmackWith(*It, Way);
	}

	// Spinning, with the painted side tipped towards him so it can be seen all the way.
	const FVector Side = (FVector(0, 0, 0.75) - (To - Hand).GetSafeNormal2D() * 0.65).GetSafeNormal();
	Spin += 1500.f * DeltaSeconds;
	Mirror->SetWorldLocationAndRotation(To, FRotationMatrix::MakeFromX(Side).ToQuat() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Spin)));
	if (Fx) Fx->Dust(From, 20.f, FLinearColor(0.75f, 0.9f, 1.f));

	if (Flight.bBack)
	{
		if (!bThere) return;
		Flight.Catch();
		Mirror->SetUsingAbsoluteLocation(false);
		Mirror->SetUsingAbsoluteRotation(false);
		Mirror->SetRelativeScale3D(FVector::OneVector);
		// Caught in front, then slung on his back.
		Raised = 1.f;
		return;
	}
	if (bWall)
	{
		// People have been dealt with above.
		RBCombat::Blast(GetWorld(), To, 85.f, 150.f, this, Way * 500.0, false);
		Flight.HitWall();
		Bounce();
	}
	else if (Flight.Hits > Before || bThere) Bounce();
}

void ARBHero1::SmackWith(ARBCharacter* Foe, const FVector& Way)
{
	Smacked.Add(Foe);
	const float Before = Foe->Health;
	Foe->TakeHit(Flight.Hurt() * Damage(), Way.GetSafeNormal2D() * 700.0 + FVector(0, 0, 300), this);
	Flight.Hit();
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) 
	{
		const FVector At = Foe->GetActorLocation() + FVector(0, 0, 30);
		Fx->Dust(At, 45.f, FLinearColor(1.f, 0.86f, 0.35f));
		if (Foe->Health < Before) Fx->Smack(At, Foe->IsOut() ? RB::EHit::Finish : RB::EHit::Heavy, this, Foe);
	}
}

void ARBHero1::Bounce()
{
	FlyTo = nullptr;
	if (Flight.bBack) return;
	double Best = RB::FShieldFlight::SkipRange;
	const FVector Now = Mirror->GetComponentLocation();
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || !IsFoe(*It) || Smacked.Contains(*It)) continue;
		const double Away = FVector::Dist(It->GetActorLocation(), Now);
		if (Away < Best) { Best = Away; FlyTo = *It; }
	}
	if (!FlyTo.IsValid()) Flight.TurnBack();
}

TArray<ARBNpc*> ARBHero1::Squad(const FVector& Near, bool bIdleOnly, double Range) const
{
	TArray<ARBNpc*> Officers;
	for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
	{
		if (It->Team != ERBTeam::Police || It->IsOut() || (bIdleOnly && It->GetOrder() != ERBOrder::Patrol)) continue;
		if (FVector::Dist(It->GetActorLocation(), Near) < Range) Officers.Add(*It);
	}
	Officers.Sort([&Near](const ARBNpc& A, const ARBNpc& B) { return FVector::DistSquared(A.GetActorLocation(), Near) < FVector::DistSquared(B.GetActorLocation(), Near); });
	if (Officers.Num() > RB::SquadSize) Officers.SetNum(RB::SquadSize);
	return Officers;
}

void ARBHero1::PointWhereAiming()
{
	// Villains come first, whoever else is standing in the way.
	if (ARBCharacter* Foe = AtCrosshair(9000.f, 0.994, 300.0, [this](const ARBCharacter* Who) { return IsFoe(Who); })) { CommandPolice(Foe->GetActorLocation(), Foe); return; }
	FHitResult Hit;
	FVector At = AimPoint(9000.f, &Hit, false);
	// Pointing at the sky or a wall means the street below it.
	if (!Hit.bBlockingHit || FMath::Abs(Hit.ImpactNormal.Z) < 0.5)
	{
		FHitResult Floor;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		const FVector From = At + (Hit.bBlockingHit ? FVector(Hit.ImpactNormal) * 150.0 : FVector::ZeroVector);
		if (GetWorld()->LineTraceSingleByObjectType(Floor, From, From - FVector(0, 0, 20000), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) At = Floor.ImpactPoint;
	}
	CommandPolice(At, AtCrosshair(9000.f, 0.9985, 0.0, [](const ARBCharacter* Who) { return Who->Team == ERBTeam::Civilian; }));
}

void ARBHero1::CommandPolice(const FVector& At, ARBCharacter* Pointed)
{
	TArray<ARBNpc*> Officers = Squad(At, false, 1e9);
	if (Officers.Num() == 0) { Say(TEXT("No officers left!")); return; }
	const bool bFoe = Pointed && IsFoe(Pointed) && !Pointed->IsOut();
	int32 Foes = 0;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It) if (!It->IsOut() && IsFoe(*It) && FVector::Dist(It->GetActorLocation(), At) < RB::AttackPoint) ++Foes;
	// Someone just walking past needs no rescuing.
	bool bRescue = false;
	if (Pointed && Pointed->Team == ERBTeam::Civilian)
	{
		for (TActorIterator<ARBNpc> It(GetWorld()); It && !bRescue; ++It) bRescue = It->IsTrapped() && FVector::Dist(It->GetActorLocation(), Pointed->GetActorLocation()) < 2500.0;
	}
	UE_LOG(LogTemp, Log, TEXT("Order from %s looking %s: point %s, pointing at %s, %d villains near it"), *GetActorLocation().ToCompactString(), *AimDirection().Rotation().ToCompactString(),
		*At.ToCompactString(), Pointed ? *Pointed->Title : TEXT("nobody"), Foes);
	switch (RB::OrderFor(bFoe, bRescue, Foes))
	{
	case RB::ESquadOrder::Attack:
		SendTo(bFoe ? Pointed->GetActorLocation() : At, Officers);
		Say(TEXT("Officers, take them in!"));
		break;
	case RB::ESquadOrder::Evacuate:
		for (ARBNpc* Officer : Officers) Officer->GiveOrder(ERBOrder::Evacuate, At, nullptr);
		Say(TEXT("Officers, get people out!"));
		break;
	default:
		for (int32 I = 0; I < Officers.Num(); ++I)
		{
			const RB::FSpot Spot = RB::HoldSpot(I, Officers.Num());
			Officers[I]->GiveOrder(ERBOrder::HoldHere, At + FVector(Spot.X, Spot.Y, 0), nullptr, I);
		}
		PlantFlag(At);
		Say(TEXT("Officers, hold that point!"));
	}
}

// An attack on everyone around a place, shared out between the officers.
void ARBHero1::SendTo(const FVector& At, TArray<ARBNpc*>& Officers)
{
	TArray<ARBCharacter*> Foes;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It) if (!It->IsOut() && IsFoe(*It) && FVector::Dist(It->GetActorLocation(), At) < RB::AttackArea) Foes.Add(*It);
	Foes.Sort([&At](const ARBCharacter& A, const ARBCharacter& B) { return FVector::DistSquared(A.GetActorLocation(), At) < FVector::DistSquared(B.GetActorLocation(), At); });
	for (int32 I = 0; I < Officers.Num(); ++I)
	{
		const int32 Which = RB::SuspectFor(I, Officers.Num(), Foes.Num());
		Officers[I]->GiveOrder(ERBOrder::Attack, At, Which >= 0 ? Foes[Which] : nullptr, I);
	}
}

// Everyone nearby falls in behind him. The cry also heals and strengthens officers and heroes, but not every time.
void ARBHero1::Rally()
{
	TArray<ARBNpc*> Officers = Squad(GetActorLocation(), false, 1e9);
	for (int32 I = 0; I < Officers.Num(); ++I) Officers[I]->GiveOrder(ERBOrder::Follow, GetActorLocation(), this, I);
	FlagLeft = 0.f;
	if (RallyIn > 0.f) { Say(TEXT("Officers, on me!")); return; }
	RallyIn = RB::RallyRest;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if ((It->Team == ERBTeam::Police || It->Team == ERBTeam::Hero) && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < RB::RallyRange) It->Inspire(RB::RallyLasts, RB::RallyHeal);
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Ring(GetActorLocation() - FVector(0, 0, 80), 600.f);
	Say(TEXT("RALLY TO ME!"));
}

void ARBHero1::PlantFlag(const FVector& At)
{
	using namespace RBArt;
	if (Flag) Discard(Flag);
	Flag = Pivot(this, GetCapsuleComponent(), FVector::ZeroVector);
	// It stays where it was planted while he walks away.
	Flag->SetUsingAbsoluteLocation(true);
	Flag->SetUsingAbsoluteRotation(true);
	Flag->SetUsingAbsoluteScale(true);
	Flag->SetWorldLocation(At);
	Part(this, Flag, EShape::Cylinder, FVector(0, 0, 160), FVector(9, 9, 320), FLinearColor(0.75f, 0.78f, 0.82f));
	Part(this, Flag, EShape::Cube, FVector(0, 52, 275), FVector(5, 100, 66), FLinearColor(0.02f, 0.13f, 0.72f));
	Part(this, Flag, EShape::Sphere, FVector(0, 52, 275), FVector(12, 34, 34), FLinearColor(1.f, 0.7f, 0.12f));
	FlagLeft = RB::HoldLasts;
}

void ARBHero1::PartnerMove()
{
	if (ARBKite* Kite = Teammate<ARBKite>())
	{
		Kite->BeamAtFor(this, 3.f);
		AssistLeft = 3.f;
		Say(TEXT("Kite, light me up! (aim the bounce)"));
	}
}

void ARBHero1::Companion(float DeltaSeconds)
{
	ThrowIn -= DeltaSeconds;
	AssistLeft -= DeltaSeconds;
	RallyIn -= DeltaSeconds;
	CommandHeld = 0.f;
	bMirror = false;
	// Someone else is being played, so he directs whichever officers have no orders yet.
	LookOutIn -= DeltaSeconds;
	if (LookOutIn <= 0.f)
	{
		LookOutIn = 4.f;
		if (ARBCharacter* Foe = RBCombat::NearestFoe(this, 2200.f))
		{
			TArray<ARBNpc*> Officers = Squad(Foe->GetActorLocation(), true, 3000.0);
			if (Officers.Num() > 0) { SendTo(Foe->GetActorLocation(), Officers); Say(TEXT("Officers, take them in!")); }
		}
	}
	if (ThrowIn <= 0.f)
	{
		ThrowIn = 1.f;
		ARBCharacter* Foe = RBCombat::NearestFoe(this, 1800.f);
		// The last blow is left to the player.
		if (Foe && Foe->Health > 40.f && FVector::Dist(Foe->GetActorLocation(), GetActorLocation()) > 400.0 && ShouldAssist(Foe)) { ThrowMirror(Foe); ThrowIn = 7.f; }
	}
	if (AssistLeft <= 0.f) Super::Companion(DeltaSeconds);
}

// ---------------------------------------------------------------- Kite

ARBKite::ARBKite()
{
	Stars = 3;
	BodyType = ERBBody::Slim;
	Title = TEXT("KITE");
	Blurb = TEXT("Solar beams from above");
	Controls = TEXT("Hold LMB beam | R combo | Space up, Ctrl down | RMB dash | E sunburst | Q have Captain Eagle raise the shield, then beam it");
	RunSpeed = 850.f;
	Look.Suit = FLinearColor(0.96f, 0.94f, 0.9f);
	Look.Accent = FLinearColor(0.98f, 0.4f, 0.55f);
	Look.Skin = FLinearColor(0.88f, 0.64f, 0.48f);
	Look.Bulk = 0.95f;
}

void ARBKite::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Diamond kite wing with a ribbon tail, aviator hood.
	Part(this, Head, EShape::Sphere, FVector(-7, 0, 8), FVector(74, 78, 68), Look.Accent);
	Part(this, Body, EShape::Cube, FVector(-40, 0, 104), FVector(6, 124, 124), FLinearColor(1.f, 0.75f, 0.2f), FRotator(0, 0, 45));
	Part(this, Body, EShape::Cube, FVector(-44, 0, 104), FVector(6, 86, 86), Look.Accent, FRotator(0, 0, 45));
	for (int32 I = 0; I < 4; ++I) Part(this, Body, EShape::Cone, FVector(-46 - I * 10, (I % 2 ? 7 : -7), 14 - I * 14), FVector(8, 22, 18), I % 2 ? Look.Accent : FLinearColor(1.f, 0.75f, 0.2f));
	for (USceneComponent* Arm : { ArmL.Get(), ArmR.Get() }) Part(this, Arm, EShape::Sphere, FVector(0, 0, -46), FVector(18, 18, 18), FLinearColor(1.f, 0.9f, 0.3f));
}

void ARBKite::Beam(const FVector& Dir, float Power)
{
	if (BeamIn > 0.f) return;
	BeamIn = 0.08f;
	bArmsUp = false;
	Swipe();
	const int32 Bounces = RBCombat::FireBeam(GetWorld(), GetActorLocation() + FVector(0, 0, 20) + Dir * 60.0, Dir, Power, this, FLinearColor(1.f, 0.85f, 0.2f));
	if (Bounces > 0 && FMath::RandRange(0, 5) == 0) Say(FString::Printf(TEXT("BOUNCE x%d"), Bounces));
}

void ARBKite::Travel(const FRBInput& Input)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxFlySpeed = 1300.f;
	Move->BrakingDecelerationFlying = 2600.f;
	if (!IsHeld())
	{
		if (Input.bJump && Move->MovementMode != MOVE_Flying) Move->SetMovementMode(MOVE_Flying);
		if (Move->MovementMode == MOVE_Flying)
		{
			AddMovementInput(FVector::UpVector, (Input.bJump ? 1.f : 0.f) - (Input.bDown ? 1.f : 0.f));
			FHitResult Floor;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			const FVector At = GetActorLocation();
			if (Input.bDown && GetWorld()->LineTraceSingleByObjectType(Floor, At, At - FVector(0, 0, 130), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Move->SetMovementMode(MOVE_Falling);
		}
	}
}

void ARBKite::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	BeamIn -= DeltaSeconds;
	DashIn -= DeltaSeconds;
	NovaIn -= DeltaSeconds;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Input.bPrimary)
	{
		FaceAim();
		const FVector From = GetActorLocation() + FVector(0, 0, 20);
		Beam((AimPoint(9000.f) - From).GetSafeNormal(), 24.f);
	}
	if (Input.bSecondaryPressed && DashIn <= 0.f) 
	{
		DashIn = 1.2f;
		// Launching always drops a character out of flight, so a flying dash sets the speed directly.
		if (Move->MovementMode == MOVE_Flying) Move->Velocity = AimDirection() * 2800.0;
		else LaunchCharacter(AimDirection() * 2800.0, true, true);
	}
	if (Input.bGrabPressed && NovaIn <= 0.f)
	{
		NovaIn = 6.f;
		RBCombat::Blast(GetWorld(), GetActorLocation(), 190.f, 520.f, this);
		Say(TEXT("SUNBURST!"));
	}
}

void ARBKite::PartnerMove()
{
	ARBHero1* Leader = Teammate<ARBHero1>();
	if (!Leader || Leader->IsOut()) return;
	Leader->HoldMirrorFor(6.f);
	const FVector Spot = GetActorLocation() + AimDirection().GetSafeNormal2D() * 700.0;
	Leader->SetActorLocation(FVector(Spot.X, Spot.Y, GetActorLocation().Z + 50.0), true, nullptr, ETeleportType::TeleportPhysics);
	Say(TEXT("Captain Eagle: shield's up! (beam me)"));
}

void ARBKite::Companion(float DeltaSeconds)
{
	BeamIn -= DeltaSeconds;
	AssistLeft -= DeltaSeconds;
	if (GetCharacterMovement()->MovementMode == MOVE_Flying) GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	if (AssistLeft > 0.f && BeamFriend.IsValid())
	{
		const FVector To = BeamFriend->GetActorLocation() - GetActorLocation();
		if (To.Size() > 1500.0 || To.Size() < 200.0)
		{
			const FVector Spot = BeamFriend->GetActorLocation() - BeamFriend->GetActorForwardVector() * 450.0 + FVector(0, 0, 220);
			SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
		}
		SetActorRotation(FRotator(0, To.Rotation().Yaw, 0));
		Beam(To.GetSafeNormal(), 24.f);
		return;
	}
	Super::Companion(DeltaSeconds);
}

// ---------------------------------------------------------------- Squall

ARBSquall::ARBSquall()
{
	Stars = 4;
	BodyType = ERBBody::Slim;
	Title = TEXT("SQUALL");
	Blurb = TEXT("What goes up comes down harder");
	Controls = TEXT("LMB combo | RMB call lightning (hit a cable to shock whoever is hooked) | E updraft | Q lift Bulk sky-high for a slam");
	MassRatio = 1.1f;
	Look.Suit = FLinearColor(0.98f, 0.8f, 0.12f);
	Look.Accent = FLinearColor(0.16f, 0.3f, 0.62f);
	Look.Skin = FLinearColor(0.72f, 0.46f, 0.3f);
}

void ARBSquall::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Rain hat, long yellow slicker, weathervane badge and a storm umbrella.
	Part(this, Head, EShape::Cone, FVector(-4, 0, 38), FVector(76, 78, 44), Look.Suit);
	Part(this, Head, EShape::Cylinder, FVector(-6, 0, 20), FVector(112, 104, 6), Look.Suit);
	Part(this, Body, EShape::Cone, FVector(0, 0, 48), FVector(76, 90, 76), Look.Suit);
	Part(this, Body, EShape::Cone, FVector(28, 0, 88), FVector(18, 18, 24), FLinearColor(0.85f, 0.35f, 0.25f), FRotator(0, 0, 90));
	Part(this, ArmR, EShape::Cylinder, FVector(10, 12, 0), FVector(6, 6, 170), FLinearColor(0.35f, 0.2f, 0.12f));
	Part(this, ArmR, EShape::Cone, FVector(10, 12, 92), FVector(150, 150, 44), Look.Accent);
	Part(this, ArmR, EShape::Sphere, FVector(10, 12, 118), FVector(14, 14, 14), FLinearColor(0.6f, 0.95f, 1.f));
}

void ARBSquall::CallLightning(const FVector& At)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	const FLinearColor Bolt(0.6f, 0.95f, 1.f);
	if (Fx)
	{
		FVector From = At + FVector(0, 0, 2400);
		for (int32 I = 1; I <= 6; ++I)
		{
			const FVector To = I == 6 ? At : At + FVector(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), 2400.0 - I * 400.0);
			Fx->BeamSegment(From, To, 26.f, Bolt);
			From = To;
		}
	}
	RBCombat::Blast(GetWorld(), At, 130.f, 280.f, this);

	// A cable carries the charge to whoever is hooked, and cracks open heavy shells.
	if (const ARBTether* Line = ARBTether::FindNear(GetWorld(), At, 350.f))
	{
		ARBCharacter* Hooked = Cast<ARBCharacter>(Line->GetTarget());
		if (Hooked && IsFoe(Hooked))
		{
			if (Fx) Fx->BeamSegment(At, Hooked->GetActorLocation(), 30.f, Bolt);
			Hooked->TakeHit(70.f, FVector(0, 0, 700), this, true);
			Say(TEXT("LIVE WIRE!"));
		}
	}
}

void ARBSquall::Updraft(const FVector& At)
{
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsHeld() || It->IsOut() || It->MassRatio > 6.f || FVector::Dist(It->GetActorLocation(), At) > 550.0) continue;
		It->LaunchCharacter(FVector(0, 0, It->Team == ERBTeam::Hero ? 2600 : 1500), true, true);
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		Fx->Ring(At, 550.f);
		Fx->Dust(At, 260.f, FLinearColor(0.8f, 0.93f, 1.f));
	}
}

void ARBSquall::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	BoltIn -= DeltaSeconds;
	GustIn -= DeltaSeconds;
	if (Input.bSecondaryPressed && BoltIn <= 0.f)
	{
		BoltIn = 1.1f;
		FaceAim();
		Swipe();
		CallLightning(AimPoint(4500.f));
	}
	if (Input.bGrabPressed && GustIn <= 0.f)
	{
		GustIn = 3.f;
		Updraft(GetActorLocation() + AimDirection().GetSafeNormal2D() * 350.0);
	}
}

void ARBSquall::PartnerMove()
{
	ARBBulk* Bulk = Teammate<ARBBulk>();
	if (!Bulk || Bulk->IsOut() || Bulk->IsHeld()) return;
	Bulk->RideUpdraft(AimPoint(2500.f));
	Say(TEXT("Bulk: up, up, and... down!"));
}

// ---------------------------------------------------------------- Knox

ARBKnox::ARBKnox()
{
	Stars = 4;
	BodyType = ERBBody::Slim;
	Title = TEXT("KNOX");
	Blurb = TEXT("Every wall is a door");
	Controls = TEXT("LMB blue portal | RMB orange portal | hold E portal shield, shots come out of the orange one | R combo | Ctrl close both | Q drop Bulk on your aim");
	Look.Suit = FLinearColor(0.24f, 0.14f, 0.5f);
	Look.Accent = FLinearColor(0.1f, 0.6f, 1.f);
	Look.Skin = FLinearColor(0.5f, 0.33f, 0.22f);
}

void ARBKnox::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Doorman's cap, long coat, and a staff topped with a brass door knocker.
	Part(this, Head, EShape::Cylinder, FVector(-2, 0, 32), FVector(74, 76, 26), Look.Suit);
	Part(this, Head, EShape::Cylinder, FVector(22, 0, 21), FVector(60, 58, 5), FLinearColor(0.85f, 0.6f, 0.15f));
	Part(this, Body, EShape::Cone, FVector(0, 0, 48), FVector(74, 86, 80), Look.Suit);
	Part(this, ArmR, EShape::Cylinder, FVector(10, 10, 0), FVector(7, 7, 180), FLinearColor(0.35f, 0.2f, 0.12f));
	Part(this, ArmR, EShape::Sphere, FVector(10, 10, 98), FVector(30, 30, 30), FLinearColor(0.85f, 0.6f, 0.15f));
}

void ARBKnox::OpenAt(int32 Which, const FVector& At, const FVector& Out, bool bOnSurface)
{
	if (ARBPortal* Old = Ends[Which].Get()) Old->Destroy();
	Ends[Which] = ARBPortal::Open(this, At, Out, AimDirection(), Which == 1, bOnSurface);
	ARBPortal::Link(Ends[0].Get(), Ends[1].Get());
}

void ARBKnox::OpenAtAim(int32 Which)
{
	if (CastIn > 0.f) return;
	CastIn = 0.25f;
	FaceAim();
	Swipe();
	FHitResult Hit;
	AimPoint(9000.f, &Hit);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	// Aimed at somebody or something: open the ground under them.
	if (Hit.bBlockingHit && Hit.GetComponent() && Hit.GetComponent()->GetCollisionObjectType() != ECC_WorldStatic)
	{
		FHitResult Ground;
		const FVector Over = Hit.GetActor() ? Hit.GetActor()->GetActorLocation() : FVector(Hit.ImpactPoint);
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Over, Over - FVector(0, 0, 1500), Solid, FCollisionQueryParams())) Hit = Ground;
		else Hit.bBlockingHit = false;
	}
	if (!Hit.bBlockingHit) { Say(TEXT("Nothing to open there")); return; }

	const FVector Out = Hit.ImpactNormal;
	FVector At = FVector(Hit.ImpactPoint) + Out * 3.0;
	if (FMath::Abs(Out.Z) < 0.7)
	{
		// Low on a wall, slide up until the bottom of the ring rests on the ground.
		FHitResult Ground;
		const FVector Off = At + Out * 60.0;
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Off, Off - FVector(0, 0, ARBPortal::PersonRadius), Solid, FCollisionQueryParams())) At.Z = Ground.ImpactPoint.Z + ARBPortal::PersonRadius;
	}
	if (ARBBuilding* Building = Cast<ARBBuilding>(Hit.GetActor())) Building->FoldAwnings(At, ARBPortal::PersonRadius + 90.f);
	OpenAt(Which, At, Out, true);
}

void ARBKnox::HoldShield()
{
	FaceAim();
	const FVector Dir = AimDirection(), At = GetActorLocation() + FVector(0, 0, 20) + Dir * 150.0;
	if (!bShield)
	{
		if (!Ends[1].IsValid()) { Say(TEXT("Open an orange portal first")); return; }
		bShield = true;
		bArmsUp = true;
		OpenAt(0, At, Dir, false);
	}
	else if (ARBPortal* Shield = Ends[0].Get())
	{
		Shield->Move(At, Dir, FVector::UpVector);
	}
}

void ARBKnox::LowerShield()
{
	if (!bShield) return;
	bShield = false;
	bArmsUp = false;
	if (ARBPortal* Shield = Ends[0].Get()) Shield->Close();
}

void ARBKnox::ClosePair()
{
	LowerShield();
	for (TWeakObjectPtr<ARBPortal>& End : Ends) if (End.IsValid()) End->Close();
}

void ARBKnox::OnKnockedOut(AActor* Source)
{
	Super::OnKnockedOut(Source);
	ClosePair();
}

void ARBKnox::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	CastIn -= DeltaSeconds;
	if (Input.bGrabPressed || (Input.bGrab && bShield)) HoldShield();
	if (!Input.bGrab) LowerShield();
	// The far end can be moved while the shield is up, which re-aims whatever comes out.
	if (Input.bPrimaryPressed && !bShield) OpenAtAim(0);
	if (Input.bSecondaryPressed) OpenAtAim(1);
	if (Input.bDown) ClosePair();
}

void ARBKnox::Companion(float DeltaSeconds)
{
	// Portals stay open for the hero being played.
	LowerShield();
	Super::Companion(DeltaSeconds);
}

void ARBKnox::PartnerMove()
{
	ARBBulk* Bulk = Teammate<ARBBulk>();
	if (!Bulk || Bulk->IsOut() || Bulk->IsHeld()) return;
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FHitResult Ground;
	const FVector Feet = Bulk->GetActorLocation();
	if (!GetWorld()->LineTraceSingleByObjectType(Ground, Feet, Feet - FVector(0, 0, 400), Solid, FCollisionQueryParams())) { Say(TEXT("Bulk's not on the ground")); return; }
	// Blue opens under Bulk's feet, orange in the sky over the target.
	const FVector Target = AimPoint(4500.f);
	LowerShield();
	OpenAt(1, Target + FVector(0, 0, 2600), FVector(0, 0, -1), false);
	OpenAt(0, FVector(Ground.ImpactPoint) + FVector(0, 0, 3), FVector::UpVector, true);
	Bulk->BraceToSlam();
	Say(TEXT("Bulk: mind the gap!"));
}

// ---------------------------------------------------------------- One power each

ARBMagnet::ARBMagnet()
{
	Stars = 3;
	BodyType = ERBBody::Medium;
	Title = TEXT("MAGNET");
	Gift = ERBPower::Magnet;
}

ARBFrost::ARBFrost()
{
	Stars = 3;
	BodyType = ERBBody::Slim;
	Title = TEXT("ICE");
	Gift = ERBPower::Ice;
}

ARBGiant::ARBGiant()
{
	Stars = 4;
	BodyType = ERBBody::Medium;
	Title = TEXT("SIZE");
	Gift = ERBPower::Size;
}
