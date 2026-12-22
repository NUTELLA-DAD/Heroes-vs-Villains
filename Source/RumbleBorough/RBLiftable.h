#pragma once

#include "CoreMinimal.h"
#include "Rules/RBCarry.h"
#include "UObject/Interface.h"
#include "RBLiftable.generated.h"

class ARBCharacter;

UINTERFACE()
class URBLiftable : public UInterface
{
	GENERATED_BODY()
};

// Anything that can be picked up: people, vehicles and street furniture.
class IRBLiftable
{
	GENERATED_BODY()

public:
	virtual RB::ELoad LoadKind() const = 0;
	// Compared with the lifter's strength; see Rules/RBCarry.h.
	virtual int32 LoadWeight() const = 0;
	// Half its depth from front to back, half its width and half its height, as held.
	virtual FVector LoadExtent() const = 0;
	virtual bool CanBeLifted() const = 0;
	virtual void TakenBy(ARBCharacter* By, RB::EHold Hold) = 0;
	// A velocity of zero means it was set down gently.
	virtual void LetGoBy(ARBCharacter* By, const FVector& Velocity) = 0;
};
