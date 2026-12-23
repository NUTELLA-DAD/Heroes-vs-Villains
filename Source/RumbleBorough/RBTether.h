#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/RBRules.h"
#include "RBTether.generated.h"

class ARBCharacter;
class UStaticMeshComponent;

// Gecko's tongue, once someone is stuck to it. Anyone strong enough can pick it up and swing whatever is on the end,
// including Gecko himself when nothing else is attached.
UCLASS()
class ARBTether : public AActor
{
	GENERATED_BODY()

public:
	ARBTether();
	virtual void Tick(float DeltaSeconds) override;

	void Connect(ARBCharacter* InLineOwner, AActor* InTarget);
	bool TakeHold(ARBCharacter* InHolder);
	// Returns the launch speed.
	float Release(const FVector& Aim);
	void Cut();

	bool IsSwinging() const { return Holder.IsValid(); }
	ARBCharacter* GetHolder() const { return Holder.Get(); }
	AActor* GetPayload() const { return Payload.Get(); }
	AActor* GetTarget() const { return Target.Get(); }
	float SpinSpeed() const { return Swing.Omega; }
	bool IsWithinReach(const FVector& At, float Range) const;

	static ARBTether* FindNear(const UWorld* World, const FVector& At, float Range);

private:
	void DrawLine(const FVector& From, const FVector& To);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Line;
	TWeakObjectPtr<ARBCharacter> LineOwner;
	TWeakObjectPtr<ARBCharacter> Holder;
	TWeakObjectPtr<AActor> Target;
	TWeakObjectPtr<AActor> Payload;
	RB::FSwing Swing;
	float IdleLeft = 8.f;
	static constexpr float SwingLength = 520.f;
};
