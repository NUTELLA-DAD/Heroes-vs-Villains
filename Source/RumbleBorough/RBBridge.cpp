#include "RBBridge.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "RBArt.h"
#include "RBCharacter.h"
#include "RBVehicle.h"
#include "RBWorldFx.h"

namespace
{
	const FLinearColor Stone(0.62f, 0.5f, 0.36f), Pale(0.86f, 0.74f, 0.55f), Water(0.08f, 0.42f, 0.62f), Foam(0.8f, 0.93f, 1.f), Roadway(0.17f, 0.175f, 0.21f);
	constexpr double TowerSide = 700.0;   // from the middle of the road to the middle of a tower leg
	constexpr double TowerTop = 1500.0;
}

ARBBridge::ARBBridge()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* ARBBridge::Layer(const FLinearColor& Color, bool bCollide)
{
	UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(this);
	Made->SetupAttachment(GetRootComponent());
	Made->SetStaticMesh(RBArt::Mesh(RBArt::EShape::Cube));
	Made->SetMaterial(0, RBArt::Paint(Color));
	Made->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	Made->RegisterComponent();
	return Made;
}

FVector ARBBridge::BlockAt(int32 Index) const
{
	return FVector(WestBank + (Index % Span.NX + 0.5) * Block, (Index / Span.NX + 0.5 - Span.NY * 0.5) * Block, 0);
}

double ARBBridge::TowerX(int32 Tower) const { return WestBank + (Span.Towers[Tower].X + 0.5) * Block; }

