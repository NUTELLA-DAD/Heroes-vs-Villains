#include "RBGecko.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBGrip.h"
#include "RBNpc.h"
#include "RBProp.h"
#include "RBTether.h"
#include "RBVehicle.h"
#include "RBWeapon.h"
#include "RBWorldFx.h"
#include "Rules/RBStars.h"

namespace
{
	const FLinearColor TonguePink(0.8f, 0.12f, 0.2f);
	const TCHAR* TongueBone = TEXT("tongue");
	const TCHAR* HiddenSkin = TEXT("/Game/Custom/M_Gecko_Hidden");

	RB::FVec3 RulesVec(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector WorldVec(const RB::FVec3& V) { return FVector(V.X, V.Y, V.Z); }

	// The strike in the terms every other blow uses, so guards, bubbles and staggers treat it the same way.
	RB::FStrike Sting(bool bAmbush)
	{
		RB::FStrike S{};
		S.Clip = RB::EMove::Lash;
		S.Hurt = 0.2f;
		S.Push = bAmbush ? 900.f : 420.f;
		S.Lift = bAmbush ? 420.f : 0.f;
		S.Stop = bAmbush ? 0.09f : 0.05f;
		S.bHeavy = bAmbush;
		S.Light = S.Heavy = RB::NoStrike;
		return S;
	}
}

ARBGecko::ARBGecko()
{
	Stars = 2;
	BodyType = ERBBody::Small;
	Title = TEXT("GECKO");
	Blurb = TEXT("Swings by his tongue and walks up walls");
	Controls = TEXT("LMB combo | hold RMB to swing, let go to fly, hold again to catch the next one | jump at a wall and keep pushing to crawl on it, Space leaps off, Shift drops | E tongue strike, hold E to grab and let go to fling | R blend in | Q have Bulk spin you, Space to let go");
	RunSpeed = 900.f;
	Look.Suit = FLinearColor(0.03f, 0.3f, 0.07f);
	Look.Accent = FLinearColor(0.45f, 0.62f, 0.03f);
	Look.Skin = FLinearColor(0.05f, 0.38f, 0.1f);
	Look.Bulk = 0.9f;
}

void ARBGecko::BuildBody()
{
	using namespace RBArt;
	Super::BuildBody();
	// Only seen until his own design is imported: a crested hood, big round eyes and a curled tail.
	const FLinearColor Scale(0.04f, 0.32f, 0.08f), Lime(0.45f, 0.62f, 0.03f), Amber(0.95f, 0.5f, 0.03f);
	Part(this, Head, EShape::Cone, FVector(-8, 0, 34), FVector(66, 40, 44), Scale);
	for (const double Side : { -1.0, 1.0 })
	{
		Part(this, Head, EShape::Sphere, FVector(24, 28 * Side, 16), FVector(28, 28, 28), Scale);
		Part(this, Head, EShape::Sphere, FVector(33, 31 * Side, 16), FVector(18, 18, 18), Amber);
	}
	for (int32 I = 0; I < 9; ++I)
	{
		const double Turn = I * 0.75, Wide = 26.0 - I * 2.4;
		Part(this, Body, EShape::Sphere, FVector(-40 - Wide * 0.4, FMath::Sin(Turn) * Wide - 8.0, 44 - FMath::Cos(Turn) * Wide), FVector(20 - I * 1.4), I % 2 ? Lime : Scale);
	}
	Cable = Part(this, Body, EShape::Cylinder, FVector::ZeroVector, FVector(1.0), TonguePink);
	Tip = Part(this, Body, EShape::Sphere, FVector::ZeroVector, FVector(22.0), TonguePink);
	for (UStaticMeshComponent* One : { Cable.Get(), Tip.Get() })
	{
		One->SetUsingAbsoluteLocation(true);
		One->SetUsingAbsoluteRotation(true);
		One->SetUsingAbsoluteScale(true);
		One->SetVisibility(false);
	}
}

FVector ARBGecko::LineFrom() const
{
	const USkeletalMeshComponent* Skin = GetMesh();
	if (Skin && Skin->DoesSocketExist(TongueBone)) return Skin->GetSocketLocation(TongueBone);
	return Head ? Head->GetComponentLocation() + GetActorForwardVector() * 34.0 : GetActorLocation() + FVector(0, 0, 50);
}

FVector ARBGecko::PushOf(const FRBInput& Input) const
{
	const FRotator Yaw(0, GetControlRotation().Yaw, 0);
	return (FRotationMatrix(Yaw).GetUnitAxis(EAxis::X) * Input.Move.Y + FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y) * Input.Move.X).GetClampedToMaxSize(1.0);
}

