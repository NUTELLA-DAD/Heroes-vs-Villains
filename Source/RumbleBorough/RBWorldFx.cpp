#include "RBWorldFx.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "RBCharacter.h"
#include "Rules/RBRules.h"

ARBWorldFx::ARBWorldFx()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

ARBWorldFx* ARBWorldFx::Get(const UWorld* World)
{
	static TWeakObjectPtr<ARBWorldFx> Cached;
	if (Cached.IsValid() && Cached->GetWorld() == World) return Cached.Get();
	for (TActorIterator<ARBWorldFx> It(World); It; ++It)
	{
		Cached = *It;
		return *It;
	}
	return nullptr;
}

ARBWorldFx::FChunk& ARBWorldFx::MakeChunk()
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetStaticMesh(RBArt::Mesh(RBArt::EShape::Cube));
	Comp->SetCollisionProfileName(TEXT("PhysicsActor"));
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetVisibility(false);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCanEverAffectNavigation(false);
	Comp->RegisterComponent();
	Comp->OnComponentHit.AddDynamic(this, &ARBWorldFx::OnRubbleHit);
	return Chunks.Add_GetRef({ Comp, 0.f, false });
}

UStaticMeshComponent* ARBWorldFx::Throw(UStaticMesh* Mesh, const FTransform& Where, bool bHurts)
{
	// The next chunk in line is always the oldest. Grow the pool only while that one is still in play.
	const bool bGrow = Chunks.Num() == 0 || (Chunks[NextChunk].bLive && Chunks.Num() < MaxChunks);
	FChunk& Chunk = bGrow ? MakeChunk() : Chunks[NextChunk];
	if (!bGrow) NextChunk = (NextChunk + 1) % Chunks.Num();
	UStaticMeshComponent* Comp = Chunk.Comp.Get();
	if (!Comp) return nullptr;
	Chunk.Age = -FMath::FRandRange(0.f, 12.f); // so a pile thins out instead of blinking away
	Chunk.bLive = true;
	Comp->SetSimulatePhysics(false);
	Comp->SetStaticMesh(Mesh);
	Comp->EmptyOverrideMaterials();
	Comp->SetNotifyRigidBodyCollision(bHurts);
	Comp->SetWorldTransform(Where, false, nullptr, ETeleportType::ResetPhysics);
	Comp->SetVisibility(true);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	return Comp;
}

void ARBWorldFx::Rubble(const FTransform& Where, const FLinearColor& Color, const FVector& Velocity)
{
	UStaticMeshComponent* Comp = Throw(RBArt::Mesh(RBArt::EShape::Cube), Where, true);
	if (!Comp) return;
	Comp->SetMaterial(0, RBArt::Paint(Color));
	Comp->SetSimulatePhysics(true);
	Comp->SetPhysicsLinearVelocity(Velocity);
	Comp->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 120.f);
}

void ARBWorldFx::PaintSlots(UStaticMeshComponent* Comp, const UStaticMesh* Mesh, const TMap<FName, FLinearColor>& Colors)
{
	const TArray<FStaticMaterial>& Slots = Mesh->GetStaticMaterials();
	for (int32 Slot = 0; Slot < Slots.Num(); ++Slot)
	{
		const FLinearColor* Found = Colors.Find(Slots[Slot].MaterialSlotName);
		Comp->SetMaterial(Slot, RBArt::Paint(Found ? *Found : FLinearColor::Gray));
	}
}

