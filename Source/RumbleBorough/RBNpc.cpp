#include "RBNpc.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBGrip.h"
#include "RBLoose.h"
#include "RBPortal.h"
#include "RBVehicle.h"
#include "RBWeapon.h"
#include "RBWorldFx.h"
#include "Rules/RBCityPlan.h"
#include "Rules/RBSquad.h"

ARBNpc* ARBNpc::Spawn(UWorld* World, ERBTeam InTeam, const FVector& At, bool bAlien, bool bInGunSeat)
{
	const FTransform Where(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), At);
	ARBNpc* Made = World->SpawnActorDeferred<ARBNpc>(ARBNpc::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	Made->Team = InTeam;
	Made->bFromSpace = bAlien;
	Made->bGunSeat = bInGunSeat;
	Made->FinishSpawning(Where);
	return Made;
}

ARBNpc* ARBNpc::SpawnVillain(UWorld* World, const FVector& At, ERBPower Kind, int32 InStars)
{
	const FTransform Where(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), At);
	ARBNpc* Made = World->SpawnActorDeferred<ARBNpc>(ARBNpc::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
	Made->Team = ERBTeam::Thug;
	Made->Gift = Kind;
	Made->Stars = InStars;
	Made->FinishSpawning(Where);
	return Made;
}

void ARBNpc::BeginPlay()
{
	// Each job has its own build: officers are solid, thugs are either burly or wiry, and townsfolk are a mix of smaller sizes.
	if (Team != ERBTeam::Thug) Gift = ERBPower::None;
	switch (Team)
	{
	case ERBTeam::Police:
		Stars = 1; Title = TEXT("Officer");
		// They all wear the same uniform, so height tells them apart.
		BodyType = ERBBody::Medium;
		BodySize = FMath::FRandRange(0.94f, 1.06f);
		break;
	case ERBTeam::Thug:
		// They all wear the same design, so height tells them apart.
		if (IsVillain())
		{
			// Someone who grows starts out ordinary; the others are built like tanks.
			Title = TEXT("Villain");
			BodyType = Gift == ERBPower::Size ? ERBBody::Medium : ERBBody::Oversize;
			Hardy = 1.5f;
			break;
		}
		Stars = 1; Title = bFromSpace ? TEXT("Alien") : TEXT("Thug"); Look.Bulk = 1.15f;
		Hardy = 1.5f;
		BodyType = ERBBody::Medium;
		BodySize = bFromSpace ? FMath::FRandRange(0.8f, 0.9f) : FMath::FRandRange(0.96f, 1.12f);
		break;
	default:
		Stars = 0; Title = TEXT("Civilian");
		BodyType = static_cast<ERBBody>(FMath::RandRange(0, 2));
		BodySize = FMath::FRandRange(0.84f, 0.96f);
		break;
	}
	Super::BeginPlay();
	Post = Destination = Footing = GetActorLocation();
	Lane = FMath::FRandRange(-65.f, 65.f);
	if (Team == ERBTeam::Thug && !IsVillain())
	{
		Weapon = NewObject<URBWeapon>(this);
		Weapon->RegisterComponent();
		const float Pick = bGunSeat ? 0.f : FMath::FRand();
		// About a third come with nothing but their fists.
		const ERBWeapon Kind = bFromSpace ? ERBWeapon::RayGun : Pick < 0.28f ? ERBWeapon::Pistol : Pick < 0.48f ? ERBWeapon::Bat : Pick < 0.66f ? ERBWeapon::Pipe : ERBWeapon::None;
		if (Kind != ERBWeapon::None) Weapon->Equip(Kind);
	}
	else if (Team == ERBTeam::Police && FMath::RandBool())
	{
		Weapon = NewObject<URBWeapon>(this);
		Weapon->RegisterComponent();
		Weapon->Equip(ERBWeapon::Pistol);
	}
}

FString ARBNpc::DesignSlot() const { return Title; }

