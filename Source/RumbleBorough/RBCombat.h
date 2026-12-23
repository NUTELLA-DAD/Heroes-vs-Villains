#pragma once

#include "CoreMinimal.h"

class ARBCharacter;

namespace RBCombat
{
	// Damages buildings, characters and loose objects around a point. Fists deal with people themselves, so they turn bPeople off.
	void Blast(UWorld* World, const FVector& At, float Power, float Radius, ARBCharacter* Source, const FVector& Push = FVector::ZeroVector, bool bPeople = true, bool bShow = true);

	// Fires a beam that bounces off raised mirror shields, gaining power each time.
	// Returns the number of bounces.
	int32 FireBeam(UWorld* World, FVector Start, FVector Dir, float Power, ARBCharacter* Source, const FLinearColor& Color);

	ARBCharacter* NearestFoe(const ARBCharacter* From, float Range);
}