void ARBGecko::Weightless(bool bOn)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const UCharacterMovementComponent* Usual = GetClass()->GetDefaultObject<ARBCharacter>()->GetCharacterMovement();
	Move->GravityScale = bOn ? 0.f : Usual->GravityScale;
	Move->AirControl = bOn ? 0.f : Usual->AirControl;
}

void ARBGecko::Travel(const FRBInput& Input)
{
	// Full hands, or a power given in place of his own, leave no way to hold on.
	if (Grip->IsEmpty() && !Talent) return;
	LetGo(false);
	StopZip();
	DropCatch();
	Tongue.Return();
	if (bClinging) Unstick(Out * 150.0, 0.5f);
}

void ARBGecko::UsePowers(const FRBInput& Input, float DeltaSeconds)
{
	StickIn -= DeltaSeconds;
	if (IsHeld())
	{
		LetGo(false);
		StopZip();
		DropCatch();
		bClinging = bRounding = false;
		// Being spun by Bulk: choose the moment to let go.
		if (Input.bJumpPressed && Tether.IsValid()) { Tether->Release(AimDirection()); Tether = nullptr; }
		return;
	}
	if (Input.bCommandPressed && CanAct())
	{
		if (Hide.IsOn()) Reveal();
		else if (Hide.Begin()) { ShowSkin(true); Say(TEXT("Now you see me...")); }
		else Say(TEXT("Not yet"));
	}
	UseTongue(Input, DeltaSeconds);
	if (bZipping) { Zip(Input, DeltaSeconds); return; }
	// From a wall, a swing starts as soon as there is something to swing from; until then he stays put.
	if (!bClinging || Input.bSecondary) Swing(Input, DeltaSeconds);
	if (bClinging) Crawl(Input, DeltaSeconds);
	else if (!bHooked && !Input.bSecondary) TryCling(Input);
}

// ---------------------------------------------------------------- Walls

void ARBGecko::TryCling(const FRBInput& Input)
{
	const FVector Push = PushOf(Input);
	if (StickIn > 0.f || Push.Size() < 0.4 || !GetCharacterMovement()->IsFalling() || !CanAct() || IsStriking()) return;
	const FVector Here = GetActorLocation(), Way = Push.GetSafeNormal();
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	FHitResult Wall;
	if (!GetWorld()->SweepSingleByObjectType(Wall, Here, Here + Way * 75.0, FQuat::Identity, Solid, FCollisionShape::MakeSphere(30.f), Params) || Wall.bStartPenetrating) return;
	if (FMath::Abs(Wall.ImpactNormal.Z) > 0.3 || -Way.Dot(Wall.ImpactNormal) < 0.5) return;
	// It has to reach his chest: benches and kerbs are for jumping onto.
	const FVector Normal = Wall.ImpactNormal.GetSafeNormal2D(), Chest = Here + FVector(0, 0, 50);
	FHitResult Higher;
	if (!GetWorld()->LineTraceSingleByObjectType(Higher, Chest, Chest - Normal * 130.0, Solid, Params)) return;
	Cling(Normal);
}

void ARBGecko::Cling(const FVector& Normal)
{
	LetGo(false);
	bClinging = true;
	bRounding = false;
	Out = Normal.GetSafeNormal2D();
	Heading = FVector::UpVector;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->SetMovementMode(MOVE_Flying);
	Move->Velocity = FVector::ZeroVector;
	SetActorRotation(FRotator(0, (-Out).Rotation().Yaw, 0));
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(GetActorLocation() - Out * 35.0, 26.f);
}

void ARBGecko::Unstick(const FVector& Velocity, float Rest)
{
	bClinging = bRounding = false;
	StickIn = FMath::Max(StickIn, Rest);
	ForgetJump();
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// Something else may already be moving him.
	if (Move->MovementMode != MOVE_Flying) return;
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = Velocity;
}

