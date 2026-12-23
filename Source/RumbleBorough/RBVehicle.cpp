#include "RBVehicle.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBArt.h"
#include "RBIce.h"
#include "RBNpc.h"
#include "RBWorldFx.h"

ARBVehicle::ARBVehicle() { Hull->SetCollisionProfileName(TEXT("PhysicsActor")); }

// A roof on posts with nothing in the windows, so the people inside can be seen.
void ARBVehicle::Cabin(double Back, double Front, double Wide, double Sill, double Top, double Gap, const FLinearColor& Color)
{
	using namespace RBArt;
	const double Middle = (Back + Front) * 0.5, Long = Front - Back;
	Part(this, Hull, EShape::Cube, FVector(Middle, 0, Top - 7), FVector(Long, Wide, 14), Color);
	const int32 Bays = FMath::Max(1, FMath::RoundToInt32(Long / Gap));
	for (int32 I = 0; I <= Bays; ++I)
	{
		for (const double Side : { -0.5, 0.5 })
		{
			Part(this, Hull, EShape::Cube, FVector(FMath::Lerp(Back + 6, Front - 6, static_cast<double>(I) / Bays), Side * (Wide - 12), (Sill + Top) * 0.5), FVector(12, 12, Top - Sill), Color);
		}
	}
}

void ARBVehicle::Assemble(ERBVehicle InKind, const FLinearColor& Color, bool bCab)
{
	using namespace RBArt;
	Kind = InKind;
	switch (Kind)
	{
	case ERBVehicle::Bus: Size = FVector(760, 250, 270); break;
	case ERBVehicle::Van: Size = FVector(460, 210, 220); break;
	case ERBVehicle::Truck: Size = FVector(640, 236, 290); break;
	// A pickup is only as tall as its bed, so people can stand in the back. The cab is for show.
	case ERBVehicle::Pickup: Size = FVector(480, 200, 110); break;
	default: Size = FVector(380, 190, 150); break;
	}
	const bool bBig = Kind == ERBVehicle::Bus || Kind == ERBVehicle::Truck;
	Hull->SetBoxExtent(Size * 0.5);
	Hull->SetMassOverrideInKg(NAME_None, bBig ? 4000.f : 1200.f, true);
	Hull->SetSimulatePhysics(true);

	const FLinearColor Dark(0.05f, 0.05f, 0.06f), Seats(0.2f, 0.15f, 0.13f);
	const double Floor = -Size.Z * 0.5, Half = Size.X * 0.5;
	switch (Kind)
	{
	case ERBVehicle::Car:
		Part(this, Hull, EShape::Cube, FVector(0, 0, -20), FVector(380, 185, 64), Color);
		Part(this, Hull, EShape::Sphere, FVector(118, 0, 8), FVector(150, 170, 44), Color);
		Part(this, Hull, EShape::Sphere, FVector(-150, 0, 8), FVector(90, 170, 40), Color);
		Part(this, Hull, EShape::Cube, FVector(-20, 0, 13), FVector(170, 150, 6), Seats);
		Cabin(-112, 62, 168, 10, 72, 90, Color);
		if (bCab)
		{
			Part(this, Hull, EShape::Cube, FVector(-20, 0, 84), FVector(34, 78, 20), FLinearColor(1.f, 0.95f, 0.75f));
			for (int32 I = 0; I < 9; ++I) Part(this, Hull, EShape::Cube, FVector(-144 + I * 36, 0, I % 2 ? -8 : -20), FVector(18, 190, 12), Dark);
		}
		break;
	case ERBVehicle::Bus:
		Part(this, Hull, EShape::Cube, FVector(0, 0, -45), FVector(760, 250, 120), Color);
		Part(this, Hull, EShape::Cube, FVector(0, 0, -22), FVector(764, 254, 14), FLinearColor(0.95f, 0.92f, 0.85f));
		Cabin(-Half, Half, 250, 14, 135, 126, Color);
		break;
	case ERBVehicle::Van:
		Part(this, Hull, EShape::Cube, FVector(-50, 0, 15), FVector(360, 206, 186), Color);
		Part(this, Hull, EShape::Cube, FVector(170, 0, -45), FVector(120, 206, 66), Color);
		Cabin(130, 222, 200, -14, 100, 100, Color);
		break;
	case ERBVehicle::Truck:
		Part(this, Hull, EShape::Cube, FVector(-90, 0, 20), FVector(460, 236, 250), FLinearColor(0.9f, 0.88f, 0.82f));
		Part(this, Hull, EShape::Cube, FVector(-90, 0, 40), FVector(464, 240, 44), Color);
		Part(this, Hull, EShape::Cube, FVector(0, 0, Floor + 50), FVector(640, 150, 30), Dark);
		Part(this, Hull, EShape::Cube, FVector(232, 0, -62), FVector(176, 220, 96), Color);
		Cabin(150, 306, 214, -16, 86, 160, Color);
		break;
	case ERBVehicle::Pickup:
		Part(this, Hull, EShape::Cube, FVector(0, 0, 2), FVector(480, 196, 60), Color);
		Part(this, Hull, EShape::Sphere, FVector(175, 0, 32), FVector(140, 176, 44), Color);
		for (const double Side : { -94.0, 94.0 }) Part(this, Hull, EShape::Cube, FVector(-118, Side, 62), FVector(236, 10, 44), Color);
		Part(this, Hull, EShape::Cube, FVector(-236, 0, 62), FVector(10, 196, 44), Color);
		Part(this, Hull, EShape::Cube, FVector(-118, 0, 50), FVector(228, 180, 8), Dark);
		Cabin(4, 112, 180, 30, 118, 110, Color);
		break;
	}
	for (const double X : { -Size.X * 0.32, Size.X * 0.32 })
	{
		Part(this, Hull, EShape::Cylinder, FVector(X, 0, Floor + 36), FVector(72, 72, Size.Y + 14), Dark, FRotator(0, 0, 90));
	}
	const double Lights = Floor + (bBig ? 82.0 : 52.0);
	for (const double Y : { -0.34, 0.34 })
	{
		Part(this, Hull, EShape::Sphere, FVector(Half, Size.Y * Y, Lights), FVector(20, 34, 34), FLinearColor(1.f, 0.95f, 0.6f));
		Part(this, Hull, EShape::Cube, FVector(-Half, Size.Y * Y, Lights), FVector(8, 30, 20), FLinearColor(0.8f, 0.04f, 0.03f));
	}
}

