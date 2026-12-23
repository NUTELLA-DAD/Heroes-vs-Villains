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
#include "RBGecko.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogRBHero, Log, All);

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
	const FVector Start = IsPlayed() ? ViewFrom() + Dir * FMath::Max(0.0, Dir.Dot(GetActorLocation() - ViewFrom())) : GetActorLocation();
	const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Dir * Range, FQuat::Identity, Objects, FCollisionShape::MakeSphere(25.f), Params);
	if (OutHit) *OutHit = Hit;
	return bHit ? FVector(Hit.ImpactPoint) : Start + Dir * Range;
}

ARBCharacter* ARBHero::AtCrosshair(float Range, double Cone, double Slack, TFunctionRef<bool(const ARBCharacter*)> Fits) const
{
	const FVector Start = IsPlayed() ? ViewFrom() : GetActorLocation(), Way = AimDirection();
	ARBCharacter* Best = nullptr;
	double Straightest = 0.0;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsOut() || !Fits(*It) || FVector::Dist(It->GetActorLocation(), GetActorLocation()) > Range) continue;
		const FVector At = It->GetActorLocation();
		const double Straight = (At - Start).GetSafeNormal().Dot(Way);
		// Not those between the camera and him.
		if ((At - GetActorLocation()).Dot(Way) < 0.0) continue;
		if (Straight <= Straightest || (Straight < Cone && FMath::PointDistToLine(At, Way, Start) > Slack)) continue;
		// Level with the hero, since the camera may be looking through a building behind them.
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, Start + Way * FMath::Max(0.0, Way.Dot(GetActorLocation() - Start)), At + FVector(0, 0, 40), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams())) continue;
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
	else if (!IsHeld() && Grip->IsEmpty() && (Input.bHeavyPressed || (!Talent && PunchPressed(Input)))) Press(Input.bHeavyPressed, AimDirection()); // thrown as soon as they are able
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
	// Once they have caught up they stay put until the leader is well away again. Otherwise those making room at the edge would be pulled straight back.
	if (Foe || To.Size2D() > 750.0) bFollowing = true;
	else if (To.Size2D() < 450.0) bFollowing = false;
	if (To.Size2D() > (Foe ? 150.0 : 450.0) && bFollowing) AddMovementInput(To.GetSafeNormal2D(), 1.f);
	else if (Foe && !Foe->IsDowned()) Press(false, To);
	if (Foe) return;
	// Teammates walk through each other, so they make room instead of standing in the same spot.
	FVector Apart = FVector::ZeroVector;
	for (TActorIterator<ARBHero> It(GetWorld()); It; ++It)
	{
		const FVector Off = GetActorLocation() - It->GetActorLocation();
		const double Gap = Off.Size2D();
		if (*It == this || It->IsOut() || Gap > 150.0) continue;
		// Two in exactly the same place each pick a way of their own.
		const double Angle = GetUniqueID() * 2.4;
		Apart += (Gap > 5.0 ? Off.GetSafeNormal2D() : FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0)) * (1.0 - Gap / 150.0);
	}
	if (Apart.Size() > 0.12) AddMovementInput(Apart.GetSafeNormal(), static_cast<float>(FMath::Min(0.6, Apart.Size())));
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