void ARBGecko::Crawl(const FRBInput& Input, float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	// The usual walking push would drag him off the wall.
	ConsumeMovementInputVector();
	if (Move->MovementMode != MOVE_Flying || !CanAct() || IsStriking()) { Unstick(Out * 120.0, 0.3f); return; }
	if (Input.bGuardPressed) { Unstick(Out * 160.0, 0.7f); return; }
	const FVector Push = PushOf(Input);
	if (Input.bJumpPressed)
	{
		// Pushing at the wall, a bound straight up it; otherwise a leap the way he is looking.
		const FVector Fore = AimDirection().GetSafeNormal2D();
		if (-Push.Dot(Out) > 0.3) Unstick(Out * 60.0 + FVector(0, 0, 1150), 0.35f);
		else
		{
			FVector Leap = (Push.IsNearlyZero() ? Fore : Push.GetSafeNormal()) * 1000.0;
			Leap += Out * FMath::Max(0.0, 420.0 - Leap.Dot(Out));
			Unstick(Leap + FVector(0, 0, 760), 0.35f);
		}
		return;
	}
	if (bRounding) { RoundCorner(DeltaSeconds); return; }

	const FVector Here = GetActorLocation();
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	FVector Way = WorldVec(RB::CrawlWay(RulesVec(Push), RulesVec(Out)));
	// Felt for with something as wide as a hand span, so the gap between two buildings does not count as the end of the wall.
	const double Palm = RB::FCrawl::Palm;
	FHitResult Wall;
	if (!GetWorld()->SweepSingleByObjectType(Wall, Here, Here - Out * (RB::FCrawl::Perch + 35.0), FQuat::Identity, Solid, FCollisionShape::MakeSphere(static_cast<float>(Palm)), Params))
	{
		// The wall ends here. Upwards that is the roof, sideways a corner.
		if (Way.Z > 0.5) { Unstick(Out * -380.0 + FVector(0, 0, 780), 0.5f); return; }
		const FVector Flat = Way.GetSafeNormal2D();
		const FVector Inside = Here - Out * (RB::FCrawl::Perch + 30.0) + Flat * 90.0;
		FHitResult Side;
		if (!Flat.IsNearlyZero() && GetWorld()->LineTraceSingleByObjectType(Side, Inside, Inside - Flat * 160.0, Solid, Params) && !Side.bStartPenetrating && Side.ImpactNormal.Dot(Flat) > 0.7)
		{
			bRounding = true;
			FromFace = Out;
			ToFace = Flat;
			Corner = Here - Out * RB::FCrawl::Perch;
			const double Beyond = (Corner - FVector(Side.ImpactPoint)).Dot(Flat);
			Corner -= Flat * Beyond;
			// He is already a little way round it.
			Rounded = FMath::Clamp(FMath::Atan2(Beyond, RB::FCrawl::Perch), 0.0, 1.2);
			RoundCorner(DeltaSeconds);
			return;
		}
		Unstick(-Out * 60.0, 0.25f);
		return;
	}
	// The edge of a gap or a ledge can point any way; only a face much like the last one turns him.
	if (!Wall.bStartPenetrating && Wall.ImpactNormal.Dot(Out) > 0.8) Out = Wall.ImpactNormal.GetSafeNormal2D();
	WallAway = Wall.bStartPenetrating ? Palm : Wall.Distance + Palm;

	if (!Way.IsNearlyZero())
	{
		// The capsule stands upright, so it reaches further up and down than sideways.
		FHitResult Ahead;
		const FVector Dir = Way.GetSafeNormal();
		const double Feel = 32.0 + 48.0 * FMath::Abs(Dir.Z);
		auto Meets = [&](FHitResult& Hit, const FVector& From, const FVector& To) { return GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Solid, FCollisionShape::MakeSphere(30.f), Params); };
		if (Meets(Ahead, Here, Here + Dir * Feel) && !Ahead.bStartPenetrating)
		{
			const FVector Normal = Ahead.ImpactNormal;
			// A ledge, or a building that stands a little further out: lean out and carry on over it.
			FHitResult Past;
			const FVector Off = Here + Out * RB::FCrawl::Step;
			if (!Meets(Past, Here, Off) && !Meets(Past, Off, Off + Dir * (Feel + 20.0)))
			{
				Heading = Dir;
				Move->Velocity = Out * RB::FCrawl::Speed + Way * (RB::FCrawl::Speed * 0.3);
				return;
			}
			// Back on the pavement, or a ledge wide enough to stand on.
			if (Normal.Z > 0.6 && Dir.Z < -0.3) { Unstick(FVector(0, 0, -200), 0.4f); return; }
			// An inside corner: onto the other wall once that is the one being pushed at.
			if (FMath::Abs(Normal.Z) < 0.3 && -Push.Dot(Normal) > -Push.Dot(Out) + 0.1) { Out = Normal.GetSafeNormal2D(); return; }
			Way -= Normal * FMath::Min(0.0, Way.Dot(Normal));
		}
	}
	if (Way.Size() > 0.15) Heading = Way.GetSafeNormal();
	Move->Velocity = Way * RB::FCrawl::Speed - Out * ((WallAway - RB::FCrawl::Perch) * 8.0);
	SetActorRotation(FRotator(0, (-Out).Rotation().Yaw, 0));
}

