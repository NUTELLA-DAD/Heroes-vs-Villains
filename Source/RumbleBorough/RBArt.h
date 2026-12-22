#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;
class AActor;

// Everything is assembled from simple shapes so the project runs with no imported assets.
// Tools/setup_toon_look.py adds the toon material; without it the engine's basic material is used.
namespace RBArt
{
	enum class EShape : uint8 { Cube, Sphere, Cylinder, Cone };

	UStaticMesh* Mesh(EShape Shape);
	UMaterialInterface* Paint(const FLinearColor& Color);
	// Soft, see-through dust. Falls back to Paint until Tools/setup_toon_look.py has been run.
	UMaterialInterface* Smoke(const FLinearColor& Color);

	// A block broken into jagged pieces, picked at random from the ready-made sets in /Game/RB/Debris.
	// Every piece keeps the block's middle as its origin. Empty until Tools/import_debris.py has been run.
	enum class EBlock : uint8 { Window, Shop, Corner, Floor };
	TArray<UStaticMesh*> Shards(EBlock Block);
	// Broken road: Crater, Crack or Road (a loose chunk). Null when the pieces have not been imported.
	UStaticMesh* Ground(const TCHAR* Kind, int32 Count);
	// Takes away a pivot and everything on it.
	void Discard(USceneComponent* Pivot);
	USceneComponent* Pivot(AActor* Actor, USceneComponent* Parent, const FVector& Location);

	// Size is in centimetres.
	UStaticMeshComponent* Part(AActor* Actor, USceneComponent* Parent, EShape Shape, const FVector& Location, const FVector& Size,
		const FLinearColor& Color, const FRotator& Rotation = FRotator::ZeroRotator, bool bCollide = false);
}
