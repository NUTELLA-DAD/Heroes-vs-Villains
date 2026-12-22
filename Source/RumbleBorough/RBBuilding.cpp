#include "RBBuilding.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBWorldFx.h"

ARBBuilding::ARBBuilding()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* ARBBuilding::Layer(const FLinearColor& LayerColor, bool bCollide, RBArt::EShape Shape)
{
	UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(this);
	Made->SetupAttachment(GetRootComponent());
	Made->SetStaticMesh(RBArt::Mesh(Shape));
	Made->SetMaterial(0, RBArt::Paint(LayerColor));
	Made->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	Made->RegisterComponent();
	Paints.Add(Made, LayerColor);
	return Made;
}

void ARBBuilding::AddPiece(int32 Cell, UInstancedStaticMeshComponent* Comp, const FTransform& Local)
{
	Pieces[Cell].Add({ Comp, Comp->AddInstance(Local), Local, Paints.FindRef(Comp) });
}

FVector ARBBuilding::CellLocal(int32 Cell) const
{
	const int32 X = Cell % Structure.NX, Y = (Cell / Structure.NX) % Structure.NY, Z = Cell / (Structure.NX * Structure.NY);
	return FVector((X + 0.5 - Structure.NX * 0.5) * CellSize, (Y + 0.5 - Structure.NY * 0.5) * CellSize, (Z + 0.5) * CellSize);
}

