#pragma once

#include "CoreMinimal.h"
#include "RBCharacter.h"
#include "Rules/RBMind.h"
#include "RBNpc.generated.h"

UENUM()
enum class ERBOrder : uint8 { Patrol, HoldHere, Attack, Evacuate, Follow };

// Civilians, police and thugs. They steer themselves; no navigation mesh is needed, so they cope with rubble.
UCLASS()
class ARBNpc : public ARBCharacter
{
	GENERATED_BODY()

public:
	static ARBNpc* Spawn(UWorld* World, ERBTeam InTeam, const FVector& At, bool bAlien = false, bool bInGunSeat = false);
	// A super-powered villain leading a gang. Wears red.
	static ARBNpc* SpawnVillain(UWorld* World, const FVector& At, ERBPower Kind, int32 InStars);
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool GoThrough(const ARBPortal* In, const FVector& Exit, double Yaw, const FVector& Velocity) override;

	// Civilians
	void SetTrapped(bool bInTrapped) { bTrapped = bInTrapped; bArmsUp = bInTrapped; }
	bool IsTrapped() const { return bTrapped; }
	void RideOn(ARBCharacter* Bearer, int32 Seat);
	void SetSafe();
	bool IsSafe() const { return bSafe; }

	// Police
	// Who is the suspect to go for first, or the leader to follow. InPlace is this officer's place in the squad.
	void GiveOrder(ERBOrder InOrder, const FVector& At, ARBCharacter* Who, int32 InPlace = 0);
	ERBOrder GetOrder() const { return Order; }

	bool bRobber = false;
	// A henchman from further away than most, with a ray gun.
	bool bFromSpace = false;
	// Rides in the back of a truck: always armed with a gun, and stays put while the truck is under them.
	bool bGunSeat = false;

protected:
	virtual void BuildBody() override;
	virtual bool IsVillain() const override { return Team == ERBTeam::Thug && Gift != ERBPower::None; }
	virtual FString DesignSlot() const override;
	virtual void OnKnockedOut(AActor* Source) override;
	virtual void TakenBy(ARBCharacter* By, RB::EHold Hold) override;
	virtual void LetGoBy(ARBCharacter* By, const FVector& Velocity) override;

private:
	void Steer(const FVector& Goal, float Speed, float DeltaSeconds, bool bSideways = false);
	// Who to go for, looked at again a few times a second.
	ARBCharacter* PickFoe(float Range);
	// Turns to face someone and keeps facing them while walking any which way.
	void FaceFoe(const ARBCharacter* Foe, float DeltaSeconds);
	// Blocks, dodges and shouts for help. Returns true while that is all they are doing.
	bool React(ARBCharacter* Foe, float DeltaSeconds);
	// Whether it is their turn to trade blows, or where to wait if it is not.
	bool TakeTurn(const ARBCharacter* Foe, FVector& OutWait);
	void MeleeFight(ARBCharacter* Foe, float DeltaSeconds);
	void GunFight(ARBCharacter* Foe, float DeltaSeconds);
	bool FindCover(const ARBCharacter* Foe, FVector& OutCover, FVector& OutPeek) const;
	bool CanSee(const FVector& From, const ARBCharacter* Foe) const;
	void WeaponFight(ARBCharacter* Foe, float DeltaSeconds);
	void PowerFight(ARBCharacter* Foe, float DeltaSeconds);
	void Wander(float Speed, float DeltaSeconds);

	// Carries out the leader's order. Returns false when there is nothing left to do for it.
	bool FollowOrder(float DeltaSeconds);
	ARBCharacter* NextSuspect() const;

	ERBOrder Order = ERBOrder::Patrol;
	int32 SquadPlace = 0;
	float HoldLeft = 0.f;
	FVector Post = FVector::ZeroVector;
	// Somewhere further along the same sidewalk, or round the corner.
	FVector Stroll() const;
	FVector Destination = FVector::ZeroVector;
	TWeakObjectPtr<ARBCharacter> Quarry;
	TWeakObjectPtr<ARBCharacter> Target;
	TWeakObjectPtr<ARBCharacter> Watched; // whose blows are being counted
	int32 BlowsSeen = 0;
	float LookIn = 0.f;
	float GuardLeft = 0.f;
	float TurnIn = 0.f;
	float TurnLeft = 0.f;
	float RingTurn = 0.f;
	float CoverIn = 0.f;
	float DodgeShotIn = 0.f;
	FVector Wait = FVector::ZeroVector;
	FVector Cover = FVector::ZeroVector;
	FVector Peek = FVector::ZeroVector;
	bool bMyTurn = false;
	bool bHasCover = false;
	float ThinkIn = 0.f;
	float HitIn = 0.f;
	float DetourLeft = 0.f;
	float DetourSide = 1.f;
	// Set down somewhere every second or so while walking, to notice when they are getting nowhere.
	FVector Footing = FVector::ZeroVector;
	float FootingIn = 0.f;
	int32 Stalls = 0;
	float StepIn = 0.f;
	float StepAside = 0.f;
	float Lane = 0.f; // how far to one side of the sidewalk's middle this one walks
	bool bTrapped = false;
	bool bSafe = false;
	bool bWasTrapped = false;
	bool bLeaving = false;
	float FireIn = 0.f;
	int32 ShotsLeft = 0;
	float SeatLeft = 1.f; // seconds without a moving truck underfoot before giving up the gun seat
};
