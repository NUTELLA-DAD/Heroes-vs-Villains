#pragma once

#include "CoreMinimal.h"
#include "RBCharacter.h"
#include "RBGrip.h"
#include "Rules/RBBulk.h"
#include "Rules/RBLine.h"
#include "Rules/RBShield.h"
#include "RBHero.generated.h"

class ARBNpc;
class ARBTether;
class UCameraComponent;
class USpringArmComponent;

// Shared hero behaviour: camera, movement, melee, rescuing people, and following along when not being played.
UCLASS(Abstract)
class ARBHero : public ARBCharacter
{
	GENERATED_BODY()

public:
	ARBHero();
	virtual void Tick(float DeltaSeconds) override;
	virtual void OnKnockedOut(AActor* Source) override;
	virtual bool GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity) override;

	void Drive(const FRBInput& Input, float DeltaSeconds);
	// Back on their feet at full health, with empty hands.
	void Recover();
	// What could keep them from acting, for the log.
	FString Condition() const;
	bool IsPlayed() const;
	FVector AimDirection() const;
	// Without bPeople, it looks past everyone to whatever is behind them.
	FVector AimPoint(float Range, FHitResult* OutHit = nullptr, bool bPeople = true) const;
	// Whoever fits and is nearest the crosshair, with no wall in between. They count when they are inside the
	// cone (the cosine of how far off they may be), or within Slack of the line of sight, which is what matters up close.
	ARBCharacter* AtCrosshair(float Range, double Cone, double Slack, TFunctionRef<bool(const ARBCharacter*)> Fits) const;

	FString Controls;
	FString Blurb;

protected:
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) {}
	// Getting around, which works with full hands; powers need them empty.
	virtual void Travel(const FRBInput& Input) {}
	virtual void PartnerMove() {}
	// The buttons while something is in hand.
	virtual void UseLoad(const FRBInput& Input);
	// Called when there is nothing in reach to lift, for anyone who can find something anyway.
	virtual bool FindLoad() { return false; }
	virtual void Companion(float DeltaSeconds);
	// Which button throws the light blows. The left one, unless a hero needs it for something else.
	virtual bool PunchPressed(const FRBInput& Input) const { return Input.bPrimaryPressed; }
	virtual bool PunchHeld(const FRBInput& Input) const { return Input.bPrimary; }
	virtual bool SmashesThings() const override { return IsPlayed(); }
	virtual bool PullsPunches() const override { return !IsPlayed(); }
	// How much of the fight this hero should take on when someone else is being played.
	bool ShouldAssist(const ARBCharacter* Foe) const;
	void FaceAim();
	void Say(const FString& Text);

	template <class T> T* Teammate() const;

	UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	float RunSpeed = 750.f;

private:
	void HelpNearby(float DeltaSeconds);
	void FightWith(const FRBInput& Input, float DeltaSeconds);
	void JumpWith(const FRBInput& Input, float DeltaSeconds);

	float PunchHeldFor = 0.f;
	float OffGround = 0.f;
	float JumpWanted = 0.f;
	bool bRising = false;
	float ZoomOut = 0.f;
	float AssistIn = 0.f;
	TWeakObjectPtr<ARBCharacter> Assisting;
	void Follow(float DeltaSeconds);

	TArray<TWeakObjectPtr<ARBNpc>> Riders;
	int32 CameraCut = 0;
	float RoomCheckIn = 0.f;
	bool bIndoors = false;
	float ShoulderUp = 110.f;
	// How much of the way back the camera is; 1 unless something is behind it.
	float Nearness = 1.f;
	float LastNearness = 1.f;
	float HelpProgress = 0.f;
	float ReviveIn = 0.f;
};