void ARBBridge::Raise()
{
	using namespace RBArt;
	USceneComponent* Root = GetRootComponent();
	const double Middle = (WestBank + EastBank) * 0.5, Wide = EastBank - WestBank;
	Part(this, Root, EShape::Cube, FVector(Middle, 0, Bed - 50), FVector(Wide, 60000, 100), FLinearColor(0.2f, 0.17f, 0.13f), FRotator::ZeroRotator, true);
	Part(this, Root, EShape::Cube, FVector(Middle, 0, WaterLine - 5), FVector(Wide, 60000, 10), Water);
	for (int32 I = 0; I < 110; ++I) Part(this, Root, EShape::Cube, FVector(FMath::FRandRange(WestBank + 200, EastBank - 200), FMath::FRandRange(-14000.0, 14000.0), WaterLine + 2), FVector(FMath::FRandRange(20.0, 40.0), FMath::FRandRange(160.0, 520.0), 4), Foam * 0.8f);
	// The wider river on the west side.
	Part(this, Root, EShape::Cube, FVector(-WestBank - 6000, 0, Bed - 50), FVector(12000, 60000, 100), FLinearColor(0.2f, 0.17f, 0.13f), FRotator::ZeroRotator, true);
	Part(this, Root, EShape::Cube, FVector(-WestBank - 6000, 0, WaterLine - 5), FVector(12000, 60000, 10), Water);
	for (int32 I = 0; I < 130; ++I) Part(this, Root, EShape::Cube, FVector(-WestBank - FMath::FRandRange(300.0, 9000.0), FMath::FRandRange(-14000.0, 14000.0), WaterLine + 2), FVector(FMath::FRandRange(20.0, 40.0), FMath::FRandRange(160.0, 620.0), 4), Foam * 0.8f);
	Part(this, Root, EShape::Cube, FVector(-WestBank + 30, 0, 45), FVector(60, 60000, 90), Pale, FRotator::ZeroRotator, true);
	Part(this, Root, EShape::Cube, FVector(-WestBank - 6, 0, -130), FVector(30, 60000, 26), Pale);
	// A stone wall and a railing along both banks, open where the road goes through.
	for (const double Bank : { WestBank, EastBank })
	{
		const double In = Bank < Middle ? -1.0 : 1.0;
		for (const double Side : { -1.0, 1.0 })
		{
			Part(this, Root, EShape::Cube, FVector(Bank + In * 30, Side * 15300, 45), FVector(60, 29400, 90), Pale, FRotator::ZeroRotator, true);
		}
		Part(this, Root, EShape::Cube, FVector(Bank - In * 6, 0, -130), FVector(30, 60000, 26), Pale);
	}

	Span.Build(FMath::RoundToInt32(Wide / Block), 6, { 6, 13 });
	Pieces.SetNum(static_cast<int32>(Span.Deck.size()));
	UInstancedStaticMeshComponent* Deck = Layer(Roadway, true);
	UInstancedStaticMeshComponent* Beams = Layer(Stone * 0.6f, false);
	UInstancedStaticMeshComponent* Lines = Layer(FLinearColor(0.95f, 0.6f, 0.05f), false);
	UInstancedStaticMeshComponent* Rails = Layer(Pale, true);
	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		const FVector At = BlockAt(I);
		const int32 Y = I / Span.NX;
		auto Add = [&](UInstancedStaticMeshComponent* Comp, const FVector& Offset, const FVector& Size)
		{
			Pieces[I].Add({ Comp, Comp->AddInstance(FTransform(FRotator::ZeroRotator, At + Offset, Size / 100.0)) });
		};
		Add(Deck, FVector(0, 0, -30), FVector(200, 200, 60));
		Add(Beams, FVector(0, 0, -78), FVector(40, 200, 40));
		if (Y == Span.NY / 2 - 1) Add(Lines, FVector(0, 86, 1), FVector(200, 10, 3));
		if (Y == Span.NY / 2) Add(Lines, FVector(0, -86, 1), FVector(200, 10, 3));
		if (Y == 0 || Y == Span.NY - 1)
		{
			const double Out = Y == 0 ? -1.0 : 1.0;
			Add(Rails, FVector(0, Out * 88, 45), FVector(200, 22, 14));
			for (const double X : { -66.0, 0.0, 66.0 }) Add(Rails, FVector(X, Out * 88, 20), FVector(16, 16, 40));
		}
	}

	Stones.SetNum(static_cast<int32>(Span.Towers.size()));
	Cables.SetNum(Stones.Num());
	for (int32 T = 0; T < Stones.Num(); ++T)
	{
		const double X = TowerX(T);
		auto Put = [&](const FVector& At, const FVector& Size, const FLinearColor& Color) { Stones[T].Add(Part(this, Root, EShape::Cube, At, Size, Color, FRotator::ZeroRotator, true)); };
		for (const double Side : { -TowerSide, TowerSide })
		{
			for (double Z = Bed; Z < TowerTop; Z += 356.7) Put(FVector(X, Side, Z + 178), FVector(230, 190, 357), Stone);
			Put(FVector(X, Side, TowerTop + 40), FVector(280, 240, 80), Pale);
		}
		Put(FVector(X, 0, TowerTop - 90), FVector(200, 1300, 180), Stone);
		Put(FVector(X, 0, 760), FVector(170, 1300, 110), Stone);

		// The cable sags away from the tower on both sides, with a hanger down to every block.
		for (const double Side : { -TowerSide, TowerSide })
		{
			for (const double Way : { -1.0, 1.0 })
			{
				// Halfway to the other tower on the inside, all the way to the bank on the outside.
				const bool bInside = (T == 0) == (Way > 0.0);
				const double Far = bInside ? 700.0 : 1300.0, Low = bInside ? 260.0 : 20.0;
				auto Hang = [&](double S) { const double Left = 1.0 - S; return FVector(X + Way * Far * S, Side, Low + (TowerTop - Low) * Left * Left); };
				constexpr int32 Bits = 6;
				for (int32 I = 0; I < Bits; ++I)
				{
					const FVector A = Hang(static_cast<double>(I) / Bits), B = Hang((I + 1.0) / Bits);
					Cables[T].Add(Part(this, Root, EShape::Cylinder, (A + B) * 0.5, FVector(16, 16, FVector::Dist(A, B) + 8), Pale * 0.5f, FRotationMatrix::MakeFromZ(B - A).Rotator()));
					if (B.Z > 60.0) Cables[T].Add(Part(this, Root, EShape::Cylinder, FVector(B.X, Side * 0.86, B.Z * 0.5), FVector(6, 6, B.Z), Pale * 0.5f));
				}
			}
		}
	}
}

