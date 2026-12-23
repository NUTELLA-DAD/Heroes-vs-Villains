#include "RBReel.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RBBuilding.h"
#include "RBCity.h"
#include "RBCombat.h"
#include "RBGameMode.h"
#include "RBGecko.h"
#include "RBHero.h"
#include "RBLightning.h"
#include "RBNpc.h"
#include "RBWeapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogRBReel, Log, All);

namespace
{
	enum : int32 { Combos, Guarding, GangFight, Swinging, Climbing, Leading, Strength, Storm, SceneCount };
	const TCHAR* Names[SceneCount] = { TEXT("combos"), TEXT("block and parry"), TEXT("gang fight"), TEXT("swinging"), TEXT("climbing"), TEXT("leading the police"), TEXT("strength"), TEXT("storm") };
	constexpr float Lengths[SceneCount] = { 9.f, 10.f, 18.f, 15.f, 17.f, 24.f, 17.f, 14.f };
}

ARBReel::ARBReel()
{
	PrimaryActorTick.bCanEverTick = true;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->SetFieldOfView(70.f);
}

bool ARBReel::IsRequested() { return FParse::Param(FCommandLine::Get(), TEXT("Reel")); }

ARBNpc* ARBReel::Thug(const FVector& Off, int32 Kind)
{
	ARBNpc* Made = ARBNpc::Spawn(GetWorld(), ERBTeam::Thug, Stage + Off, Kind == 2);
	// Kind 0 is bare hands, 1 is whatever they brought, 2 is an alien.
	if (Kind == 0 && Made->GetWeapon()) Made->GetWeapon()->Knock(FVector::ZeroVector);
	Crew.Add(Made);
	return Made;
}