// Head and shoulders are all that show above the doors.
void ARBVehicle::Seat(ERBTeam Who, const FVector& At)
{
	using namespace RBArt;
	const bool bThug = Who == ERBTeam::Thug;
	static const FLinearColor Shirts[] = { {0.05f, 0.35f, 0.36f}, {0.6f, 0.04f, 0.03f}, {0.84f, 0.4f, 0.03f}, {0.2f, 0.09f, 0.48f}, {0.7f, 0.7f, 0.68f}, {0.1f, 0.32f, 0.06f} };
	const FLinearColor Shirt = bThug ? FLinearColor(0.42f, 0.03f, 0.03f) : Shirts[FMath::RandRange(0, 5)], Face(0.84f, 0.46f, 0.26f);
	People.Add(Part(this, Hull, EShape::Sphere, At + FVector(0, 0, 8), FVector(34, 58, 52), Shirt));
	People.Add(Part(this, Hull, EShape::Sphere, At + FVector(2, 0, 46), FVector(38, 38, 42), Face));
	People.Add(Part(this, Hull, EShape::Sphere, At + FVector(-4, 0, 55), FVector(40, 41, 34), bThug ? FLinearColor(0.05f, 0.03f, 0.02f) : FLinearColor(0.2f, 0.08f, 0.035f)));
	++Aboard;
}

void ARBVehicle::SetOff(const RB::FDrive& Route, ERBTeam InDriver, float InTopSpeed)
{
	Drive = Route;
	Driver = InDriver;
	TopSpeed = InTopSpeed;
	Pace = InTopSpeed * 0.6f;
	Toughness = Kind == ERBVehicle::Car ? 260.f : Kind == ERBVehicle::Bus || Kind == ERBVehicle::Truck ? 700.f : 420.f;
	bDriving = true;
	// Driven rather than simulated: it holds its lane, and people on the roof are carried along smoothly.
	Hull->SetSimulatePhysics(false);

	switch (Kind)
	{
	case ERBVehicle::Car:
		Seat(Driver, FVector(18, -40, -14));
		if (FMath::RandBool()) Seat(Driver, FVector(18, 40, -14));
		break;
	case ERBVehicle::Bus:
		for (int32 I = 0; I < 6; ++I) Seat(Driver, FVector(310 - I * 120, I % 2 ? 70 : -70, 28));
		break;
	case ERBVehicle::Van: Seat(Driver, FVector(172, -45, -8)); break;
	case ERBVehicle::Truck: Seat(Driver, FVector(222, -48, -12)); break;
	case ERBVehicle::Pickup: Seat(Driver, FVector(52, -42, 28)); break;
	}
	const RB::FPose At = Drive.Pose();
	SetActorLocationAndRotation(FVector(At.X, At.Y, Size.Z * 0.5 + 2.0), FRotator(0, At.Yaw, 0));
}

