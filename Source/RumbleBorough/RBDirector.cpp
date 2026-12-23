#include "RBDirector.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBBoss.h"
#include "RBBuilding.h"
#include "RBCity.h"
#include "RBCombat.h"
#include "RBNpc.h"
#include "RBTraffic.h"
#include "RBVehicle.h"
#include "RBWorldFx.h"

namespace
{
	const FVector FuelDepot(RB::HalfX - 1000.0, 0, 0);
	const FVector BusStart(-RB::HalfX + 1000.0, 0, 180);
}

ARBDirector::ARBDirector() { PrimaryActorTick.bCanEverTick = true; }

void ARBDirector::Begin(ARBCity* InCity)
{
	City = InCity;
	for (int32 I = 0; I < 34; ++I) ARBNpc::Spawn(GetWorld(), ERBTeam::Civilian, ARBCity::SidewalkSpot(I % 4, (I / 4) % 4));
	for (int32 I = 0; I < 8; ++I) ARBNpc::Spawn(GetWorld(), ERBTeam::Police, ARBCity::SidewalkSpot(1 + I % 2, 1 + (I / 2) % 2));
	Traffic = GetWorld()->SpawnActor<ARBTraffic>();
	Clock = 6.f;
	Headline = TEXT("Heroes vs Villains");
	Detail = TEXT("Stretch your legs. Trouble is on its way.");
}

void ARBDirector::Populate()
{
	int32 Civilians = 0, Police = 0;
	for (TActorIterator<ARBNpc> It(GetWorld()); It; ++It)
	{
		Civilians += It->Team == ERBTeam::Civilian;
		Police += It->Team == ERBTeam::Police;
	}
	if (Civilians < 30) ARBNpc::Spawn(GetWorld(), ERBTeam::Civilian, ARBCity::SidewalkSpot(FMath::RandRange(0, 3), FMath::RandRange(0, 3)));
	if (Police < 7) ARBNpc::Spawn(GetWorld(), ERBTeam::Police, ARBCity::SidewalkSpot(FMath::RandRange(0, 3), FMath::RandRange(0, 3)));
}

void ARBDirector::Gang(const FVector& At, int32 Count, bool bRobbers)
{
	for (int32 I = 0; I < Count; ++I)
	{
		// Aliens join street fights, but have no use for a bank.
		const bool bAlien = !bRobbers && FMath::FRand() < 0.35f;
		ARBNpc* Thug = ARBNpc::Spawn(GetWorld(), ERBTeam::Thug, At + FVector(FMath::FRandRange(-350.f, 350.f), FMath::FRandRange(-350.f, 350.f), 110), bAlien);
		Thug->bRobber = bRobbers;
		Crew.Add(Thug);
	}
	// Bank crews always bring someone with a power. Street gangs find one after the first round, and stronger ones later.
	if (!bRobbers && Round == 0) return;
	const ERBPower Kinds[] = { ERBPower::Magnet, ERBPower::Ice, ERBPower::Size };
	Crew.Add(ARBNpc::SpawnVillain(GetWorld(), At + FVector(0, 0, 130), Kinds[FMath::RandRange(0, 2)], FMath::Min(4, 3 + Round / 2)));
}

// The crossing nearest the player that is far enough away to see them coming.
FVector ARBDirector::StreetNearPlayer() const
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Player = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector;
	FVector Best(0, 0, 100);
	double BestAway = 1e9;
	for (int32 X = -4; X <= 4; ++X) for (int32 Y = -4; Y <= 4; ++Y)
	{
		// Crossings, and the middle of the street between them.
		if (X % 2 != 0 && Y % 2 != 0) continue;
		const FVector Spot(X * RB::PitchX * 0.5, Y * RB::PitchY * 0.5, 100);
		const double Away = FVector::Dist2D(Spot, Player);
		if (Away > 1100.0 && Away < BestAway) { BestAway = Away; Best = Spot; }
	}
	return Best;
}

int32 ARBDirector::ThugsLeft() const
{
	int32 Left = 0;
	for (const TWeakObjectPtr<ARBNpc>& One : Crew) Left += One.IsValid() && One->Team == ERBTeam::Thug && !One->IsOut();
	return Left;
}

