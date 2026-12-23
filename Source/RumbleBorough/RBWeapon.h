#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Rules/RBMotion.h"
#include "RBWeapon.generated.h"

class ARBCharacter;
class USceneComponent;

UENUM()
enum class ERBWeapon : uint8 { None, Bat, Pipe, Pistol, RayGun, Mallet };

// Something small carried in the right hand: a bat or pipe to swing, a pistol or ray gun to shoot, or Lightning Man's mallet.
// Ticks after animation, so it never trails behind the hand.
UCLASS()
class URBWeapon : public UActorComponent
{
	GENERATED_BODY()

public:
	URBWeapon();
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void Equip(ERBWeapon InKind);
	bool IsGun() const { return Kind == ERBWeapon::Pistol || Kind == ERBWeapon::RayGun; }
	bool IsClub() const { return Kind == ERBWeapon::Bat || Kind == ERBWeapon::Pipe; }

	bool IsArmed() const { return Kind != ERBWeapon::None; }
	bool IsMetal() const { return IsGun() || Kind == ERBWeapon::Pipe; }
	// The middle of the mallet's head.
	FVector MalletHead() const;
	// Knocked out of the hand, for good. Nobody gets the mallet away from its owner.
	void Knock(const FVector& Velocity);
	void SetAiming(bool bInAiming) { bAiming = bInAiming; }
	bool IsAiming() const { return bAiming; }
	// Both return false while still busy with the last one.
	bool Swing();
	bool Shoot(const FVector& Target);
	bool IsSwinging() const { return SwingLeft > 0.f; }

	// What the whole body does, and what the arms do while the legs are busy. Count means nothing special.
	RB::EMove Clip(bool bMoving) const;
	RB::EMove Arms() const;

private:
	ARBCharacter* Me() const;
	void Strike();
	FVector Muzzle() const;
	// Turns the mallet in the hand so its head always meets what it is swung at. Returns how far, in radians.
	double TurnMallet(const FVector& At, const FVector& Along, float DeltaSeconds);

	UPROPERTY() TObjectPtr<USceneComponent> Prop;
	ERBWeapon Kind = ERBWeapon::None;
	TArray<TWeakObjectPtr<AActor>> Struck;
	float SwingLeft = 0.f;
	float ShotLeft = 0.f;
	bool bAiming = false;
	double Turned = 0.0;
	FVector LastHead = FVector::ZeroVector; // from the middle of its owner
};