ARBNpc* ARBVehicle::AddGunman(bool bAlien)
{
	ARBNpc* Gunman = ARBNpc::Spawn(GetWorld(), ERBTeam::Thug, GetActorTransform().TransformPosition(FVector(-120, 0, Size.Z * 0.5 + 105)), bAlien, true);
	Gunman->SetActorRotation(GetActorRotation());
	return Gunman;
}

void ARBVehicle::StopDriving()
{
	if (!bDriving) return;
	bDriving = false;
	for (UStaticMeshComponent* Part : People) Part->SetVisibility(false);
	People.Empty();
	// They climb out on both sides.
	for (int32 I = 0; I < FMath::Min(Aboard, 4); ++I)
	{
		const FVector Door(120.0 - 110.0 * (I / 2), (I % 2 ? 1 : -1) * (Size.Y * 0.5 + 75.0), 0);
		FVector Out = GetActorTransform().TransformPosition(Door);
		Out.Z += 110.0 - Size.Z * 0.5;
		ARBNpc::Spawn(GetWorld(), Driver, Out);
	}
	Aboard = 0;
}

void ARBVehicle::KnockLoose(const FVector& Velocity)
{
	if (!bDriving) return;
	const FVector Onward = GetActorForwardVector() * Pace;
	StopDriving();
	Hull->SetSimulatePhysics(true);
	Hull->SetPhysicsLinearVelocity(Onward + Velocity);
	Hull->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * FMath::Min(140.0, Velocity.Size() * 0.12));
	SetLifeSpan(60.f);
}

void ARBVehicle::Dent(float Power, const FVector& Push)
{
	if (!bDriving) return;
	Toughness -= Power;
	Pace *= 0.7f;
	if (Toughness <= 0.f) KnockLoose(Push);
}

void ARBVehicle::StartRunaway(const FVector& Direction, float Speed)
{
	Heading = Direction.GetSafeNormal();
	Cruise = Speed;
	Course = GetActorLocation();
	for (int32 I = 0; I < 6; ++I) Seat(ERBTeam::Civilian, FVector(310 - I * 120, I % 2 ? 70 : -70, 28));
	Aboard = 0; // the director lets these passengers out
}

void ARBVehicle::Brake(float Amount)
{
	Cruise = FMath::Max(0.f, Cruise - Amount);
	if (!IsGetaway()) return;
	TopSpeed -= Amount;
	Pace = FMath::Min(Pace, TopSpeed);
	if (TopSpeed < 80.f) KnockLoose(FVector::ZeroVector);
}

void ARBVehicle::AddCold(float Amount)
{
	const bool bFast = IsRunaway() || IsGetaway();
	if (bDriving) Pace = FMath::Max(0.f, Pace - 1500.f * Amount);
	Brake((IsGetaway() ? 450.f : 130.f) * Amount);
	IceLeft = FMath::Max(IceLeft, Pace < 40.f && !IsRunaway() ? 6.f : 0.f);
	if (IceLeft <= 0.f || Ice || (!bFast && !bDriving)) return;
	Ice = ARBIce::Encrust(this, Hull, FVector(0, 0, -Size.Z * 0.5), Size.Y * 0.62, Size.Z * 1.1);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("FROZEN!"), GetActorLocation() + FVector(0, 0, 200), FLinearColor(0.6f, 0.9f, 1.f));
}

void ARBVehicle::RunDown(ARBCharacter* Victim)
{
	if (Victim->StandsFirm())
	{
		// The car comes off worse.
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) { Fx->Smack(Victim->GetActorLocation() + FVector(0, 0, 60), RB::EHit::Heavy, Victim, nullptr, "CRUNCH!"); Fx->AddShake(0.4f); }
		KnockLoose(GetActorForwardVector() * (Pace * -1.4) + FVector(0, 0, 380));
		return;
	}
	Victim->TakeHit(16.f, GetActorForwardVector() * (Pace * 0.9) + FVector(0, 0, 420), nullptr);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Smack(Victim->GetActorLocation() + FVector(0, 0, 60), RB::EHit::Heavy, nullptr, Victim, "WHAM!");
}

