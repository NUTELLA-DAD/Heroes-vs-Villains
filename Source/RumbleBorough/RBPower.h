#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rules/RBMotion.h"
#include "Rules/RBPowers.h"
#include "RBPower.generated.h"

class ARBCharacter;
class ARBIce;
class ARBLoose;

struct FRBInput
{
	FVector2D Move = FVector2D::ZeroVector;
	FVector2D Turn = FVector2D::ZeroVector;
	bool bPrimary = false, bPrimaryPressed = false;
	bool bSecondary = false, bSecondaryPressed = false, bSecondaryReleased = false;
	bool bGrab = false, bGrabPressed = false, bGrabReleased = false;
	bool bJump = false, bJumpPressed = false;
	bool bDown = false;
	bool bHelp = false;
	bool bPartnerPressed = false;
	bool bCommand = false, bCommandPressed = false;
	bool bLiftPressed = false;
	bool bHeavyPressed = false;
	bool bGuard = false, bGuardPressed = false;
};

struct FRBAim
{
	FVector Dir = FVector::ForwardVector;
	FVector At = FVector::ZeroVector;
};

// Powers that anyone can be given: set Gift on a character, in code or in DefaultGame.ini.
UENUM()
enum class ERBPower : uint8 { None, Magnet, Ice, Size };

// One power on one character. Players press buttons; everyone else asks Think which buttons to press, so both
// use exactly the same power. When a frame goes by without Use, Rest puts everything away.
UCLASS(Abstract)
class URBPower : public UActorComponent
{
	GENERATED_BODY()

public:
	URBPower();
	static URBPower* Give(ARBCharacter* Who, ERBPower Kind);
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Use(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds);
	// bCareful is for teammates of the player, who never wreck the city on their own.
	virtual FRBInput Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds) { return FRBInput(); }
	// How close to a foe this power wants to be.
	virtual float Reach() const { return 160.f; }

	// What it changes about its owner.
	virtual float Muscle() const { return 1.f; }
	virtual float Pace() const { return 1.f; }
	virtual float Notice() const { return 1.f; }
	virtual int32 ExtraStrength() const { return 0; }
	virtual RB::EMove Clip() const { return RB::EMove::Count; }
	virtual RB::EMove Arms() const { return RB::EMove::Count; }
	virtual void OnLanded(float Fall) {}

	FString Blurb;
	FString Controls;

protected:
	virtual void Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds) {}
	virtual void Rest() {}
	ARBCharacter* Me() const;
	void Face(const FRBAim& Aim);
	void Punch(const FRBAim& Aim);
	void Shout(const FString& Text) const;

	float ThinkClock = 0.f;

private:
	bool bUsed = false;
};

// Pulls cars, signs, lamps and trash cans out of the street, keeps them circling as a shield, and fires them off one by one.
UCLASS()
class URBMagnetPower : public URBPower
{
	GENERATED_BODY()

public:
	URBMagnetPower();
	virtual FRBInput Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds) override;
	virtual float Reach() const override { return 1100.f; }
	virtual RB::EMove Arms() const override;

protected:
	virtual void Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds) override;
	virtual void Rest() override;

private:
	void Grab(const FRBAim& Aim);
	void Hold(float DeltaSeconds);
	void Launch(const FRBAim& Aim);
	void Pulse();

	TArray<TWeakObjectPtr<ARBLoose>> Things;
	float GrabIn = 0.f;
	float LaunchIn = 0.f;
	float PulseIn = 0.f;
	float BumpIn = 0.f;
	float ArmLeft = 0.f;
};

// Sprays frost until people freeze solid, slides on a ramp of ice laid as it goes, and raises walls.
UCLASS()
class URBIcePower : public URBPower
{
	GENERATED_BODY()

public:
	URBIcePower();
	virtual FRBInput Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds) override;
	virtual float Reach() const override { return 700.f; }
	virtual RB::EMove Clip() const override { return bSliding ? RB::EMove::Guard : RB::EMove::Count; }
	virtual RB::EMove Arms() const override { return bSpraying ? RB::EMove::Aim : RB::EMove::Count; }

protected:
	virtual void Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds) override;
	virtual void Rest() override;

private:
	void Spray(const FRBAim& Aim, float DeltaSeconds);
	void Slide(const FRBAim& Aim, float DeltaSeconds);
	void Wall(const FRBAim& Aim);

	FVector LastPiece = FVector::ZeroVector;
	FVector SlideDir = FVector::ForwardVector;
	int32 Pieces = 0;
	float WallIn = 0.f;
	float MistIn = 0.f;
	bool bSpraying = false;
	bool bSliding = false;
};

// Grows into a giant who breaks out of any room, or shrinks out of sight.
UCLASS()
class URBSizePower : public URBPower
{
	GENERATED_BODY()

public:
	URBSizePower();
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual FRBInput Think(const ARBCharacter* Foe, bool bCareful, float DeltaSeconds) override;
	virtual float Reach() const override { return 120.f + 110.f * Size.Scale; }
	virtual float Muscle() const override { return Size.Muscle(); }
	virtual float Pace() const override { return Size.Pace(); }
	virtual float Notice() const override { return Size.Notice(); }
	virtual int32 ExtraStrength() const override { return Size.ExtraStrength(); }
	virtual void OnLanded(float Fall) override;

protected:
	virtual void Act(const FRBInput& Input, const FRBAim& Aim, float DeltaSeconds) override;

private:
	void Ask(float Wanted);
	bool HasRoom(float Scale) const;

	RB::FSize Size;
	float StartedAt = 1.f;
	float BurstIn = 0.f;
};