void ARBNpc::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	if (Team == ERBTeam::Police)
	{
		Part(this, Head, EShape::Cylinder, FVector(0, 0, 30), FVector(76, 78, 22), Look.Suit);
		Part(this, Head, EShape::Cylinder, FVector(22, 0, 21), FVector(66, 60, 5), FLinearColor(0.03f, 0.03f, 0.05f));
		Part(this, Head, EShape::Sphere, FVector(38, 0, 32), FVector(8, 14, 14), Look.Accent);
	}
	else if (Team == ERBTeam::Thug)
	{
		Part(this, Head, EShape::Sphere, FVector(-2, 0, 12), FVector(74, 76, 58), Look.Accent);
		Part(this, Head, EShape::Cube, FVector(30, 0, 2), FVector(10, 56, 16), FLinearColor(0.05f, 0.04f, 0.06f));
	}
	else
	{
		const FLinearColor Hair = FLinearColor(FMath::FRandRange(0.05f, 0.5f), FMath::FRandRange(0.03f, 0.25f), 0.05f);
		Part(this, Head, EShape::Sphere, FVector(-8, 0, 12), FVector(70, 78, 62), Hair);
	}
}

bool ARBNpc::GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity)
{
	if (!Super::GoThrough(In, Exit, Yaw, Velocity)) return false;
	DetourLeft = 0.f;
	Post = Destination = Exit;
	// Out of a trapped building and down on the street: that is a rescue.
	if (Team == ERBTeam::Civilian && (bWasTrapped || bTrapped) && Exit.Z < 400.0) SetSafe();
	bLeaving = false;
	return true;
}

void ARBNpc::Steer(const FVector& Goal, float Speed, float DeltaSeconds, bool bSideways)
{
	if (bGunSeat) return;
	if (!bSideways) GetCharacterMovement()->bOrientRotationToMovement = true;
	// Everyone knows a good shortcut when they see one, villains included.
	const ARBPortal* Way = bLeaving ? nullptr : ARBPortal::Shortcut(this, Goal);
	FVector To = Way ? Way->Doorstep() : Goal;
	// On the ground, go round the end of a block instead of into its wall.
	const FVector Now = GetActorLocation();
	if (!Way && Now.Z < 350.0)
	{
		const RB::FPlace Next = RB::WayRound({ Now.X, Now.Y }, { Goal.X, Goal.Y });
		To = FVector(Next.X, Next.Y, Goal.Z);
	}
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	FVector Dir = (To - GetActorLocation()).GetSafeNormal2D();
	if (Dir.IsNearlyZero()) return;

	DetourLeft -= DeltaSeconds;
	if (DetourLeft <= 0.f)
	{
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		const FVector From = GetActorLocation();
		if (!bLeaving && !Way && GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Dir * 230.0, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			DetourLeft = 0.8f;
			if (FMath::RandRange(0, 3) == 0) DetourSide = -DetourSide;
		}
	}
	FootingIn -= DeltaSeconds;
	if (FootingIn <= 0.f)
	{
		FootingIn = 1.2f;
		// Walking, but still in the same place: try the other way round.
		if (FVector::Dist2D(Footing, GetActorLocation()) < Speed * 0.3) { ++Stalls; DetourLeft = 0.9f; DetourSide = -DetourSide; }
		else Stalls = 0;
		Footing = GetActorLocation();
	}
	if (DetourLeft > 0.f) Dir = Dir.RotateAngleAxis(80.0 * DetourSide, FVector::UpVector);
	else if (!bSideways && StepIn <= 0.f)
	{
		// Two people about to meet both step to their right, so they pass each other.
		StepIn = FMath::FRandRange(0.15f, 0.25f);
		StepAside = 0.f;
		for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
		{
			if (*It == this || It->IsOut() || IsFoe(*It)) continue;
			const FVector There = It->GetActorLocation() - Now;
			if (There.SizeSquared() > 230.0 * 230.0 || There.GetSafeNormal2D().Dot(Dir) < 0.6) continue;
			StepAside = 45.f;
			break;
		}
	}
	StepIn -= DeltaSeconds;
	if (DetourLeft <= 0.f && !bSideways) Dir = Dir.RotateAngleAxis(StepAside, FVector::UpVector);
	AddMovementInput(Dir, 1.f);
}