void ARBBuilding::Construct(int32 CellsX, int32 CellsY, int32 Stories, const FLinearColor& WallColor, float Toughness, const FString& InLabel)
{
	Label = InLabel;
	Color = WallColor;
	Structure.Build(CellsX, CellsY, Stories, Toughness);
	Structure.Furnish(Toughness);
	const RB::FRooms Rooms{ CellsX, CellsY };
	Pieces.SetNum(static_cast<int32>(Structure.Cells.size()));

	using RBArt::EShape;
	const FLinearColor Stone(0.86f, 0.74f, 0.55f), Iron(0.04f, 0.04f, 0.055f), Timber(0.36f, 0.18f, 0.08f);
	static const FLinearColor AwningColors[] = { {0.75f, 0.05f, 0.05f}, {0.05f, 0.22f, 0.7f}, {0.9f, 0.55f, 0.04f}, {0.03f, 0.4f, 0.36f} };
	UInstancedStaticMeshComponent* Walls = Layer(WallColor, true);
	UInstancedStaticMeshComponent* Shopfront = Layer(WallColor * 0.5f, true);
	UInstancedStaticMeshComponent* Corners = Layer(FMath::Lerp(WallColor, Stone, 0.2f), true);
	UInstancedStaticMeshComponent* Trim = Layer(Stone, false);
	UInstancedStaticMeshComponent* Floors = Layer(FLinearColor(0.36f, 0.32f, 0.3f), true);
	UInstancedStaticMeshComponent* Glass = Layer(FLinearColor(0.1f, 0.24f, 0.42f), false);
	UInstancedStaticMeshComponent* ShopGlass = Layer(FLinearColor(0.75f, 0.5f, 0.22f), false);
	UInstancedStaticMeshComponent* Ironwork = Layer(Iron, false);
	UInstancedStaticMeshComponent* Stripe = Layer(AwningColors[(CellsX + CellsY * 2 + Stories) % 4], false);
	UInstancedStaticMeshComponent* Cream = Layer(FLinearColor(0.95f, 0.9f, 0.8f), false);
	Awnings = { Stripe, Cream };
	UInstancedStaticMeshComponent* Tank = Layer(Timber, false, EShape::Cylinder);
	UInstancedStaticMeshComponent* TankRoof = Layer(Timber * 0.6f, false, EShape::Cone);

	// Insides: plaster over the brick, a bright pane behind each window and boards on the ground floor.
	UInstancedStaticMeshComponent* Plaster = Layer(FLinearColor(0.80f, 0.70f, 0.52f), false);
	UInstancedStaticMeshComponent* Daylight = Layer(FLinearColor(0.62f, 0.82f, 0.95f), false);
	UInstancedStaticMeshComponent* Boards = Layer(FLinearColor(0.42f, 0.24f, 0.12f), false);
	UInstancedStaticMeshComponent* Steps = Layer(FLinearColor(0.55f, 0.36f, 0.2f), true);
	Stairs(Steps, Walls, Trim);
	Furnish();

	const bool bWaterTower = Stories >= 3;
	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		const RB::ECell Kind = Structure.Cells[I].Kind;
		if (Kind == RB::ECell::Empty || Kind == RB::ECell::Stair || Kind == RB::ECell::Room) continue;
		const FVector At = CellLocal(I);
		const int32 X = I % Structure.NX, Y = (I / Structure.NX) % Structure.NY, Z = I / (Structure.NX * Structure.NY);
		const bool bTop = Z == Structure.NZ - 1;
		// Decoration belongs to the block behind it, so it goes when the block goes.
		auto Add = [&](UInstancedStaticMeshComponent* Comp, const FVector& Offset, const FVector& Size, const FRotator& Turn = FRotator::ZeroRotator)
		{
			AddPiece(I, Comp, FTransform(Turn, At + Offset, Size / 100.0));
		};

		if (Kind == RB::ECell::Column)
		{
			Add(Corners, FVector::ZeroVector, FVector(204, 204, 200));
			// Alternating long and short corner stones.
			const FVector Outer(X == 0 ? -1 : 1, Y == 0 ? -1 : 1, 0);
			for (int32 Row = 0; Row < 4; ++Row)
			{
				const double Long = Row % 2 ? 96 : 60;
				Add(Trim, FVector(Outer.X * (108 - Long * 0.5), Outer.Y * (108 - Long * 0.5), -75 + Row * 50), FVector(Long, Long, 44));
			}
			if (bTop) Add(Trim, FVector(0, 0, 92), FVector(250, 250, 34));
			continue;
		}
		if (Kind == RB::ECell::Slab)
		{
			Add(Floors, FVector(0, 0, 80), FVector(200, 200, 40));
			if (bTop && bWaterTower && X == Structure.NX - 2 && Y == 1)
			{
				for (const double SX : { -60.0, 60.0 }) for (const double SY : { -60.0, 60.0 }) Add(Ironwork, FVector(SX, SY, 200), FVector(12, 12, 200));
				Add(Tank, FVector(0, 0, 390), FVector(190, 190, 190));
				Add(TankRoof, FVector(0, 0, 520), FVector(216, 216, 80));
			}
			continue;
		}

		FVector Out = FVector::ZeroVector;
		if (X == 0) Out.X = -1; else if (X == Structure.NX - 1) Out.X = 1; else Out.Y = Y == 0 ? -1 : 1;
		const FVector Side(FMath::Abs(Out.Y), FMath::Abs(Out.X), 0);
		const FVector Deep(FMath::Abs(Out.X), FMath::Abs(Out.Y), 0);
		// Width runs along the wall, depth sticks out of it.
		auto Face = [&](UInstancedStaticMeshComponent* Comp, double Along, double Proud, double Up, double Width, double Depth, double High)
		{
			Add(Comp, Side * Along + Out * (100 + Proud) + FVector(0, 0, Up), Side * Width + Deep * Depth + FVector(0, 0, High));
		};

		if (Z == 0)
		{
			Face(Boards, 0, -122, -98, 200, 156, 4);
			if (Rooms.IsDoor(X, Y, Z))
			{
				// Wide and tall enough for anyone but the Landlord. The door stands open against the inside.
				for (const double Along : { -90.0, 90.0 }) Face(Shopfront, Along, -22, 0, 20, 44, 200);
				for (const double Along : { -78.0, 78.0 }) Face(Trim, Along, -20, 0, 8, 60, 200);
				Face(Ironwork, -84, -112, 10, 8, 130, 216);
				continue;
			}
			Face(Shopfront, 0, -22, 0, 200, 44, 200);
			Face(Plaster, 0, -46, 0, 200, 4, 200);
			Face(ShopGlass, 0, 1, -5, 165, 8, 120);
			Face(Daylight, 0, -49, -5, 165, 4, 120);
			continue;
		}
		// A thin outer wall with the floor running up to it, so rooms show once the wall is gone.
		const bool bOverDoor = Z == 1 && Rooms.IsDoor(X, Y, 0);
		if (bOverDoor) Face(Walls, 0, -22, 35, 200, 44, 130);
		else Face(Walls, 0, -22, 0, 200, 44, 200);
		Face(Plaster, 0, -46, bOverDoor ? 35 : 0, 200, 4, bOverDoor ? 130 : 200);
		if (Z % 2 == 1) Face(Floors, 0, -122, 80, 200, 156, 40);
		if (bOverDoor)
		{
			for (const double Along : { -90.0, 90.0 }) Face(Shopfront, Along, -22, -65, 20, 44, 70);
			Face(Trim, 0, 4, -20, 200, 30, 24);
			Face(Stripe, 0, 6, 28, 190, 14, 60); // the sign over the door
			continue;
		}
		if (Z == 1)
		{
			// A striped awning hangs over the shopfront.
			for (int32 Band = 0; Band < 4; ++Band) Face(Band % 2 ? Cream : Stripe, -75 + Band * 50, 55, -85, 50, 110, 22);
			for (int32 Band = 0; Band < 4; ++Band) Face(Band % 2 ? Cream : Stripe, -75 + Band * 50, 106, -104, 50, 8, 30);
		}
		Face(Trim, 0, 1, 10, 104, 8, 142);
		Face(Glass, 0, 4, 8, 82, 8, 122);
		Face(Ironwork, 0, 6, 8, 82, 8, 7);
		Face(Trim, 0, 8, -66, 122, 24, 14);
		Face(Trim, 0, -49, 8, 100, 5, 140);
		Face(Daylight, 0, -52, 8, 82, 5, 122);
		if (bTop)
		{
			Face(Trim, 0, 14, 88, 200, 50, 26);
			for (const double Along : { -66.0, 0.0, 66.0 }) Face(Trim, Along, 12, 64, 20, 34, 26);
		}
		// Fire escape: a balcony on every upper story with a slanted ladder between them.
		const bool bEscape = Out.X != 0 && Y == Structure.NY / 2 && Z >= 2;
		if (bEscape && Z % 2 == 0)
		{
			Face(Ironwork, 0, 60, -84, 190, 112, 8);
			for (const double Up : { -50.0, -18.0 }) Face(Ironwork, 0, 114, Up, 190, 6, 6);
			for (int32 Bar = 0; Bar < 8; ++Bar) Face(Ironwork, -91 + Bar * 26, 114, -50, 5, 5, 66);
		}
		else if (bEscape && !bTop)
		{
			for (const double Rail : { 40.0, 90.0 }) Add(Ironwork, Out * (100 + Rail) + FVector(0, 0, -90), FVector(8, 8, 420), FRotator(0, 0, 24));
		}
	}
}