void ARBWorldFx::Crater(const FVector& At, float Power, float BlastRadius)
{
	const RB::FCrater Made = RB::CraterFrom(Power, BlastRadius);
	if (Made.Radius <= 0.f) return;

	// Dust rolls outwards along the ground whether or not the art is in.
	const int32 Rolls = FMath::Min(60, 24 + FMath::RoundToInt32(Made.Radius * 0.09f));
	for (int32 I = 0; I < Rolls; ++I)
	{
		const double Angle = 2.0 * PI * (I + FMath::FRandRange(-0.5, 0.5)) / Rolls, Reach = FMath::FRandRange(0.55, 1.0);
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0);
		const double Size = (0.35 + Made.Radius * 0.0027) * FMath::FRandRange(0.45, 1.35);
		Spawn(RBArt::EShape::Sphere, FTransform(FRotator::ZeroRotator, At + Dir * Made.Radius * Reach + FVector(0, 0, 12), FVector(Size, Size, Size * 0.5)), FVector(0.01),
			Dir * (160.0 + Made.Radius * 1.7) * Reach + FVector(0, 0, 60), FMath::FRandRange(0.45f, 1.1f), FLinearColor(0.85f, 0.8f, 0.72f), true);
	}

	UStaticMesh* Mesh = Made.bPit ? RBArt::Ground(TEXT("Crater"), 3) : RBArt::Ground(TEXT("Crack"), 2);
	if (!Mesh) return;
	// Pavements stand a step above the road and are paler.
	const bool bPavement = At.Z > 6.0;
	const TMap<FName, FLinearColor> Road = { { TEXT("Road"), FLinearColor(0.12f, 0.125f, 0.16f) }, { TEXT("Under"), FLinearColor(0.4f, 0.36f, 0.33f) }, { TEXT("Pit"), FLinearColor(0.075f, 0.055f, 0.05f) }, { TEXT("Deep"), FLinearColor(0.016f, 0.012f, 0.016f) } };
	const TMap<FName, FLinearColor> Pavement = { { TEXT("Road"), FLinearColor(0.62f, 0.57f, 0.5f) }, { TEXT("Under"), FLinearColor(0.46f, 0.4f, 0.35f) }, { TEXT("Pit"), FLinearColor(0.12f, 0.085f, 0.07f) }, { TEXT("Deep"), FLinearColor(0.02f, 0.015f, 0.018f) } };
	const TMap<FName, FLinearColor>& Colors = bPavement ? Pavement : Road;

	// A second hit in the same place deepens the old crater instead of stacking another on it.
	FHole* Hole = nullptr;
	for (FHole& Old : Holes)
	{
		if (Old.Comp.IsValid() && FVector::Dist2D(Old.Comp->GetComponentLocation(), At) < FMath::Max(Old.Radius, Made.Radius) * 0.5f) { Hole = &Old; break; }
	}
	if (Hole && Hole->Radius >= Made.Radius)
	{
		Hole->Age = 0.08f; // jolts, but keeps its size
	}
	else
	{
		if (!Hole && Holes.Num() < MaxHoles)
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
			Comp->SetMobility(EComponentMobility::Movable);
			Comp->SetCollisionProfileName(TEXT("NoCollision"));
			Comp->RegisterComponent();
			Hole = &Holes.Add_GetRef({ Comp, 0.f, 0.f });
		}
		if (!Hole)
		{
			Hole = &Holes[NextHole];
			NextHole = (NextHole + 1) % MaxHoles;
		}
		UStaticMeshComponent* Comp = Hole->Comp.Get();
		if (!Comp) return;
		Hole->Radius = Made.Radius;
		Hole->Age = 0.f;
		Comp->SetStaticMesh(Mesh);
		Comp->EmptyOverrideMaterials();
		PaintSlots(Comp, Mesh, Colors);
		// Each crater sits a hair higher than the last, so overlapping ones never flicker.
		const double Lift = 3.0 + 0.15 * static_cast<double>(Hole - Holes.GetData());
		Comp->SetWorldTransform(FTransform(FRotator(0, FMath::FRandRange(0.f, 360.f), 0), At + FVector(0, 0, Lift), FVector(Made.Radius * 0.0045)));
	}

	for (int32 I = 0; I < Made.Chunks; ++I)
	{
		UStaticMesh* Lump = RBArt::Ground(TEXT("Road"), 5);
		const double Angle = FMath::FRandRange(0.0, 2.0 * PI);
		const FVector Dir(FMath::Cos(Angle), FMath::Sin(Angle), 0);
		UStaticMeshComponent* Comp = Lump ? Throw(Lump, FTransform(FMath::VRand().Rotation(), At + Dir * Made.Radius * FMath::FRandRange(0.2, 0.8) + FVector(0, 0, 40), FVector(Made.Fling * FMath::FRandRange(0.45, 1.0))), I < 6) : nullptr;
		if (!Comp) continue;
		PaintSlots(Comp, Lump, Colors);
		Comp->SetSimulatePhysics(true);
		Comp->SetPhysicsLinearVelocity((Dir * FMath::FRandRange(150.0, 500.0) + FVector(0, 0, FMath::FRandRange(400.0, 950.0))) * Made.Fling);
		Comp->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 340.f);
	}
}

