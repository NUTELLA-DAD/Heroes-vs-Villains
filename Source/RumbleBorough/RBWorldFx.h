#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RBArt.h"
#include "Rules/RBBubble.h"
#include "RBWorldFx.generated.h"

class ARBCharacter;
class UStaticMesh;
class UStaticMeshComponent;

struct FRBPopup
{
	FString Text;
	FVector At;
	FLinearColor Color;
	float Age = 0.f;
};

// A comic book POW, drawn by the HUD where a blow landed. It stays there while the fight moves on.
struct FRBBubble
{
	FVector At;
	const char* Word;
	RB::EHit Kind;
	RB::EInkSide Side;
	uint32 Seed;
	float Life;
	float Age = 0.f;
};

// Owns the pooled rubble, dust and pop-up words, and the running score.
UCLASS()
class ARBWorldFx : public AActor
{
	GENERATED_BODY()

public:
	ARBWorldFx();
	static ARBWorldFx* Get(const UWorld* World);
	virtual void Tick(float DeltaSeconds) override;

	void Rubble(const FTransform& Where, const FLinearColor& Color, const FVector& Velocity);
	// Breaks a block into its jagged pieces. Returns false when the pieces have not been imported.
	bool Shatter(RBArt::EBlock Block, const FTransform& Where, const FLinearColor& WallColor, const FVector& Velocity);
	// Loose bricks and, optionally, broken glass. Decoration only: nothing collides with it.
	void Bits(const FVector& At, float Spread, const FLinearColor& Brick, const FVector& Velocity, bool bGlass);
	// Breaks the ground if the blast is strong enough: cracks, then craters with chunks of road thrown up.
	void Crater(const FVector& At, float Power, float BlastRadius);
	void Dust(const FVector& At, float Size, const FLinearColor& Color = FLinearColor(0.85f, 0.8f, 0.72f));
	// A puff of cold blown along a line.
	void Mist(const FVector& From, const FVector& Dir, float Reach, const FLinearColor& Color);
	void Ring(const FVector& At, float Radius);
	void BeamSegment(const FVector& From, const FVector& To, float Width, const FLinearColor& Color);
	void Popup(const FString& Text, const FVector& At, const FLinearColor& Color);
	// A comic bubble for a blow that landed. By and Victim may be null. Picks a word unless given one, in capitals.
	void Smack(const FVector& At, RB::EHit Kind, const ARBCharacter* By, const ARBCharacter* Victim, const char* Word = nullptr);
	void AddScore(int32 Points, const FString& Reason, const FVector& At);
	void AddShake(float Amount) { Shake = FMath::Min(1.f, Shake + Amount); }

	TArray<FRBPopup> Popups;
	TArray<FRBBubble> Bubbles;
	int32 Score = 0;
	int32 Rescued = 0;
	float Shake = 0.f;

private:
	struct FPuff
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		FVector StartScale, EndScale, Velocity;
		float Age, Life;
		RBArt::EShape Shape;
		float Gravity;
	};
	struct FChunk
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		float Age;
		bool bLive;
		bool bStill = false; // was barely moving when last looked at
	};

	struct FHole
	{
		TWeakObjectPtr<UStaticMeshComponent> Comp;
		float Radius;
		float Age;
	};

	static void PaintSlots(UStaticMeshComponent* Comp, const UStaticMesh* Mesh, const TMap<FName, FLinearColor>& Colors);
	FChunk& MakeChunk();
	UStaticMeshComponent* Throw(UStaticMesh* Mesh, const FTransform& Where, bool bHurts);
	void Spawn(RBArt::EShape Shape, const FTransform& Where, const FVector& EndScale, const FVector& Velocity, float Life, const FLinearColor& Color, bool bSmoke = false, float Gravity = 0.f);

	UFUNCTION()
	void OnRubbleHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	static constexpr int32 MaxChunks = 700;
	static constexpr int32 MaxPuffs = 600;
	static constexpr int32 MaxHoles = 24;
	static constexpr int32 MaxBubbles = 6;
	const char* LastWord = nullptr;
	TArray<FHole> Holes;
	int32 NextHole = 0;
	TArray<FChunk> Chunks;
	int32 NextChunk = 0;
	int32 RestTurn = 0;
	TArray<FPuff> Puffs;
	TMap<uint8, TArray<TWeakObjectPtr<UStaticMeshComponent>>> Spare;
};