// Bulk, the strong one. Slams scale with how far he fell. He pitches cars like baseballs or spins round and lets them go, tears up
// the street when there is nothing else to throw, and charges through what is in his way. Can pick up Latch's line.
UCLASS()
class ARBBulk : public ARBHero
{
	GENERATED_BODY()
public:
	ARBBulk();
	void SwingLine(ARBTether* Line);
	// Drops him out of the sky onto a spot, as a slam.
	void RideUpdraft(const FVector& Target);
	// The next landing is a slam, however he got up there.
	void BraceToSlam() { bSlamming = true; }
	virtual void Tick(float DeltaSeconds) override;
	virtual bool StandsFirm() const override { return !IsOut(); }
protected:
	virtual float Wallop() const override { return RB::BulkWallop; }
	virtual void UseLoad(const FRBInput& Input) override;
	virtual bool FindLoad() override;
	virtual void Companion(float DeltaSeconds) override;
	virtual void BuildBody() override;
	virtual bool PunchPressed(const FRBInput& Input) const override { return Input.bPrimaryPressed && !Tether.IsValid(); }
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void OnHeavyLanding(float FallHeight) override;
private:
	void Slam();
	void Charge(float DeltaSeconds);
	TWeakObjectPtr<ARBTether> Tether;
	float Crouched = -1.f; // how long a leap has been building up, or less than 0
	float ChargeLeft = 0.f;
	float ChargeIn = 0.f;
	float NextHit = 0.f;
	float Blocked = 0.f;
	bool bSlamming = false;
};

// The cable runner. Swings from buildings and hooks people and cars.
UCLASS()
class ARBLatch : public ARBHero
{
	GENERATED_BODY()
public:
	ARBLatch();
	ARBTether* FireLine(AActor* Target);
protected:
	virtual void BuildBody() override;
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void Companion(float DeltaSeconds) override;
	virtual void OnKnockedOut(AActor* Source) override;
	virtual bool GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity) override;
private:
	// Finds the best place to swing from: under the crosshair if it will do, otherwise the best corner ahead and above.
	bool FindHook(const FVector& Ahead, FVector& OutHook) const;
	void Hang(const FVector& At);
	void LetGo(bool bJump);
	void Swing(const FRBInput& Input, float DeltaSeconds);
	// Hops over something low in the way, such as a hut on a roof, when there is nothing to hook.
	bool Vault(const FVector& Fore);
	// Trees, lamp posts and friends do not stop someone flying past at speed.
	void SlipPastProps();
	void DrawCable();
	virtual void Travel(const FRBInput& Input) override { if (!Grip->IsEmpty() || Talent) LetGo(false); }

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Cable;
	TWeakObjectPtr<ARBTether> Tether;
	FVector Hook = FVector::ZeroVector;
	RB::FLine Line;
	TArray<TWeakObjectPtr<AActor>> Passing;
	FVector Asked = FVector::ZeroVector; // the speed given to the engine last frame
	float SearchIn = 0.f;
	float LineOut = 0.f; // how much of the cable has shot out so far, 0 to 1
	bool bHooked = false;
};

// Captain Eagle, the leader. A fair fighter with a star shield that blocks hits, bounces beams and can be thrown or dived with.
// Directs the police: attack or hold where he points, or rally to him.
UCLASS()
class ARBHero1 : public ARBHero
{
	GENERATED_BODY()
public:
	ARBHero1();
	virtual void Tick(float DeltaSeconds) override;
	virtual bool IsMirrorUp() const override { return !Flight.bOut && (bMirror || bDiving || AssistLeft > 0.f); }
	virtual FVector MirrorDirection(const FVector& Incoming) const override;
	virtual void TakeHit(float Amount, const FVector& Launch, AActor* Source, bool bBouncedBeam) override;
	void HoldMirrorFor(float Seconds) { AssistLeft = Seconds; }
	const RB::FShieldFlight& GetFlight() const { return Flight; }
	bool IsDiving() const { return bDiving; }
protected:
	virtual void BuildBody() override;
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void Companion(float DeltaSeconds) override;
	virtual void OnHeavyLanding(float FallHeight) override;
private:
	// Throws the shield at whoever is nearest the crosshair, or at Foe.
	void ThrowMirror(ARBCharacter* Foe = nullptr);
	void FlyMirror(float DeltaSeconds);
	// The next villain it bounces to, or home if there is none.
	void Bounce();
	void SmackWith(ARBCharacter* Foe, const FVector& Way);
	// Comes down shield first on whatever he is looking at.
	void Dive();
	// The nearest officers still on their feet, up to a squad.
	TArray<ARBNpc*> Squad(const FVector& Near, bool bIdleOnly, double Range) const;
	// Sends the nearest officers to a place, to do what the place calls for.
	void CommandPolice(const FVector& At, ARBCharacter* Pointed);
	void SendTo(const FVector& At, TArray<ARBNpc*>& Officers);
	void PointWhereAiming();
	void Rally();
	void PlantFlag(const FVector& At);
	UPROPERTY() TObjectPtr<USceneComponent> Mirror;
	// Marks the point the police are holding.
	UPROPERTY() TObjectPtr<USceneComponent> Flag;
	float FlagLeft = 0.f;
	float CommandHeld = 0.f;
	float RallyIn = 0.f;
	float LookOutIn = 0.f;
	float OnBack = 46.f;
	bool bDiving = false;
	float Raised = 0.f;
	RB::FShieldFlight Flight;
	TWeakObjectPtr<ARBCharacter> FlyTo;
	TArray<TWeakObjectPtr<ARBCharacter>> Smacked;
	FVector FlyPoint = FVector::ZeroVector; // where it is headed when that is not a person
	float Spin = 0.f;
	float WindUp = 0.f; // the arm swings before the shield leaves it
	float ThrowIn = 0.f; // before he throws again when someone else is being played
	float AssistLeft = 0.f;
	bool bMirror = false;
};