// Two flights to a story with a landing between, so every story's stairs start above the last.
void ARBBuilding::Stairs(UInstancedStaticMeshComponent* Steps, UInstancedStaticMeshComponent* Hut, UInstancedStaticMeshComponent* Trim)
{
	using RB::FRooms;
	constexpr int32 First = FRooms::StairFrom, Last = FRooms::StairTo;
	const FVector Corner = CellLocal(Structure.Index(First, First, 0)) - FVector(CellSize * 0.5);
	auto Put = [&](UInstancedStaticMeshComponent* Comp, int32 X, int32 Y, int32 Z, const FVector& Middle, const FVector& Size)
	{
		AddPiece(Structure.Index(X, Y, Z), Comp, FTransform(FRotator::ZeroRotator, Corner + Middle, Size / 100.0));
	};
	for (int32 Story = 0; Story * 2 < Structure.NZ; ++Story)
	{
		const double Base = Story * RB::StoryHeight;
		for (int32 I = 0; I < FRooms::StepsPerFlight; ++I)
		{
			const double Up = Base + FRooms::StepRise * (I + 1), Back = 2.0 * CellSize - FRooms::StepRun * (I + 0.5), Forth = FRooms::Landing + FRooms::StepRun * (I + 0.5);
			const FVector Size(186, FRooms::StepRun + 2.0, 36);
			Put(Steps, First, Back > CellSize ? Last : First, Story * 2, FVector(100, Back, Up - 18), Size);
			Put(Steps, Last, Forth > CellSize ? Last : First, Story * 2 + 1, FVector(300, Forth, Up + 200 - 18), Size);
		}
		for (const int32 X : { First, Last }) Put(Steps, X, First, Story * 2, FVector(X * CellSize - 100, FRooms::Landing * 0.5, Base + 182), FVector(200, FRooms::Landing, 36));
		// A low wall between the flights.
		Put(Trim, First, First, Story * 2 + 1, FVector(200, 255, Base + 290), FVector(10, 290, 60));
	}
	// A hut on the roof keeps the rain out. It opens the way the stairs arrive.
	const double Roof = Height();
	const int32 Top = Structure.NZ - 1;
	for (const int32 Y : { First, Last })
	{
		const double Along = Y * CellSize - 100;
		Put(Hut, First, Y, Top, FVector(6, Along, Roof + 130), FVector(12, 200, 260));
		Put(Hut, Last, Y, Top, FVector(394, Along, Roof + 130), FVector(12, 200, 260));
		for (const int32 X : { First, Last }) Put(Trim, X, Y, Top, FVector(X * CellSize - 100, Along, Roof + 268), FVector(212, 212, 16));
	}
	for (const int32 X : { First, Last }) Put(Hut, X, First, Top, FVector(X * CellSize - 100, 6, Roof + 130), FVector(200, 12, 260));
}

