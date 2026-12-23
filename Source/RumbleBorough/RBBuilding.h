#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBArt.h"
#include "Rules/RBCityPlan.h"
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

	void Construct(const RB::FLot& InLot, const FLinearColor& WallColor, float Toughness, const FString& InLabel);
	virtual void Tick(float DeltaSeconds) override;

	// Returns how many blocks broke.
	int32 ApplyImpact(const FVector& At, float Power, float Radius, const FVector& Push, bool bByHero = false);

	bool IsDown() const { return bDown; }
	float Integrity() const { return Structure.Integrity(); }
	float Height() const { return Structure.NZ * CellSize; }
	const RB::FLot& GetLot() const { return Lot; }
	FVector HalfSize() const { return FVector(Structure.NX, Structure.NY, Structure.NZ) * CellSize * 0.5; }
	// The open part of the roof, clear of the top of the stairs.
	FVector RoofPoint() const { return GetActorLocation() + FVector(150.0, 150.0, Height() + 100.0); }
	bool IsInside(const FVector& At) const;
	// Whether a part is wall or floor, rather than furniture, stairs or trim. Those cast no shadow.
	// Whether a place is above, below or in it.
	bool Covers(const FVector& At) const;
	// Whether a line goes through it anywhere, even where the wall has been smashed.
	bool IsCrossed(const FVector& From, const FVector& To) const;
	// How far to move something outside so that it is Room clear of the walls.
	FVector StandClear(const FVector& At, double Room) const;
	static bool IsShell(const UPrimitiveComponent* Part);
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

	// Inside is only drawn from close by, and like the small trim it casts no shadow.
	enum class ELayer : uint8 { Solid, Trim, Inside, InsideSolid };
	UInstancedStaticMeshComponent* Layer(const FLinearColor& LayerColor, ELayer Kind, RBArt::EShape Shape = RBArt::EShape::Cube);
	// Which way a wall or corner block faces. Zero for blocks inside.
	FVector Outward(int32 X, int32 Y, int32 Z) const;
	bool IsParty(int32 X, int32 Y, int32 Z) const;
	void Sign(const char* Text, int32 Story, bool bSouth, UInstancedStaticMeshComponent* Board, UInstancedStaticMeshComponent* Letters);
	void Billboard(const char* Text, const FVector& Out, UInstancedStaticMeshComponent* Board, UInstancedStaticMeshComponent* Letters, UInstancedStaticMeshComponent* Frame);
	void Rooftop();
	void AddPiece(int32 Cell, UInstancedStaticMeshComponent* Comp, const FTransform& Local);
	FVector CellLocal(int32 Cell) const;
	void Stairs(UInstancedStaticMeshComponent* Steps, UInstancedStaticMeshComponent* Hut, UInstancedStaticMeshComponent* Trim);
	void Furnish();
	void LightRooms();
	// Blocks on their way down. A big collapse is spread over several frames, so no single frame has to do it all.
	struct FFall
	{
		int32 Cell;
		FVector Velocity;
		bool bPlain; // goes without loose pieces of its own
	};
	void CarryOutFalls();
	// The outside of a big fall comes down as one mass, leaning over and sinking into its own rubble.
	struct FSlump
	{
		TWeakObjectPtr<USceneComponent> Pivot;
		TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Parts;
		FVector Axis = FVector::ZeroVector; // it tips over around this
		double Tall = 0.0;
		double LastFallen = 0.0;
		float Age = 0.f;
		float PuffIn = 0.f;
	};
	void StartSlump(const TArray<int32>& Cells);
	void CarryOnSlumps(float DeltaSeconds);
	void Break(int32 Cell, const FVector& Velocity, bool bPlain);
	void ShowCracked(int32 Cell);

	RB::FStructure Structure;
	RB::FLot Lot;
	TArray<TArray<FPiece>> Pieces;
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Awnings;
	TSet<int32> Cracked;
	TArray<FFall> Falls;
	int32 NextFall = 0;
	TArray<FSlump> Slumps;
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
