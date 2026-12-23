#pragma once

#include "CoreMinimal.h"
#include "RBCharacter.h"
#include "RBLoose.h"
#include "Rules/RBTraffic.h"
#include "RBVehicle.generated.h"

class ARBNpc;

UENUM()
enum class ERBVehicle : uint8 { Car, Bus, Van, Truck, Pickup };

// Drives the streets with people inside, and can be stood on, ridden and fought on while it does.
// Hit it hard enough and it becomes a loose physics body that can be thrown, swung or braced against.
UCLASS()
class ARBVehicle : public ARBLoose
{
	GENERATED_BODY()

public:
	ARBVehicle();
	virtual void Tick(float DeltaSeconds) override;
	void Assemble(ERBVehicle InKind, const FLinearColor& Color, bool bCab = false);

	// Joins the traffic. Thugs ignore the lights and run people down.
	void SetOff(const RB::FDrive& Route, ERBTeam InDriver, float InTopSpeed);
	bool IsDriving() const { return bDriving; }
	bool IsGetaway() const { return bDriving && Driver == ERBTeam::Thug; }
	// Stands a gunman in the back of a pickup.
	ARBNpc* AddGunman(bool bAlien);
	// Damage to a moving vehicle. It keeps going until it has had enough.
	void Dent(float Power, const FVector& Push);
	// Off the road and into the hands of physics. Everyone inside gets out.
	void KnockLoose(const FVector& Velocity);

	void StartRunaway(const FVector& Direction, float Speed);
	// Slows a runaway or a getaway. A getaway that has been held long enough gives up.
	void Brake(float Amount);
	// Frost slows it down, and once it has stopped the wheels freeze to the road.
	void AddCold(float Amount);
	bool IsRunaway() const { return Cruise > 30.f; }

	virtual RB::ELoad LoadKind() const override { return RB::ELoad::Vehicle; }
	virtual int32 LoadWeight() const override { return Kind == ERBVehicle::Bus || Kind == ERBVehicle::Truck ? 4 : 3; }
	virtual bool IsMetal() const override { return true; }
	virtual bool CanBeLifted() const override { return Super::CanBeLifted() && !IsRunaway(); }

	ERBVehicle Kind = ERBVehicle::Car;

protected:
	virtual void Loosen() override { StopDriving(); }

private:
	void Cabin(double Back, double Front, double Wide, double Sill, double Top, double Gap, const FLinearColor& Color);
	void Seat(ERBTeam Who, const FVector& At);
	void DriveOn(float DeltaSeconds);
	double GapAhead(bool& bOutBlocked);
	void RunDown(ARBCharacter* Victim);
	void Shunt(ARBVehicle* Other);
	// Keeps a runaway in the middle of its road, and clears the way in front of it.
	void HoldCourse();
	void StopDriving();

	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> People;
	FVector Size = FVector::OneVector;
	RB::FDrive Drive;
	ERBTeam Driver = ERBTeam::Civilian;
	FVector Heading = FVector::ForwardVector;
	float Cruise = 0.f;
	float Pace = 0.f;
	float TopSpeed = 0.f;
	float Toughness = 0.f;
	float Stuck = 0.f;
	float Jammed = 0.f; // how long it has been getting nowhere, in all
	TWeakObjectPtr<AActor> InWay;
	FVector Course = FVector::ZeroVector; // a point on the line a runaway keeps to
	float Barge = 0.f; // seconds left of pushing in, once two cars have waited for each other long enough
	int32 Aboard = 0;
	UPROPERTY() TObjectPtr<USceneComponent> Ice;
	float IceLeft = 0.f;
	bool bDriving = false;
};