void ARBBridge::Splash(const FVector& At, float Size)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Fx) return;
	const FVector Top(At.X, At.Y, WaterLine + 10.0);
	Fx->Dust(Top, Size, Foam);
	Fx->Ring(Top, Size * 2.f);
}

void ARBBridge::Drop(int32 Index, const FVector& Velocity)
{
	if (Pieces[Index].Num() == 0) return;
	for (const FPiece& Piece : Pieces[Index])
	{
		// Parked far below instead of removed, so the other instance numbers stay valid.
		if (Piece.Comp.IsValid()) Piece.Comp->UpdateInstanceTransform(Piece.Instance, FTransform(FVector(0, 0, -50000)), false, true, true);
	}
	Pieces[Index].Empty();
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (!Fx) return;
	const FVector At = BlockAt(Index) + FVector(0, 0, -30);
	// Two slabs and a lump of beam, so it does not fall as one tidy square.
	Fx->Rubble(FTransform(FRotator(0, FMath::FRandRange(-9.0, 9.0), 0), At + FVector(-48, 0, 0), FVector(0.95, 1.8, 0.55)), Roadway, Velocity);
	Fx->Rubble(FTransform(FRotator(0, FMath::FRandRange(-9.0, 9.0), 0), At + FVector(50, 0, 0), FVector(0.88, 1.7, 0.5)), Roadway * 1.15f, Velocity * 0.8);
	if (FMath::RandBool()) Fx->Dust(At, FMath::FRandRange(100.f, 240.f));
	if (FMath::RandRange(0, 2) == 0) Splash(At, 160.f);
}

void ARBBridge::Topple(int32 Tower, const FVector& Push)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	for (const TWeakObjectPtr<UStaticMeshComponent>& Stone1 : Stones[Tower])
	{
		if (!Stone1.IsValid()) continue;
		const FTransform Where = Stone1->GetComponentTransform();
		if (Fx)
		{
			// Long stones come apart along their length. The higher they were, the further they are thrown.
			const FVector Size = Where.GetScale3D() * 100.0;
			const int32 Cuts = FMath::Clamp(FMath::RoundToInt32(Size.GetMax() / 190.0), 1, 7);
			const bool bAcross = Size.Y > Size.Z;
			for (int32 I = 0; I < Cuts; ++I)
			{
				const double Along = ((I + 0.5) / Cuts - 0.5) * Size.GetMax();
				const FVector At = Where.GetLocation() + (bAcross ? FVector(0, Along, 0) : FVector(0, 0, Along));
				const FVector Bit = (bAcross ? FVector(Size.X, Size.Y / Cuts, Size.Z) : FVector(Size.X, Size.Y, Size.Z / Cuts)) / 100.0 * 0.92;
				Fx->Rubble(FTransform(FRotator::ZeroRotator, At, Bit), Stone, Push.GetSafeNormal2D() * (80.0 + FMath::Max(0.0, At.Z) * 0.35) + FMath::VRand() * 90.0);
			}
			Fx->Dust(Where.GetLocation(), 320.f);
		}
		Stone1->DestroyComponent();
	}
	for (const TWeakObjectPtr<UStaticMeshComponent>& Cable : Cables[Tower]) if (Cable.IsValid()) Cable->DestroyComponent();
	Stones[Tower].Empty();
	Cables[Tower].Empty();
	if (!Fx) return;
	Fx->AddShake(1.f);
	Fx->Popup(TEXT("BRIDGE OUT!"), FVector(TowerX(Tower), 0, 500), FLinearColor(1.f, 0.5f, 0.2f));
}