FVector ARBNpc::Stroll() const
{
	const FVector Here = GetActorLocation();
	const double MidX = RB::BlockMidX(FMath::Clamp(FMath::RoundToInt32(Here.X / RB::PitchX + (RB::BlocksX - 1) * 0.5), 0, RB::BlocksX - 1));
	const double MidY = RB::BlockMidY(FMath::Clamp(FMath::RoundToInt32(Here.Y / RB::PitchY + (RB::BlocksY - 1) * 0.5), 0, RB::BlocksY - 1));
	const double EdgeX = RB::BlockX * 0.5 - 170.0, EdgeY = RB::BlockY * 0.5 - 190.0;
	const double X = Here.X - MidX, Y = Here.Y - MidY, SideX = X < 0.0 ? -1.0 : 1.0, SideY = Y < 0.0 ? -1.0 : 1.0;
	const bool bOnStreet = FMath::Abs(Y) > EdgeY - 120.0, bOnAvenue = FMath::Abs(X) > EdgeX - 100.0;
	// At a corner either way will do; anywhere else, carry on along this side.
	const bool bAlongX = bOnStreet && bOnAvenue ? FMath::RandBool() : bOnStreet || !bOnAvenue;
	// Every so often, all the way to a corner.
	const double Far = FMath::RandRange(0, 2) == 0 ? (FMath::RandBool() ? 1.0 : -1.0) : FMath::FRandRange(-1.0, 1.0);
	return bAlongX ? FVector(MidX + Far * EdgeX, MidY + SideY * (EdgeY + Lane), Here.Z) : FVector(MidX + SideX * (EdgeX + Lane), MidY + Far * EdgeY, Here.Z);
}

void ARBNpc::Wander(float Speed, float DeltaSeconds)
{
	// There, taking too long about it, or getting nowhere: go somewhere else.
	if (FVector::Dist2D(Destination, GetActorLocation()) < 150.0 || ThinkIn <= -12.f || Stalls >= 2)
	{
		Stalls = 0;
		const bool bStrolls = Team != ERBTeam::Thug && GetActorLocation().Z < 350.0;
		Destination = bStrolls ? Stroll() : Post + FVector(FMath::FRandRange(-1100.f, 1100.f), FMath::FRandRange(-1100.f, 1100.f), 0);
		ThinkIn = 0.f;
	}
	Steer(Destination, Speed, DeltaSeconds);
}

ARBCharacter* ARBNpc::PickFoe(float Range)
{
	if (LookIn > 0.f && Target.IsValid() && !Target->IsOut()) return Target.Get();
	LookIn = FMath::FRandRange(0.35f, 0.55f);
	ARBCharacter* Best = nullptr;
	double BestCost = 1e9;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || It->IsHeld() || !IsFoe(*It)) continue;
		const double Away = FVector::Dist(It->GetActorLocation(), GetActorLocation());
		const bool bCurrent = *It == Target.Get();
		if (Away > Range * It->Notice() * (bCurrent ? 1.3 : 1.0)) continue;
		// Townsfolk are only worth chasing when there is nobody to fight.
		const double Cost = RB::TargetCost(Away, It->IsPlayerControlled(), bCurrent) + (It->Team == ERBTeam::Civilian ? 1500.0 : 0.0);
		if (Cost < BestCost) { BestCost = Cost; Best = *It; }
	}
	if (Best && !Target.IsValid())
	{
		// Whoever sees trouble first brings their friends into it.
		for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
		{
			if (It->Team == Team && !It->Target.IsValid() && !It->bRobber && FVector::Dist(It->GetActorLocation(), GetActorLocation()) < 1600.0) { It->Target = Best; It->LookIn = 1.f; }
		}
	}
	Target = Best;
	return Best;
}

void ARBNpc::FaceFoe(const ARBCharacter* Foe, float DeltaSeconds)
{
	GetCharacterMovement()->bOrientRotationToMovement = false;
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, To.Rotation().Yaw, 0), DeltaSeconds, 12.f));
}