void ARBGecko::RoundCorner(float DeltaSeconds)
{
	const double Before = Rounded;
	Rounded = FMath::Min(Rounded + RB::FCrawl::Speed / RB::FCrawl::Perch * DeltaSeconds, UE_DOUBLE_HALF_PI);
	GetCharacterMovement()->Velocity = FVector::ZeroVector;
	FVector Next = WorldVec(RB::CrawlRound(RulesVec(Corner), RulesVec(FromFace), RulesVec(ToFace), Rounded));
	const bool bDone = Rounded >= UE_DOUBLE_HALF_PI;
	// A little past the edge, so there is wall under him again.
	if (bDone) Next -= FromFace * 12.0;
	FHitResult Block;
	SetActorLocation(Next, true, &Block);
	if (Block.bBlockingHit) { Unstick(Out * 200.0, 0.3f); return; }
	Out = (FromFace * FMath::Cos(Rounded) + ToFace * FMath::Sin(Rounded)).GetSafeNormal();
	Heading = (ToFace * FMath::Cos(Rounded) - FromFace * FMath::Sin(Rounded)).GetSafeNormal();
	WallAway = RB::FCrawl::Perch;
	SetActorRotation(FRotator(0, (-Out).Rotation().Yaw, 0));
	// The view goes round with him, so the same key keeps going the same way.
	if (AController* Mine = GetController())
	{
		FRotator View = Mine->GetControlRotation();
		View.Yaw += FMath::RadiansToDegrees(Rounded - Before) * (FromFace.X * ToFace.Y - FromFace.Y * ToFace.X > 0.0 ? 1.0 : -1.0);
		Mine->SetControlRotation(View);
	}
	if (bDone) { Out = ToFace; bRounding = false; }
}

// ---------------------------------------------------------------- Swinging