bool ARBWorldFx::Shatter(RBArt::EBlock Block, const FTransform& Where, const FLinearColor& WallColor, const FVector& Velocity)
{
	const TArray<UStaticMesh*> Shards = RBArt::Shards(Block);
	if (Shards.Num() == 0) return false;
	const TMap<FName, FLinearColor> Colors = {
		{ TEXT("Wall"), WallColor }, { TEXT("Dark"), WallColor * 0.72f }, { TEXT("Shop"), WallColor * 0.5f },
		{ TEXT("Trim"), FLinearColor(0.86f, 0.74f, 0.55f) }, { TEXT("Glass"), FLinearColor(0.1f, 0.24f, 0.42f) },
		{ TEXT("Iron"), FLinearColor(0.04f, 0.04f, 0.055f) }, { TEXT("Inside"), FLinearColor(0.5f, 0.4f, 0.33f) } };
	for (int32 I = 0; I < Shards.Num(); ++I)
	{
		// Two pieces of each block can hurt someone; reporting every hit of every piece would be slow.
		UStaticMeshComponent* Comp = Throw(Shards[I], Where, I < 2);
		if (!Comp) continue;
		PaintSlots(Comp, Shards[I], Colors);
		// Pieces burst away from the middle of the block they came from.
		const FVector Out = Comp->Bounds.Origin - Where.GetLocation();
		Comp->SetSimulatePhysics(true);
		Comp->SetPhysicsLinearVelocity(Velocity + Out * 1.1 + FMath::VRand() * 50.0);
		Comp->SetPhysicsAngularVelocityInDegrees(FMath::VRand() * 120.f);
	}
	return true;
}

void ARBWorldFx::OnRubbleHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	ARBCharacter* Victim = Cast<ARBCharacter>(OtherActor);
	if (!Victim || !HitComp) return;
	const float Speed = static_cast<float>(HitComp->GetPhysicsLinearVelocity().Size());
	if (Speed > 600.f) Victim->TakeHit(FMath::Min(20.f, Speed / 100.f), (HitComp->GetPhysicsLinearVelocity() * 0.4).GetClampedToMaxSize(1000.0), this);
}

void ARBWorldFx::Spawn(RBArt::EShape Shape, const FTransform& Where, const FVector& EndScale, const FVector& Velocity, float Life, const FLinearColor& Color, bool bSmoke, float Gravity)
{
	if (Puffs.Num() >= MaxPuffs) return;
	UStaticMeshComponent* Comp = nullptr;
	TArray<TWeakObjectPtr<UStaticMeshComponent>>& Free = Spare.FindOrAdd(static_cast<uint8>(Shape));
	if (Free.Num() > 0) Comp = Free.Pop().Get();
	if (!Comp)
	{
		Comp = RBArt::Part(this, GetRootComponent(), Shape, FVector::ZeroVector, FVector(1.0), Color);
		Comp->SetCastShadow(false);
	}
	Comp->SetMaterial(0, bSmoke ? RBArt::Smoke(Color) : RBArt::Paint(Color));
	Comp->SetWorldTransform(Where);
	Comp->SetVisibility(true);
	Puffs.Add({ Comp, Where.GetScale3D(), EndScale, Velocity, 0.f, Life, Shape, Gravity });
}

void ARBWorldFx::Dust(const FVector& At, float Size, const FLinearColor& Color)
{
	for (int32 I = 0; I < 5; ++I)
	{
		const FVector Dir = (FMath::VRand() + FVector(0, 0, 0.5)).GetSafeNormal();
		const double Scale = Size / 100.0 * FMath::FRandRange(0.5, 1.0);
		Spawn(RBArt::EShape::Sphere, FTransform(FRotator::ZeroRotator, At + Dir * Size * 0.3, FVector(Scale)), FVector(0.01), Dir * Size * 1.5, FMath::FRandRange(0.4f, 0.9f), Color, true);
	}
}