void ARBDirector::Start(ERBEvent Next)
{
	Event = Next;
	Crew.Empty();
	bHasMarker = true;
	switch (Event)
	{
	case ERBEvent::Brawl:
		Headline = TEXT("Street gang on Main");
		Marker = StreetNearPlayer();
		Gang(Marker, 7 + Round * 2, false);
		WavesLeft = 2;
		Clock = 170.f;
		break;

	case ERBEvent::DriveBy:
	{
		Headline = TEXT("Drive-by shooters heading for the bridge");
		TArray<ARBNpc*> Gunmen;
		Trucks.Empty();
		for (ARBVehicle* Truck : Traffic->Getaway(FMath::Min(4, 2 + Round), Gunmen)) Trucks.Add(Truck);
		for (ARBNpc* Gunman : Gunmen) Crew.Add(Gunman);
		Clock = 100.f;
		break;
	}

	case ERBEvent::RunawayBus:
		Headline = TEXT("Runaway bus!");
		Bus = GetWorld()->SpawnActor<ARBVehicle>(BusStart, FRotator::ZeroRotator);
		if (Bus.IsValid())
		{
			Bus->Assemble(ERBVehicle::Bus, FLinearColor(0.98f, 0.62f, 0.12f));
			Bus->StartRunaway(FVector::ForwardVector, 420.f + Round * 60.f);
		}
		break;

	case ERBEvent::BankJob:
		Headline = TEXT("Bank robbery in progress");
		Marker = City->GetBank() ? City->GetBank()->GetActorLocation() - FVector(0, 1050, 0) : FVector::ZeroVector;
		Gang(Marker, 7 + Round * 2, true);
		Clock = 75.f;
		break;

	case ERBEvent::Rooftop:
		Headline = TEXT("Rooftop rescue");
		Tower = City->RandomStandingBuilding(4);
		if (!Tower.IsValid()) { Start(ERBEvent::Landlord); return; }
		Marker = Tower->RoofPoint();
		for (int32 I = 0; I < 4; ++I)
		{
			ARBNpc* Stuck = ARBNpc::Spawn(GetWorld(), ERBTeam::Civilian, Tower->RoofPoint() + FVector((I % 2 ? 110 : -110), (I / 2 ? 110 : -110), 20));
			Stuck->SetTrapped(true);
			Crew.Add(Stuck);
		}
		Clock = 80.f;
		CrumbleIn = 8.f;
		break;

	case ERBEvent::Landlord:
		Headline = TEXT("THE LANDLORD IS EVICTING THE BOROUGH");
		Boss = GetWorld()->SpawnActor<ARBBoss>(FVector(-RB::PitchX, RB::PitchY, 700), FRotator::ZeroRotator);
		Gang(FVector(-RB::PitchX, RB::PitchY - 1100, 0), 4 + Round, false);
		break;

	default: break;
	}
}

void ARBDirector::Finish(bool bWon, const FString& Line)
{
	const ERBEvent Done = Event;
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->AddScore(bWon ? 300 : -200, Line, Marker);
	Headline = Line;
	Detail = TEXT("Catch your breath. Next call coming in.");
	bHasMarker = false;
	Event = ERBEvent::Quiet;
	Clock = 9.f;
	if (Done == ERBEvent::Landlord) { ++Round; Upcoming = ERBEvent::Brawl; }
	else Upcoming = static_cast<ERBEvent>(static_cast<uint8>(Done) + 1);
}