bool ARBNpc::CanSee(const FVector& From, const ARBCharacter* Foe) const
{
	FHitResult Wall;
	FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	Solid.AddObjectTypesToQuery(ECC_PhysicsBody);
	Solid.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	Params.AddIgnoredActor(Foe);
	return !GetWorld()->LineTraceSingleByObjectType(Wall, From + FVector(0, 0, 45), Foe->GetActorLocation() + FVector(0, 0, 20), Solid, Params);
}

// Rolls once for every blow thrown at them: block it, get out of the way, or take it.
bool ARBNpc::React(ARBCharacter* Foe, float DeltaSeconds)
{
	GuardLeft -= DeltaSeconds;
	if (Watched.Get() != Foe) { Watched = Foe; BlowsSeen = Foe->GetBlowCount(); }
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	if (Foe->GetBlowCount() != BlowsSeen)
	{
		BlowsSeen = Foe->GetBlowCount();
		const bool bAtMe = To.Size() < 330.0 && Foe->GetActorForwardVector().Dot(-To.GetSafeNormal2D()) > 0.5;
		if (bAtMe && Foe->IsStriking() && !IsStriking())
		{
			const bool bHeavy = Foe->Blow().bHeavy;
			const float Roll = FMath::FRand(), Leave = RB::DodgeChance(Stars, bHeavy);
			if (Roll < Leave)
			{
				const FVector Aside(-To.GetSafeNormal2D().Y, To.GetSafeNormal2D().X, 0);
				if (Dodge(Aside * (FMath::RandBool() ? 1.0 : -1.0) - To.GetSafeNormal2D() * 0.7)) { GuardLeft = 0.f; HoldGuard(false); return true; }
			}
			else if (Roll < Leave + RB::BlockChance(Stars, bHeavy) && !(Weapon && Weapon->IsGun())) GuardLeft = FMath::FRandRange(0.45f, 0.9f);
		}
	}
	// Cars and lamp posts on their way over are worth jumping out of the way of.
	DodgeShotIn -= DeltaSeconds;
	if (DodgeShotIn <= 0.f)
	{
		DodgeShotIn = 0.18f;
		for (TActorIterator<ARBLoose> It(GetWorld()); It; ++It)
		{
			const FVector From = GetActorLocation() - It->GetActorLocation(), Speed = It->GetVelocity();
			if (Speed.Size() < 900.0 || From.Size() > 1100.0 || Speed.GetSafeNormal().Dot(From.GetSafeNormal()) < 0.9) continue;
			DodgeShotIn = 1.2f;
			const FVector Along = Speed.GetSafeNormal2D();
			if (FMath::FRand() < 0.3f + 0.12f * Stars && Dodge(FVector(-Along.Y, Along.X, 0) * (FMath::RandBool() ? 1.0 : -1.0))) return true;
		}
	}
	HoldGuard(GuardLeft > 0.f);
	if (IsGuarding()) FaceFoe(Foe, DeltaSeconds);
	return IsDodging() || IsGuarding();
}

bool ARBNpc::TakeTurn(const ARBCharacter* Foe, FVector& OutWait)
{
	if (TurnIn <= 0.f)
	{
		TurnIn = FMath::FRandRange(0.25f, 0.4f);
		int32 Busy = 0, Waiting = 0, Place = 0;
		for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
		{
			if (It->IsOut() || It->Target.Get() != Foe || It->Team != Team || (It->Weapon && It->Weapon->IsGun())) continue;
			if (It->bMyTurn && *It != this) ++Busy;
			if (*It == this) Place = Waiting;
			++Waiting;
		}
		if (bMyTurn && TurnLeft <= 0.f) { bMyTurn = false; TurnIn = FMath::FRandRange(0.9f, 1.6f); }
		else if (!bMyTurn && Busy < RB::AttackersAllowed(Foe->IsPlayerControlled(), Foe->Stars)) { bMyTurn = true; TurnLeft = FMath::FRandRange(2.5f, 4.5f); }
		RingTurn += 0.09f;
		const double Angle = RB::RingAngle(Place, Waiting, RingTurn);
		Wait = Foe->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 430.0;
	}
	OutWait = Wait;
	return bMyTurn;
}

