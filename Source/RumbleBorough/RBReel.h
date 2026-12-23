#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBPower.h"
#include "RBReel.generated.h"

class ARBHero;
class ARBNpc;
class ARBPlayerController;
class UCameraComponent;

// Plays the game by itself: a combo, blocks and parries, a gang fight, a run of swings, then Bulk's throws, charge and slam. Only spawned with -Reel.
// It presses the same buttons a player would, so it films and checks the real thing. Closes the game when it is done.
UCLASS()
class ARBReel : public AActor
{
	GENERATED_BODY()

public:
	ARBReel();
	static bool IsRequested();
	virtual void Tick(float DeltaSeconds) override;

private:
	void Begin(int32 Next);
	void Report();
	ARBNpc* Thug(const FVector& Off, int32 Kind);
	FRBInput Script(float DeltaSeconds);
	FRBInput AutoFight(float DeltaSeconds);
	FRBInput AutoSwing(float DeltaSeconds);
	FRBInput Strongman(float DeltaSeconds);
	void Film(float DeltaSeconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	TWeakObjectPtr<ARBHero> Star;
	TArray<TWeakObjectPtr<ARBNpc>> Crew;
	FVector Stage = FVector::ZeroVector;
	FVector Look = FVector::ZeroVector;
	int32 Scene = -1;
	float Clock = 0.f;
	float Before = 0.f;
	float TapIn = 0.f;
	int32 Taps = 0;
	// What happened, for the log.
	int32 BestCombo = 0;
	int32 Blows = 0;
	int32 Hooks = 0;
	double TopSpeed = 0.0;
	bool bHung = false;
};
