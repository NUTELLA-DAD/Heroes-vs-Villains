#include "RBCharacter.h"
#include "Animation/AnimSequence.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/PackageName.h"
#include "RBAnim.h"
#include "RBArt.h"
#include "RBBuilding.h"
#include "RBCombat.h"
#include "RBGrip.h"
#include "RBIce.h"
#include "RBPortal.h"
#include "RBWeapon.h"
#include "RBWorldFx.h"
#include "Rules/RBSquad.h"
#include "Rules/RBStars.h"

// Measured from Art/Bodies: height and the ground covered by one walk or run cycle, in centimetres.
struct FRBPlainBody
{
	const TCHAR* Name;
	double Height;
	float WalkCycle, RunCycle;
};
static const FRBPlainBody PlainBodies[] = {
	{ TEXT("Small"), 162.0, 85.f, 293.f }, { TEXT("Medium"), 179.0, 90.f, 308.f }, { TEXT("Slim"), 189.0, 110.f, 377.f }, { TEXT("Large"), 211.0, 104.f, 357.f } };

// Finished designs from Art/Designs with their own skeletons, and the ground one of their walk or run cycles covers.
static const FRBPlainBody Designs[] = { { TEXT("Thug"), 179.0, 93.f, 319.f }, { TEXT("Alien"), 179.0, 78.f, 270.f }, { TEXT("Civilian"), 179.0, 93.f, 318.f }, { TEXT("Officer"), 179.0, 90.f, 309.f }, { TEXT("Hero1"), 179.0, 87.f, 298.f }, { TEXT("Bulk"), 211.0, 103.f, 355.f }, { TEXT("Lightning"), 179.0, 84.f, 290.f },
	// Made 179 cm tall like the others but worn at the small size, and his steps shrink with him.
	{ TEXT("Gecko"), 162.0, 74.f, 256.f } };
static const FRBPlainBody* FindDesign(const FString& Name)
{
	for (const FRBPlainBody& Design : Designs) if (Name == Design.Name) return &Design;
	return nullptr;
}

static FLinearColor RoleColor(ERBTeam Team)
{
	switch (Team)
	{
	case ERBTeam::Hero: return FLinearColor(0.02f, 0.13f, 0.72f);
	case ERBTeam::Boss: return FLinearColor(0.72f, 0.02f, 0.02f);
	case ERBTeam::Police: return FLinearColor(0.03f, 0.36f, 0.07f);
	case ERBTeam::Thug: return FLinearColor(0.95f, 0.27f, 0.01f);
	default: return FLinearColor(0.82f, 0.82f, 0.8f);
	}
}

ARBCharacter::ARBCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(42.f, 90.f);
	// A crowd must not push the camera into the hero's back.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	bUseControllerRotationYaw = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bRunPhysicsWithNoController = true; // townsfolk steer themselves without an AI controller
	Move->bOrientRotationToMovement = true;
	Move->RotationRate = FRotator(0, 720, 0);
	Move->GravityScale = 2.f;
	Move->AirControl = 0.6f;
	Move->MaxAcceleration = 4000.f;
	Move->bPushForceScaledToMass = true;
	Grip = CreateDefaultSubobject<URBGrip>(TEXT("Grip"));
}

void ARBCharacter::BeginPlay()
{
	Super::BeginPlay();
	Stars = FMath::Clamp(Stars, 0, RB::MaxStars);
	Health = MaxHealth = RB::RankOf(Stars).Health * Hardy;
	ApexZ = GetActorLocation().Z;
	Body = RBArt::Pivot(this, GetCapsuleComponent(), FVector(0, 0, -90));
	const FLinearColor Shade = RoleColor(IsVillain() ? ERBTeam::Boss : Team);
	Look.Suit = Shade;
	Look.Accent = Shade * 0.55f;
	Look.Skin = FMath::Lerp(Shade, FLinearColor::White, 0.25f);
	BuildBody();
	WearBody();
	UsualSize = BodySize;
	UsualMass = MassRatio;
	Talent = URBPower::Give(this, Gift);
}

// Bodies are looked up in order: a finished design in /Game/Custom/<Slot>, then the plain body in /Game/Bodies, painted by
// role, then the simple built-in shapes. A design with no skeleton moves as one solid piece.
void ARBCharacter::WearBody()
{
	const FString Slot = DesignSlot();
	const FString Plain = PlainBodies[static_cast<int32>(BodyType)].Name;
	for (const bool bPlain : { false, true })
	{
		const FString Name = bPlain ? Plain : Slot;
		const FString Package = (bPlain ? TEXT("/Game/Bodies/") : TEXT("/Game/Custom/")) + Name;
		if (!FPackageName::DoesPackageExist(Package)) continue;
		UObject* Found = LoadObject<UObject>(nullptr, *(Package + TEXT(".") + Name));
		// The plain bodies and the designs in Art/Designs face Unreal's +Y.
		const float Yaw = bPlain ? -90.f : CustomBodyYaw + (FindDesign(Name) ? -90.f : 0.f);
		if (USkeletalMesh* Rigged = Cast<USkeletalMesh>(Found)) { WearRigged(Rigged, Package, Yaw, bPlain); return; }
		UStaticMesh* Solid = Cast<UStaticMesh>(Found);
		if (!Solid) continue;

		Body->SetVisibility(false, true);
		UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(this);
		Made->SetupAttachment(Body);
		Made->SetStaticMesh(Solid);
		Made->SetCollisionProfileName(TEXT("NoCollision"));
		Made->SetRelativeTransform(FitToHeight(Solid->GetBoundingBox(), Yaw, false));
		Made->RegisterComponent();
		return;
	}
}

