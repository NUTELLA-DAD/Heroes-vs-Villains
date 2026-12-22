#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBArt.h"
#include "Rules/RBRules.h"
#include "RBBuilding.generated.h"

class UInstancedStaticMeshComponent;
class UPointLightComponent;

// A building made of blocks. Blocks break where they are hit, unsupported blocks fall,
// and once too much is gone the whole building comes down.
UCLASS()
class ARBBuilding : public AActor
{
	GENERATED_BODY()

public:
	ARBBuilding();
	static constexpr float CellSize = 200.f;

	void Construct(int32 CellsX, int32 CellsY, int32 Stories, const FLinearColor& WallColor, float Toughness, const FString& InLabel);
	virtual void Tick(float DeltaSeconds) override;

	// Returns how many blocks broke.
	int32 ApplyImpact(const FVector& At, float Power, float Radius, const FVector& Push, bool bByHero = false);

	bool IsDown() const { return bDown; }
	float Integrity() const { return Structure.Integrity(); }
	float Height() const { return Structure.NZ * CellSize; }
	FVector HalfSize() const { return FVector(Structure.NX, Structure.NY, Structure.NZ) * CellSize * 0.5; }
	// The open part of the roof, clear of the top of the stairs.
	FVector RoofPoint() const { return GetActorLocation() + FVector(150.0, 150.0, Height() + 100.0); }
	bool IsInside(const FVector& At) const;
	bool IsNear(const FVector& At, float Radius) const;
	// Folds away the awnings around a point, so a portal on the shopfront is not cut in half.
	void FoldAwnings(const FVector& At, float Radius);

	FString Label;

private:
	struct FPiece
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Comp;
		int32 Instance;
		FTransform Local;
		FLinearColor Color;
	};

	UInstancedStaticMeshComponent* Layer(const FLinearColor& LayerColor, bool bCollide, RBArt::EShape Shape = RBArt::EShape::Cube);
	void AddPiece(int32 Cell, UInstancedStaticMeshComponent* Comp, const FTransform& Local);
	FVector CellLocal(int32 Cell) const;
	void Stairs(UInstancedStaticMeshComponent* Steps, UInstancedStaticMeshComponent* Hut, UInstancedStaticMeshComponent* Trim);
	void Furnish();
	void LightRooms();
	void Break(int32 Cell, const FVector& Velocity);
	void ShowCracked(int32 Cell);

	RB::FStructure Structure;
	TArray<TArray<FPiece>> Pieces;
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Awnings;
	TSet<int32> Cracked;
	TMap<TWeakObjectPtr<UInstancedStaticMeshComponent>, FLinearColor> Paints;
	// One soft lamp per story, lit only while someone is near enough to see it.
	TArray<TWeakObjectPtr<UPointLightComponent>> Lamps;
	float LampsIn = 0.f;
	FLinearColor Color;
	float SettleIn = -1.f;
	bool bDown = false;
	bool bLastHitByHero = false;
	FVector Lean = FVector::ZeroVector; // which way it topples: towards the side that was last knocked out
};