bool ARBGecko::FindHook(const FVector& Ahead, FVector& OutHook) const
{
	const FVector From = GetActorLocation() + FVector(0, 0, 60), Aim = AimDirection();
	const RB::FVec3 Way = RulesVec(Ahead), View = RulesVec(Aim);
	double Best = 0.0;
	auto Try = [&](const FVector& Dir)
	{
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Dir * RB::FLine::Longest, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return;
		const double Score = RB::HookScore(RulesVec(FVector(Hit.ImpactPoint) - From), Way, View);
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

void ARBGecko::Hang(const FVector& At)
{
	if (bClinging) Unstick(Out * 200.0, 0.f);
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
	Weightless(true);
	Asked = FVector(Line.Velocity.X, Line.Velocity.Y, Line.Velocity.Z);
	Move->Velocity = Asked;
}

void ARBGecko::LetGo(bool bJump)
{
	if (!bHooked) return;
	bHooked = false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Weightless(false);
	if (IsHeld()) return;
	// No higher than a little above the hook, where the next one can still be found.
	const double Rise = FMath::Max(bJump ? 450.0 : 250.0, Hook.Z - GetActorLocation().Z + (bJump ? 500.0 : 250.0));
	const RB::FVec3 V = RB::FLine::Level(Line.Release(bJump), Rise, FMath::Abs(Move->GetGravityZ()));
	// At the top of a short, fast swing the line can already be pulling back. Carry on the way they were really going.
	const FVector Real = Move->Velocity;
	const bool bBack = Real.X * V.X + Real.Y * V.Y < 0.0;
	Move->Velocity = FVector(bBack ? Real.X : V.X, bBack ? Real.Y : V.Y, V.Z);
}

void ARBGecko::Swing(const FRBInput& Input, float DeltaSeconds)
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
					StickIn = 0.5f;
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
}

bool ARBGecko::Vault(const FVector& Fore)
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

void ARBGecko::SlipPastProps()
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

// ---------------------------------------------------------------- The tongue

void ARBGecko::UseTongue(const FRBInput& Input, float DeltaSeconds)
{
	bTongueStepped = true;
	// Whatever it was holding on to is gone.
	if (Tongue.State == RB::FTongue::EState::Stuck && !Snagged.IsValid() && !bZipping) Tongue.Return();
	const bool bAsked = Input.bGrabPressed || (bClinging && Input.bPrimaryPressed);
	if (bAsked && !bHooked && !bZipping && CanAct() && !IsStriking() && Tongue.IsReady())
	{
		if (Tether.IsValid()) { Tether->Cut(); Tether = nullptr; }
		Lash(nullptr);
		bLashHeld = Input.bGrabPressed;
	}
	if (!Input.bGrab) bLashHeld = false;
	if (Snagged.IsValid()) { ReelIn(Input, DeltaSeconds); return; }
	const ARBCharacter* Who = Cast<ARBCharacter>(Licked.Get());
	if (Who) LickAt = Who->GetActorLocation() + FVector(0, 0, 25);
	const FVector Mouth = LineFrom();
	if (Tongue.Step(DeltaSeconds, FVector::Dist(Mouth, LickAt))) Land(bLashHeld);
}

void ARBGecko::Lash(ARBCharacter* Foe)
{
	if (!Tongue.Flick()) return;
	Licked = Foe;
	if (!Foe)
	{
		FHitResult Hit;
		LickAt = AimPoint(RB::FTongue::Reach, &Hit);
		Licked = Hit.GetActor();
		if (!Cast<ARBCharacter>(Licked.Get()))
		{
			// Pointing nearly at someone is good enough, as long as nothing solid is in between.
			const FVector Eye = GetActorLocation() + FVector(0, 0, 40), Way = (LickAt - Eye).GetSafeNormal();
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			double Best = 0.985;
			for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
			{
				if (It->IsOut() || !IsFoe(*It)) continue;
				const FVector To = It->GetActorLocation() - Eye;
				const double Straight = To.GetSafeNormal().Dot(Way);
				FHitResult Between;
				if (To.Size() > RB::FTongue::Reach || Straight < Best || GetWorld()->LineTraceSingleByObjectType(Between, Eye, It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) continue;
				Best = Straight;
				Licked = *It;
			}
		}
	}
	LashLeft = 0.4f;
	if (bClinging) return;
	ReplayMove(RB::EMove::Lash);
	const FVector Way = Foe ? Foe->GetActorLocation() - GetActorLocation() : AimDirection();
	SetActorRotation(FRotator(0, Way.Rotation().Yaw, 0));
}

// The moment it touches. Held, it holds on to whatever that is.
void ARBGecko::Land(bool bHold)
{
	AActor* Thing = Licked.Get();
	if (!Thing) return;
	const FVector Mouth = LineFrom(), Way = (LickAt - Mouth).GetSafeNormal();
	const float Power = RB::RankOf(Stars).Punch;
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (ARBCharacter* Who = Cast<ARBCharacter>(Thing))
	{
		if (Who->IsOut() || Who->IsHeld()) return;
		if (IsFoe(Who))
		{
			const bool bAmbush = Hide.IsOn();
			const RB::FStrike S = Sting(bAmbush && !bHold);
			float Amount = S.Hurt * Power * Damage() * static_cast<float>(RB::LashHurt(FVector::Dist(Mouth, LickAt))) * (bAmbush ? RB::FHide::Ambush : 1.f);
			if (PullsPunches()) Amount = FMath::Min(Amount * 0.5f, FMath::Max(0.f, Who->Health - 1.f));
			const FVector Launch = bHold ? FVector::ZeroVector : Way.GetSafeNormal2D() * S.Push + FVector(0, 0, S.Lift);
			Reveal();
			if (!Who->Struck(S, Amount, Launch, this)) return;
			++Lashes;
			// It is sticky, so a bat or a gun comes away with it.
			if (Who->GetWeapon() && Who->GetWeapon()->IsArmed()) Who->GetWeapon()->Knock(Way * -450.0 + FVector(0, 0, 380));
			if (Who->IsOut()) return;
		}
		if (!bHold) return;
		if (Who->MassRatio < 6.f) Snag(Who);
		else bZipping = true;
	}
	else if (ARBProp* Prop = Cast<ARBProp>(Thing))
	{
		if (bHold || Prop->LoadWeight() <= 2) Prop->KnockLoose(Way * -700.0 + FVector(0, 0, 420));
	}
	else if (bHold) bZipping = true;
	else
	{
		RBCombat::Blast(GetWorld(), LickAt, Power * 0.5f, 110.f, this, Way * 300.0, false);
		if (Fx) Fx->Dust(LickAt, 30.f);
	}
	if (!bZipping) return;
	ZipFor = 0.f;
	Tongue.Stick();
	if (bClinging) Unstick(Out * 200.0, 0.f);
	Weightless(true);
	// Off the ground first, or the street would hold him back.
	if (GetCharacterMovement()->IsMovingOnGround()) SetActorLocation(GetActorLocation() + FVector(0, 0, 40), true);
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	GetCharacterMovement()->Velocity = Way * RB::FTongue::ZipSpeed;
}

void ARBGecko::Snag(ARBCharacter* Who)
{
	Snagged = Who;
	SnagFor = Stalled = 0.f;
	Who->SetHeld(true);
	Tongue.Stick();
}

void ARBGecko::DropCatch()
{
	if (!Snagged.IsValid()) return;
	if (Snagged->IsHeld()) Snagged->SetHeld(false);
	Snagged = nullptr;
	Tongue.Return();
}

void ARBGecko::ReelIn(const FRBInput& Input, float DeltaSeconds)
{
	ARBCharacter* Who = Snagged.Get();
	SnagFor += DeltaSeconds;
	// Knocked out, or picked up by someone else.
	if (Who->IsOut() || !Who->IsHeld() || !CanAct()) { DropCatch(); return; }
	const FVector Front = bClinging ? Out : AimDirection().GetSafeNormal2D();
	const FVector Goal = GetActorLocation() + Front * 170.0 + FVector(0, 0, 10);
	const FVector To = Goal - Who->GetActorLocation();
	FHitResult Block;
	Who->SetActorLocation(Who->GetActorLocation() + To.GetClampedToMaxSize(RB::FTongue::ReelSpeed * DeltaSeconds), true, &Block);
	// Caught on a corner or a car.
	Stalled = Block.bBlockingHit && To.Size() > 90.0 ? Stalled + DeltaSeconds : 0.f;
	LickAt = Who->GetActorLocation() + FVector(0, 0, 25);
	Tongue.Step(DeltaSeconds, FVector::Dist(LineFrom(), LickAt));
	if (Input.bGrab && SnagFor < 3.f && Stalled < 0.35f) return;
	const bool bClose = To.Size() < 160.0;
	DropCatch();
	if (!IsFoe(Who))
	{
		// Someone trapped is safe once they are down on the street.
		ARBNpc* Rescued = Cast<ARBNpc>(Who);
		if (Rescued && Rescued->IsTrapped() && bClose && Who->GetActorLocation().Z < 200.0) { Rescued->SetSafe(); Say(TEXT("Gotcha!")); }
		return;
	}
	if (!bClose) { Who->LaunchCharacter(To.GetSafeNormal() * 700.0 + FVector(0, 0, 250), true, true); return; }
	Who->Hurl(AimDirection() * 2300.0 + FVector(0, 0, 300), this);
	LashLeft = 0.4f;
	ReplayMove(RB::EMove::Lash);
}

void ARBGecko::StopZip()
{
	if (!bZipping) return;
	bZipping = false;
	Weightless(false);
	Tongue.Return();
}

void ARBGecko::Zip(const FRBInput& Input, float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	ConsumeMovementInputVector();
	ZipFor += DeltaSeconds;
	// What he is stuck to may be driving off.
	if (const ARBVehicle* Ride = Cast<ARBVehicle>(Licked.Get())) LickAt = Ride->GetActorLocation() + FVector(0, 0, 130);
	const FVector Here = GetActorLocation(), To = LickAt - Here, Way = To.GetSafeNormal();
	const bool bThere = To.Size() < 135.0, bStuck = ZipFor > 0.2f && Move->Velocity.Size() < 500.0;
	if (!bThere && !bStuck && Input.bGrab && !Input.bJumpPressed && ZipFor < 1.6f && CanAct() && !Move->IsMovingOnGround())
	{
		Move->Velocity = Way * RB::FTongue::ZipSpeed;
		SetActorRotation(FRotator(0, Way.Rotation().Yaw, 0));
		return;
	}
	StopZip();
	if (!CanAct()) return;
	FHitResult Wall;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	const FVector Flat = Way.GetSafeNormal2D();
	if ((bThere || bStuck) && GetWorld()->LineTraceSingleByObjectType(Wall, Here, Here + Flat * 190.0, FCollisionObjectQueryParams(ECC_WorldStatic), Params) && FMath::Abs(Wall.ImpactNormal.Z) < 0.3)
	{
		Move->SetMovementMode(MOVE_Falling);
		Cling(Wall.ImpactNormal);
		return;
	}
	// Onto a roof or a car, or let go early to fly on.
	Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = bThere || bStuck ? Flat * 420.0 + FVector(0, 0, 620) : Way * 1500.0 + FVector(0, 0, 420);
	StickIn = 0.2f;
}

void ARBGecko::DrawTongue(float DeltaSeconds)
{
	if (!Cable || !Tip) return;
	const bool bShow = bHooked || bZipping || Snagged.IsValid() || Tongue.IsShowing();
	Cable->SetVisibility(bShow);
	Tip->SetVisibility(bShow);
	// The one he pokes out folds away while the long one is drawn.
	USkeletalMeshComponent* Skin = GetMesh();
	const bool bFold = bShow || Tether.IsValid();
	if (bFold != bTongueHidden && Skin && Skin->GetBoneIndex(TongueBone) != INDEX_NONE)
	{
		if (bFold) Skin->HideBoneByName(TongueBone, PBO_None);
		else Skin->UnHideBoneByName(TongueBone);
		bTongueHidden = bFold;
	}
	if (!bShow) return;
	// He moves after this, so start from where the mouth is about to be.
	const FVector Mouth = LineFrom() + GetVelocity() * DeltaSeconds;
	const FVector Along = (bHooked ? Hook : LickAt) - Mouth;
	const FVector End = bHooked ? Mouth + Along * LineOut : bZipping || Snagged.IsValid() ? Mouth + Along : Mouth + Along.GetSafeNormal() * FMath::Max(2.0, Tongue.Length);
	const double Long = FMath::Max(1.0, FVector::Dist(Mouth, End));
	Cable->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Along).Rotator(), (Mouth + End) * 0.5, FVector(0.09, 0.09, Long / 100.0)));
	Tip->SetWorldTransform(FTransform(FQuat::Identity, End, FVector(0.22)));
}