void ARBNpc::MeleeFight(ARBCharacter* Foe, float DeltaSeconds)
{
	if (React(Foe, DeltaSeconds)) return;
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	const double Gap = To.Size2D();
	const bool bClub = Weapon && Weapon->IsClub();
	if (bClub && Weapon->IsSwinging()) return;
	FVector Spot;
	const bool bMine = TakeTurn(Foe, Spot);
	if (Gap > 1000.0) { Steer(Foe->GetActorLocation(), 520.f, DeltaSeconds); return; }
	if (!bMine)
	{
		// Circle, fists up, looking for a way in.
		if (Gap < 700.0) FaceFoe(Foe, DeltaSeconds);
		if (FVector::Dist2D(Spot, GetActorLocation()) > 70.0) Steer(Spot, Gap < 700.0 ? 240.f : 460.f, DeltaSeconds, Gap < 700.0);
		return;
	}
	const double Near = bClub ? 175.0 : 200.0;
	if (Gap > Near) { Steer(Foe->GetActorLocation(), 500.f, DeltaSeconds); return; }
	FaceFoe(Foe, DeltaSeconds);
	// Nobody kicks someone who is down.
	if (HitIn > 0.f || Foe->IsDowned()) return;
	if (bClub) { if (Weapon->Swing()) HitIn = FMath::FRandRange(0.95f, 1.6f); return; }
	HitIn = FMath::FRandRange(0.2f, 0.32f);
	Press(FMath::FRand() < (Foe->IsGuarding() ? 0.45f : 0.12f), To);
}