FTransform ARBCharacter::FitToHeight(const FBox& Bounds, float Yaw, bool bCentred) const
{
	const double Scale = PlainBodies[static_cast<int32>(BodyType)].Height * BodySize / FMath::Max(1.0, Bounds.GetSize().Z);
	const FRotator Turn(0, Yaw, 0);
	// A rigged body stands on its own origin; its bounds can be lopsided when it holds something.
	const FVector Foot = bCentred ? FVector(0, 0, Bounds.Min.Z) : FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z);
	return FTransform(Turn, Turn.RotateVector(Foot) * -Scale, FVector(Scale));
}

void ARBCharacter::WearRigged(USkeletalMesh* Rigged, const FString& Package, float Yaw, bool bPlain)
{
	Body->SetVisibility(false, true);
	USkeletalMeshComponent* Skin = GetMesh();
	Skin->SetSkeletalMeshAsset(Rigged);
	Skin->SetCollisionProfileName(TEXT("NoCollision"));
	Skin->AttachToComponent(Body, FAttachmentTransformRules::KeepRelativeTransform);
	Skin->SetRelativeTransform(FitToHeight(Rigged->GetBounds().GetBox(), Yaw, true));
	if (bPlain)
	{
		const TArray<FSkeletalMaterial>& Slots = Rigged->GetMaterials();
		for (int32 I = 0; I < Slots.Num(); ++I)
		{
			const bool bDark = Slots[I].MaterialSlotName.ToString().Contains(TEXT("Dark"));
			Skin->SetMaterial(I, RBArt::Paint(bDark ? Look.Accent : Look.Suit));
		}
	}

	else
	{
		// Some designs come in several colors, so a crowd is not all one person.
		const FString Paint = TEXT("/Game/Custom/M_") + DesignSlot() + TEXT("_");
		int32 Extra = 0;
		while (Extra < 12 && FPackageName::DoesPackageExist(Paint + FString::FromInt(Extra + 1))) ++Extra;
		const int32 Pick = FMath::RandRange(0, Extra);
		{
			// The first color is set here too, in case the mesh lost its own when it was imported.
			const FString Path = Pick > 0 ? Paint + FString::FromInt(Pick) : TEXT("/Game/Custom/M_") + DesignSlot();
			if (!FPackageName::DoesPackageExist(Path)) { UE_LOG(LogTemp, Warning, TEXT("No paint at %s"), *Path); }
			else if (UMaterialInterface* Chosen = LoadObject<UMaterialInterface>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)))) Skin->SetMaterial(0, Chosen);
		}
	}

	// A design on the same skeleton only needs the clips that differ; the rest come from the plain body of its size.
	static const TCHAR* Suffixes[] = { TEXT("_Idle"), TEXT("_Walk"), TEXT("_Run"), TEXT("_Panic"), TEXT("_Wave"), TEXT("_Jump"), TEXT("_Fall"), TEXT("_Land"), TEXT("_Attack"), TEXT("_AttackB"), TEXT("_Guard"), TEXT("_Hit"),
		TEXT("_Lift"), TEXT("_Hold"), TEXT("_Throw"), TEXT("_Lower"), TEXT("_Scoop"), TEXT("_Cradle"), TEXT("_SetDown"), TEXT("_Held"), TEXT("_Cradled"), TEXT("_Rip"), TEXT("_Bat"), TEXT("_Swing"), TEXT("_Aim"), TEXT("_Shoot"),
		TEXT("_Stance"), TEXT("_Jab"), TEXT("_Cross"), TEXT("_Uppercut"), TEXT("_Kick"), TEXT("_Heavy"), TEXT("_Block"), TEXT("_BlockHit"), TEXT("_Dodge"), TEXT("_HitB"), TEXT("_Down"), TEXT("_GetUp"), TEXT("_Pitch"), TEXT("_Spin"),
		TEXT("_Dangle"), TEXT("_Lash"), TEXT("_Cling"), TEXT("_Crawl"),
		TEXT("_Mallet"), TEXT("_MalletB"), TEXT("_Smash"), TEXT("_Upswing") };
	static_assert(UE_ARRAY_COUNT(Suffixes) == RB::MoveCount, "one suffix per move, in the order of RB::EMove");
	const FRBPlainBody& Plain = PlainBodies[static_cast<int32>(BodyType)];
	TArray<UAnimSequence*> Clips;
	for (const TCHAR* Suffix : Suffixes)
	{
		UAnimSequence* Clip = nullptr;
		for (const FString& From : { Package, FString(TEXT("/Game/Bodies/")) + Plain.Name })
		{
			const FString Path = From + Suffix;
			if (Clip || !FPackageName::DoesPackageExist(Path)) continue;
			Clip = LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + FPackageName::GetShortName(Path)));
			if (Clip && Clip->GetSkeleton() != Rigged->GetSkeleton()) Clip = nullptr;
		}
		Clips.Add(Clip);
	}
	Skin->SetAnimInstanceClass(URBAnim::StaticClass());
	Moves = Cast<URBAnim>(Skin->GetAnimInstance());
	const FRBPlainBody* Design = bPlain ? nullptr : FindDesign(DesignSlot());
	const FRBPlainBody& Steps = Design ? *Design : Plain;
	if (Moves) Moves->Wear(Clips, Steps.WalkCycle, Steps.RunCycle);
}

FString ARBCharacter::DesignSlot() const { return GetClass()->GetName().Replace(TEXT("RB"), TEXT("")); }

void ARBCharacter::Swipe()
{
	SwipeTime = 0.3f;
	AttackLeft = 0.46f;
	bLeftHook = !bLeftHook;
	if (Moves) Moves->Restart(bLeftHook ? RB::EMove::AttackB : RB::EMove::Attack);
}

