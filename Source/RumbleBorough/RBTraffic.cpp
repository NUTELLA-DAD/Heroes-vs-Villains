#include "RBTraffic.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RBNpc.h"
#include "RBProp.h"
#include "RBVehicle.h"

ARBTraffic::ARBTraffic() { PrimaryActorTick.bCanEverTick = true; }

void ARBTraffic::BeginPlay()
{
	Super::BeginPlay();
	for (int32 I = 0; I < Busy * 3 && Made < Busy; ++I) AddOne(false);
	Lights();
}

bool ARBTraffic::AddOne(bool bOutOfSight)
{
	const RB::FLeg Leg{ FMath::RandRange(-RB::GridHalf, RB::GridHalf), FMath::RandRange(-RB::GridHalf, RB::GridHalf), FMath::RandRange(0, 3) };
	if (!RB::RoadOpen(Leg.X, Leg.Y, Leg.Dir)) return false;
	const RB::FDrive Route(Leg, FMath::FRandRange(100.0, Leg.Length() - 300.0));
	const RB::FPose At = Route.Pose();
	const FVector Where(At.X, At.Y, 200);
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (bOutOfSight && Player && Player->GetPawn() && FVector::Dist2D(Player->GetPawn()->GetActorLocation(), Where) < 5500.0) return false;
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It)
	{
		if (FVector::Dist2D(It->GetActorLocation(), Where) < (It->IsDriving() ? 1000.0 : 330.0)) return false;
	}
	ARBVehicle* One = GetWorld()->SpawnActor<ARBVehicle>(Where, FRotator(0, At.Yaw, 0));
	if (!One) return false;

	// Mostly cars, with a truck, a van and a bus in every eight.
	static const FLinearColor Paints[] = { {0.7f, 0.08f, 0.06f}, {0.12f, 0.3f, 0.55f}, {0.95f, 0.55f, 0.02f}, {0.7f, 0.7f, 0.72f}, {0.1f, 0.42f, 0.2f}, {0.5f, 0.2f, 0.55f} };
	const int32 Turn = Made++ % 8;
	const ERBVehicle Kind = Turn == 2 ? ERBVehicle::Truck : Turn == 4 ? ERBVehicle::Bus : Turn == 6 ? ERBVehicle::Van : ERBVehicle::Car;
	const bool bCab = Kind == ERBVehicle::Car && Turn % 2 == 1;
	One->Assemble(Kind, bCab ? Paints[2] : Kind == ERBVehicle::Bus ? FLinearColor(0.1f, 0.4f, 0.62f) : Paints[FMath::RandRange(0, 5)], bCab);
	One->SetOff(Route, ERBTeam::Civilian, Kind == ERBVehicle::Car ? FMath::FRandRange(700.f, 900.f) : FMath::FRandRange(560.f, 680.f));
	return true;
}

TArray<ARBVehicle*> ARBTraffic::Getaway(int32 Count, TArray<ARBNpc*>& OutGunmen)
{
	TArray<ARBVehicle*> Trucks;
	for (int32 I = 0; I < Count; ++I)
	{
		const RB::FDrive Route({ -RB::GridHalf, I % 2, 0 }, 2400.0 - I / 2 * 900.0);
		const RB::FPose At = Route.Pose();
		ARBVehicle* Truck = GetWorld()->SpawnActor<ARBVehicle>(FVector(At.X, At.Y, 200), FRotator(0, At.Yaw, 0));
		if (!Truck) continue;
		Truck->Assemble(ERBVehicle::Pickup, FLinearColor(0.16f, 0.15f, 0.18f));
		Truck->SetOff(Route, ERBTeam::Thug, 1250.f);
		OutGunmen.Add(Truck->AddGunman(I % 2 == 1));
		Trucks.Add(Truck);
	}
	return Trucks;
}

void ARBTraffic::Lights()
{
	const double Now = GetWorld()->GetTimeSeconds();
	for (TActorIterator<ARBProp> It(GetWorld()); It; ++It) It->ShowSignal(Now);
}

void ARBTraffic::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	LightsIn -= DeltaSeconds;
	if (LightsIn <= 0.f) { LightsIn = 0.5f; Lights(); }
	TopUpIn -= DeltaSeconds;
	if (TopUpIn > 0.f) return;
	TopUpIn = 1.5f;
	int32 Driving = 0;
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It) Driving += It->IsDriving() && !It->IsGetaway();
	if (Driving < Busy) AddOne(true);
}