void ARBReel::Begin(int32 Next)
{
	Report();
	for (const TWeakObjectPtr<ARBNpc>& One : Crew) if (One.IsValid()) One->Destroy();
	Crew.Empty();
	for (const TWeakObjectPtr<ARBNpc>& One : Officers) if (One.IsValid()) One->Destroy();
	Officers.Empty();
	if (Bystander.IsValid()) Bystander->Destroy();
	ShieldHits = 0;
	bCaught = bDived = false;
	Scene = Next;
	Clock = Before = TapIn = 0.f;
	Taps = BestCombo = Hooks = 0;
	TopSpeed = Crawled = Highest = 0.0;
	bFlung = false;
	Hidden = LastRise = Blinded = Unseen = 0.0;
	ARBPlayerController* PC = Cast<ARBPlayerController>(GetWorld()->GetFirstPlayerController());
	ARBGameMode* Mode = GetWorld()->GetAuthGameMode<ARBGameMode>();
	if (!PC || !Mode) return;
	if (Scene >= SceneCount)
	{
		UE_LOG(LogRBReel, Display, TEXT("Reel finished"));
		PC->ConsoleCommand(TEXT("quit"));
		return;
	}
	PC->Play(Scene == Swinging || Scene == Climbing ? 1 : Scene == Strength ? 0 : Scene == Storm ? 4 : 2);
	Star = Cast<ARBHero>(PC->GetPawn());
	for (ARBHero* One : Mode->Heroes) if (One && One != Star.Get()) One->SetActorLocation(FVector(-RB::Shore + 350, -3000 + 300 * FMath::RandRange(0, 5), 200), false, nullptr, ETeleportType::TeleportPhysics);
	Stage = Scene == Swinging ? FVector(-RB::HalfX + 1500, 0, 110) : FVector(2000, 0, 110);
	Star->SetActorLocation(Stage, false, nullptr, ETeleportType::TeleportPhysics);
	// Whatever happened to them in the last scene stays there.
	UE_LOG(LogRBReel, Display, TEXT("Before %s: %s"), Names[Scene], *Star->Condition());
	Star->Recover();
	PC->SetControlRotation(FRotator(-6, 0, 0));
	if (Scene == Climbing)
	{
		// Starts a few steps from the nearest building on either side of the street.
		double Nearest = 1e9;
		for (const FVector& Way : { FVector::RightVector, FVector::LeftVector })
		{
			FHitResult Wall;
			const FVector From = Stage + FVector(0, 0, 150);
			if (!GetWorld()->LineTraceSingleByObjectType(Wall, From, From + Way * 6000.0, FCollisionObjectQueryParams(ECC_WorldStatic)) || Wall.Distance > Nearest) continue;
			Nearest = Wall.Distance;
			WallWay = Way;
		}
		if (Nearest < 1e8) Stage += WallWay * (Nearest - 260.0);
		else UE_LOG(LogRBReel, Warning, TEXT("No wall to climb"));
		Star->SetActorLocation(Stage, false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(WallWay.Rotation());
		for (int32 I = 0; I < 3; ++I) Thug(WallWay * -900.0 + FVector((I - 1) * 420, 0, 0), I);
	}
	Blows = Star->GetBlowCount();
	if (Scene == Combos) for (int32 I = 0; I < 3; ++I) Thug(FVector(330 + I * 260, (I % 2 ? 170 : -60), 0), 0);
	if (Scene == Guarding) for (int32 I = 0; I < 3; ++I) Thug(FVector(420, (I - 1) * 260, 0), 0);
	if (Scene == GangFight || Scene == Strength || Scene == Storm) for (int32 I = 0; I < 9; ++I) Thug(FVector(900 + 130 * (I % 3), (I / 3 - 1) * 330, 0), I % 4 == 3 ? 2 : 1);
	if (Scene == Leading)
	{
		for (int32 I = 0; I < 4; ++I) Thug(FVector(1300 + 200 * (I / 2), (I % 2 ? 200 : -200), 0), I % 2);
		for (int32 I = 0; I < 5; ++I) Officers.Add(ARBNpc::Spawn(GetWorld(), ERBTeam::Police, Stage + FVector(-350 - 150 * (I / 2), (I % 2 ? 200 : -200), 0)));
	}
	// Someone right in the line of sight, who must not draw the order away from the gang.
	if (Scene == Leading) Bystander = ARBNpc::Spawn(GetWorld(), ERBTeam::Civilian, Stage + FVector(420, 40, 0));
	Look = Stage + FVector(150, 0, 20);
	UE_LOG(LogRBReel, Display, TEXT("Scene: %s"), Names[Scene]);
}

void ARBReel::Report()
{
	if (Scene < 0 || Scene >= SceneCount || !Star.IsValid()) return;
	int32 Down = 0;
	for (const TWeakObjectPtr<ARBNpc>& One : Crew) Down += !One.IsValid() || One->IsOut();
	UE_LOG(LogRBReel, Display, TEXT("Result of %s: %d blows thrown, best combo %d hits, %d of %d enemies down, health %.0f of %.0f, %d hooks, top speed %.0f cm/s, travelled %.0f cm, camera behind a wall for %.2f s, too close to see the hero for %.2f s"),
		Names[Scene], Star->GetBlowCount() - Blows, BestCombo, Down, Crew.Num(), Star->Health, Star->MaxHealth, Hooks, TopSpeed, FVector::Dist2D(Star->GetActorLocation(), Stage), Blinded, Unseen);
}

// Moves, and presses taken off a list of moments.
FRBInput ARBReel::Script(float DeltaSeconds)
{
	FRBInput In;
	auto At = [this](float When) { return Before < When && Clock >= When; };
	In.bPrimaryPressed = At(1.f) || At(1.24f) || At(1.48f) || At(1.74f) || At(3.6f) || At(4.3f) || At(4.6f) || At(6.5f) || At(6.74f) || At(6.98f);
	In.bHeavyPressed = At(3.82f) || At(4.9f) || At(7.25f);
	In.bJumpPressed = At(4.12f);
	In.bJump = Clock > 4.12f && Clock < 4.5f;
	In.bPrimary = In.bPrimaryPressed;
	return In;
}

FRBInput ARBReel::AutoFight(float DeltaSeconds)
{
	FRBInput In;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 6000.f);
	if (!Foe || !PC) return In;
	const FVector To = Foe->GetActorLocation() - Star->GetActorLocation();
	PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), FRotator(-9, To.Rotation().Yaw, 0), DeltaSeconds, 5.f));
	TapIn -= DeltaSeconds;
	bool bIncoming = false;
	for (const TWeakObjectPtr<ARBNpc>& One : Crew)
	{
		if (!One.IsValid() || One->IsOut() || FVector::Dist(One->GetActorLocation(), Star->GetActorLocation()) > 300.0) continue;
		bIncoming |= One->IsWindingUp() || (One->GetWeapon() && One->GetWeapon()->IsSwinging());
	}
	// The first few seconds of the guard scene only block, to show the guard holding.
	const bool bGuardOnly = Scene == Guarding && Clock < 4.f;
	if (bGuardOnly || (bIncoming && !Star->IsStriking())) { In.bGuard = true; return In; }
	if (To.Size2D() > 270.0)
	{
		const FRotator Off(0, To.Rotation().Yaw - PC->GetControlRotation().Yaw, 0);
		In.Move = FVector2D(Off.Vector().Y, Off.Vector().X);
	}
	else if (TapIn <= 0.f)
	{
		TapIn = 0.22f;
		if (++Taps % 5 == 0) In.bHeavyPressed = true;
		else In.bPrimaryPressed = true;
	}
	return In;
}

