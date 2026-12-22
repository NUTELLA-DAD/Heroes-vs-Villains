#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBProp.h"
#include "RBCity.generated.h"

class ARBBuilding;

// Lays out the borough: 4x4 blocks, roads, trees, parked cars, light and sky.
UCLASS()
class ARBCity : public AActor
{
	GENERATED_BODY()

public:
	ARBCity();
	void Raise();

	static constexpr double Pitch = 3600.0;     // block plus road
	static constexpr double BlockWidth = 2400.0;
	static constexpr double HalfCity = Pitch * 2.0;
	static FVector BlockCentre(int32 X, int32 Y) { return FVector((X - 1.5) * Pitch, (Y - 1.5) * Pitch, 15.0); }
	static FVector SidewalkSpot(int32 X, int32 Y);

	ARBBuilding* GetBank() const { return Bank.Get(); }
	ARBBuilding* RandomStandingBuilding(int32 MaxStories) const;

private:
	void Light();
	void Streets();
	void Skyline();
	void Prop(ERBProp Kind, const FVector& At, double Yaw, const FLinearColor& Color = FLinearColor::White);

	TArray<TWeakObjectPtr<ARBBuilding>> Buildings;
	TWeakObjectPtr<ARBBuilding> Bank;
};
