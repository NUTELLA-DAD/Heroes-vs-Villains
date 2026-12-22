#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBLiftable.h"
#include "RBLoose.generated.h"

class UBoxComponent;

// Shared by vehicles and street furniture: a box that can be lifted, thrown, and does damage where it lands.
UCLASS(Abstract)
class ARBLoose : public AActor, public IRBLiftable
{
	GENERATED_BODY()

public:
	ARBLoose();
	virtual void Tick(float DeltaSeconds) override;

	virtual RB::ELoad LoadKind() const override { return RB::ELoad::Light; }
	virtual int32 LoadWeight() const override { return 1; }
	virtual bool IsMetal() const { return false; }
	// Hangs in the air until LetGoBy, going wherever Steer sends it.
	void Float();
	void Steer(const FVector& Velocity);
	virtual FVector LoadExtent() const override;
	virtual bool CanBeLifted() const override { return !bTaken; }
	virtual void TakenBy(ARBCharacter* By, RB::EHold Hold) override;
	virtual void LetGoBy(ARBCharacter* By, const FVector& Velocity) override;

	// Came out of a portal. A foe's throw now counts as the caster's.
	void GoThrough(ARBCharacter* Caster, const FVector& Velocity);

protected:
	virtual void Loosen() {}

	UPROPERTY() TObjectPtr<UBoxComponent> Hull;

private:
	UFUNCTION()
	void OnBump(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	TWeakObjectPtr<ARBCharacter> ThrownBy;
	FVector LastVelocity = FVector::ZeroVector;
	float ThrownLeft = 0.f;
	bool bTaken = false;
};
