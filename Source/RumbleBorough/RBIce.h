#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBIce.generated.h"

class UBoxComponent;
class USceneComponent;

UENUM()
enum class ERBIce : uint8 { Ramp, Wall };

// A piece of solid ice: part of a slide, or part of a wall. Stops cars and shots, breaks when hit, and melts by itself.
UCLASS()
class ARBIce : public AActor
{
	GENERATED_BODY()

public:
	ARBIce();
	static ARBIce* Raise(UWorld* World, ERBIce InKind, const FVector& Middle, const FRotator& Lie, const FVector& Size, float Seconds, bool bLeg);
	// Ice that grows round something frozen. Destroy it to thaw.
	static USceneComponent* Encrust(AActor* Around, USceneComponent* Parent, const FVector& Foot, double Wide, double High);
	static void Chips(const UWorld* World, const FVector& At, float Spread, const FVector& Velocity);

	virtual void Tick(float DeltaSeconds) override;
	bool Overlaps(const FVector& At, float Radius) const;
	void Break(const FVector& Push);

private:
	UPROPERTY() TObjectPtr<UBoxComponent> Solid;
	UPROPERTY() TObjectPtr<USceneComponent> Shape;
	FVector Extent = FVector::ZeroVector;
	ERBIce Kind = ERBIce::Ramp;
	float Age = 0.f;
	float Life = 9.f;
};