ARBTether* ARBGecko::FireLine(AActor* Target)
{
	if (Tether.IsValid()) Tether->Cut();
	LetGo(false);
	StopZip();
	DropCatch();
	ARBTether* Made = GetWorld()->SpawnActor<ARBTether>(GetActorLocation(), FRotator::ZeroRotator);
	Made->Connect(this, Target);
	Tether = Made;
	Swipe();
	return Made;
}

void ARBGecko::PartnerMove()
{
	ARBBulk* Bulk = nullptr;
	for (TActorIterator<ARBBulk> It(GetWorld()); It; ++It) Bulk = *It;
	if (!Bulk || Bulk->IsOut() || IsHeld()) return;
	Bulk->SetActorLocation(GetActorLocation() - GetActorRightVector() * 240.0 + FVector(0, 0, 40), false, nullptr, ETeleportType::TeleportPhysics);
	ARBTether* Rope = FireLine(nullptr);
	if (Rope->TakeHold(Bulk)) Bulk->SwingLine(Rope);
	Say(TEXT("Bulk: got your tongue! (Space to let go)"));
}

// ---------------------------------------------------------------- Blending in

void ARBGecko::ShowSkin(bool bBlend)
{
	USkeletalMeshComponent* Skin = GetMesh();
	if (bBlend == bSkinHidden || !Skin || !Skin->GetSkeletalMeshAsset()) return;
	bSkinHidden = bBlend;
	if (bBlend)
	{
		Paint = Skin->GetMaterial(0);
		static const bool bHasSkin = FPackageName::DoesPackageExist(HiddenSkin);
		UMaterialInterface* Clear = bHasSkin ? LoadObject<UMaterialInterface>(nullptr, *(FString(HiddenSkin) + TEXT(".M_Gecko_Hidden"))) : nullptr;
		Skin->SetMaterial(0, Clear ? Clear : RBArt::Smoke(FLinearColor(0.35f, 0.6f, 0.4f)));
	}
	else Skin->SetMaterial(0, Paint);
	Skin->SetCastShadow(!bBlend);
}

