#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBArt.h"
#include "RBProp.h"
#include "Rules/RBCityPlan.h"
#include "RBCity.generated.h"

class ARBBuilding;
class UInstancedStaticMeshComponent;

// Lays out the borough from the plan in Rules/RBCityPlan.h: roads, blocks, the park, what stands on the sidewalks, the
// rest of the city beyond the part that can be smashed, light and sky.
UCLASS()
class ARBCity : public AActor
{
	GENERATED_BODY()

public:
	ARBCity();
	void Raise();
	virtual void Tick(float DeltaSeconds) override;

	static FVector BlockCentre(int32 X, int32 Y) { return FVector(RB::BlockMidX(X), RB::BlockMidY(Y), 15.0); }
	static FVector SidewalkSpot(int32 X, int32 Y);

	ARBBuilding* GetBank() const { return Bank.Get(); }
	ARBBuilding* RandomStandingBuilding(int32 MaxStories) const;

private:
	void Light();
	void Roads();
	void Sidewalk(const FVector& Centre, bool bPark);
	void Furniture(int32 X, int32 Y);
	void Park();
	void Buildings();
	void Beyond();
	void Tower(const FVector& At, const FVector& Size, const FLinearColor& Wall, const FLinearColor& Glass, bool bSolid);
	void Prop(ERBProp Kind, const FVector& At, double Yaw, const FLinearColor& Color = FLinearColor::White);
	// Adds one shape to a shared batch, so thousands of them cost next to nothing to draw. Size is in centimetres.
	void Stamp(const FVector& At, const FVector& Size, const FLinearColor& Color, bool bSolid = false, const FRotator& Turn = FRotator::ZeroRotator, RBArt::EShape Shape = RBArt::EShape::Cube, bool bShadow = false);

	struct FBatch
	{
		FLinearColor Color;
		RBArt::EShape Shape;
		bool bSolid, bShadow;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Comp;
	};
	TArray<FBatch> Batches;
	TArray<TWeakObjectPtr<ARBBuilding>> Standing;
	TWeakObjectPtr<ARBBuilding> Bank;
	TArray<FVector> Vents; // manholes that steam
	float SteamIn = 1.f;
};
