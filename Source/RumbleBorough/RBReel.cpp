#include "RBReel.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RBCity.h"
#include "RBCombat.h"
#include "RBGameMode.h"
#include "RBHero.h"
#include "RBNpc.h"
#include "RBWeapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogRBReel, Log, All);

namespace
{
	enum : int32 { Combos, Guarding, GangFight, Swinging, Strength, SceneCount };
	const TCHAR* Names[SceneCount] = { TEXT("combos"), TEXT("block and parry"), TEXT("gang fight"), TEXT("swinging"), TEXT("strength") };
	constexpr float Lengths[SceneCount] = { 9.f, 10.f, 18.f, 15.f, 17.f };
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
	Scene = Next;
	Clock = Before = TapIn = 0.f;
	Taps = BestCombo = Hooks = 0;
	TopSpeed = 0.0;
	ARBPlayerController* PC = Cast<ARBPlayerController>(GetWorld()->GetFirstPlayerController());
	ARBGameMode* Mode = GetWorld()->GetAuthGameMode<ARBGameMode>();
	if (!PC || !Mode) return;
	if (Scene >= SceneCount)
	{
		UE_LOG(LogRBReel, Display, TEXT("Reel finished"));
		PC->ConsoleCommand(TEXT("quit"));
		return;
	}
	PC->Play(Scene == Swinging ? 1 : Scene == Strength ? 0 : 2);
	Star = Cast<ARBHero>(PC->GetPawn());
	for (ARBHero* One : Mode->Heroes) if (One && One != Star.Get()) One->SetActorLocation(FVector(-RB::Shore + 350, -3000 + 300 * FMath::RandRange(0, 5), 200), false, nullptr, ETeleportType::TeleportPhysics);
	Stage = Scene == Swinging ? FVector(-RB::HalfX + 1500, 0, 110) : FVector(2000, 0, 110);
	Star->SetActorLocation(Stage, false, nullptr, ETeleportType::TeleportPhysics);
	PC->SetControlRotation(FRotator(-6, 0, 0));
	Blows = Star->GetBlowCount();
	if (Scene == Combos) for (int32 I = 0; I < 3; ++I) Thug(FVector(330 + I * 260, (I % 2 ? 170 : -60), 0), 0);
	if (Scene == Guarding) for (int32 I = 0; I < 3; ++I) Thug(FVector(420, (I - 1) * 260, 0), 0);
	if (Scene == GangFight || Scene == Strength) for (int32 I = 0; I < 9; ++I) Thug(FVector(900 + 130 * (I % 3), (I / 3 - 1) * 330, 0), I % 4 == 3 ? 2 : 1);
	Look = Stage + FVector(150, 0, 20);
	UE_LOG(LogRBReel, Display, TEXT("Scene: %s"), Names[Scene]);
}

void ARBReel::Report()
{
	if (Scene < 0 || Scene >= SceneCount || !Star.IsValid()) return;
	int32 Down = 0;
	for (const TWeakObjectPtr<ARBNpc>& One : Crew) Down += !One.IsValid() || One->IsOut();
	UE_LOG(LogRBReel, Display, TEXT("Result of %s: %d blows thrown, best combo %d hits, %d of %d enemies down, health %.0f of %.0f, %d hooks, top speed %.0f cm/s, travelled %.0f cm"),
		Names[Scene], Star->GetBlowCount() - Blows, BestCombo, Down, Crew.Num(), Star->Health, Star->MaxHealth, Hooks, TopSpeed, FVector::Dist2D(Star->GetActorLocation(), Stage));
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

void ARBReel::Film(float DeltaSeconds)
{
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const bool bOwnView = Scene == GangFight || Scene == Swinging || Scene == Strength;
	AActor* Wanted = bOwnView ? static_cast<AActor*>(Star.Get()) : this;
	PC->bAutoManageActiveCameraTarget = false;
	if (PC->GetViewTarget() != Wanted) PC->SetViewTarget(Wanted);
	const ARBCharacter* Foe = RBCombat::NearestFoe(Star.Get(), 1200.f);
	const FVector Middle = Foe ? (Star->GetActorLocation() + Foe->GetActorLocation()) * 0.5 : Star->GetActorLocation();
	Look = FMath::VInterpTo(Look, Middle, DeltaSeconds, 5.f);
	const FVector At = Look + FVector(-120, -560, 95);
	SetActorLocationAndRotation(At, (Look + FVector(0, 0, 15) - At).Rotation());
}

void ARBReel::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Scene < 0) { Clock += DeltaSeconds; if (Clock > 1.5f) Begin(0); return; }
	if (Scene >= SceneCount || !Star.IsValid()) return;
	Before = Clock;
	Clock += DeltaSeconds;
	if (Clock > Lengths[Scene]) { Begin(Scene + 1); return; }
	const FRBInput In = Scene == Combos ? Script(DeltaSeconds) : Scene == Swinging ? AutoSwing(DeltaSeconds) : Scene == Strength ? Strongman(DeltaSeconds) : AutoFight(DeltaSeconds);
	Star->Drive(In, DeltaSeconds);
	BestCombo = FMath::Max(BestCombo, Star->GetComboHits());
	TopSpeed = FMath::Max(TopSpeed, Star->GetVelocity().Size());
	Film(DeltaSeconds);
}