void ARBBuilding::Furnish()
{
	const RB::FRooms Rooms{ Structure.NX, Structure.NY };
	UInstancedStaticMeshComponent* Wood = Layer(FLinearColor(0.5f, 0.27f, 0.1f), true);
	UInstancedStaticMeshComponent* Cloth = Layer(FLinearColor(0.62f, 0.09f, 0.1f), true);
	UInstancedStaticMeshComponent* Pale = Layer(FLinearColor(0.85f, 0.83f, 0.76f), true);
	UInstancedStaticMeshComponent* Dark = Layer(FLinearColor(0.09f, 0.09f, 0.13f), true);
	UInstancedStaticMeshComponent* Bright = Layer(FLinearColor(0.12f, 0.65f, 0.8f), false);
	UInstancedStaticMeshComponent* Gold = Layer(FLinearColor(0.95f, 0.62f, 0.08f), false);
	UInstancedStaticMeshComponent* Boards = Layer(FLinearColor(0.42f, 0.24f, 0.12f), false);
	UInstancedStaticMeshComponent* Partition = Layer(FLinearColor(0.72f, 0.6f, 0.42f), true);

	enum class ERoom : uint8 { Cafe, Laundry, Shelves, Arcade, Bank, Home, Office };
	ERoom Shop = ERoom::Home;
	if (Label == TEXT("Noodle bar") || Label == TEXT("Bakery")) Shop = ERoom::Cafe;
	else if (Label == TEXT("Laundromat")) Shop = ERoom::Laundry;
	else if (Label == TEXT("Record shop") || Label == TEXT("Library")) Shop = ERoom::Shelves;
	else if (Label == TEXT("Arcade")) Shop = ERoom::Arcade;
	else if (Label == TEXT("Borough Bank")) Shop = ERoom::Bank;

	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		if (Structure.Cells[I].Kind != RB::ECell::Room) continue;
		const int32 X = I % Structure.NX, Y = (I / Structure.NX) % Structure.NY, Z = I / (Structure.NX * Structure.NY);
		const FVector Floor = CellLocal(I) - FVector(0, 0, 100);
		// Everything is placed by its middle, except that Up is measured from the floor to its underside.
		auto Add = [&](UInstancedStaticMeshComponent* Comp, double AtX, double AtY, double Up, double SizeX, double SizeY, double High)
		{
			AddPiece(I, Comp, FTransform(FRotator::ZeroRotator, Floor + FVector(AtX, AtY, Up + High * 0.5), FVector(SizeX, SizeY, High) / 100.0));
		};
		if (Rooms.HasWall(X, Y))
		{
			// Runs on past the last cell to meet the outer wall.
			const double Low = Y == 1 ? -256 : -100, High = Y == Structure.NY - 2 ? 256 : 100;
			Add(Partition, -100, (Low + High) * 0.5, 0, 12, High - Low, 358);
		}

		const ERoom Room = Z == 0 ? Shop : Z % 4 == 2 ? ERoom::Home : ERoom::Office;
		const int32 Pick = (X * 7 + Y * 13 + Z * 5 + Structure.NX) % 4;
		// The strip along the outer wall is always free for shelves and cabinets, even beside a walkway.
		if (X == Structure.NX - 2)
		{
			if (Room == ERoom::Arcade) { Add(Dark, 212, 0, 0, 80, 74, 190); Add(Bright, 170, 0, 105, 6, 58, 50); Add(Gold, 170, 0, 162, 6, 62, 20); }
			else if (Room == ERoom::Laundry) { for (const double Side : { -46.0, 46.0 }) { Add(Pale, 215, Side, 0, 78, 84, 100); Add(Bright, 174, Side, 28, 5, 48, 48); } }
			else if (Pick != 3)
			{
				Add(Wood, 232, 0, 0, 44, 170, 200);
				for (int32 Row = 0; Row < 3; ++Row) Add(Row % 2 ? Cloth : Bright, 207, (Row - 1) * 12.0, 30 + Row * 58, 8, 128, 34);
			}
		}
		if (Z == 0) Add(Boards, 0, 0, 0, 200, 200, 4);
		if (Rooms.IsWay(X, Y) || Pick == 3) continue;

		switch (Room)
		{
		case ERoom::Cafe:
			Add(Wood, 10, 0, 70, 110, 110, 8);
			Add(Dark, 10, 0, 4, 14, 14, 66);
			for (const double Side : { -84.0, 84.0 }) Add(Cloth, 10, Side, 4, 42, 34, 44);
			Add(Pale, 10, 14, 78, 34, 34, 12);
			break;
		case ERoom::Laundry:
			for (const double Side : { -46.0, 46.0 }) { Add(Pale, 30, Side, 4, 78, 84, 100); Add(Bright, -11, Side, 30, 5, 48, 48); }
			break;
		case ERoom::Shelves:
			Add(Wood, 20, 0, 4, 60, 180, 150);
			for (int32 Row = 0; Row < 3; ++Row) Add(Row % 2 ? Gold : Cloth, -13, (Row - 1) * 10.0, 22 + Row * 44, 8, 140, 28);
			break;
		case ERoom::Arcade:
			Add(Dark, 20, 0, 4, 80, 74, 186);
			Add(Bright, -23, 0, 105, 6, 58, 50);
			Add(Cloth, -23, 0, 82, 34, 66, 10);
			break;
		case ERoom::Bank:
			if (Y == 1 || X == Structure.NX - 3) { Add(Pale, 10, 0, 4, 150, 150, 210); Add(Dark, 10, 78, 40, 90, 8, 130); Add(Gold, 10, 84, 96, 26, 8, 26); }
			else { Add(Wood, 10, 0, 4, 60, 196, 104); Add(Pale, 10, 0, 108, 76, 200, 8); }
			break;
		case ERoom::Home:
			if (Pick % 2 == 0) { Add(Wood, 10, 0, 0, 140, 190, 34); Add(Pale, 10, 0, 34, 132, 182, 20); Add(Cloth, 10, 32, 54, 136, 116, 8); }
			else { Add(Cloth, 10, 0, 0, 84, 180, 46); Add(Cloth, 44, 0, 46, 22, 180, 48); }
			break;
		case ERoom::Office:
			Add(Wood, 20, 0, 0, 74, 150, 74);
			Add(Dark, 34, 0, 74, 10, 76, 52);
			Add(Bright, 27, 0, 80, 5, 66, 40);
			Add(Cloth, -58, 0, 0, 48, 48, 48);
			break;
		}
	}

	for (int32 Z = 0; Z < Structure.NZ; Z += 2)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
		Lamp->SetupAttachment(GetRootComponent());
		Lamp->SetRelativeLocation(FVector(0, 0, Z * CellSize + 300));
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(22.f);
		Lamp->SetLightColor(FLinearColor(1.f, 0.84f, 0.6f));
		Lamp->SetAttenuationRadius(FMath::Max(Structure.NX, Structure.NY) * CellSize * 0.62f);
		Lamp->SetCastShadows(false);
		Lamp->SetVisibility(false);
		Lamp->RegisterComponent();
		Lamps.Add(Lamp);
	}
}