RB::EMove ARBCharacter::ChooseMove() const
{
	using RB::EMove;
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bMoving = GetVelocity().Size2D() > 25.0 * BodySize;
	if (bHeld) return HeldMove;
	if (bOut || bDowned) return EMove::Down;
	if (RiseLeft > 0.f) return EMove::GetUp;
	if (Grip->Clip() != EMove::Count) return Grip->Clip();
	if (bHurled && Move->IsFalling()) return EMove::Held;
	if (OwnMove() != EMove::Count) return OwnMove();
	if (DodgeLeft > 0.f) return EMove::Dodge;
	if (BlockHitLeft > 0.f) return EMove::BlockHit;
	if (Combo.IsBusy()) return Combo.Strike().Clip;
	if (HitLeft > 0.f && (!bMoving || StunTime > 0.f)) return bOtherSide ? EMove::HitB : EMove::Hit;
	if (Weapon && Weapon->Clip(bMoving) != EMove::Count) return Weapon->Clip(bMoving);
	if (AttackLeft > 0.f) return bLeftHook ? EMove::AttackB : EMove::Attack;
	if (Talent && Talent->Clip() != EMove::Count) return Talent->Clip();
	if (IsMirrorUp()) return EMove::Guard;
	if (Guard.bUp) return bMoving ? EMove::Run : EMove::Block;
	if (Coil >= 0.f) return EMove::Land;
	if (bArmsUp) return bMoving ? EMove::Panic : EMove::Wave;
	if (Move->IsFalling() || Move->IsFlying()) return AirTime < 0.42f ? EMove::Jump : EMove::Fall;
	if (LandLeft > 0.f && !bMoving) return EMove::Land;
	return bMoving ? EMove::Run : IsFighting() && !(Weapon && Weapon->IsArmed()) ? EMove::Stance : EMove::Idle;
}

// ---------------------------------------------------------------- Hand to hand

void ARBCharacter::Press(bool bHeavy, const FVector& Towards)
{
	if (!Towards.IsNearlyZero()) BlowDir = Towards.GetSafeNormal2D();
	if (RestLeft <= 0.f && !IsDowned() && !bHeld && !bOut) Combo.Press(bHeavy);
}

bool ARBCharacter::Dodge(const FVector& Dir)
{
	if (DodgeIn > 0.f || !CanAct() || !Combo.CanLeave() || !Grip->IsEmpty()) return false;
	Combo.Stop();
	DodgeDir = Dir.GetSafeNormal2D();
	if (DodgeDir.IsNearlyZero()) DodgeDir = -GetActorForwardVector();
	DodgeLeft = 0.34f;
	DodgeIn = 0.62f;
	FightLeft = 3.f;
	SetActorRotation(FRotator(0, DodgeDir.Rotation().Yaw, 0));
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Dust(GetActorLocation() - FVector(0, 0, GetSimpleCollisionHalfHeight() - 15.0), 55.f);
	return true;
}

// Picks who the blow is meant for: someone in reach of a step, as near as possible to the way the fighter is pushing.
void ARBCharacter::AimBlow()
{
	const RB::FStrike& S = Combo.Strike();
	const double Size = FMath::Max(1.0, GetActorScale3D().X);
	Mark = nullptr;
	double Best = 1e9;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || !IsFoe(*It)) continue;
		const FVector To = It->GetActorLocation() - GetActorLocation();
		const double Gap = To.Size2D() - It->GetCapsuleComponent()->GetScaledCapsuleRadius(), Facing = To.GetSafeNormal2D().Dot(BlowDir);
		if (Gap > (S.Reach + S.Lunge) * Size || FMath::Abs(To.Z) > 260.0 * Size + It->GetSimpleCollisionHalfHeight() || (Facing < 0.25 && Gap > 130.0)) continue;
		const double Cost = Gap * (1.8 - Facing) + (It->IsDowned() ? 250.0 : 0.0);
		if (Cost < Best) { Best = Cost; Mark = *It; }
	}
	if (Mark.IsValid()) BlowDir = (Mark->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (!BlowDir.IsNearlyZero()) SetActorRotation(FRotator(0, BlowDir.Rotation().Yaw, 0));
}

void ARBCharacter::LandBlow()
{
	const RB::FStrike& S = Combo.Strike();
	const double Size = FMath::Max(1.0, GetActorScale3D().X);
	const float Power = RB::RankOf(Stars).Punch, Heft = Wallop();
	const FVector Ahead = GetActorForwardVector();
	int32 Hits = 0;
	TArray<ARBCharacter*> Near;
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsOut() || !IsFoe(*It)) continue;
		const FVector To = It->GetActorLocation() - GetActorLocation();
		const double Gap = To.Size2D() - It->GetCapsuleComponent()->GetScaledCapsuleRadius();
		if (Gap > S.Reach * Size || FMath::Abs(To.Z) > 150.0 * Size + It->GetSimpleCollisionHalfHeight()) continue;
		if (*It == Mark.Get() || Gap < 40.0 || To.GetSafeNormal2D().Dot(Ahead) > (S.bHeavy ? 0.35 : 0.6)) Near.Add(*It);
	}
	for (ARBCharacter* One : Near)
	{
		// A light blow is for one person; a heavy one sweeps everybody in front.
		if (!S.bHeavy && Mark.IsValid() && One != Mark.Get()) continue;
		float Amount = S.Hurt * Power * Damage() * FMath::Sqrt(Heft);
		if (PullsPunches()) Amount = FMath::Min(Amount * 0.5f, FMath::Max(0.f, One->Health - 1.f));
		const FVector Out = (One->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (!One->Struck(S, Amount, Out * S.Push * Size * Heft + FVector(0, 0, S.Lift), this)) continue;
		++Hits;
		// Hit hard enough, they fly like something thrown: into other people and through walls.
		if (Heft > 1.f && S.bHeavy && One->MassRatio < 6.f && !One->bHeld) { One->bHurled = true; One->HurledBy = this; }
	}
	if (SmashesThings() && S.Smash > 0.f && (Hits == 0 || S.bHeavy))
	{
		RBCombat::Blast(GetWorld(), GetActorLocation() + Ahead * 130.0 * Size, Power * S.Smash * Heft, static_cast<float>(190.0 * Size), this, Ahead * Power * 4.0 * S.Smash * Heft, false);
	}
	if (Hits > 0)
	{
		HitStop(S.Stop);
		ComboHits += Hits;
		ChainLeft = 1.6f;
		// Staying up with someone knocked into the air keeps a juggle going.
		if (GetCharacterMovement()->IsFalling()) GetCharacterMovement()->Velocity.Z = FMath::Max(GetCharacterMovement()->Velocity.Z, 330.0);
	}
	OnBlowLanded(S, Hits);
}