void ARBWorldFx::Bits(const FVector& At, float Spread, const FLinearColor& Brick, const FVector& Velocity, bool bGlass)
{
	for (int32 I = 0; I < 6; ++I)
	{
		const bool bPane = bGlass && I < 2;
		const FVector Size = bPane ? FVector(FMath::FRandRange(0.08, 0.2), 0.02, FMath::FRandRange(0.08, 0.25)) : FVector(0.24, 0.12, 0.09);
		const FVector Speed = Velocity * FMath::FRandRange(0.5, 1.3) + FMath::VRand() * 150.0 + FVector(0, 0, FMath::FRandRange(0.f, 300.f));
		Spawn(RBArt::EShape::Cube, FTransform(FMath::VRand().Rotation(), At + FMath::VRand() * Spread, Size), Size, Speed, FMath::FRandRange(1.2f, 2.2f),
			bPane ? FLinearColor(0.45f, 0.75f, 0.95f) : Brick, false, 980.f);
	}
}

void ARBWorldFx::Mist(const FVector& From, const FVector& Dir, float Reach, const FLinearColor& Color)
{
	for (int32 I = 0; I < 3; ++I)
	{
		const FVector Way = (Dir + FMath::VRand() * 0.13).GetSafeNormal();
		const double Size = Reach / 1100.0 * FMath::FRandRange(0.9, 1.7);
		const float Life = FMath::FRandRange(0.4f, 0.6f);
		Spawn(RBArt::EShape::Sphere, FTransform(FRotator::ZeroRotator, From, FVector(0.12)), FVector(Size), Way * (Reach / Life), Life, Color, true);
	}
	const FVector Sliver(0.05, 0.05, 0.16);
	Spawn(RBArt::EShape::Cube, FTransform(FMath::VRand().Rotation(), From, Sliver), Sliver, (Dir + FMath::VRand() * 0.16) * Reach * 1.7, 0.6f, FLinearColor::White, false, 300.f);
}

void ARBWorldFx::Ring(const FVector& At, float Radius)
{
	const double End = Radius / 50.0;
	Spawn(RBArt::EShape::Cylinder, FTransform(FRotator::ZeroRotator, At, FVector(0.5, 0.5, 0.12)), FVector(End, End, 0.01), FVector::ZeroVector, 0.3f, FLinearColor(1.f, 0.9f, 0.55f));
}

void ARBWorldFx::BeamSegment(const FVector& From, const FVector& To, float Width, const FLinearColor& Color)
{
	const FVector Along = To - From;
	if (Along.IsNearlyZero()) return;
	const FTransform Where(FRotationMatrix::MakeFromZ(Along).Rotator(), (From + To) * 0.5, FVector(Width / 100.0, Width / 100.0, Along.Size() / 100.0));
	Spawn(RBArt::EShape::Cylinder, Where, FVector(0.02, 0.02, Along.Size() / 100.0), FVector::ZeroVector, 0.12f, Color);
}

void ARBWorldFx::Popup(const FString& Text, const FVector& At, const FLinearColor& Color)
{
	if (Popups.Num() > 14) Popups.RemoveAt(0);
	Popups.Add({ Text, At, Color, 0.f });
}

void ARBWorldFx::Smack(const FVector& At, RB::EHit Kind, const ARBCharacter* By, const ARBCharacter* Victim, const char* Word)
{
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const ARBCharacter* Player = PC ? Cast<ARBCharacter>(PC->GetPawn()) : nullptr;
	if (!Player) return;
	if (By != Player && Victim != Player)
	{
		// Other people's fights only get a bubble for the big blows, close by and in plain sight.
		if (Kind == RB::EHit::Light) return;
		FVector Eye;
		FRotator Facing;
		PC->GetPlayerViewPoint(Eye, Facing);
		FHitResult Wall;
		if (FVector::Dist(Eye, At) > 4000.0 || GetWorld()->LineTraceSingleByObjectType(Wall, Eye, At + (Eye - At).GetSafeNormal() * 80.0, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams())) return;
	}
	for (FRBBubble& Old : Bubbles)
	{
		if (FVector::Dist(Old.At, At) > 170.0) continue;
		// One bubble for one blow, and the next blow in the same place takes over from it.
		if (Old.Age < 0.15f && Old.Kind >= Kind) return;
		Old.Life = FMath::Min(Old.Life, Old.Age + 0.07f);
	}
	if (Bubbles.Num() >= MaxBubbles) Bubbles.RemoveAt(0);
	const uint32 Seed = static_cast<uint32>(FMath::RandRange(0, 100000));
	if (!Word) Word = LastWord = RB::HitWord(Kind, Seed, LastWord);
	const bool bTheirs = Victim == Player || (By && By->IsFoe(Player));
	Bubbles.Add({ At, Word, Kind, bTheirs ? RB::EInkSide::Theirs : RB::EInkSide::Ours, Seed, RB::HitLook(Kind).Life });
}