void ARBGecko::Reveal()
{
	if (Hide.End()) ShowSkin(false);
}

void ARBGecko::OnBlowLanded(const RB::FStrike& Blow, int32 Victims)
{
	Super::OnBlowLanded(Blow, Victims);
	if (Victims > 0 && Hide.IsOn()) { Say(TEXT("...now you don't!")); Reveal(); }
}

void ARBGecko::TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam)
{
	if (Amount > 0.f && Hide.IsSettled()) Reveal();
	// His grip is good: a bolt or a bullet stings, but it takes something heavier to knock him off a wall.
	const bool bHangsOn = bClinging && Launch.SizeSquared() < FMath::Square(RB::FCrawl::Grip);
	Super::TakeHit(Amount, bHangsOn ? FVector::ZeroVector : Launch, Source, bBouncedBeam);
}

// ---------------------------------------------------------------- How he looks

FVector ARBGecko::CameraShift(const FVector& Usual) const
{
	if (!bClinging) return Usual;
	const FRotator View = GetControlRotation();
	FVector World = View.RotateVector(Usual);
	// The more he looks out over the street, the further out it has to be to clear him and the wall behind.
	const double Wanted = 10.0 + 90.0 * FMath::Max(0.0, View.Vector().Dot(Out));
	World += Out * FMath::Max(0.0, Wanted - World.Dot(Out));
	return View.UnrotateVector(World);
}

