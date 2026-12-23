#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "RBLiftable.h"
#include "RBPower.h"
#include "Rules/RBCombo.h"
#include "RBCharacter.generated.h"

class ARBPortal;
class URBAnim;
class URBGrip;
class URBWeapon;
class USceneComponent;
class USkeletalMesh;

UENUM()
enum class ERBTeam : uint8 { Hero, Police, Civilian, Thug, Boss };

// The four plain bodies. Only heroes and villains are Oversize.
UENUM()
enum class ERBBody : uint8 { Small, Medium, Slim, Oversize };

struct FRBLook
{
	FLinearColor Suit = FLinearColor::Gray;
	FLinearColor Accent = FLinearColor::White;
	FLinearColor Skin = FLinearColor(0.8f, 0.52f, 0.36f);
	float Bulk = 1.f; // width of torso and arms
};

// Shared by heroes, police, civilians, thugs and the boss: chunky toon body, health, being thrown around.
UCLASS(Abstract, Config = Game)
class ARBCharacter : public ACharacter, public IRBLiftable
{
	GENERATED_BODY()

public:
	ARBCharacter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

	virtual void TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam = false);
	// Hand to hand. Presses are remembered for a moment, so blows flow into each other; see Rules/RBCombo.h.
	void Press(bool bHeavy, const FVector& Towards);
	void HoldGuard(bool bUp) { bWantsGuard = bUp; }
	bool Dodge(const FVector& Dir);
	// One blow from someone else's fists. Returns false if it was blocked or dodged.
	bool Struck(const RB::FStrike& Blow, float Amount, const FVector& Launch, ARBCharacter* By);
	// Off their feet until they have lain there a moment and got up.
	void KnockDown();
	void HitStop(float Seconds) { StopLeft = FMath::Max(StopLeft, Seconds); }
	bool IsStriking() const { return Combo.IsBusy(); }
	bool IsWindingUp() const { return Combo.IsWindingUp(); }
	const RB::FStrike& Blow() const { return Combo.Strike(); }
	// Goes up by one with every blow thrown, so others can react once to each.
	int32 GetBlowCount() const { return BlowCount; }
	bool IsGuarding() const { return Guard.bUp; }
	bool IsDowned() const { return bDowned || RiseLeft > 0.f; }
	bool IsDodging() const { return DodgeLeft > 0.f; }
	// Whether the whole body is in a move of this character's own.
	bool IsBusyByHimself() const { return OwnMove() != RB::EMove::Count; }
	int32 GetComboHits() const { return ComboHits; }
	float GetGuardStrength() const { return Guard.Strength / RB::FGuard::Full; }

	virtual bool IsMirrorUp() const { return false; }
	virtual FVector MirrorDirection(const FVector& Incoming) const { return -Incoming; }

	bool IsFoe(const ARBCharacter* Other) const;
	// Too heavy for light blows or a speeding car to budge.
	virtual bool StandsFirm() const { return false; }
	bool IsOut() const { return bOut; }

	// Being swung or carried: normal movement is off until released.
	void SetHeld(bool bInHeld, RB::EMove InHeldMove = RB::EMove::Held);
	bool IsHeld() const { return bHeld; }
	void Hurl(const FVector& Velocity, ARBCharacter* Thrower);
	// Steps out of the other end of a portal. Returns false if there is no room there.
	virtual bool GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity);

	// Being lifted by someone else.
	virtual RB::ELoad LoadKind() const override { return RB::ELoad::Person; }
	virtual int32 LoadWeight() const override;
	virtual FVector LoadExtent() const override;
	virtual bool CanBeLifted() const override { return !bHeld && !bOut; }
	virtual void TakenBy(ARBCharacter* By, RB::EHold Hold) override;
	virtual void LetGoBy(ARBCharacter* By, const FVector& Velocity) override;
	// Foes wriggle loose after a while; a player can hurry it along.
	void Struggle(float Seconds) { StruggleLeft -= Seconds; }

	// Lifting.
	int32 Strength() const;
	bool IsOversize() const { return BodyType == ERBBody::Oversize; }
	float GetBodySize() const { return BodySize; }
	// The middle of both palms, and the chest they rise from.
	FVector GetPalms(FVector& OutChest) const;
	// The right fist, and the way a pole in it points.
	void GetFist(FVector& OutAt, FVector& OutAlong) const;
	// Where the right hand's knuckles point, which is the way a pistol in it points.
	FVector GetKnuckles() const;
	// Where a line held by this character starts.
	virtual FVector LineFrom() const { return GetActorLocation(); }
	void ReplayMove(RB::EMove Move);
	bool HasMove(RB::EMove Move) const;
	void Swipe();
	URBGrip* GetGrip() const { return Grip; }
	URBWeapon* GetWeapon() const { return Weapon; }

	// Powers.
	URBPower* GetPower() const { return Talent; }
	// How visible this character is to foes: less than 1 can only be seen from close by.
	virtual float Notice() const { return Talent ? Talent->Notice() : 1.f; }
	// Scales the whole character, feet staying where they are.
	void SetSize(float Scale, float Mass);
	// Being sprayed with frost. Enough of it freezes them solid for a few seconds.
	void AddCold(float Amount);
	void BreakIce(float Seconds) { if (IsFrozen()) Chill.FrozenLeft = FMath::Max(0.02f, Chill.FrozenLeft - Seconds); }
	bool IsFrozen() const { return Chill.IsFrozen(); }

	ERBTeam Team = ERBTeam::Civilian;
	// How powerful this character is, 0 to 5: health, strength and damage all follow. See Rules/RBStars.h.
	// Change it per character in DefaultGame.ini, e.g.
	// [/Script/RumbleBorough.RBHero1]
	// Stars=4
	UPROPERTY(Config) int32 Stars = 1;
	float Damage() const;
	// A leader's rallying cry: hits harder for a while, and gets some health back.
	void Inspire(float Seconds, float Heal);
	bool IsInspired() const { return InspiredLeft > 0.f; }
	// A power anyone can be given, in place of their own if they have one. In DefaultGame.ini, e.g.
	// [/Script/RumbleBorough.RBHero1]
	// Gift=Ice
	UPROPERTY(Config) ERBPower Gift = ERBPower::None;
	float MaxHealth = 100.f;
	float Health = 100.f;
	float MassRatio = 1.f;
	FString Title;