void ARBWorldFx::AddScore(int32 Points, const FString& Reason, const FVector& At)
{
	Score = FMath::Max(0, Score + Points);
	Popup(FString::Printf(TEXT("%s  %+d"), *Reason, Points), At + FVector(0, 0, 160), Points >= 0 ? FLinearColor(1.f, 0.85f, 0.2f) : FLinearColor(1.f, 0.35f, 0.3f));
}

void ARBWorldFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Shake = FMath::Max(0.f, Shake - DeltaSeconds * 1.6f);

	for (int32 I = Popups.Num() - 1; I >= 0; --I)
	{
		Popups[I].Age += DeltaSeconds;
		if (Popups[I].Age > 1.6f) Popups.RemoveAt(I);
	}
	for (int32 I = Bubbles.Num() - 1; I >= 0; --I)
	{
		Bubbles[I].Age += DeltaSeconds;
		if (Bubbles[I].Age >= Bubbles[I].Life) Bubbles.RemoveAt(I);
	}
	for (int32 I = Puffs.Num() - 1; I >= 0; --I)
	{
		FPuff& Puff = Puffs[I];
		Puff.Age += DeltaSeconds;
		UStaticMeshComponent* Comp = Puff.Comp.Get();
		if (!Comp || Puff.Age >= Puff.Life)
		{
			if (Comp)
			{
				Comp->SetVisibility(false);
				Spare.FindOrAdd(static_cast<uint8>(Puff.Shape)).Add(Comp);
			}
			Puffs.RemoveAtSwap(I);
			continue;
		}
		Comp->SetWorldScale3D(FMath::Lerp(Puff.StartScale, Puff.EndScale, static_cast<double>(Puff.Age / Puff.Life)));
		Puff.Velocity.Z -= Puff.Gravity * DeltaSeconds;
		Comp->AddWorldOffset(Puff.Velocity * DeltaSeconds);
	}
	for (FHole& Hole : Holes)
	{
		// Bursts open in a sixth of a second, overshoots a touch, then stays put.
		if (Hole.Age > 0.16f || !Hole.Comp.IsValid()) continue;
		Hole.Age += DeltaSeconds;
		const double K = FMath::Min(1.0, Hole.Age / 0.16) - 1.0, Size = Hole.Radius / 100.0 * (1.0 + 2.2 * K * K * K + 1.2 * K * K);
		Hole.Comp->SetWorldScale3D(FVector(Size, Size, Size * (1.0 + 0.5 * FMath::Sin(-PI * K))));
	}
	// Build the pool a little at a time, so the first big collapse does not stall.
	for (int32 I = 0; I < 12 && Chunks.Num() < MaxChunks; ++I) MakeChunk();

	RestTurn = (RestTurn + 1) % 8;
	for (int32 I = 0; I < Chunks.Num(); ++I)
	{
		FChunk& Chunk = Chunks[I];
		UStaticMeshComponent* Comp = Chunk.Comp.Get();
		if (!Comp || !Chunk.bLive) continue;
		Chunk.Age += DeltaSeconds;
		if (Chunk.Age > 25.f || Comp->GetComponentLocation().Z < -3000.0)
		{
			Chunk.bLive = false;
			Comp->SetSimulatePhysics(false);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetVisibility(false);
		}
		// Pieces that have all but stopped go to sleep, a few each frame. Awake ones cost time however little they move, and a knock wakes them again.
		else if (I % 8 == RestTurn && Comp->IsAnyRigidBodyAwake())
		{
			const bool bStill = Comp->GetPhysicsLinearVelocity().Size() < 35.0 && Comp->GetPhysicsAngularVelocityInDegrees().Size() < 50.0;
			if (bStill && Chunk.bStill) Comp->PutRigidBodyToSleep();
			Chunk.bStill = bStill;
		}
	}
}