// How far a ball gets from one place to another before something stops it. When it is wedged against something at the start, only
// what is really in between counts, so brushing past a broken wall does not bring the camera right up to the hero's head.
static double FreeWay(const UWorld* World, const FVector& From, const FVector& To, float Radius, TFunctionRef<bool(const FHitResult&)> Stops)
{
	double Free = FVector::Dist(From, To);
	bool bWedged = false;
	TArray<FHitResult> Hits;
	World->SweepMultiByObjectType(Hits, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), FCollisionQueryParams());
	for (const FHitResult& Hit : Hits)
	{
		if (!Stops(Hit)) continue;
		if (Hit.bStartPenetrating) bWedged = true;
		else Free = FMath::Min(Free, static_cast<double>(Hit.Distance));
	}
	if (!bWedged) return Free;
	World->LineTraceMultiByObjectType(Hits, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams());
	for (const FHitResult& Hit : Hits) if (Stops(Hit)) Free = FMath::Min(Free, FMath::Max(0.0, Hit.Distance - 12.0));
	return Free;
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
	ShiftKept = FMath::FInterpTo(ShiftKept, KeepsCameraShift() ? 1.f : 0.f, DeltaSeconds, 8.f);
	const FVector Usual(0, 55.0 * Far, ShoulderUp);
	const FVector Shoulder = FMath::Lerp(Usual, CameraShift(Usual), ShiftKept);

	const FVector From = GetActorLocation() + FVector(0, 0, 45.0 * Scale);
	const FVector To = GetActorLocation() + GetControlRotation().RotateVector(FVector(-Wanted, 0, 0) + Shoulder);
	const double Full = FMath::Max(1.0, FVector::Dist(From, To));
	// People, cars and ice never get in the way of the view; only the city does.
	const double Room = FreeWay(GetWorld(), From, To, 18.f, [](const FHitResult& Hit) { return !Cast<ARBIce>(Hit.GetActor()); });
	const double Behind = FreeWay(GetWorld(), From, To, 18.f, [this](const FHitResult& Hit) { return !Cast<ARBIce>(Hit.GetActor()) && !MayCut(Hit.GetActor()); });
	bCutAway = !KeepsCameraShift() && RB::CutsAway(bCutAway, Room, Behind);
	const double Free = bCutAway ? Behind : Room;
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
	Boom->SocketOffset = Shoulder * FMath::Lerp(Nearness, 1.f, ShiftKept) + Rumble;
	// The view opens up a little at speed.
	ZoomOut = FMath::FInterpTo(ZoomOut, static_cast<float>(FMath::Clamp((GetVelocity().Size() - 1100.0) / 1900.0, 0.0, 1.0)), DeltaSeconds, 3.f);
	Camera->SetFieldOfView(85.f + 13.f * ZoomOut);
}

// Follow eases the camera in from where the hero is, but it trails behind a fast one and could be dragged through a wall.
// So the last word is had here, once everything has moved: it never gets past the outside of a building or a bridge, and it
// stands clear of the signs and awnings on a wall beside it. A building it does look through, because there was no room in front of
// it or through a hole in its wall, is left out of the picture, and so is a teammate right in front of it.
void ARBHero::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	const FVector From = GetActorLocation() + FVector(0, 0, 45.0 * GetActorScale3D().X);
	auto Stop = [&](const FVector& Start, const FVector& End)
	{
		const double Free = FreeWay(GetWorld(), Start, End, 16.f, [this](const FHitResult& Hit) { return (ARBBuilding::IsShell(Hit.GetComponent()) && !(bCutAway && MayCut(Hit.GetActor()))) || Cast<ARBBridge>(Hit.GetActor()); });
		return Start + (End - Start).GetSafeNormal() * Free;
	};
	FVector At = Stop(From, OutResult.Location);
	FVector Wanted = FVector::ZeroVector;
	// Only the wall that is most in the way counts, since the houses in a row share one.
	if (!bCutAway && !bIndoors && !KeepsCameraShift()) for (TActorIterator<ARBBuilding> It(GetWorld()); It; ++It)
	{
		const FVector Move = It->StandClear(At, 110.0);
		if (Move.SizeSquared() > Wanted.SizeSquared()) Wanted = Move;
	}
	ClearOfWalls = CameraCut > 0 ? Wanted : FMath::VInterpTo(ClearOfWalls, Wanted, DeltaTime, 12.f);
	if (!ClearOfWalls.IsNearlyZero(1.0)) At = Stop(From, Stop(At, At + ClearOfWalls));
	EyeShift = At - Camera->GetComponentLocation();
	OutResult.Location = At;
	TArray<AActor*> Those;
	if (!KeepsCameraShift()) for (TActorIterator<ARBBuilding> It(GetWorld()); It; ++It) if (MayCut(*It) && It->IsCrossed(From, At)) Those.Add(*It);
	for (TActorIterator<ARBHero> It(GetWorld()); It; ++It) if (*It != this && FVector::Dist(It->GetActorLocation(), At) < 150.0 * It->GetActorScale3D().X) Those.Add(*It);
	LeaveOut(Those);
	ShowInView(!RB::TooCloseToSee(bTooClose, FVector::Dist(From, At), GetActorScale3D().X));
}