void ARBDirector::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!City.IsValid()) return;
	Clock -= DeltaSeconds;
	TopUpIn -= DeltaSeconds;
	if (TopUpIn <= 0.f) { TopUpIn = 3.f; Populate(); }

	switch (Event)
	{
	case ERBEvent::Quiet:
		if (Clock <= 0.f) Start(Upcoming);
		break;

	case ERBEvent::Brawl:
		Detail = FString::Printf(TEXT("Clear the thugs: %d left"), ThugsLeft());
		if (WavesLeft > 0 && ThugsLeft() <= 2)
		{
			// More of them, from another street, before the last of the first lot are down.
			--WavesLeft;
			Marker = StreetNearPlayer();
			Gang(Marker, 6 + Round * 2, false);
			Headline = WavesLeft > 0 ? TEXT("They called for backup") : TEXT("Last of the gang incoming");
		}
		else if (ThugsLeft() == 0) Finish(true, TEXT("Street cleared"));
		else if (Clock <= 0.f) Finish(false, TEXT("The gang got away"));
		break;

	case ERBEvent::DriveBy:
	{
		int32 Driving = 0;
		for (const TWeakObjectPtr<ARBVehicle>& Truck : Trucks)
		{
			if (!Truck.IsValid() || !Truck->IsGetaway()) continue;
			if (Driving++ == 0) Marker = Truck->GetActorLocation();
		}
		Detail = FString::Printf(TEXT("Land on a truck, wreck it, or hold F beside it: %d still driving, %d s"), Driving, FMath::Max(0, FMath::CeilToInt32(Clock)));
		if (Driving == 0) Finish(true, TEXT("Trucks stopped"));
		else if (Clock <= 0.f)
		{
			for (const TWeakObjectPtr<ARBVehicle>& Truck : Trucks) if (Truck.IsValid() && Truck->IsGetaway()) Truck->Destroy();
			for (const TWeakObjectPtr<ARBNpc>& One : Crew) if (One.IsValid()) One->Destroy();
			Finish(false, TEXT("The trucks got away"));
		}
		break;
	}

	case ERBEvent::RunawayBus:
	{
		if (!Bus.IsValid()) { Finish(false, TEXT("Lost the bus")); break; }
		Marker = Bus->GetActorLocation();
		const double Left = FuelDepot.X - Marker.X;
		Detail = FString::Printf(TEXT("Get close and hold F to brace against it. %d m to the fuel depot"), FMath::Max(0, FMath::RoundToInt32(Left / 100.0)));
		if (!Bus->IsRunaway())
		{
			Bus->Brake(1000.f);
			for (int32 I = 0; I < 6; ++I) ARBNpc::Spawn(GetWorld(), ERBTeam::Civilian, Marker + FVector(I * 110 - 280, 260, 20))->SetSafe();
			Finish(true, TEXT("Bus stopped!"));
		}
		else if (Left < 0.0)
		{
			Bus->Brake(1000.f);
			RBCombat::Blast(GetWorld(), Marker, 700.f, 1400.f, nullptr);
			Finish(false, TEXT("The bus hit the depot"));
		}
		break;
	}

	case ERBEvent::BankJob:
		Detail = FString::Printf(TEXT("Stop the crew before they crack the vault: %d left, %d s"), ThugsLeft(), FMath::Max(0, FMath::CeilToInt32(Clock)));
		if (ThugsLeft() == 0) Finish(true, TEXT("Bank saved"));
		else if (Clock <= 0.f)
		{
			for (TWeakObjectPtr<ARBNpc>& One : Crew) if (One.IsValid()) One->Destroy();
			Finish(false, TEXT("They got the money"));
		}
		break;

	case ERBEvent::Rooftop:
	{
		int32 Waiting = 0, Safe = 0;
		for (const TWeakObjectPtr<ARBNpc>& One : Crew)
		{
			if (!One.IsValid() || One->IsOut()) continue;
			if (One->IsSafe()) ++Safe;
			else ++Waiting;
		}
		Detail = FString::Printf(TEXT("Hold F to pick people up, then get them to the street: %d waiting, %d s"), Waiting, FMath::Max(0, FMath::CeilToInt32(Clock)));
		CrumbleIn -= DeltaSeconds;
		if (CrumbleIn <= 0.f && Tower.IsValid())
		{
			CrumbleIn = 5.f;
			const FVector Corner = Tower->GetActorLocation() + FVector(FMath::RandBool() ? 500 : -500, FMath::RandBool() ? 500 : -500, FMath::FRandRange(300.f, Tower->Height()));
			Tower->ApplyImpact(Corner, 130.f, 230.f, FVector::ZeroVector);
		}
		if (Waiting == 0) Finish(Safe > 0, Safe > 0 ? TEXT("Everyone down safely") : TEXT("Rooftop lost"));
		else if (Clock <= 0.f)
		{
			if (Tower.IsValid()) Tower->ApplyImpact(Tower->GetActorLocation(), 5000.f, 1200.f, FVector::ZeroVector);
			for (TWeakObjectPtr<ARBNpc>& One : Crew) if (One.IsValid() && One->IsTrapped()) One->SetTrapped(false);
			Finish(false, TEXT("The roof gave way"));
		}
		break;
	}

	case ERBEvent::Landlord:
		if (!Boss.IsValid() || Boss->IsOut()) { Finish(true, TEXT("The borough stands!")); break; }
		Marker = Boss->GetActorLocation() + FVector(0, 0, 500);
		Detail = Boss->IsCracked() ? TEXT("Shell cracked! Pour it on!") : TEXT("Its shell is too thick. Bounce a beam into it, or sling someone at it");
		break;
	}
}