void ARBBuilding::LightRooms()
{
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	const FVector At = Pawn ? Pawn->GetActorLocation() - GetActorLocation() : FVector(0, 0, 1.0e6);
	const bool bNear = !bDown && At.Size2D() < 1900.0;
	for (int32 I = 0; I < Lamps.Num(); ++I)
	{
		// The story they are on and the ones either side.
		if (Lamps[I].IsValid()) Lamps[I]->SetVisibility(bNear && FMath::Abs(At.Z - (I + 0.5) * RB::StoryHeight) < RB::StoryHeight * 1.5);
	}
}

bool ARBBuilding::IsInside(const FVector& At) const
{
	const FVector Local = At - GetActorLocation();
	return !bDown && FMath::Abs(Local.X) < Structure.NX * CellSize * 0.5 && FMath::Abs(Local.Y) < Structure.NY * CellSize * 0.5 && Local.Z > 0.0 && Local.Z < Height();
}

void ARBBuilding::FoldAwnings(const FVector& At, float Radius)
{
	const FVector Local = GetActorTransform().InverseTransformPosition(At);
	for (TArray<FPiece>& Cell : Pieces)
	{
		for (int32 I = Cell.Num() - 1; I >= 0; --I)
		{
			const FPiece Piece = Cell[I];
			if (!Awnings.Contains(Piece.Comp) || FVector::Dist(Piece.Local.GetLocation(), Local) > Radius) continue;
			if (Piece.Comp.IsValid()) Piece.Comp->UpdateInstanceTransform(Piece.Instance, FTransform(FVector(0, 0, -50000)), false, true, true);
			Cell.RemoveAt(I);
		}
	}
}