// The flyer. Fires a solar beam that Leader can bounce.
UCLASS()
class ARBKite : public ARBHero
{
	GENERATED_BODY()
public:
	ARBKite();
	void BeamAtFor(ARBCharacter* Friend, float Seconds) { BeamFriend = Friend; AssistLeft = Seconds; }
protected:
	virtual void BuildBody() override;
	virtual bool PunchPressed(const FRBInput& Input) const override { return Input.bCommandPressed; }
	virtual bool PunchHeld(const FRBInput& Input) const override { return false; }
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void Travel(const FRBInput& Input) override;
	virtual void PartnerMove() override;
	virtual void Companion(float DeltaSeconds) override;
private:
	void Beam(const FVector& Dir, float Power);
	TWeakObjectPtr<ARBCharacter> BeamFriend;
	float AssistLeft = 0.f;
	float BeamIn = 0.f;
	float DashIn = 0.f;
	float NovaIn = 0.f;
};

// The weather-caster. Calls lightning, which runs along Latch's cable, and lifts friends and foes on an updraft.
UCLASS()
class ARBSquall : public ARBHero
{
	GENERATED_BODY()
public:
	ARBSquall();
protected:
	virtual void BuildBody() override;
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
private:
	void CallLightning(const FVector& At);
	void Updraft(const FVector& At);
	float BoltIn = 0.f;
	float GustIn = 0.f;
};

// The portal wizard. Opens a linked pair on any surface, and holds one up as a shield that sends shots out of the other.
UCLASS()
class ARBKnox : public ARBHero
{
	GENERATED_BODY()
public:
	ARBKnox();
	virtual void OnKnockedOut(AActor* Source) override;
protected:
	virtual void BuildBody() override;
	virtual bool PunchPressed(const FRBInput& Input) const override { return Input.bCommandPressed; }
	virtual bool PunchHeld(const FRBInput& Input) const override { return false; }
	virtual void UsePowers(const FRBInput& Input, float DeltaSeconds) override;
	virtual void PartnerMove() override;
	virtual void Companion(float DeltaSeconds) override;
private:
	void OpenAtAim(int32 Which);
	void OpenAt(int32 Which, const FVector& At, const FVector& Out, bool bOnSurface);
	void HoldShield();
	void LowerShield();
	void ClosePair();
	// Blue, then orange.
	TWeakObjectPtr<ARBPortal> Ends[2];
	bool bShield = false;
	float CastIn = 0.f;
};

// Three heroes who each wear one of the powers in RBPower.h. Anyone else can be given one too; see the README.
UCLASS()
class ARBMagnet : public ARBHero
{
	GENERATED_BODY()

public:
	ARBMagnet();
};

UCLASS()
class ARBFrost : public ARBHero
{
	GENERATED_BODY()

public:
	ARBFrost();
};

UCLASS()
class ARBGiant : public ARBHero
{
	GENERATED_BODY()

public:
	ARBGiant();
};