protected:
	// Extra health for whoever fights a whole team alone.
	float Hardy = 1.f;
	virtual void BuildBody();
	virtual void OnKnockedOut(AActor* Source);
	// A move only this character has, or Count.
	virtual RB::EMove OwnMove() const { return RB::EMove::Count; }
	// How fast the feet, or hands and feet, are going over whatever they are on.
	virtual float StepSpeed() const { return static_cast<float>(GetVelocity().Size2D()); }
	// Turns the body about its middle and shifts it, both relative to the upright capsule.
	virtual void PoseBody(FQuat& Turn, FVector& Middle, float DeltaSeconds) {}
	virtual void OnHeavyLanding(float FallHeight) {}
	virtual void OnBlowLanded(const RB::FStrike& Blow, int32 Victims) {}
	// Whether fists break walls and dent cars.
	virtual bool SmashesThings() const { return false; }
	// How much further than usual fists send people, and how much more they break.
	virtual float Wallop() const { return 1.f; }
	// Teammates of the player leave the last blow to them.
	virtual bool PullsPunches() const { return false; }
	bool CanAct() const { return !bOut && !bHeld && StunTime <= 0.f && !IsDowned() && !IsFrozen(); }
	// Villains wear red, whatever side of the street they started on.
	virtual bool IsVillain() const { return Team == ERBTeam::Boss; }
	// The name of this character's place in /Game/Custom, where a finished design goes.
	virtual FString DesignSlot() const;
	ERBBody BodyType = ERBBody::Medium;
	float BodySize = 1.f;
	// Turns a design to face forwards. Set per character in DefaultGame.ini, e.g.
	// [/Script/RumbleBorough.RBBulk]
	// CustomBodyYaw=90
	UPROPERTY(Config) float CustomBodyYaw = 0.f;

	UPROPERTY() TObjectPtr<URBGrip> Grip;
	// Only for those who carry one.
	UPROPERTY() TObjectPtr<URBWeapon> Weapon;
	UPROPERTY() TObjectPtr<URBPower> Talent;
	FRBLook Look;
	float StunTime = 0.f;
	bool bOut = false;
	bool bArmsUp = false;
	float Coil = -1.f; // crouched to spring, from 0 for barely to 1 for right down; less than 0 is not at all

	UPROPERTY() TObjectPtr<USceneComponent> Body;
	UPROPERTY() TObjectPtr<USceneComponent> ArmL;
	UPROPERTY() TObjectPtr<USceneComponent> ArmR;
	UPROPERTY() TObjectPtr<USceneComponent> LegL;
	UPROPERTY() TObjectPtr<USceneComponent> LegR;
	UPROPERTY() TObjectPtr<USceneComponent> Head;

private:
	void Animate(float DeltaSeconds);
	void Thaw(bool bShattered);
	void StepFight(float DeltaSeconds);
	void AimBlow();
	void LandBlow();
	bool IsFighting() const { return FightLeft > 0.f; }
	void WearBody();
	void WearRigged(USkeletalMesh* Rigged, const FString& Package, float Yaw, bool bPlain);
	FTransform FitToHeight(const FBox& Bounds, float Yaw, bool bCentred) const;
	RB::EMove ChooseMove() const;

	UPROPERTY() TObjectPtr<URBAnim> Moves;
	UPROPERTY() TObjectPtr<USceneComponent> Ice;
	RB::FChill Chill;
	float UsualSize = 1.f;
	float UsualMass = 1.f;
	float AttackLeft = 0.f;
	float LandLeft = 0.f;
	float HitLeft = 0.f;
	float AirTime = 0.f;
	bool bLeftHook = false;
	bool bOtherSide = false; // flinches alternate

	RB::FCombo Combo;
	RB::FGuard Guard;
	FVector BlowDir = FVector::ForwardVector;
	TWeakObjectPtr<ARBCharacter> Mark; // who the blow in progress is aimed at
	FVector DodgeDir = FVector::ZeroVector;
	float DodgeLeft = 0.f;
	float DodgeIn = 0.f;
	float StopLeft = 0.f;
	float FightLeft = 0.f;
	float BlockHitLeft = 0.f;
	float DownLeft = 0.f;
	float RiseLeft = 0.f;
	float ChainLeft = 0.f;
	float InspiredLeft = 0.f;
	float RestLeft = 0.f; // computer fighters pause between flurries
	int32 BlowsBeforeRest = 3;
	int32 BlowCount = 0;
	int32 ComboHits = 0;
	bool bWantsGuard = false;
	bool bDowned = false;
	bool bHeavyBlow = false;
	bool bJustGuarded = false;

	TWeakObjectPtr<ARBCharacter> HurledBy;
	TWeakObjectPtr<ARBCharacter> Carrier;
	RB::EMove HeldMove = RB::EMove::Held;
	FQuat StandFrom = FQuat::Identity;
	float StandLeft = 0.f;
	float StruggleLeft = 0.f;
	FVector LastVelocity = FVector::ZeroVector;
	double ApexZ = 0.0;
	float WalkPhase = 0.f;
	float SwipeTime = 0.f;
	bool bHeld = false;
	bool bHurled = false;
};