// Looks around for something solid to stand behind, with a spot one step away that has a clear shot.
bool ARBNpc::FindCover(const ARBCharacter* Foe, FVector& OutCover, FVector& OutPeek) const
{
	double Best = 1e9;
	const FVector Here = GetActorLocation(), Enemy = Foe->GetActorLocation();
	for (int32 I = 0; I < 24; ++I)
	{
		const double Angle = I * 6.2831853 / 12.0;
		const FVector At = Here + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (I < 12 ? 320.0 : 680.0);
		const double Away = FVector::Dist2D(At, Enemy);
		if (Away < 600.0 || Away > 1900.0 || CanSee(At, Foe)) continue;
		FHitResult Wall;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (GetWorld()->LineTraceSingleByObjectType(Wall, Here, At, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) continue;
		const FVector Line = (Enemy - At).GetSafeNormal2D(), Aside(-Line.Y, Line.X, 0);
		for (const double Side : { 190.0, -190.0 })
		{
			const FVector Out = At + Aside * Side;
			if (!CanSee(Out, Foe)) continue;
			const double Cost = FVector::Dist2D(At, Here) + FMath::Abs(Away - 1100.0) * 0.4;
			if (Cost < Best) { Best = Cost; OutCover = At; OutPeek = Out; }
		}
	}
	return Best < 1e8;
}

void ARBNpc::GunFight(ARBCharacter* Foe, float DeltaSeconds)
{
	if (React(Foe, DeltaSeconds)) { Weapon->SetAiming(false); return; }
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	const double Away = To.Size();
	// Up close, a pistol whip is quicker than aiming.
	if (Away < 190.0 && !bGunSeat)
	{
		Weapon->SetAiming(false);
		FaceFoe(Foe, DeltaSeconds);
		if (HitIn <= 0.f && !Foe->IsDowned()) { HitIn = 0.3f; Press(false, To); }
		return;
	}
	if (!bGunSeat && CoverIn <= 0.f)
	{
		CoverIn = FMath::FRandRange(2.2f, 3.4f);
		bHasCover = Away < 2000.0 && FindCover(Foe, Cover, Peek);
	}
	const bool bClear = Away < 1900.0 && CanSee(GetActorLocation(), Foe);
	const bool bReady = FireIn <= 0.45f;
	if (!bGunSeat && bHasCover)
	{
		// Behind cover between bursts, and out to the side to shoot.
		const FVector Spot = bReady ? Peek : Cover;
		if (FVector::Dist2D(Spot, GetActorLocation()) > 60.0 && !(bReady && bClear)) { Weapon->SetAiming(false); Steer(Spot, 430.f, DeltaSeconds); return; }
	}
	else if (!bClear) { Weapon->SetAiming(false); Steer(Foe->GetActorLocation(), 440.f, DeltaSeconds); return; }
	else if (!bGunSeat && Away < 620.0)
	{
		// Backing off keeps the gun useful.
		FaceFoe(Foe, DeltaSeconds);
		Steer(GetActorLocation() - To.GetSafeNormal2D() * 400.0, 300.f, DeltaSeconds, true);
	}
	if (!bClear) { Weapon->SetAiming(false); return; }
	if (!Weapon->IsAiming())
	{
		Weapon->SetAiming(true);
		FireIn = FMath::Max(FireIn, FMath::FRandRange(0.45f, 0.75f));
		ShotsLeft = FMath::RandRange(2, 4);
	}
	FaceFoe(Foe, DeltaSeconds);
	if (FireIn > 0.f || FMath::Abs(FMath::Fmod(To.Rotation().Yaw - GetActorRotation().Yaw + 540.0, 360.0) - 180.0) > 25.0) return;
	// Leads a moving target a little: standing still is dangerous, and so is running in a straight line.
	const FVector Lead = Foe->GetVelocity() * RB::LeadTime(Away, 2600.0, 0.65);
	if (!Weapon->Shoot(Foe->GetActorLocation() + FVector(0, 0, 20) + Lead + FMath::VRand() * (18.0 + Away * 0.045))) return;
	if (--ShotsLeft > 0) FireIn = 0.34f;
	else
	{
		ShotsLeft = FMath::RandRange(2, 4);
		FireIn = FMath::FRandRange(1.4f, 2.4f);
	}
}

void ARBNpc::PowerFight(ARBCharacter* Foe, float DeltaSeconds)
{
	if (React(Foe, DeltaSeconds)) return;
	const FVector To = Foe->GetActorLocation() - GetActorLocation();
	const double Reach = Talent->Reach();
	if (To.Size() > Reach) Steer(Foe->GetActorLocation(), 500.f * Talent->Pace(), DeltaSeconds);
	else
	{
		FaceFoe(Foe, DeltaSeconds);
		// Those who fight from afar drift sideways instead of standing there to be hit.
		if (Reach > 400.0 && To.Size() > 260.0)
		{
			if (TurnIn <= 0.f) { TurnIn = FMath::FRandRange(1.f, 2.4f); DetourSide = -DetourSide; }
			const FVector Aside(-To.GetSafeNormal2D().Y, To.GetSafeNormal2D().X, 0);
			Steer(GetActorLocation() + Aside * DetourSide * 400.0 + To.GetSafeNormal2D() * (To.Size() < 550.0 ? -260.0 : 60.0), 260.f, DeltaSeconds, true);
		}
	}
	if (To.Size() < 230.0 && !Foe->IsDowned() && HitIn <= 0.f) { HitIn = 0.28f; Press(FMath::FRand() < 0.2f, To); }
	Talent->Use(Talent->Think(Foe, false, DeltaSeconds), { To.GetSafeNormal(), Foe->GetActorLocation() }, DeltaSeconds);
}

void ARBNpc::WeaponFight(ARBCharacter* Foe, float DeltaSeconds)
{
	if (Talent) PowerFight(Foe, DeltaSeconds);
	else if (Weapon && Weapon->IsGun()) GunFight(Foe, DeltaSeconds);
	else MeleeFight(Foe, DeltaSeconds);
}

void ARBNpc::RideOn(ARBCharacter* Bearer, int32 Seat)
{
	SetTrapped(false);
	SetHeld(true, RB::EMove::Cradled);
	SetActorEnableCollision(false);
	AttachToActor(Bearer, FAttachmentTransformRules::KeepWorldTransform);
	SetActorRelativeLocation(FVector(-70, (Seat - 1) * 55.0, 60 + Seat * 15.0));
}

void ARBNpc::TakenBy(ARBCharacter* By, RB::EHold Hold)
{
	bWasTrapped |= bTrapped;
	SetTrapped(false);
	Super::TakenBy(By, Hold);
}

void ARBNpc::LetGoBy(ARBCharacter* By, const FVector& Velocity)
{
	Super::LetGoBy(By, Velocity);
	Post = Destination = GetActorLocation();
	// Set down on the street by someone friendly: that is a rescue.
	if (Team == ERBTeam::Civilian && bWasTrapped && Velocity.IsNearlyZero() && GetActorLocation().Z < 200.0) SetSafe();
}

void ARBNpc::SetSafe()
{
	if (bSafe) return;
	bSafe = true;
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorEnableCollision(true);
	SetTrapped(false);
	SetHeld(false);
	Post = Destination = GetActorLocation();
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		++Fx->Rescued;
		Fx->AddScore(100, TEXT("Rescued!"), GetActorLocation());
	}
}

