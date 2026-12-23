#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Rules/RBCityPlan.h"
#include "Rules/RBSpan.h"
#include "RBBridge.generated.h"

class ARBCharacter;
class ARBVehicle;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

// The bridge out of the borough and the river under it. The deck hangs from two stone towers:
// break a tower and the span it held goes into the water with everything on it.
UCLASS()
class ARBBridge : public AActor
{
	GENERATED_BODY()

public:
	ARBBridge();
	void Raise();
	virtual void Tick(float DeltaSeconds) override;
	void ApplyImpact(const FVector& At, float Power, float Radius, const FVector& Push);

	static constexpr double WestBank = RB::Shore;
	static constexpr double EastBank = RB::Shore + 4000.0;
	static constexpr double Bed = -640.0;
	static constexpr double WaterLine = -330.0;

private:
	struct FPiece
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Comp;
		int32 Instance;
	};

	UInstancedStaticMeshComponent* Layer(const FLinearColor& Color, bool bCollide);
	FVector BlockAt(int32 Block) const;
	double TowerX(int32 Tower) const;
	void Drop(int32 Block, const FVector& Velocity);
	void Topple(int32 Tower, const FVector& Push);
	void Splash(const FVector& At, float Size);
	void WashAshore(float DeltaSeconds);

	static constexpr double Block = 200.0;
	RB::FSpan Span;
	TArray<TArray<FPiece>> Pieces;
	// Each tower's stones and the cables that hang from it.
	TArray<TArray<TWeakObjectPtr<UStaticMeshComponent>>> Stones;
	TArray<TArray<TWeakObjectPtr<UStaticMeshComponent>>> Cables;
	TMap<TWeakObjectPtr<ARBCharacter>, float> Swimmers;
	TSet<TWeakObjectPtr<ARBVehicle>> Sunk;
	float SettleIn = -1.f;
};