bool ARBCharacter::Struck(const RB::FStrike& S, float Amount, const FVector& Launch, ARBCharacter* By)
{
	if (bOut) return false;
	bHeavyBlow = S.bHeavy;
	bJustGuarded = false;
	TakeHit(Amount, FVector::ZeroVector, By);
	bHeavyBlow = false;
	if (bJustGuarded) return false;
	HitStop(S.Stop);
	FightLeft = 3.f;
	const bool bBig = MassRatio >= 6.f;
	if (!bBig && !bHeld && (S.bHeavy || !StandsFirm()))
	{
		const bool bAir = GetCharacterMovement()->IsFalling();
		FVector Fly = Launch / FMath::Sqrt(FMath::Max(1.f, MassRatio));
		if (bAir && S.Lift >= 0.f) Fly.Z = FMath::Max(Fly.Z, 360.0);
		if (Fly.Z != 0.0) LaunchCharacter(Fly, true, true);
		else GetCharacterMovement()->Velocity = Fly * 2.6;
		// The player only loses a combo to a heavy blow.
		const bool bCarryOn = IsPlayerControlled() && !S.bHeavy && Combo.IsBusy();
		if (!bCarryOn) StunTime = FMath::Max(StunTime, IsPlayerControlled() ? 0.16f : S.bHeavy ? 0.5f : 0.34f);
		if ((S.bHeavy || (bAir && !bCarryOn)) && !bOut) KnockDown();
	}
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()))
	{
		const FVector At = GetActorLocation() - (GetActorLocation() - By->GetActorLocation()).GetSafeNormal2D() * GetCapsuleComponent()->GetScaledCapsuleRadius() + FVector(0, 0, 40);
		Fx->Dust(At, S.bHeavy ? 70.f : 34.f, FLinearColor(1.f, 0.86f, 0.35f));
		Fx->Smack(At, bOut ? RB::EHit::Finish : S.bHeavy ? RB::EHit::Heavy : RB::EHit::Light, By, this);
		if (S.bHeavy) { Fx->Ring(At, 130.f); if (IsPlayerControlled() || By->IsPlayerControlled()) Fx->AddShake(0.28f); }
	}
	return true;
}

void ARBCharacter::KnockDown()
{
	if (bOut || MassRatio >= 6.f || IsFrozen()) return;
	Combo.Stop();
	if (!bDowned && Moves) Moves->Restart(RB::EMove::Down);
	bDowned = true;
	RiseLeft = DodgeLeft = 0.f;
	DownLeft = IsPlayerControlled() ? 0.45f : 0.8f;
}

void ARBCharacter::StepFight(float DeltaSeconds)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bAir = Move->IsFalling() || Move->IsFlying();
	FightLeft -= DeltaSeconds;
	DodgeIn -= DeltaSeconds;
	RestLeft -= DeltaSeconds;
	BlockHitLeft -= DeltaSeconds;
	ChainLeft -= DeltaSeconds;
	if (ChainLeft <= 0.f) ComboHits = 0;

	if (bDowned)
	{
		// Time on the floor only counts on the floor.
		if (!bAir && !bHeld) DownLeft -= DeltaSeconds;
		if (DownLeft <= 0.f && !bOut) { bDowned = false; RiseLeft = 0.5f; StunTime = 0.f; }
	}
	else RiseLeft = FMath::Max(0.f, RiseLeft - DeltaSeconds);

	Guard.Update(DeltaSeconds, bWantsGuard && CanAct() && !bAir && DodgeLeft <= 0.f && Combo.CanLeave() && Grip->IsEmpty());
	if (Guard.bUp) { FightLeft = 3.f; Combo.Stop(); }

	if (DodgeLeft > 0.f)
	{
		DodgeLeft -= DeltaSeconds;
		const double Speed = 1950.0 * FMath::Max(0.25f, DodgeLeft / 0.34f);
		Move->Velocity = FVector(DodgeDir.X * Speed, DodgeDir.Y * Speed, Move->Velocity.Z);
		return;
	}
	if (!CanAct() || !Grip->IsEmpty()) { if (Combo.IsBusy()) Combo.Stop(); return; }

	const RB::FCombo::FStep Step = Combo.Step(DeltaSeconds, bAir);
	if (Step.bLands) LandBlow();
	if (Step.bStarted)
	{
		++BlowCount;
		FightLeft = 3.f;
		SwipeTime = 0.3f;
		AimBlow();
		if (Moves) Moves->Restart(Combo.Strike().Clip);
		if (!IsPlayerControlled() && --BlowsBeforeRest <= 0)
		{
			BlowsBeforeRest = FMath::RandRange(1, 2 + FMath::Min(2, Stars));
			RestLeft = FMath::FRandRange(0.9f, 1.9f) - 0.15f * Stars;
		}
	}
	// Step in so the blow arrives where the other person is, rather than where they were.
	if (Combo.IsWindingUp() && Mark.IsValid() && !Mark->IsOut())
	{
		const FVector To = Mark->GetActorLocation() - GetActorLocation();
		const double Room = To.Size2D() - Mark->GetCapsuleComponent()->GetScaledCapsuleRadius() - 78.0 * FMath::Max(1.0, GetActorScale3D().X);
		const double Speed = FMath::Clamp(Room * 1.25 / FMath::Max(0.03f, Combo.Strike().Hit - Combo.Clock), 0.0, 1900.0);
		const FVector Way = To.GetSafeNormal2D();
		Move->Velocity = FVector(Way.X * Speed, Way.Y * Speed, Move->Velocity.Z);
		SetActorRotation(FRotator(0, Way.Rotation().Yaw, 0));
	}
}