// Holds on through the bottom of each arc and lets go on the way up.
FRBInput ARBReel::AutoSwing(float DeltaSeconds)
{
	FRBInput In;
	In.Move = FVector2D(0, 1);
	const float Beat = FMath::Fmod(Clock, 1.75f);
	In.bSecondary = Clock > 0.8f && Beat < 1.35f;
	In.bSecondaryPressed = In.bSecondary && Beat < DeltaSeconds * 1.5f;
	const bool bNow = Star->GetCharacterMovement()->GravityScale == 0.f;
	if (bNow && !bHung) ++Hooks;
	bHung = bNow;
	// Turns round before running out of city.
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && FMath::Abs(Star->GetActorLocation().X) > RB::HalfX - 900.0)
	{
		const double Home = Star->GetActorLocation().X > 0.0 ? 180.0 : 0.0;
		PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), FRotator(-6, Home, 0), DeltaSeconds, 3.f));
	}
	return In;
}

FRBInput ARBReel::Climb(float DeltaSeconds)
{
	FRBInput In;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBGecko* Gecko = Cast<ARBGecko>(Star.Get());
	if (!Gecko || !PC) return In;
	auto At = [this](float When) { return Before < When && Clock >= When; };
	auto During = [this](float From, float To) { return Clock >= From && Clock < To; };
	// Looks at the wall while climbing, then back over his shoulder at the street.
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 5000.f);
	const FRotator View = Clock < 6.f || !Foe ? FRotator(8, WallWay.Rotation().Yaw, 0) : (Foe->GetActorLocation() - Star->GetActorLocation()).Rotation();
	PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), View, DeltaSeconds, 7.f));
	if (During(0.5f, 3.6f)) In.Move.Y = 1.0;
	else if (During(3.6f, 5.6f)) In.Move.X = 1.0;
	In.bJumpPressed = At(0.9f) || At(14.4f);
	In.bJump = During(0.9f, 1.2f) || During(14.4f, 14.8f);
	// Two quick strikes, then a long one that brings someone back.
	In.bGrabPressed = At(7.2f) || At(10.2f);
	In.bGrab = During(7.2f, 7.25f) || During(10.2f, 11.4f);
	In.bPrimaryPressed = In.bPrimary = At(8.6f);
	In.bCommandPressed = At(12.6f);
	if (Gecko->IsClinging()) Crawled += Star->GetVelocity().Size() * DeltaSeconds;
	Highest = FMath::Max(Highest, Star->GetActorLocation().Z);
	bFlung |= Gecko->HasSomeone();
	if (Gecko->IsHidden()) Hidden += DeltaSeconds;
	if (At(3.5f) || At(6.5f)) UE_LOG(LogRBReel, Display, TEXT("Gecko on the wall: %s, height %.0f cm"), Gecko->IsClinging() ? TEXT("yes") : TEXT("no"), Star->GetActorLocation().Z);
	if (At(16.5f)) UE_LOG(LogRBReel, Display, TEXT("Gecko: crawled %.0f cm, highest %.0f cm, %d tongue strikes landed, caught someone %s, hid for %.1f s"), Crawled, Highest, Gecko->GetLashes(), bFlung ? TEXT("yes") : TEXT("no"), Hidden);
	return In;
}

// Bulk: a pitch, a spin throw, a charge, then the highest leap and a slam, all at whoever is nearest.
FRBInput ARBReel::Strongman(float DeltaSeconds)
{
	FRBInput In;
	auto At = [this](float When) { return Before < When && Clock >= When; };
	auto During = [this](float From, float To) { return Clock >= From && Clock < To; };
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 6000.f);
	if (PC && Foe) PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), (Foe->GetActorLocation() - Star->GetActorLocation()).Rotation(), DeltaSeconds, 6.f));
	In.bLiftPressed = At(0.8f) || At(4.2f);
	In.bPrimaryPressed = In.bPrimary = At(2.4f);
	In.bSecondary = During(5.8f, 7.6f) || During(11.5f, 12.4f) || At(13.7f);
	In.bSecondaryPressed = At(5.8f) || At(11.5f) || At(13.7f);
	In.bCommandPressed = At(9.2f);
	return In;
}

