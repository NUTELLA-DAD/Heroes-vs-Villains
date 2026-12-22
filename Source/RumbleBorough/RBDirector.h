#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBDirector.generated.h"

class ARBBoss;
class ARBBuilding;
class ARBCity;
class ARBNpc;
class ARBTraffic;
class ARBVehicle;

UENUM()
enum class ERBEvent : uint8 { Quiet, Brawl, DriveBy, RunawayBus, BankJob, Rooftop, Landlord };

// Runs the emergencies in order, from street trouble to the borough-wide event, then goes round again harder.
UCLASS()
class ARBDirector : public AActor
{
	GENERATED_BODY()

public:
	ARBDirector();
	virtual void Tick(float DeltaSeconds) override;
	void Begin(ARBCity* InCity);

	FString Headline;
	FString Detail;
	FVector Marker = FVector::ZeroVector;
	bool bHasMarker = false;
	const ARBBoss* GetBoss() const { return Boss.Get(); }

private:
	void Start(ERBEvent Next);
	void Finish(bool bWon, const FString& Line);
	void Populate();
	int32 ThugsLeft() const;
	FVector StreetNearPlayer() const;
	int32 WavesLeft = 0;
	void Gang(const FVector& At, int32 Count, bool bRobbers);

	TWeakObjectPtr<ARBCity> City;
	TWeakObjectPtr<ARBVehicle> Bus;
	TWeakObjectPtr<ARBTraffic> Traffic;
	TArray<TWeakObjectPtr<ARBVehicle>> Trucks;
	TWeakObjectPtr<ARBBuilding> Tower;
	TWeakObjectPtr<ARBBoss> Boss;
	TArray<TWeakObjectPtr<ARBNpc>> Crew;
	ERBEvent Event = ERBEvent::Quiet;
	ERBEvent Upcoming = ERBEvent::Brawl;
	float Clock = 0.f;
	float CrumbleIn = 0.f;
	float TopUpIn = 0.f;
	int32 Round = 0;
};