void ARBCharacter::BuildBody()
{
	using namespace RBArt;
	const double W = Look.Bulk;
	const FLinearColor Dark = Look.Suit * 0.45f;

	Part(this, Body, EShape::Sphere, FVector(0, 0, 78), FVector(52, 66 * W, 66), Look.Suit);
	Part(this, Body, EShape::Cylinder, FVector(0, 0, 58), FVector(50, 58 * W, 9), Look.Accent);

	// Big head on a small body gives the chibi proportions.
	Head = Pivot(this, Body, FVector(0, 0, 134));
	Part(this, Head, EShape::Sphere, FVector::ZeroVector, FVector(70, 72, 68), Look.Skin);
	for (const double Side : { -1.0, 1.0 })
	{
		Part(this, Head, EShape::Sphere, FVector(31, 14 * Side, 2), FVector(9, 13, 18), FLinearColor::White);
		Part(this, Head, EShape::Sphere, FVector(35, 13 * Side, 1), FVector(5, 7, 11), FLinearColor(0.02f, 0.02f, 0.04f));
	}

	ArmL = Pivot(this, Body, FVector(0, -36 * W, 98));
	ArmR = Pivot(this, Body, FVector(0, 36 * W, 98));
	LegL = Pivot(this, Body, FVector(0, -15 * W, 50));
	LegR = Pivot(this, Body, FVector(0, 15 * W, 50));
	for (USceneComponent* Arm : { ArmL.Get(), ArmR.Get() })
	{
		Part(this, Arm, EShape::Sphere, FVector(0, 0, -18), FVector(22 * W, 22 * W, 46), Look.Suit);
		Part(this, Arm, EShape::Sphere, FVector(0, 0, -42), FVector(26 * W, 26 * W, 26 * W), Look.Accent);
	}
	for (USceneComponent* Leg : { LegL.Get(), LegR.Get() })
	{
		Part(this, Leg, EShape::Cylinder, FVector(0, 0, -22), FVector(24, 24, 44), Dark);
		Part(this, Leg, EShape::Sphere, FVector(6, 0, -42), FVector(40, 27, 20), Look.Accent);
	}
}

bool ARBCharacter::IsFoe(const ARBCharacter* Other) const
{
	auto IsBad = [](ERBTeam T) { return T == ERBTeam::Thug || T == ERBTeam::Boss; };
	return Other && Other != this && IsBad(Team) != IsBad(Other->Team);
}

void ARBCharacter::SetHeld(bool bInHeld, RB::EMove InHeldMove)
{
	bHeld = bInHeld;
	HeldMove = InHeldMove;
	if (bHeld) Grip->Drop();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(bHeld ? MOVE_None : MOVE_Falling);
	ApexZ = GetActorLocation().Z;
}

int32 ARBCharacter::Strength() const { return RB::RankOf(Stars).Strength + (Talent ? Talent->ExtraStrength() : 0); }
float ARBCharacter::Damage() const { return RB::RankOf(Stars).Damage * (Talent ? Talent->Muscle() : 1.f) * (IsInspired() ? RB::RallyDamage : 1.f); }

void ARBCharacter::Inspire(float Seconds, float Heal)
{
	if (IsOut()) return;
	InspiredLeft = FMath::Max(InspiredLeft, Seconds);
	Health = FMath::Min(MaxHealth, Health + MaxHealth * Heal);
}

void ARBCharacter::SetSize(float Scale, float Mass)
{
	const double Before = GetSimpleCollisionHalfHeight();
	BodySize = UsualSize * Scale;
	MassRatio = UsualMass * Mass;
	SetActorScale3D(FVector(Scale));
	AddActorWorldOffset(FVector(0, 0, GetSimpleCollisionHalfHeight() - Before));
	// What a giant can lift, a small person can not.
	const IRBLiftable* Load = Cast<IRBLiftable>(Grip->GetThing());
	if (Load && !RB::CanLift(Strength(), Load->LoadWeight())) Grip->Drop();
}

void ARBCharacter::AddCold(float Amount)
{
	if (bOut || !Chill.Add(Amount, Stars)) return;
	Grip->Drop();
	if (USkeletalMeshComponent* Skin = GetMesh()) Skin->bPauseAnims = true;
	const double Half = GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	Ice = ARBIce::Encrust(this, GetCapsuleComponent(), FVector(0, 0, -Half), 34.0, Half * 2.0);
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("FROZEN!"), GetActorLocation() + FVector(0, 0, 130), FLinearColor(0.6f, 0.9f, 1.f));
}

void ARBCharacter::Thaw(bool bShattered)
{
	if (bShattered) Chill.Shatter();
	GetMesh()->bPauseAnims = false;
	if (!Ice) return;
	ARBIce::Chips(GetWorld(), GetActorLocation(), 60.f, bShattered ? FVector(0, 0, 250) : FVector::ZeroVector);
	RBArt::Discard(Ice);
	Ice = nullptr;
}