// Getaway drivers do not queue. They knock whatever is in front out of the lane.
void ARBVehicle::Shunt(ARBVehicle* Other)
{
	const FVector Forward = GetActorForwardVector(), Right = GetActorRightVector();
	const double Side = Right.Dot(Other->GetActorLocation() - GetActorLocation()) < 0.0 ? -1.0 : 1.0;
	const FVector Shove = Forward * (Pace * 0.7) + Right * (Side * 520.0) + FVector(0, 0, 330);
	if (Other->IsDriving()) Other->KnockLoose(Shove);
	else if (Other->Hull->IsSimulatingPhysics()) Other->Hull->SetPhysicsLinearVelocity(Shove);
	Pace *= 0.8f;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Smack(Other->GetActorLocation() + FVector(0, 0, 120), RB::EHit::Heavy, nullptr, nullptr, "CRUNCH!");
}

// How far the nose can go before it has to stop.
double ARBVehicle::GapAhead(bool& bOutBlocked)
{
	const FVector At = GetActorLocation(), Forward = GetActorForwardVector();
	const double Nose = Size.X * 0.5, Road = At.Z - Size.Z * 0.5;
	double Gap = 1.0e6;
	bOutBlocked = false;
	InWay = nullptr;
	// Someone who was held up just past the line waits for the next green. Someone moving is through already.
	const double PastLine = Pace < 200.f ? 200.0 : 60.0;
	if (!IsGetaway() && !Drive.IsTurning() && !Drive.HasGreen(GetWorld()->GetTimeSeconds()) && Drive.ToLine() > Nose - PastLine) Gap = Drive.ToLine() - Nose;

	// Look less far round corners, where straight ahead is the sidewalk.
	const double Look = Drive.IsTurning() ? 260.0 : 1100.0;
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	const FVector From(At.X, At.Y, Road + 75.0);
	TArray<FHitResult> Hits;
	GetWorld()->SweepMultiByObjectType(Hits, From, From + Forward * (Nose + Look), GetActorQuat(), Objects, FCollisionShape::MakeBox(FVector(20, Size.Y * 0.46, 32)), Params);
	for (const FHitResult& Hit : Hits)
	{
		const double Left = Hit.Distance - Nose;
		if (ARBCharacter* Person = Cast<ARBCharacter>(Hit.GetActor()))
		{
			if (Person->IsHeld()) continue;
			if (IsGetaway())
			{
				if (Left < 60.0 && Pace > 350.f && Person->Team != ERBTeam::Thug && Person->Team != ERBTeam::Boss) RunDown(Person);
				continue;
			}
		}
		if (ARBVehicle* Other = Cast<ARBVehicle>(Hit.GetActor()))
		{
			if (Other->IsDriving() && Barge > 0.f) continue;
			if (IsGetaway() && !Other->IsGetaway() && !Other->IsRunaway())
			{
				if (Left < 60.0 && Pace > 350.f) Shunt(Other);
				if (Pace > 350.f) continue;
			}
		}
		if (Left - 110.0 < Gap) { Gap = Left - 110.0; bOutBlocked = true; InWay = Hit.GetActor(); }
	}

	// A hole in the road, or a bridge that is no longer there.
	FHitResult Ground;
	const FVector Ahead = From + Forward * (Nose + FMath::Clamp(static_cast<double>(Pace) * 0.6, 120.0, 700.0));
	if (!GetWorld()->LineTraceSingleByObjectType(Ground, Ahead, Ahead - FVector(0, 0, 260), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) { Gap = 0.0; bOutBlocked = true; }
	return Gap;
}

void ARBVehicle::DriveOn(float DeltaSeconds)
{
	bool bBlocked = false;
	const double Want = RB::SafeSpeed(GapAhead(bBlocked), Drive.IsTurning() ? FMath::Min(TopSpeed, IsGetaway() ? 900.f : 480.f) : TopSpeed);
	if (!bDriving) return;
	Pace = static_cast<float>(FMath::Clamp(Want, FMath::Max(0.0, Pace - 1900.0 * DeltaSeconds), Pace + 520.0 * DeltaSeconds));

	Barge -= DeltaSeconds;
	Stuck = bBlocked && Pace < 25.f ? Stuck + DeltaSeconds : 0.f;
	Jammed = bBlocked && Pace < 25.f ? Jammed + DeltaSeconds : Pace > 200.f ? 0.f : Jammed;
	if (Jammed > 14.f && Drive.IsTurning())
	{
		// Stuck in the middle of a junction for this long, people get out and leave it.
		KnockLoose(FVector::ZeroVector);
		SetLifeSpan(20.f);
		return;
	}
	if (Stuck > 4.f)
	{
		// Nose a wreck out of the way.
		if (ARBVehicle* Wreck = Cast<ARBVehicle>(InWay.Get()); Wreck && !Wreck->IsDriving() && !Wreck->IsRunaway() && Wreck->Hull->IsSimulatingPhysics())
		{
			const FVector Aside = GetActorRightVector();
			const double Side = Aside.Dot(Wreck->GetActorLocation() - GetActorLocation()) < 0.0 ? -1.0 : 1.0;
			Wreck->Hull->SetPhysicsLinearVelocity(GetActorForwardVector() * 250.0 + Aside * Side * 420.0 + FVector(0, 0, 160));
		}
		// First push past other drivers, in case each is waiting for the other. If that is not it, go back the other way.
		if (Barge < -6.f) Barge = 2.f;
		else Drive.TurnBack();
		Stuck = 0.f;
	}

	Drive.Advance(Pace * DeltaSeconds, FMath::FRand());
	const RB::FPose Next = Drive.Pose();
	const FVector Was = GetActorLocation(), Now(Next.X, Next.Y, Was.Z);
	Hull->ComponentVelocity = (Now - Was) / FMath::Max(DeltaSeconds, 0.001f); // people jumping off keep this speed
	SetActorLocationAndRotation(Now, FRotator(0, Next.Yaw, 0));

	// The road went out from under it.
	FHitResult Ground;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	if (!GetWorld()->LineTraceSingleByObjectType(Ground, Now, Now - FVector(0, 0, Size.Z * 0.5 + 160.0), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) KnockLoose(FVector::ZeroVector);
}

void ARBVehicle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	IceLeft -= DeltaSeconds;
	if (Ice && IceLeft <= 0.f)
	{
		ARBIce::Chips(GetWorld(), GetActorLocation(), 120.f, FVector::ZeroVector);
		RBArt::Discard(Ice);
		Ice = nullptr;
	}
	if (bDriving && !Ice) DriveOn(DeltaSeconds);
	if (Cruise > 0.f && Hull->IsSimulatingPhysics())
	{
		HoldCourse();
	}
}

void ARBVehicle::HoldCourse()
{
	const FVector Right(-Heading.Y, Heading.X, 0), At = GetActorLocation();
	FVector Velocity = Heading * Cruise + Right * FMath::Clamp((Course - At).Dot(Right) * 1.5, -260.0, 260.0);
	Velocity.Z = FMath::Min(0.0, Hull->GetPhysicsLinearVelocity().Z);
	Hull->SetPhysicsLinearVelocity(Velocity);
	// Back upright and facing down the road after a knock.
	FQuat Turn = Heading.Rotation().Quaternion() * GetActorQuat().Inverse();
	Turn.EnforceShortestArcWith(FQuat::Identity);
	Hull->SetPhysicsAngularVelocityInDegrees((Turn.ToRotationVector() * (3.0 * 180.0 / PI)).GetClampedToMaxSize(120.0));

	const double Nose = Size.X * 0.5;
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It)
	{
		if (*It == this || It->IsRunaway()) continue;
		const FVector To = It->GetActorLocation() - At;
		const double Ahead = To.Dot(Heading), Off = To.Dot(Right), Side = Off < 0.0 ? -1.0 : 1.0;
		if (Ahead < 0.0 || FMath::Abs(Off) > 260.0 || FMath::Abs(To.Z) > 400.0) continue;
		const FVector Shove = Heading * Cruise * 1.3 + Right * Side * 500.0 + FVector(0, 0, 420);
		// Nothing in the traffic holds up a runaway, and nor does a wreck.
		if (It->IsDriving()) { if (Ahead < Nose + 420.0) It->KnockLoose(Shove); }
		else if (Ahead < Nose + 330.0 && It->Hull->IsSimulatingPhysics() && It->GetVelocity().Size() < 300.0) It->Hull->SetPhysicsLinearVelocity(Shove);
	}
	for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
	{
		if (It->IsHeld() || It->IsOut()) continue;
		const FVector To = It->GetActorLocation() - At;
		const double Ahead = To.Dot(Heading), Off = To.Dot(Right), Side = Off < 0.0 ? -1.0 : 1.0;
		if (Ahead < 0.0 || Ahead > Nose + 900.0 || FMath::Abs(Off) > 210.0 || FMath::Abs(To.Z) > 250.0) continue;
		// People jump clear if they can. Anyone still in front is thrown clear.
		if (Ahead > Nose + 130.0) It->Dodge(Right * Side);
		else if (It->GetVelocity().Size() < 400.0) It->TakeHit(8.f, Right * Side * 650.0 + Heading * 250.0 + FVector(0, 0, 380), nullptr);
	}
}
