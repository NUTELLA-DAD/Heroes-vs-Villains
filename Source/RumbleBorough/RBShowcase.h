#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBShowcase.generated.h"

class ARBBuilding;
class UCameraComponent;

// Scripted fly-through that knocks down one building after another. Only spawned with -Showcase.
UCLASS()
class ARBShowcase : public AActor
{
	GENERATED_BODY()

public:
	ARBShowcase();
	static bool IsRequested();
	virtual void Tick(float DeltaSeconds) override;

private:
	bool PickBuilding();
	void Slam(float FallHeight);
	void AimCamera();
	void MeasureFrame(float RealSeconds);
	void Fade(float From, float To, float Seconds, bool bHold);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	TWeakObjectPtr<ARBBuilding> Target;
	FVector2D Side = FVector2D(-1, -1); // which corner of the block the camera watches from
	float Clock = 0.f;                  // real seconds, so slow motion does not stretch the script
	float NextSlam = 0.f;
	float DownAt = -1.f;
	int32 Slams = 0;
	bool bFadingOut = false;
	bool bReported = false;

	int32 Frames = 0;
	float FrameSeconds = 0.f;
	float WorstFrame = 0.f;
};