// Lightning Man: shots, a mallet jump with a strike from the air, a large strike on the ground, then a combo.
FRBInput ARBReel::CallStorm(float DeltaSeconds)
{
	FRBInput In;
	const ARBLightning* Man = Cast<ARBLightning>(Star.Get());
	if (!Man) return In;
	auto At = [this](float When) { return Before < When && Clock >= When; };
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 6000.f);
	if (PC && Foe) PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), (Foe->GetActorLocation() - Star->GetActorLocation()).Rotation(), DeltaSeconds, 6.f));
	In.bSecondaryPressed = At(1.f) || At(1.7f) || At(2.4f);
	In.bGrabPressed = At(4.f);
	In.Move.Y = Clock > 3.8f && Clock < 5.f ? 1.0 : 0.0;
	In.bHeavyPressed = At(5.f) || At(8.f);
	In.bPrimaryPressed = In.bPrimary = At(9.5f) || At(9.75f) || At(10.f) || At(10.3f);
	Highest = FMath::Max(Highest, Star->GetActorLocation().Z);
	// So a move that did not happen, or a launch nobody asked for, can be explained.
	if (In.bGrabPressed || In.bHeavyPressed || In.bSecondaryPressed) UE_LOG(LogRBReel, Display, TEXT("Asked at %.1f s: %s"), Clock, *Star->Condition());
	const double Rising = Star->GetVelocity().Z;
	if (Rising > 0.0 && Rising - LastRise > 1200.0) UE_LOG(LogRBReel, Display, TEXT("Thrown up at %.0f cm/s at %.1f s: %s"), Rising, Clock, *Star->Condition());
	LastRise = Rising;
	if (At(13.f)) UE_LOG(LogRBReel, Display, TEXT("Lightning Man: %d shots that jumped %d times, %d bolts called down, highest %.0f cm"), Man->GetShots(), Man->GetArcs(), Man->GetBolts(), Highest);
	return In;
}

void ARBReel::LogSquad(const TCHAR* When) const
{
	int32 Orders[5] = {}, Out = 0;
	double Furthest = 0.0;
	for (const TWeakObjectPtr<ARBNpc>& One : Officers)
	{
		if (!One.IsValid() || One->IsOut()) { ++Out; continue; }
		++Orders[static_cast<int32>(One->GetOrder())];
		Furthest = FMath::Max(Furthest, FVector::Dist2D(One->GetActorLocation(), Star->GetActorLocation()));
	}
	UE_LOG(LogRBReel, Display, TEXT("%s: %d on patrol, %d holding, %d attacking, %d evacuating, %d following, %d out, furthest %.0f cm from the leader"), When,
		Orders[0], Orders[1], Orders[2], Orders[3], Orders[4], Out, Furthest);
}

FRBInput ARBReel::Lead(float DeltaSeconds)
{
	FRBInput In;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBHero1* Captain = Cast<ARBHero1>(Star.Get());
	if (!Captain || !PC) return In;
	auto At = [this](float When) { return Before < When && Clock >= When; };
	auto During = [this](float From, float To) { return Clock >= From && Clock < To; };
	// Looks at the gang, then at quiet ground behind him.
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 5000.f);
	const FVector To = Foe ? Foe->GetActorLocation() - Star->GetActorLocation() - FVector(0, 0, 60) : FVector::ForwardVector;
	FRotator View = Clock < 9.f && Foe ? To.Rotation() : FRotator(-14, 180, 0);
	PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), View, DeltaSeconds, 8.f));
	// Two taps, then a long press.
	In.bCommandPressed = At(1.f) || At(11.f) || At(17.f);
	In.bCommand = During(1.f, 1.1f) || During(11.f, 11.1f) || During(17.f, 17.7f);
	In.bGrabPressed = At(1.8f) || At(5.f) || At(21.9f);
	In.bJumpPressed = At(21.5f);
	In.bJump = During(21.5f, 21.9f);
	ShieldHits = FMath::Max(ShieldHits, Captain->GetFlight().Hits);
	bCaught |= Clock > 2.f && !Captain->GetFlight().bOut;
	bDived |= Captain->IsDiving();
	if (In.bCommandPressed) UE_LOG(LogRBReel, Display, TEXT("Giving an order: %s"), *Star->Condition());
	if (At(1.5f)) LogSquad(TEXT("Told to attack"));
	if (At(8.f)) LogSquad(TEXT("After the attack"));
	if (At(11.5f)) LogSquad(TEXT("Told to hold"));
	if (At(16.5f)) LogSquad(TEXT("Holding"));
	if (At(18.f)) LogSquad(TEXT("Rallied"));
	if (At(21.f)) LogSquad(TEXT("Following"));
	if (At(23.5f)) UE_LOG(LogRBReel, Display, TEXT("Shield: most hits in one throw %d, caught %s, dived %s, inspired %s"), ShieldHits, bCaught ? TEXT("yes") : TEXT("no"), bDived ? TEXT("yes") : TEXT("no"), Star->IsInspired() ? TEXT("yes") : TEXT("no"));
	return In;
}