int32 ARBCharacter::LoadWeight() const { return BodySize > 3.f ? 99 : BodyType == ERBBody::Oversize ? 3 : 1; }

FVector ARBCharacter::LoadExtent() const
{
	const double Thick = (BodyType == ERBBody::Oversize ? 30.0 : 17.0) * BodySize;
	return FVector(Thick, Thick, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void ARBCharacter::TakenBy(ARBCharacter* By, RB::EHold Hold)
{
	SetHeld(true, Hold == RB::EHold::Cradle ? RB::EMove::Cradled : RB::EMove::Held);
	SetActorEnableCollision(false);
	Carrier = By;
	StruggleLeft = 5.f;
}

void ARBCharacter::LetGoBy(ARBCharacter* By, const FVector& Velocity)
{
	Carrier = nullptr;
	// The capsule goes upright at once; the body on it swings up over a moment.
	const FRotator Upright(0, Velocity.IsNearlyZero() ? By->GetActorRotation().Yaw : Velocity.Rotation().Yaw, 0);
	StandFrom = Upright.Quaternion().Inverse() * GetActorQuat();
	StandLeft = 1.f;
	SetActorRotation(Upright, ETeleportType::TeleportPhysics);
	SetActorEnableCollision(true);
	SetHeld(false);
	if (!Velocity.IsNearlyZero()) Hurl(Velocity, By);
}

FVector ARBCharacter::GetPalms(FVector& OutChest) const
{
	const USkeletalMeshComponent* Skin = GetMesh();
	if (Skin->DoesSocketExist(TEXT("hand_l")) && Skin->DoesSocketExist(TEXT("spine_02")))
	{
		OutChest = Skin->GetSocketLocation(TEXT("spine_02"));
		FVector Middle = FVector::ZeroVector;
		for (const TCHAR* Bone : { TEXT("hand_l"), TEXT("hand_r"), TEXT("fingers_01_l"), TEXT("fingers_01_r") }) Middle += Skin->GetSocketLocation(Bone) * 0.25;
		return Middle;
	}
	// No skeleton to follow: overhead for the biggest bodies, at the chest for everyone else.
	OutChest = GetActorLocation() + FVector(0, 0, 10.0 * BodySize);
	return OutChest + (IsOversize() ? FVector(0, 0, 110.0 * BodySize) : GetActorForwardVector() * 45.0 * BodySize);
}

FVector ARBCharacter::GetKnuckles() const
{
	const USkeletalMeshComponent* Skin = GetMesh();
	if (!Skin->DoesSocketExist(TEXT("hand_r")) || !Skin->DoesSocketExist(TEXT("fingers_01_r"))) return GetActorForwardVector();
	return (Skin->GetSocketLocation(TEXT("fingers_01_r")) - Skin->GetSocketLocation(TEXT("hand_r"))).GetSafeNormal();
}

void ARBCharacter::ReplayMove(RB::EMove Move)
{
	if (Moves) Moves->Restart(Move);
}

bool ARBCharacter::HasMove(RB::EMove Move) const { return Moves && Moves->Has(Move); }

void ARBCharacter::GetFist(FVector& OutAt, FVector& OutAlong) const
{
	const USkeletalMeshComponent* Skin = GetMesh();
	if (Skin->DoesSocketExist(TEXT("grip")) && Skin->DoesSocketExist(TEXT("grip_tip")))
	{
		OutAt = Skin->GetSocketLocation(TEXT("grip"));
		OutAlong = (Skin->GetSocketLocation(TEXT("grip_tip")) - OutAt).GetSafeNormal();
		return;
	}
	OutAt = GetActorLocation() + (GetActorForwardVector() * 45.0 + GetActorRightVector() * 25.0) * BodySize;
	OutAlong = SwipeTime > 0.f ? GetActorForwardVector() : (FVector::UpVector - GetActorForwardVector() * 0.6).GetSafeNormal();
}

void ARBCharacter::Hurl(const FVector& Velocity, ARBCharacter* Thrower)
{
	bHurled = true;
	HurledBy = Thrower;
	LastVelocity = Velocity;
	LaunchCharacter(Velocity, true, true);
}

bool ARBCharacter::GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity)
{
	if (!TeleportTo(Exit, FRotator(0, Yaw, 0))) return false;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->MovementMode != MOVE_Flying) Move->SetMovementMode(MOVE_Falling);
	Move->Velocity = Velocity;
	LastVelocity = Velocity;
	// Speed counts as height already fallen, so a long drop still lands hard after going through.
	ApexZ = Exit.Z + Velocity.SizeSquared() / (2.0 * FMath::Max(1.0, FMath::Abs(static_cast<double>(Move->GetGravityZ()))));
	ARBCharacter* Caster = In->GetCaster();
	if (bHurled && Caster && HurledBy.IsValid() && Caster->IsFoe(HurledBy.Get())) HurledBy = Caster;
	return true;
}