FVector ARBHero::ViewFrom() const { return Camera->GetComponentLocation() + EyeShift; }

void ARBHero::ShowInView(bool bShow)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (bTooClose != bShow || !PC) return;
	bTooClose = !bShow;
	if (bShow) PC->HiddenActors.Remove(this);
	else PC->HiddenActors.AddUnique(this);
}

bool ARBHero::MayCut(const AActor* Building) const
{
	const ARBBuilding* One = Cast<ARBBuilding>(Building);
	return One && !One->Covers(GetActorLocation());
}

void ARBHero::LeaveOut(const TArray<AActor*>& Those)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC) return;
	for (const TWeakObjectPtr<AActor>& One : LeftOut) if (One.IsValid()) PC->HiddenActors.Remove(One.Get());
	LeftOut.Reset();
	for (AActor* One : Those)
	{
		PC->HiddenActors.AddUnique(One);
		LeftOut.Add(One);
	}
}

void ARBHero::Recover()
{
	bOut = false;
	Health = MaxHealth;
	Grip->Drop();
}

FString ARBHero::Condition() const
{
	return FString::Printf(TEXT("health %.0f, knocked out %s (back in %.1f s), held %s, hands %s, stunned for %.1f s, on the ground %s, frozen %s, moving at %.0f cm/s"), Health, IsOut() ? TEXT("yes") : TEXT("no"), IsOut() ? ReviveIn : 0.f,
		IsHeld() ? TEXT("yes") : TEXT("no"), Grip->IsEmpty() ? TEXT("empty") : TEXT("full"), StunTime,
		IsDowned() ? TEXT("yes") : TEXT("no"), IsFrozen() ? TEXT("yes") : TEXT("no"), GetVelocity().Size());
}

void ARBHero::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Nothing is meant to move a hero faster than this, so whatever did does not fling them across the city.
	constexpr double Fastest = 8000.0;
	if (GetVelocity().Size() > Fastest)
	{
		UE_LOG(LogRBHero, Warning, TEXT("%s was moving at %.0f cm/s: %s"), *GetName(), GetVelocity().Size(), *Condition());
		GetCharacterMovement()->Velocity = GetVelocity().GetClampedToMaxSize(Fastest);
	}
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
		ShowInView(true);
		if (LeftOut.Num() > 0) LeaveOut({});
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
	Controls = TEXT("LMB combo | RMB super leap, hold it to leap higher, RMB again in the air to slam where you aim | R charge | E or C grab anything, or tear up the street | with something in hand: LMB baseball throw, hold RMB to spin it and let go to launch | Q spin someone on Gecko's tongue");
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
	// Gecko catches the nearest foe if there is one, otherwise he offers himself as the payload.
	ARBGecko* Gecko = Teammate<ARBGecko>();
	if (!Gecko || Gecko->IsOut() || Tether.IsValid()) return;
	Gecko->SetActorLocation(GetActorLocation() + GetActorRightVector() * 220.0 + FVector(0, 0, 40), false, nullptr, ETeleportType::TeleportPhysics);
	ARBCharacter* Foe = RBCombat::NearestFoe(this, 1600.f);
	Gecko->FireLine(Foe && Foe->MassRatio < 6.f ? Foe : nullptr);
	Say(TEXT("Gecko: grab my tongue! (hold E)"));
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