RB::EMove ARBGecko::OwnMove() const
{
	using RB::EMove;
	if (IsStriking()) return EMove::Count;
	if (bClinging) return StepSpeed() > 40.f ? EMove::Crawl : EMove::Cling;
	if (bHooked || bZipping) return EMove::Dangle;
	return LashLeft > 0.f ? EMove::Lash : EMove::Count;
}

float ARBGecko::StepSpeed() const
{
	if (!bClinging) return Super::StepSpeed();
	return bRounding ? static_cast<float>(RB::FCrawl::Speed) : static_cast<float>(FVector::VectorPlaneProject(GetVelocity(), Out).Size());
}

void ARBGecko::PoseBody(FQuat& Turn, FVector& Middle, float DeltaSeconds)
{
	const bool bPosed = bClinging || bHooked;
	const FQuat Mine = GetActorQuat();
	FQuat Goal = Mine * Turn;
	FVector Shift = FVector::ZeroVector;
	if (bClinging)
	{
		// Belly to the wall, head the way he is going.
		Goal = FRotationMatrix::MakeFromXZ(-Out, Heading).ToQuat();
		Shift = Out * (RB::FCrawl::Belly - WallAway);
	}
	else if (bHooked)
	{
		// Hanging from his mouth, so he leans towards the hook.
		const FVector Up = (FVector::UpVector * 0.9 + (Hook - GetActorLocation()).GetSafeNormal()).GetSafeNormal();
		Goal = FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).ToQuat();
	}
	if (ShownShare <= 0.f) { Shown = Mine * Turn; ShownShift = FVector::ZeroVector; }
	ShownShare = FMath::Clamp(ShownShare + (bPosed ? 8.f : -6.f) * DeltaSeconds, 0.f, 1.f);
	if (ShownShare <= 0.f) return;
	const double Ease = 1.0 - FMath::Exp(-14.0 * DeltaSeconds);
	Shown = FQuat::Slerp(Shown, Goal, Ease);
	ShownShift = FMath::Lerp(ShownShift, Shift, Ease);
	Turn = FQuat::Slerp(Turn, Mine.Inverse() * Shown, bPosed ? 1.0 : FMath::SmoothStep(0.0, 1.0, static_cast<double>(ShownShare)));
	Middle = Mine.UnrotateVector(ShownShift) * (bPosed ? 1.0 : static_cast<double>(ShownShare));
}

void ARBGecko::Tick(float DeltaSeconds)
{
	if (Hide.Step(DeltaSeconds)) ShowSkin(false);
	LashLeft = FMath::Max(0.f, LashLeft - DeltaSeconds);
	Super::Tick(DeltaSeconds);
	// With full hands or someone holding him, it still has to come back in.
	if (!bTongueStepped)
	{
		Tongue.Return();
		Tongue.Step(DeltaSeconds, 0.0);
	}
	bTongueStepped = false;
	DrawTongue(DeltaSeconds);
}

void ARBGecko::Companion(float DeltaSeconds)
{
	LetGo(false);
	StopZip();
	if (bClinging) Unstick(Out * 200.0, 0.f);
	// Switched away from with someone on the tongue: he keeps hold of them, for Bulk to swing or Lightning Man to strike.
	if (ARBCharacter* Caught = Snagged.Get())
	{
		DropCatch();
		if (IsFoe(Caught)) FireLine(Caught);
	}
	LashIn -= DeltaSeconds;
	if (LashIn <= 0.f && !Tether.IsValid() && CanAct() && Grip->IsEmpty())
	{
		LashIn = 1.f;
		ARBCharacter* Foe = RBCombat::NearestFoe(this, 1600.f);
		FHitResult Between;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		// The last blow is left to the player.
		if (Foe && Foe->Health > 30.f && FVector::Dist(Foe->GetActorLocation(), GetActorLocation()) > 350.0 && ShouldAssist(Foe)
			&& !GetWorld()->LineTraceSingleByObjectType(Between, GetActorLocation(), Foe->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			Lash(Foe);
			LashIn = 5.f;
		}
	}
	bLashHeld = false;
	UseTongue(FRBInput(), DeltaSeconds);
	Super::Companion(DeltaSeconds);
}

void ARBGecko::OnKnockedOut(AActor* Source)
{
	LetGo(false);
	StopZip();
	DropCatch();
	if (bClinging) Unstick(Out * 200.0, 0.f);
	Reveal();
	Super::OnKnockedOut(Source);
}

bool ARBGecko::GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity)
{
	LetGo(false);
	StopZip();
	DropCatch();
	if (bClinging) Unstick(Velocity, 0.2f);
	return Super::GoThrough(In, Exit, Yaw, Velocity);
}