void ARBCharacter::TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam)
{
	if (bOut) return;
	// A dodge slips most of the way through a blow, and nobody is hit again while getting up.
	if (Amount > 0.f && (DodgeLeft > 0.08f || RiseLeft > 0.f)) { bJustGuarded = true; return; }
	if (Source && Amount > 0.f)
	{
		ARBCharacter* By = Cast<ARBCharacter>(Source);
		const bool bAhead = (Source->GetActorLocation() - GetActorLocation()).GetSafeNormal2D().Dot(GetActorForwardVector()) > 0.1;
		const RB::FGuard::EResult Result = Guard.Take(Amount, bHeavyBlow || Launch.SizeSquared() > FMath::Square(900.0), bAhead);
		ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
		const FVector Over = GetActorLocation() + FVector(0, 0, 130);
		if (Result == RB::FGuard::Parried || Result == RB::FGuard::Blocked)
		{
			bJustGuarded = true;
			FightLeft = 3.f;
			BlockHitLeft = 0.2f;
			if (Moves) Moves->Restart(RB::EMove::BlockHit);
			if (Fx) Fx->Dust(GetActorLocation() + GetActorForwardVector() * 50.0 + FVector(0, 0, 40), 30.f, FLinearColor(0.6f, 0.9f, 1.f));
			if (Result == RB::FGuard::Parried)
			{
				// The attacker is left wide open.
				if (By && By->MassRatio < 6.f && FVector::Dist(By->GetActorLocation(), GetActorLocation()) < 350.0)
				{
					By->Combo.Stop();
					By->StunTime = FMath::Max(By->StunTime, 0.75f);
					By->HitLeft = 0.42f;
					By->HitStop(0.1f);
				}
				HitStop(0.08f);
				if (Fx) Fx->Popup(TEXT("PARRY!"), Over, FLinearColor(0.4f, 1.f, 1.f));
				return;
			}
			if (Fx && IsPlayerControlled()) Fx->Popup(TEXT("BLOCK"), Over, FLinearColor(0.6f, 0.9f, 1.f));
			Health = FMath::Max(1.f, Health - Amount * RB::BlockedShare);
			GetCharacterMovement()->Velocity = (GetActorLocation() - Source->GetActorLocation()).GetSafeNormal2D() * 260.0;
			return;
		}
		if (Result == RB::FGuard::Broken)
		{
			StunTime = FMath::Max(StunTime, IsPlayerControlled() ? 0.7f : 1.1f);
			if (Fx) Fx->Popup(TEXT("GUARD BROKEN!"), Over, FLinearColor(1.f, 0.4f, 0.2f));
		}
	}
	if (IsFrozen() && Amount > 8.f)
	{
		Amount *= RB::ShatterDamage;
		Thaw(true);
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("SHATTER!"), GetActorLocation() + FVector(0, 0, 150), FLinearColor(0.6f, 0.9f, 1.f));
	}
	Health -= Amount;
	if (Amount > 4.f)
	{
		FightLeft = 3.f;
		const bool bFlinch = bHeavyBlow || !StandsFirm();
		if (bFlinch)
		{
			HitLeft = 0.36f;
			bOtherSide = !bOtherSide;
			if (Moves) Moves->Restart(bOtherSide ? RB::EMove::HitB : RB::EMove::Hit);
		}
		// A small knock does not stop someone who is already swinging hard.
		if (bFlinch && MassRatio < 6.f && !(IsPlayerControlled() && Combo.IsBusy())) Combo.Stop();
	}
	if (!bHeld && Launch.SizeSquared() > FMath::Square(StandsFirm() ? 900.0 : 200.0))
	{
		if (MassRatio < 6.f) Grip->Drop();
		// Blows that land together, such as a shower of rubble, do not add up to more than one big one.
		const FVector Knock = Launch.GetClampedToMaxSize(4500.0) / FMath::Max(1.f, MassRatio);
		LaunchCharacter((GetVelocity() + Knock).GetClampedToMaxSize(RB::MostKnocked(GetVelocity().Size(), Knock.Size())), true, true);
		if (!(IsPlayerControlled() && Combo.IsBusy())) StunTime = FMath::Max(StunTime, IsPlayerControlled() ? 0.15f : 0.35f);
		if (Launch.SizeSquared() > FMath::Square(StandsFirm() ? 2200.0 : 950.0)) KnockDown();
	}
	if (Health <= 0.f)
	{
		Health = 0.f;
		bOut = true;
		Grip->Drop();
		Combo.Stop();
		if (Moves && !bDowned) Moves->Restart(RB::EMove::Down);
		bDowned = false;
		OnKnockedOut(Source);
	}
}

void ARBCharacter::OnKnockedOut(AActor* Source)
{
	SetLifeSpan(4.f);
}

void ARBCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	const float Fall = static_cast<float>(FMath::Max(0.0, ApexZ - GetActorLocation().Z));
	OnHeavyLanding(Fall);
	if (Talent) Talent->OnLanded(Fall);
	if (Fall > 60.f) LandLeft = 0.34f;
	if (bHurled && LastVelocity.Size() > 1500.0)
	{
		RBCombat::Blast(GetWorld(), Hit.ImpactPoint, static_cast<float>(LastVelocity.Size()) * 0.06f, 260.f, HurledBy.IsValid() ? HurledBy.Get() : this);
	}
	bHurled = false;
	ApexZ = GetActorLocation().Z;
}

void ARBCharacter::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
	const float Speed = static_cast<float>(LastVelocity.Size());
	if (!bHurled || Speed < 1300.f) return;

	// Thrown bodies punch holes in walls and bowl over whoever they hit.
	if (ARBBuilding* Building = Cast<ARBBuilding>(Other))
	{
		if (FMath::Abs(HitNormal.Z) > 0.7) return; // landing on a roof is handled by Landed
		const FVector Through = LastVelocity * 0.75;
		Building->ApplyImpact(HitLocation, Speed * 0.08f * MassRatio, 170.f + Speed * 0.03f, LastVelocity * 0.3, HurledBy.IsValid() && HurledBy->Team == ERBTeam::Hero);
		if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Smack(HitLocation, RB::EHit::Heavy, HurledBy.Get(), this, "KRUNCH!");
		if (Team != ERBTeam::Hero) TakeHit(Speed * 0.012f, FVector::ZeroVector, HurledBy.Get());
		LastVelocity = Through;
		GetCharacterMovement()->Velocity = Through;
	}
	else if (ARBCharacter* Victim = Cast<ARBCharacter>(Other))
	{
		ARBCharacter* Thrower = HurledBy.IsValid() ? HurledBy.Get() : this;
		if (Thrower->IsFoe(Victim))
		{
			const float Before = Victim->Health;
			Victim->TakeHit(Speed * 0.02f, LastVelocity * 0.7, Thrower, true);
			ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
			if (Fx && Victim->Health < Before) Fx->Smack(HitLocation, Victim->IsOut() ? RB::EHit::Finish : RB::EHit::Heavy, Thrower, Victim);
		}
	}
}

void ARBCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	StunTime = FMath::Max(0.f, StunTime - DeltaSeconds);
	InspiredLeft = FMath::Max(0.f, InspiredLeft - DeltaSeconds);
	// The cold slows everything they do, so it wears off by the clock on the wall rather than by theirs.
	const bool bWasFrozen = IsFrozen();
	Chill.Update(GetWorld()->GetDeltaSeconds());
	if (bWasFrozen && !IsFrozen()) Thaw(false);
	// Both fighters hold still for an instant when a blow lands, which is most of what makes it feel heavy.
	StopLeft = FMath::Max(0.f, StopLeft - GetWorld()->GetDeltaSeconds());
	CustomTimeDilation = Chill.Pace() * (StopLeft > 0.f ? 0.03f : 1.f);
	StepFight(DeltaSeconds);
	if (IsFrozen()) StunTime = FMath::Max(StunTime, 0.1f);
	const bool bAirborne = GetCharacterMovement()->IsFalling();
	ApexZ = bAirborne ? FMath::Max(ApexZ, GetActorLocation().Z) : GetActorLocation().Z;
	LastVelocity = GetVelocity();
	if (bHeld && Carrier.IsValid() && Carrier->IsFoe(this))
	{
		StruggleLeft -= DeltaSeconds;
		if (StruggleLeft <= 0.f) Carrier->GetGrip()->Drop();
	}
	Animate(DeltaSeconds);
	if (GetActorLocation().Z < -2500.0) SetActorLocation(FVector(0, 0, 400), false, nullptr, ETeleportType::TeleportPhysics);
}

void ARBCharacter::Animate(float DeltaSeconds)
{
	if (!Body || !ArmL || !LegL) return;
	const float Speed = static_cast<float>(GetVelocity().Size2D());
	WalkPhase += DeltaSeconds * FMath::Clamp(Speed / 45.f, 0.f, 18.f);
	SwipeTime = FMath::Max(0.f, SwipeTime - DeltaSeconds);
	AttackLeft = FMath::Max(0.f, AttackLeft - DeltaSeconds);
	LandLeft = FMath::Max(0.f, LandLeft - DeltaSeconds);
	HitLeft = FMath::Max(0.f, HitLeft - DeltaSeconds);

	const bool bAirborne = GetCharacterMovement()->IsFalling();
	AirTime = bAirborne || GetCharacterMovement()->IsFlying() ? AirTime + DeltaSeconds : 0.f;
	// Held at the deepest part of a landing, which looks the same as getting ready to jump.
	if (Moves && Coil >= 0.f) Moves->Restart(RB::EMove::Land, 0.084f * Coil);
	if (Moves) Moves->Ask(ChooseMove(), StepSpeed() / BodySize, bOut || bHeld ? RB::EMove::Count : !Grip->IsEmpty() ? Grip->Arms() : Talent ? Talent->Arms() : Weapon ? Weapon->Arms() : Guard.bUp && Speed > 25.f * BodySize ? RB::EMove::Block : RB::EMove::Count);
	const float Stride = FMath::Min(1.f, Speed / 300.f) * 45.f * FMath::Sin(WalkPhase);
	LegL->SetRelativeRotation(FRotator(bAirborne ? 35.f : Stride, 0, 0));
	LegR->SetRelativeRotation(FRotator(bAirborne ? -20.f : -Stride, 0, 0));
	const float Raise = (bArmsUp || bHeld) ? 165.f + 15.f * FMath::Sin(GetWorld()->GetTimeSeconds() * 14.f) : (bAirborne ? 70.f : 0.f);
	ArmL->SetRelativeRotation(FRotator(Raise > 0.f ? Raise : -Stride, 0, -12));
	ArmR->SetRelativeRotation(FRotator(SwipeTime > 0.f ? 100.f : (Raise > 0.f ? Raise : Stride), 0, 12));

	// The clips carry their own bob.
	const float Bob = Moves ? 0.f : FMath::Abs(FMath::Sin(WalkPhase)) * FMath::Min(5.f, Speed / 80.f);
	const float Tumble = bHurled && bAirborne && !bOut && !bDowned ? static_cast<float>(FMath::Fmod(GetWorld()->GetTimeSeconds() * 720.0, 360.0)) : 0.f;
	if (bOut && !HasMove(RB::EMove::Down))
	{
		Body->SetRelativeLocation(FVector(0, 0, -65));
		Body->SetRelativeRotation(FRotator(90, 0, 0));
		return;
	}
	// Tumbling and getting back upright both turn about the middle of the body, not the feet.
	StandLeft = FMath::Max(0.f, StandLeft - DeltaSeconds / 0.32f);
	FQuat Turn = FQuat::Slerp(FRotator(Tumble, 0, 0).Quaternion(), StandFrom, FMath::SmoothStep(0.f, 1.f, StandLeft));
	FVector Middle = FVector::ZeroVector;
	PoseBody(Turn, Middle, DeltaSeconds);
	Body->SetRelativeLocation(Turn.RotateVector(FVector(0, 0, -90 + Bob)) + Middle);
	Body->SetRelativeRotation(Turn);
}