bool ARBBuilding::IsNear(const FVector& At, float Radius) const
{
	if (bDown) return false;
	const FVector Half(Structure.NX * CellSize * 0.5, Structure.NY * CellSize * 0.5, Height() * 0.5);
	const FVector Middle = GetActorLocation() + FVector(0, 0, Half.Z);
	return FBox(Middle - Half, Middle + Half).ComputeSquaredDistanceToPoint(At) < FMath::Square(static_cast<double>(Radius));
}

int32 ARBBuilding::ApplyImpact(const FVector& At, float Power, float Radius, const FVector& Push, bool bByHero)
{
	if (!IsNear(At, Radius)) return 0;
	const FVector Local = At - GetActorLocation();
	int32 Broken = 0;
	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		if (!Structure.Cells[I].Standing()) continue;
		const FVector Mid = CellLocal(I);
		const double Reach = FBox(Mid - FVector(CellSize * 0.5), Mid + FVector(CellSize * 0.5)).ComputeSquaredDistanceToPoint(Local);
		if (Reach > FMath::Square(static_cast<double>(Radius))) continue;
		const float Falloff = 1.f - 0.7f * static_cast<float>(FMath::Sqrt(Reach)) / Radius;
		if (Structure.Hit(I, Power * Falloff))
		{
			Break(I, Push + (Mid - Local).GetSafeNormal() * 350.0 + FVector(0, 0, 150));
			++Broken;
		}
		else if (Structure.Cells[I].Hp < Structure.Cells[I].MaxHp * 0.6f)
		{
			ShowCracked(I);
		}
	}
	if (Broken > 0)
	{
		bLastHitByHero = bByHero;
		Lean = Local.GetSafeNormal2D();
	}
	if (Broken > 0 && SettleIn < 0.f) SettleIn = 0.3f; // a beat of suspense before gravity wins
	return Broken;
}

