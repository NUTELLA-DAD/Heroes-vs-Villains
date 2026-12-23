#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBPower.h"
#include "RBReel.generated.h"

class ARBHero;
class ARBNpc;
class ARBPlayerController;
class UCameraComponent;

// Plays the game by itself: a combo, blocks and parries, a gang fight, a run of swings, Gecko on a wall and striking with his tongue, the police following orders, then Bulk's throws, charge and slam. Only spawned with -Reel.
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
	// Gecko jumps at a wall, crawls up and along it, strikes from there, flings someone, blends in and leaps off.
	FRBInput Climb(float DeltaSeconds);
	FRBInput Strongman(float DeltaSeconds);
	FRBInput CallStorm(float DeltaSeconds);
	// Captain Eagle sends the police to attack, then hold a point, then rallies them, and throws and dives with his shield.
	FRBInput Lead(float DeltaSeconds);
	void LogSquad(const TCHAR* When) const;
	void Film(float DeltaSeconds);

	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	TWeakObjectPtr<ARBHero> Star;
	TArray<TWeakObjectPtr<ARBNpc>> Crew;
	TArray<TWeakObjectPtr<ARBNpc>> Officers;
	TWeakObjectPtr<ARBNpc> Bystander;
	int32 ShieldHits = 0;
	bool bCaught = false, bDived = false;
	FVector Stage = FVector::ZeroVector;
	FVector Look = FVector::ZeroVector;
	int32 Scene = -1;
	int32 Only = -1; // -ReelScene=4 plays just that scene, counting from 0
	float Clock = 0.f;
	float Before = 0.f;
	float TapIn = 0.f;
	int32 Taps = 0;
	// What happened, for the log.
	int32 BestCombo = 0;
	int32 Blows = 0;
	int32 Hooks = 0;
	double TopSpeed = 0.0;
	double Crawled = 0.0, Highest = 0.0, LastRise = 0.0;
	double Blinded = 0.0; // seconds a building in the picture was between the camera and the hero outside it
	double Unseen = 0.0;  // seconds the hero was left out of the picture for being right up against the camera
	FVector WallWay = FVector::RightVector; // from the stage to the wall he climbs
	bool bFlung = false;
	double Hidden = 0.0; // seconds
	bool bHung = false;
};