void ARBReel::Film(float DeltaSeconds)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bOwnView = Scene == GangFight || Scene == Swinging || (Scene == Climbing && Clock < 6.f) || Scene == Leading || Scene == Strength || Scene == Storm;
	AActor* Wanted = bOwnView ? static_cast<AActor*>(Star.Get()) : this;
	PC->bAutoManageActiveCameraTarget = false;
	if (PC->GetViewTarget() != Wanted) PC->SetViewTarget(Wanted);
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 1200.f);
	const FVector Middle = Foe ? (Star->GetActorLocation() + Foe->GetActorLocation()) * 0.5 : Star->GetActorLocation();
	if (Scene == Climbing)
	{
		// From out over the street, to see his face and where the tongue comes from.
		const FVector Mid = Star->GetActorLocation(), Eye = Mid - WallWay * 420.0 + FVector(330, 0, 60);
		SetActorLocationAndRotation(Eye, (Mid - Eye).Rotation());
		return;
	}
	Look = FMath::VInterpTo(Look, Middle, DeltaSeconds, 5.f);
	const FVector At = Look + FVector(-120, -560, 95);
	SetActorLocationAndRotation(At, (Look + FVector(0, 0, 15) - At).Rotation());
}

void ARBReel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Scene < 0) { Clock += DeltaSeconds; if (Clock > 1.5f) { FParse::Value(FCommandLine::Get(), TEXT("ReelScene="), Only); Begin(FMath::Clamp(Only, 0, SceneCount - 1)); } return; }
	if (Scene >= SceneCount || !Star.IsValid()) return;
	Before = Clock;
	Clock += DeltaSeconds;
	if (Clock > Lengths[Scene]) { Begin(Only >= 0 ? static_cast<int32>(SceneCount) : Scene + 1); return; }
	const FRBInput In = Scene == Combos ? Script(DeltaSeconds) : Scene == Swinging ? AutoSwing(DeltaSeconds) : Scene == Climbing ? Climb(DeltaSeconds) : Scene == Leading ? Lead(DeltaSeconds) : Scene == Strength ? Strongman(DeltaSeconds) : Scene == Storm ? CallStorm(DeltaSeconds) : AutoFight(DeltaSeconds);
	Star->Drive(In, DeltaSeconds);
	BestCombo = FMath::Max(BestCombo, Star->GetComboHits());
	TopSpeed = FMath::Max(TopSpeed, Star->GetVelocity().Size());
	Film(DeltaSeconds);
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager || PC->GetViewTarget() != Star.Get()) return;
	if (PC->HiddenActors.Contains(Star.Get())) Unseen += DeltaSeconds;
	const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
	if (Scene == Storm && FMath::FloorToInt32(Before * 2.f) != FMath::FloorToInt32(Clock * 2.f))
	{
		const UCharacterMovementComponent* Move = Star->GetCharacterMovement();
		UE_LOG(LogRBReel, Display, TEXT("At %.1f s: hero %s, camera %.0f cm away, in the air %s, standing on %s; %s"), Clock, *Star->GetActorLocation().ToCompactString(), FVector::Dist(Eye, Star->GetActorLocation()),
			Move->IsFalling() ? TEXT("yes") : TEXT("no"), *GetNameSafe(Star->GetMovementBase() ? Star->GetMovementBase()->GetOwner() : nullptr), *Star->Condition());
	}
	for (TActorIterator<ARBBuilding> It(GetWorld()); It; ++It)
	{
		if (It->IsInside(Star->GetActorLocation())) return;
		if (!It->IsInside(Eye)) continue;
		// Looking in through a hole that someone smashed is fine.
		FHitResult Wall;
		if (!GetWorld()->LineTraceSingleByObjectType(Wall, Eye, Star->GetActorLocation() + FVector(0, 0, 45), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams())) continue;
		if (Blinded == 0.0) UE_LOG(LogRBReel, Display, TEXT("Camera behind a wall at %.1f s: camera %s, hero %s, %s in between"), Clock, *Eye.ToCompactString(), *Star->GetActorLocation().ToCompactString(), *GetNameSafe(Wall.GetActor()));
		Blinded += DeltaSeconds;
		return;
	}
}