void ARBBuilding::Break(int32 Cell, const FVector& Velocity)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	for (const FPiece& Piece : Pieces[Cell])
	{
		// Instances are parked far below the city instead of removed, so the other instance numbers stay valid.
		if (Piece.Comp.IsValid()) Piece.Comp->UpdateInstanceTransform(Piece.Instance, FTransform(FVector(0, 0, -50000)), false, true, true);
	}
	if (Fx)
	{
		// The rules have already emptied this cell, so its part of the building is read from where it sits.
		const int32 X = Cell % Structure.NX, Y = (Cell / Structure.NX) % Structure.NY, Z = Cell / (Structure.NX * Structure.NY);
		const bool bEdgeX = X == 0 || X == Structure.NX - 1, bEdgeY = Y == 0 || Y == Structure.NY - 1;
		const bool bSlab = !bEdgeX && !bEdgeY, bColumn = bEdgeX && bEdgeY;
		if (bSlab && (Z % 2 == 0 || RB::FRooms::IsStair(X, Y)))
		{
			// Furniture and stairs come apart into the pieces they were made of. Two or three are enough to read.
			for (int32 I = 0; I < FMath::Min(Pieces[Cell].Num(), 3); ++I)
			{
				const FPiece& Piece = Pieces[Cell][I];
				FTransform Where = Piece.Local;
				Where.AddToTranslation(GetActorLocation());
				Fx->Rubble(Where, Piece.Color, Velocity + FMath::VRand() * 90.0);
			}
			Pieces[Cell].Empty();
			return;
		}
		FVector Out = FVector::ZeroVector;
		if (X == 0) Out.X = -1; else if (X == Structure.NX - 1) Out.X = 1;
		if (bColumn || Out.X == 0) Out.Y = Y == 0 ? -1 : 1;
		// The ready-made walls face -Y and the corners point to +X -Y.
		const double Yaw = bSlab ? 0.0 : FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)) + (bColumn ? 45.0 : 90.0);
		const RBArt::EBlock Block = bSlab ? RBArt::EBlock::Floor : bColumn ? RBArt::EBlock::Corner : Z == 0 ? RBArt::EBlock::Shop : RBArt::EBlock::Window;
		const FVector At = GetActorLocation() + CellLocal(Cell);
		if (Fx->Shatter(Block, FTransform(FRotator(0, Yaw, 0), At), Color, Velocity))
		{
			if (!bSlab) Fx->Bits(At + Out * 90.0, 70.f, Color * 0.8f, Velocity, !bColumn);
		}
		else
		{
			Fx->Rubble(FTransform(FRotator::ZeroRotator, At + FVector(0, 0, bSlab ? 80 : 0), bSlab ? FVector(1.8, 1.8, 0.36) : FVector(1.75)), bSlab ? FLinearColor(0.42f, 0.38f, 0.36f) : Color, Velocity);
		}
		if (FMath::RandBool()) Fx->Dust(At + FMath::VRand() * 120.0, FMath::FRandRange(120.f, 300.f));
	}
	Pieces[Cell].Empty();
}

void ARBBuilding::ShowCracked(int32 Cell)
{
	if (Cracked.Contains(Cell) || Pieces[Cell].Num() == 0) return;
	Cracked.Add(Cell);
	FPiece& Piece = Pieces[Cell][0];
	FTransform Bent = Piece.Local;
	Bent.SetRotation(FRotator(FMath::FRandRange(-5.f, 5.f), FMath::FRandRange(-5.f, 5.f), FMath::FRandRange(-5.f, 5.f)).Quaternion());
	Bent.SetScale3D(Bent.GetScale3D() * 0.95);
	if (Piece.Comp.IsValid()) Piece.Comp->UpdateInstanceTransform(Piece.Instance, Bent, false, true, true);
}

void ARBBuilding::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	LampsIn -= DeltaSeconds;
	if (LampsIn <= 0.f) { LampsIn = 0.4f; LightRooms(); }
	if (SettleIn < 0.f) return;
	SettleIn -= DeltaSeconds;
	if (SettleIn > 0.f) return;

	const std::vector<int> Falling = Structure.Settle();
	SettleIn = Falling.empty() ? -1.f : 0.25f;
	for (int32 Cell : Falling)
	{
		// A full collapse topples: the higher the block, the faster it leans out. Otherwise stacked blocks could stay standing.
		const FVector Topple = Structure.bCollapsed ? Lean * (60.0 + CellLocal(Cell).Z * 0.32) : FVector::ZeroVector;
		const float Scatter = Structure.bCollapsed ? 200.f : 80.f;
		Break(Cell, Topple + FVector(FMath::FRandRange(-Scatter, Scatter), FMath::FRandRange(-Scatter, Scatter), -120.f));
	}
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	if (Fx && Falling.size() > 25) Fx->AddShake(0.5f);

	if (!bDown && (Structure.bCollapsed || Structure.StandingCount == 0))
	{
		bDown = true;
		if (Fx)
		{
			Fx->AddShake(1.f);
			for (int32 I = 0; I < 8; ++I)
			{
				Fx->Dust(GetActorLocation() + FVector(FMath::FRandRange(-600.f, 600.f), FMath::FRandRange(-600.f, 600.f), 150.f), 500.f);
			}
			Fx->Popup(TEXT("COLLAPSE!"), GetActorLocation() + FVector(0, 0, 500), FLinearColor(1.f, 0.5f, 0.2f));
			if (bLastHitByHero) Fx->AddScore(-150, Label + TEXT(" lost"), GetActorLocation() + FVector(0, 0, 300));
		}
	}
}
