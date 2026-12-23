#pragma once

#include "Components/ActorComponent.h"
#include "CoreMinimal.h"
#include "Rules/RBCarry.h"
#include "RBGrip.generated.h"

class ARBCharacter;
class IRBLiftable;

// Every character's hands: finds something to lift, holds it to the animated hands, and throws, swings or sets it down.
UCLASS()
class URBGrip : public UActorComponent
{
	GENERATED_BODY()

public:
	URBGrip();
	virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// Lifts the best thing in reach. Returns false if there is nothing, and says so in OutWhy when it is only too heavy.
	bool TakeNearest(FString* OutWhy = nullptr);
	bool Take(AActor* Wanted);
	void Throw(const FVector& Direction);
	void Swing() { Struck.Empty(); Carry.Swing(); }
	void SetDown() { Carry.Lower(); }
	// One-handed and overarm, like a baseball, at a point.
	void Pitch(const FVector& At);
	// Round and round with it at arm's length until Fling, which lets go when the turn lines up with At.
	void Spin();
	void Fling(const FVector& At);
	bool IsSpinning() const { return Carry.Step == RB::ECarryStep::Spinning; }
	bool IsCradling() const { return Carry.Hold == RB::EHold::Cradle; }
	// Lets go at once, for when the carrier is hit.
	void Drop();

	bool IsEmpty() const { return Carry.IsIdle(); }
	bool IsHolding() const { return Carry.IsHolding(); }
	bool IsRooted() const { return Carry.IsRooted(); }
	bool HasBat() const { return Carry.Hold == RB::EHold::Bat; }
	float HeldFor() const { return Carry.IsHolding() ? Carry.Time : 0.f; }
	float SpeedFactor() const;
	AActor* GetThing() const { return Thing.Get(); }
	RB::EMove Clip() const { return Carry.Clip(); }
	RB::EMove Arms() const { return Carry.Arms(); }

private:
	ARBCharacter* Me() const;
	IRBLiftable* Load() const;
	FTransform InHand() const;
	void StepUp();
	void Strike(const FVector& Push);
	void Whirl(float DeltaSeconds);
	// The speed that takes it from the hands to the target.
	FVector ThrowAt(const FVector& At, float Boost) const;
	void LetGo(const FVector& Velocity);

	RB::FCarry Carry;
	TWeakObjectPtr<AActor> Thing;
	TArray<TWeakObjectPtr<AActor>> Struck;
	FTransform From;
	FVector Aim = FVector::ForwardVector;
	FVector Target = FVector::ZeroVector;
	RB::FWhirl Round;
	float Boost = 1.f; // what the spin was worth when it was let go
	FVector StandAt = FVector::ZeroVector;
	float Closing = 0.f;
	int32 Dents = 0;
};