void ARBBridge::ApplyImpact(const FVector& At, float Power, float Radius, const FVector& Push)
{
	if (At.X < WestBank - Radius || At.X > EastBank + Radius || FMath::Abs(At.Y) > TowerSide + 120.0 + Radius) return;
	bool bBroke = false;
	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		if (!Span.Standing(I)) continue;
		const FVector Mid = BlockAt(I) - FVector(0, 0, 30), Half(Block * 0.5, Block * 0.5, 30);
		const double Reach = FMath::Sqrt(FBox(Mid - Half, Mid + Half).ComputeSquaredDistanceToPoint(At));
		if (Reach > Radius || !Span.HitDeck(I, Power * (1.f - 0.7f * static_cast<float>(Reach) / Radius))) continue;
		Drop(I, Push * 0.4 + FVector(0, 0, 60));
		bBroke = true;
	}
	for (int32 T = 0; T < Stones.Num(); ++T)
	{
		if (!Span.Towers[T].Standing()) continue;
		double Reach = 1.0e6;
		for (const double Side : { -TowerSide, TowerSide })
		{
			Reach = FMath::Min(Reach, FMath::Sqrt(FBox(FVector(TowerX(T) - 115, Side - 95, Bed), FVector(TowerX(T) + 115, Side + 95, TowerTop + 80)).ComputeSquaredDistanceToPoint(At)));
		}
		if (Reach > Radius || !Span.HitTower(T, Power * (1.f - 0.7f * static_cast<float>(Reach) / Radius))) continue;
		Topple(T, Push.IsNearlyZero() ? FVector(TowerX(T) - At.X, -At.Y, 0) : Push);
		bBroke = true;
	}
	if (bBroke && SettleIn < 0.f) SettleIn = 0.35f;
}

void ARBBridge::WashAshore(float DeltaSeconds)
{
	auto InRiver = [](const FVector& At) { return ((At.X > WestBank && At.X < EastBank) || At.X < -WestBank) && At.Z < WaterLine; };
	for (TActorIterator<ARBCharacter> It(GetWorld()); It; ++It)
	{
		ARBCharacter* Who = *It;
		const FVector At = Who->GetActorLocation();
		if (!InRiver(At) || Who->Team == ERBTeam::Boss || Who->IsHeld()) { if (Swimmers.Num() > 0) Swimmers.Remove(Who); continue; }
		float& Wet = Swimmers.FindOrAdd(Who, 0.f);
		if (Wet == 0.f)
		{
			Splash(At, 130.f);
			if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld())) Fx->Popup(TEXT("SPLASH!"), FVector(At.X, At.Y, WaterLine + 120.0), Foam);
		}
		Wet += DeltaSeconds;
		if (Wet < 1.2f) continue;
		// Out on the nearer bank, beside the road rather than on it.
		Swimmers.Remove(Who);
		if (At.X < 0.0)
		{
			Who->SetActorLocation(FVector(-WestBank + 190.0, At.Y, 180), false, nullptr, ETeleportType::TeleportPhysics);
			Splash(FVector(-WestBank - 60.0, At.Y, 0), 110.f);
			continue;
		}
		const bool bWest = At.X < (WestBank + EastBank) * 0.5;
		const double Beside = FMath::Abs(At.Y) < 850.0 ? (At.Y < 0.0 ? -850.0 : 850.0) : At.Y;
		Who->SetActorLocation(FVector(bWest ? WestBank - 170.0 : EastBank + 170.0, Beside, 180), false, nullptr, ETeleportType::TeleportPhysics);
		Splash(FVector(bWest ? WestBank + 60.0 : EastBank - 60.0, Beside, 0), 110.f);
	}
	for (TActorIterator<ARBVehicle> It(GetWorld()); It; ++It)
	{
		if (!InRiver(It->GetActorLocation()) || Sunk.Contains(*It)) continue;
		Sunk.Add(*It);
		Splash(It->GetActorLocation(), 320.f);
		It->SetLifeSpan(12.f);
	}
}

void ARBBridge::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	WashAshore(DeltaSeconds);
	if (SettleIn < 0.f) return;
	SettleIn -= DeltaSeconds;
	if (SettleIn > 0.f) return;
	const std::vector<int> Falling = Span.Settle();
	SettleIn = Falling.empty() ? -1.f : 0.25f;
	for (const int32 Index : Falling) Drop(Index, FVector(FMath::FRandRange(-60.0, 60.0), FMath::FRandRange(-60.0, 60.0), -60));
	if (ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld()); Fx && Falling.size() > 10) Fx->AddShake(0.8f);
}