void ARBNpc::GiveOrder(ERBOrder InOrder, const FVector& At, ARBCharacter* Who, int32 InPlace)
{
	Order = InOrder;
	Post = Destination = At;
	Quarry = Who;
	SquadPlace = InPlace;
	HoldLeft = RB::HoldLasts;
	// Drop whatever they were busy with.
	Target = nullptr;
	LookIn = 0.f;
	bMyTurn = false;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("ON IT!"), GetActorLocation() + FVector(0, 0, 130), FLinearColor(0.5f, 0.75f, 1.f));
}

// Whoever is still standing nearest to the place they were sent to.
ARBCharacter* ARBNpc::NextSuspect() const
{
	ARBCharacter* Best = nullptr;
	double BestAway = RB::AttackArea;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || It->IsHeld() || !IsFoe(*It)) continue;
		const double Away = FVector::Dist(It->GetActorLocation(), Post);
		if (Away < BestAway) { BestAway = Away; Best = *It; }
	}
	return Best;
}

bool ARBNpc::FollowOrder(float DeltaSeconds)
{
	const FVector Here = GetActorLocation();
	switch (Order)
	{
	case ERBOrder::Attack:
		if (!Quarry.IsValid() || Quarry->IsOut()) Quarry = NextSuspect();
		if (Quarry.IsValid()) { Target = Quarry; WeaponFight(Quarry.Get(), DeltaSeconds); return true; }
		if (FVector::Dist2D(Post, Here) > 400.0) { Steer(Post, 500.f, DeltaSeconds); return true; }
		// The place is clear. Keep it that way for a while.
		Order = ERBOrder::HoldHere;
		HoldLeft = RB::HoldAfterAttack;
		return true;

	case ERBOrder::HoldHere:
	{
		HoldLeft -= DeltaSeconds;
		if (HoldLeft <= 0.f) return false;
		const double FromPost = FVector::Dist2D(Post, Here);
		if (!RB::TooFarFromPost(FromPost))
		{
			ARBCharacter* Foe = PickFoe(static_cast<float>(RB::HoldSight));
			// Fists only go for those who come to them; a gun covers the rest.
			const bool bGun = Weapon && Weapon->IsGun();
			if (Foe && (bGun || FVector::Dist2D(Foe->GetActorLocation(), Post) < RB::HoldLeash)) { WeaponFight(Foe, DeltaSeconds); return true; }
		}
		HoldGuard(false);
		if (Weapon) Weapon->SetAiming(false);
		if (FromPost > 120.0) Steer(Post, 480.f, DeltaSeconds);
		return true;
	}

	case ERBOrder::Follow:
	{
		const ARBCharacter* Leader = Quarry.Get();
		if (!Leader) return false;
		const RB::FSpot Behind = RB::FollowSpot(SquadPlace);
		const FVector Spot = Leader->GetActorLocation() + FRotator(0, Leader->GetActorRotation().Yaw, 0).RotateVector(FVector(Behind.X, Behind.Y, 0));
		const double Away = FVector::Dist2D(Spot, Here);
		if (Away < 1300.0) { if (ARBCharacter* Foe = PickFoe(900.f)) { WeaponFight(Foe, DeltaSeconds); return true; } }
		HoldGuard(false);
		if (Weapon) Weapon->SetAiming(false);
		if (Away > 110.0) Steer(Spot, Away > 500.0 ? 720.f : 520.f, DeltaSeconds);
		return true;
	}

	case ERBOrder::Evacuate:
	{
		ARBNpc* Nearest = nullptr;
		double Best = FMath::Square(2500.0);
		for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
		{
			const double Distance = FVector::DistSquared(It->GetActorLocation(), Here);
			if (It->IsTrapped() && FMath::Abs(It->GetActorLocation().Z - Here.Z) < 200.0 && Distance < Best) { Best = Distance; Nearest = *It; }
		}
		if (!Nearest) return false;
		if (Best < FMath::Square(180.0)) Nearest->SetSafe();
		else Steer(Nearest->GetActorLocation(), 460.f, DeltaSeconds);
		return true;
	}

	default: return false;
	}
}

