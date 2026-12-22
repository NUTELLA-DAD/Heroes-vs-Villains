#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBTraffic.generated.h"

class ARBNpc;
class ARBVehicle;

// Keeps the streets busy, runs the traffic lights and sends out getaway trucks.
UCLASS()
class ARBTraffic : public AActor
{
	GENERATED_BODY()

public:
	ARBTraffic();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// Pickups with a gunman in the back, one behind the other on the road to the bridge.
	TArray<ARBVehicle*> Getaway(int32 Count, TArray<ARBNpc*>& OutGunmen);

private:
	bool AddOne(bool bOutOfSight);
	void Lights();

	int32 Made = 0;
	float LightsIn = 0.f;
	float TopUpIn = 6.f;
	static constexpr int32 Busy = 15;
};
