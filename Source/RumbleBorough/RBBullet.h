#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBBullet.generated.h"

class ARBCharacter;

// A toon bullet or ray gun bolt, slow enough to see and dodge. Raised shields bounce it, and portals carry it through.
UCLASS()
class ARBBullet : public AActor
{
	GENERATED_BODY()

public:
	ARBBullet();
	virtual void Tick(float DeltaSeconds) override;
	static void Fire(ARBCharacter* From, const FVector& At, const FVector& Dir, bool bRay);

private:
	void Face();

	// Whoever last turned it owns it, so foes can be hit by their own shots.
	TWeakObjectPtr<ARBCharacter> Shooter;
	TWeakObjectPtr<AActor> Ignore;
	FVector Heading = FVector::ForwardVector;
	FLinearColor Puff = FLinearColor(0.85f, 0.8f, 0.72f);
	bool bTurned = false;

	static constexpr double Speed = 2600.0;
	static constexpr float Damage = 13.f;
};