void ARBNpc::OnKnockedOut(AActor* Source)
{
	Super::OnKnockedOut(Source);
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Fx) return;
	const ARBCharacter* By = Cast<ARBCharacter>(Source);
	if (IsVillain()) Fx->AddScore(200, TEXT("Villain down!"), GetActorLocation());
	else if (Team == ERBTeam::Thug) Fx->AddScore(50, By && By->Team == ERBTeam::Police ? TEXT("Arrested!") : TEXT("Thug down!"), GetActorLocation());
	if (Team == ERBTeam::Civilian && By && By->Team == ERBTeam::Hero) Fx->AddScore(-100, TEXT("Civilian hurt"), GetActorLocation());
}

void ARBNpc::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ThinkIn -= DeltaSeconds;
	HitIn -= DeltaSeconds;
	FireIn -= DeltaSeconds;
	LookIn -= DeltaSeconds;
	TurnIn -= DeltaSeconds;
	TurnLeft -= DeltaSeconds;
	CoverIn -= DeltaSeconds;
	if (!CanAct()) { HoldGuard(false); if (IsOut() || IsDowned()) bMyTurn = false; return; }
	if (Grip->IsRooted()) return;

	if (bTrapped)
	{
		// Too scared to move, unless someone opens a portal down to the street.
		const ARBPortal* Way = ARBPortal::WayOut(this, 1800.f, nullptr);
		bLeaving = Way != nullptr;
		if (Way) Steer(Way->Doorstep(), 480.f, DeltaSeconds);
		return;
	}

	if (Team == ERBTeam::Civilian)
	{
		const ARBCharacter* Danger = RBCombat::NearestFoe(this, 900.f);
		bArmsUp = Danger != nullptr;
		const ARBPortal* Way = Danger ? ARBPortal::WayOut(this, 1200.f, Danger) : nullptr;
		bLeaving = Way != nullptr;
		if (Way) Steer(Way->Doorstep(), 500.f, DeltaSeconds);
		else if (Danger) Steer(GetActorLocation() + (GetActorLocation() - Danger->GetActorLocation()) * 3.0, 480.f, DeltaSeconds);
		else Wander(170.f, DeltaSeconds);
		return;
	}
	if (Team == ERBTeam::Thug)
	{
		if (bGunSeat)
		{
			// Off the truck, or the truck has stopped: from here on it is an ordinary fight.
			const UPrimitiveComponent* Under = GetMovementBase();
			const ARBVehicle* Truck = Under ? Cast<ARBVehicle>(Under->GetOwner()) : nullptr;
			SeatLeft = Truck && Truck->IsDriving() ? 1.f : SeatLeft - DeltaSeconds;
			if (SeatLeft <= 0.f) bGunSeat = false;
		}
		if (ARBCharacter* Foe = PickFoe(bRobber ? 1300.f : 3000.f)) WeaponFight(Foe, DeltaSeconds);
		else { HoldGuard(false); if (Weapon) Weapon->SetAiming(false); Wander(230.f, DeltaSeconds); }
		return;
	}

	// Police
	if (FollowOrder(DeltaSeconds)) return;
	Order = ERBOrder::Patrol;
	if (ARBCharacter* Foe = PickFoe(1500.f)) { WeaponFight(Foe, DeltaSeconds); return; }
	HoldGuard(false);
	if (Weapon) Weapon->SetAiming(false);
	Wander(190.f, DeltaSeconds);
}
