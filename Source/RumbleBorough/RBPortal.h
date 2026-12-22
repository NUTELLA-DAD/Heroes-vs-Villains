#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/RBPortal.h"
#include "RBPortal.generated.h"

class ARBCharacter;
class USceneComponent;

// One end of a linked pair. Anyone and anything loose that goes in comes out of the other end at the same speed.
UCLASS()
class ARBPortal : public AActor
{
	GENERATED_BODY()

public:
	ARBPortal();
	virtual void Tick(float DeltaSeconds) override;

	static ARBPortal* Open(ARBCharacter* Caster, const FVector& At, const FVector& Out, const FVector& Hint, bool bSecond, bool bOnSurface);
	static void Link(ARBPortal* A, ARBPortal* B);
	void Move(const FVector& At, const FVector& Out, const FVector& Hint);
	void Close();

	bool IsLinked() const { return Twin.IsValid(); }
	ARBPortal* GetTwin() const { return Twin.Get(); }
	ARBCharacter* GetCaster() const { return Caster.Get(); }
	const RB::FGate& GetGate() const { return Gate; }
	// Sends a beam or bullet that has reached this portal out of the other. If a foe's, it becomes the caster's.
	void Bend(FVector& At, FVector& Dir, ARBCharacter*& Shooter, bool& bTurned) const;
	// Where to stand to walk in.
	FVector Doorstep() const;

	// The first portal a ray goes into within Range, and how far along.
	static ARBPortal* FirstHit(const UWorld* World, const FVector& From, const FVector& Dir, double Range, double& OutDistance);
	// The end to walk into when going through is a shorter way to somewhere, or null.
	static ARBPortal* Shortcut(const ARBCharacter* Who, const FVector& To);
	// An end this character can walk into right now, whose other end is at street level and away from any danger.
	static ARBPortal* WayOut(const ARBCharacter* Who, float Range, const ARBCharacter* Danger);

	static constexpr float PersonRadius = 170.f;

private:
	bool HasRoomFor(const ARBCharacter* Who) const;
	void CarryPeople(float DeltaSeconds);
	void CarryThings(float DeltaSeconds);
	void Stretch(float DeltaSeconds);
	bool IsSurfaceGone() const;

	UPROPERTY() TObjectPtr<USceneComponent> Face;
	UPROPERTY() TObjectPtr<USceneComponent> Rim;
	TWeakObjectPtr<ARBPortal> Twin;
	TWeakObjectPtr<ARBCharacter> Caster;
	RB::FGate Gate;
	FLinearColor Color;
	float Radius = PersonRadius;
	float Age = 0.f;
	float CheckIn = 0.f;
	bool bOnSurface = true;
};
