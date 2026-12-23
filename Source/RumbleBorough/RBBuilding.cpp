#include "RBBuilding.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "RBArt.h"
#include "RBCombat.h"
#include "RBWorldFx.h"
#include "Rules/RBLetters.h"
#include "Rules/RBView.h"

ARBBuilding::ARBBuilding()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

UInstancedStaticMeshComponent* ARBBuilding::Layer(const FLinearColor& LayerColor, ELayer Kind, RBArt::EShape Shape)
{
	const bool bInside = Kind == ELayer::Inside || Kind == ELayer::InsideSolid, bCollide = Kind == ELayer::Solid || Kind == ELayer::InsideSolid;
	UInstancedStaticMeshComponent* Made = NewObject<UInstancedStaticMeshComponent>(this);
	Made->SetupAttachment(GetRootComponent());
	Made->SetStaticMesh(RBArt::Mesh(Shape));
	Made->SetMaterial(0, RBArt::Paint(LayerColor));
	Made->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	if (Kind != ELayer::Solid) Made->SetCastShadow(false);
	if (bInside) Made->SetCullDistances(5500, 6500);
	Made->RegisterComponent();
	Paints.Add(Made, LayerColor);
	return Made;
}

FVector ARBBuilding::Outward(int32 X, int32 Y, int32 Z) const
{
	const int32 LastX = Structure.SpanX(Z) - 1, LastY = Structure.SpanY(Z) - 1;
	return FVector(X == 0 ? -1 : X == LastX ? 1 : 0, Y == 0 ? -1 : Y == LastY ? 1 : 0, 0);
}

// Up against the building next door, so there is no point in windows.
bool ARBBuilding::IsParty(int32 X, int32 Y, int32 Z) const
{
	const double Side = Outward(X, Y, Z).X;
	return (Side < 0 && Z < Lot.Low * 2) || (Side > 0 && Z < Lot.High * 2 && Structure.SpanX(Z) == Structure.NX);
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

void ARBBuilding::Construct(const RB::FLot& InLot, const FLinearColor& WallColor, float Toughness, const FString& InLabel)
{
	Lot = InLot;
	Label = InLabel;
	Color = WallColor;
	Structure.Build(Lot.NX, Lot.NY, Lot.Stories, Toughness, Lot.StepStory, Lot.StepX, Lot.StepY);
	Structure.Furnish(Toughness);
	const RB::FRooms Rooms{ Lot.NX, Lot.NY };
	Pieces.SetNum(static_cast<int32>(Structure.Cells.size()));

	using RBArt::EShape;
	using RB::ELook;
	const ELook Look = Lot.Look;
	const bool bTower = Look == ELook::Deco || Look == ELook::Glass;
	const FLinearColor Iron(0.035f, 0.04f, 0.05f);
	// Brownstone is all one stone, brick and lofts are picked out in cream, and towers in their own color.
	const FLinearColor Stone = Look == ELook::Brownstone ? WallColor * 0.62f : bTower ? FMath::Lerp(WallColor, FLinearColor(0.95f, 0.9f, 0.8f), 0.45f) : FLinearColor(0.8f, 0.72f, 0.58f);
	static const FLinearColor AwningColors[] = { {0.62f, 0.04f, 0.04f}, {0.03f, 0.16f, 0.42f}, {0.85f, 0.45f, 0.03f}, {0.02f, 0.28f, 0.16f} };
	const FLinearColor Awning = AwningColors[(Lot.NX + Lot.BX * 3 + Lot.BY * 5 + Lot.Place) % 4];
	UInstancedStaticMeshComponent* Walls = Layer(WallColor, ELayer::Solid);
	UInstancedStaticMeshComponent* Shopfront = Layer(Look == ELook::Brownstone ? WallColor * 0.8f : Look == ELook::Bank ? WallColor : WallColor * 0.35f, ELayer::Solid);
	UInstancedStaticMeshComponent* Corners = Layer(FMath::Lerp(WallColor, Stone, 0.15f), ELayer::Solid);
	UInstancedStaticMeshComponent* Trim = Layer(Stone, ELayer::Trim);
	UInstancedStaticMeshComponent* Ledge = Layer(Look == ELook::Brick ? FMath::Lerp(Stone, WallColor, 0.25f) : Stone, ELayer::Solid);
	UInstancedStaticMeshComponent* Floors = Layer(FLinearColor(0.3f, 0.28f, 0.27f), ELayer::Solid);
	UInstancedStaticMeshComponent* Glass = Layer(Look == ELook::Glass ? FLinearColor(0.07f, 0.26f, 0.38f) : FLinearColor(0.06f, 0.13f, 0.22f), ELayer::Trim);
	UInstancedStaticMeshComponent* LitGlass = Layer(FLinearColor(0.85f, 0.6f, 0.26f), ELayer::Trim);
	UInstancedStaticMeshComponent* Ironwork = Layer(Iron, ELayer::Trim);
	UInstancedStaticMeshComponent* Stripe = Layer(Awning, ELayer::Trim);
	UInstancedStaticMeshComponent* Cream = Layer(FLinearColor(0.95f, 0.9f, 0.8f), ELayer::Trim);
	Awnings = { Stripe, Cream };

	// Insides: plaster over the brick, a bright pane behind each window and boards on the ground floor.
	UInstancedStaticMeshComponent* Plaster = Layer(FLinearColor(0.80f, 0.70f, 0.52f), ELayer::Inside);
	UInstancedStaticMeshComponent* Daylight = Layer(FLinearColor(0.62f, 0.82f, 0.95f), ELayer::Inside);
	UInstancedStaticMeshComponent* Boards = Layer(FLinearColor(0.42f, 0.24f, 0.12f), ELayer::Inside);
	UInstancedStaticMeshComponent* Steps = Layer(FLinearColor(0.55f, 0.36f, 0.2f), ELayer::InsideSolid);
	Stairs(Steps, Walls, Trim);
	Furnish();

	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		const RB::ECell Kind = Structure.Cells[I].Kind;
		if (Kind == RB::ECell::Empty || Kind == RB::ECell::Stair || Kind == RB::ECell::Room) continue;
		const FVector At = CellLocal(I);
		const int32 X = I % Structure.NX, Y = (I / Structure.NX) % Structure.NY, Z = I / (Structure.NX * Structure.NY);
		const bool bTop = Structure.IsTop(X, Y, Z);
		// Decoration belongs to the block behind it, so it goes when the block goes.
		auto Add = [&](UInstancedStaticMeshComponent* Comp, const FVector& Offset, const FVector& Size, const FRotator& Turn = FRotator::ZeroRotator)
		{
			AddPiece(I, Comp, FTransform(Turn, At + Offset, Size / 100.0));
		};

		if (Kind == RB::ECell::Slab)
		{
			Add(Floors, FVector(0, 0, 80), FVector(200, 200, 40));
			continue;
		}
		const FVector Out = Outward(X, Y, Z);
		const bool bParty = IsParty(X, Y, Z);
		if (Kind == RB::ECell::Column)
		{
			Add(Corners, FVector::ZeroVector, FVector(204, 204, 200));
			if (Z == 0) Add(Trim, FVector(0, Out.Y * 6, -84), FVector(bParty ? 204 : 218, 210, 32));
			if (Look == ELook::Brick || Look == ELook::Bank)
			{
				// Alternating long and short corner stones.
				if (!bParty) for (int32 Row = 0; Row < 4; ++Row)
				{
					const double Long = Row % 2 ? 90 : 56;
					Add(Trim, FVector(Out.X * (107 - Long * 0.5), Out.Y * (107 - Long * 0.5), -75 + Row * 50), FVector(Long, Long, 44));
				}
			}
			else if (bTower)
			{
				// Ribs that run all the way up.
				for (const double Along : { -62.0, 0.0, 62.0 })
				{
					Add(Trim, FVector(Along, Out.Y * 104, 0), FVector(22, 12, 200));
					if (!bParty) Add(Trim, FVector(Out.X * 104, Along, 0), FVector(12, 22, 200));
				}
			}
			else
			{
				Add(Trim, FVector(0, Out.Y * 104, 0), FVector(120, 8, 200));
				if (!bParty) Add(Trim, FVector(Out.X * 104, 0, 0), FVector(8, 120, 200));
			}
			if (bTop)
			{
				Add(Ledge, FVector(0, 0, 122), FVector(bParty ? 200 : 214, 214, 44));
				if (!bTower) Add(Trim, FVector(0, Out.Y * 12, 88), FVector(bParty ? 200 : 244, 236, 30));
			}
			continue;
		}

		const FVector Side(FMath::Abs(Out.Y), FMath::Abs(Out.X), 0);
		const FVector Deep(FMath::Abs(Out.X), FMath::Abs(Out.Y), 0);
		// Width runs along the wall, depth sticks out of it.
		auto Face = [&](UInstancedStaticMeshComponent* Comp, double Along, double Proud, double Up, double Width, double Depth, double High)
		{
			Add(Comp, Side * Along + Out * (100 + Proud) + FVector(0, 0, Up), Side * Width + Deep * Depth + FVector(0, 0, High));
		};
		// A low wall round every roof and terrace.
		if (bTop) Face(Ledge, 0, -12, 122, 200, 26, 44);
		if (Z % 2 == 1) Face(Floors, 0, -122, 80, 200, 156, 40);

		if (bParty)
		{
			if (Z == 0) Face(Boards, 0, -122, -98, 200, 156, 4);
			Face(Walls, 0, -22, 0, 200, 44, 200);
			Face(Plaster, 0, -46, 0, 200, 4, 200);
			continue;
		}
		if (Z == 0)
		{
			Face(Boards, 0, -122, -98, 200, 156, 4);
			if (Rooms.IsDoor(X, Y, Z))
			{
				// Wide and tall enough for anyone but the Landlord. The door stands open against the inside.
				for (const double Along : { -90.0, 90.0 }) Face(Shopfront, Along, -22, 0, 20, 44, 200);
				for (const double Along : { -78.0, 78.0 }) Face(Trim, Along, -20, 0, 8, 60, 200);
				for (const double Along : { -94.0, 94.0 }) Face(Trim, Along, 8, 0, 14, 22, 200);
				Face(Ironwork, -84, -112, 10, 8, 130, 216);
				continue;
			}
			Face(Shopfront, 0, -22, 0, 200, 44, 200);
			Face(Plaster, 0, -46, 0, 200, 4, 200);
			if (Look == ELook::Brownstone)
			{
				// A front room, with railings on the sidewalk.
				Face(Trim, 0, 2, 0, 116, 8, 150);
				Face(Glass, 0, 5, 0, 88, 8, 124);
				Face(Ironwork, 0, 7, 0, 88, 8, 6);
				if (Out.Y != 0) for (int32 Bar = 0; Bar < 5; ++Bar) Face(Ironwork, -80 + Bar * 40, 62, -55, 5, 5, 90);
				if (Out.Y != 0) Face(Ironwork, 0, 62, -14, 200, 6, 6);
			}
			else
			{
				Face(LitGlass, 0, 1, 4, 172, 8, 126);
				Face(Ironwork, 0, 4, 4, 6, 6, 126);
				Face(Ironwork, 0, 4, 40, 172, 6, 5);
				Face(Trim, 0, 4, -78, 200, 14, 34);
				if (Look != ELook::Brick) for (const double Along : { -91.0, 91.0 }) Face(Trim, Along, 8, 0, 18, 22, 200);
			}
			Face(Daylight, 0, -49, 0, 150, 4, 120);
			continue;
		}
		// A thin outer wall with the floor running up to it, so rooms show once the wall is gone.
		const bool bOverDoor = Z == 1 && Rooms.IsDoor(X, Y, 0);
		if (bOverDoor) Face(Walls, 0, -22, 35, 200, 44, 130);
		else Face(Walls, 0, -22, 0, 200, 44, 200);
		Face(Plaster, 0, -46, bOverDoor ? 35 : 0, 200, 4, bOverDoor ? 130 : 200);
		if (bOverDoor)
		{
			for (const double Along : { -90.0, 90.0 }) Face(Shopfront, Along, -22, -65, 20, 44, 70);
			Face(Trim, 0, 10, -20, 208, 40, 20);
			if (Look == ELook::Brownstone || Look == ELook::Bank) continue;
			// A canopy out over the sidewalk.
			Face(Stripe, 0, 74, -40, 170, 148, 14);
			Face(Cream, 0, 149, -46, 170, 6, 26);
			continue;
		}
		if (Z == 1 && (Look == ELook::Brick || Look == ELook::Loft))
		{
			// A striped awning hangs over the shopfront.
			for (int32 Band = 0; Band < 4; ++Band) Face(Band % 2 ? Cream : Stripe, -75 + Band * 50, 55, -85, 50, 110, 18);
			for (int32 Band = 0; Band < 4; ++Band) Face(Band % 2 ? Cream : Stripe, -75 + Band * 50, 106, -102, 50, 8, 26);
		}
		else if (Z == 1 && Look != ELook::Brownstone) Face(Trim, 0, 8, -88, 200, 24, 24);

		// Now and then someone is home.
		const bool bLit = (X * 7 + Y * 11 + Z * 13 + Lot.BX * 5) % 9 == 0;
		UInstancedStaticMeshComponent* Pane = bLit ? LitGlass : Glass;
		switch (Look)
		{
		case ELook::Glass:
			// Glass from floor to floor, with thin bars between.
			Face(Pane, 0, 3, 6, 194, 8, 168);
			for (const double Along : { -98.0, 0.0 }) Face(Trim, Along, 6, 0, 4, 14, 200);
			Face(Ironwork, 0, 5, -88, 200, 10, 22);
			break;
		case ELook::Deco:
			// Windows in tall recessed strips between ribs.
			for (const double Along : { -50.0, 50.0 }) { Face(Pane, Along, 2, 14, 58, 6, 128); Face(Ironwork, Along, 2, -72, 58, 6, 40); }
			for (const double Along : { -90.0, 0.0, 90.0 }) Face(Trim, Along, 5, 0, 20, 14, 200);
			break;
		case ELook::Loft:
		case ELook::Bank:
			// Big windows in an iron front, with a sill along every story.
			Face(Pane, 0, 2, 8, 146, 6, 144);
			for (const double Along : { -25.0, 25.0 }) Face(Ironwork, Along, 4, 8, 6, 6, 144);
			Face(Ironwork, 0, 4, 30, 146, 6, 6);
			for (const double Along : { -89.0, 89.0 }) Face(Trim, Along, 7, 0, 22, 16, 200);
			Face(Trim, 0, 10, -84, 200, 26, 18);
			break;
		default:
			// Sash windows with a stone head and sill.
			Face(Pane, 0, 3, 6, 84, 8, 128);
			Face(Ironwork, 0, 5, 6, 84, 8, 7);
			for (const double Along : { -46.0, 46.0 }) Face(Trim, Along, 4, 6, 9, 10, 128);
			Face(Trim, 0, 8, -66, 120, 24, 14);
			Face(Trim, 0, 6, 80, 116, 18, 24);
			break;
		}
		Face(Daylight, 0, -49, 8, 82, 5, 122);

		if (bTop && !bTower)
		{
			// A deep cornice on brackets.
			Face(Trim, 0, 18, 88, 200, 54, 26);
			for (const double Along : { -66.0, 0.0, 66.0 }) Face(Trim, Along, 14, 62, 20, 38, 28);
		}
		else if (bTop) Face(Trim, 0, 6, 92, 200, 18, 16);

		// Fire escape: a balcony on every upper story with a slanted ladder between them.
		const bool bEscape = Look == ELook::Brick && Z >= 2 && !Lot.bBright && (Out.Y != 0 ? X == Structure.NX / 2 - 1 : Y == Structure.NY / 2);
		if (bEscape && Z % 2 == 0)
		{
			Face(Ironwork, 0, 60, -84, 190, 112, 8);
			for (const double Up : { -50.0, -18.0 }) Face(Ironwork, 0, 114, Up, 190, 6, 6);
			for (int32 Bar = 0; Bar < 8; ++Bar) Face(Ironwork, -91 + Bar * 26, 114, -50, 5, 5, 66);
		}
		else if (bEscape && !bTop)
		{
			const FRotator Slant = Out.X != 0 ? FRotator(0, 0, 24) : FRotator(24, 0, 0);
			for (const double Rail : { 40.0, 90.0 }) Add(Ironwork, Out * (100 + Rail) + FVector(0, 0, -90), FVector(8, 8, 420), Slant);
		}
	}

	if (Look == ELook::Bank)
	{
		// Columns along the front.
		UInstancedStaticMeshComponent* Shafts = Layer(FLinearColor(0.93f, 0.9f, 0.82f), ELayer::Trim, EShape::Cylinder);
		for (int32 X = 1; X < Structure.NX; ++X)
		{
			for (int32 Z = 0; Z < 4; ++Z) AddPiece(Structure.Index(X, 0, Z), Shafts, FTransform(FRotator::ZeroRotator, CellLocal(Structure.Index(X, 0, Z)) + FVector(-100, -146, 0), FVector(0.56, 0.56, 2.0)));
			AddPiece(Structure.Index(X, 0, 4), Trim, FTransform(FRotator::ZeroRotator, CellLocal(Structure.Index(X, 0, 4)) + FVector(-100, -140, -70), FVector(2.0, 0.9, 0.5)));
		}
	}

	static const struct { const TCHAR* Name; const char* Board; } ShopSigns[] = {
		{ TEXT("Noodle bar"), "NOODLES" }, { TEXT("Laundromat"), "WASH" }, { TEXT("Record shop"), "RECORDS" }, { TEXT("Arcade"), "ARCADE" },
		{ TEXT("Bakery"), "BAGELS" }, { TEXT("Library"), "BOOKS" }, { TEXT("Pizzeria"), "PIZZA" }, { TEXT("Deli"), "DELI" }, { TEXT("Borough Bank"), "BANK" } };
	for (const auto& One : ShopSigns)
	{
		if (!(Label == One.Name)) continue;
		for (const bool bSouth : { true, false }) Sign(One.Board, Look == ELook::Bank ? 5 : 1, bSouth, Look == ELook::Bank ? Trim : Stripe, Look == ELook::Bank ? Ironwork : Cream);
	}
	if (Lot.bBright)
	{
		static const char* Ads[] = { "HEROES", "PIZZA!", "BAGELS", "DANCE!", "SODA", "MOVIES" };
		static const FLinearColor Paper[] = { {0.9f, 0.05f, 0.25f}, {0.02f, 0.3f, 0.85f}, {0.98f, 0.65f, 0.02f}, {0.03f, 0.55f, 0.45f}, {0.45f, 0.08f, 0.7f}, {0.95f, 0.3f, 0.05f} };
		const FVector Outs[] = { FVector(Lot.Corner(), 0, 0), FVector(0, -1, 0), FVector(0, 1, 0) };
		for (int32 I = 0; I < 3; ++I)
		{
			// The first one short enough for this wall.
			const int32 Room = (Outs[I].Y != 0.0 ? Structure.NX : Structure.NY) - 1;
			int32 Pick = (I * 2 + (Lot.Place ? 1 : 0)) % 6;
			for (int32 Try = 0; Try < 6 && static_cast<int32>(FCStringAnsi::Strlen(Ads[Pick])) > Room; ++Try) Pick = (Pick + 1) % 6;
			Billboard(Ads[Pick], Outs[I], Layer(Paper[Pick], ELayer::Trim), Layer(FLinearColor(1.f, 0.97f, 0.88f), ELayer::Trim), Ironwork);
		}
	}
	Rooftop();
}

// Raised letters over the shopfront, on the side that faces the street.
void ARBBuilding::Sign(const char* Text, int32 Z, bool bSouth, UInstancedStaticMeshComponent* Board, UInstancedStaticMeshComponent* Letters)
{
	int32 Count = 0;
	while (Text[Count]) ++Count;
	constexpr double Dot = 13.0;
	const double Wide = (Count * 4 - 1) * Dot, Face = bSouth ? -1.0 : 1.0;
	const double Wall = Face * (Structure.NY * CellSize * 0.5), Up = Z * CellSize + 118.0;
	// Seen from the street, left to right runs against X on the south side.
	auto Put = [&](UInstancedStaticMeshComponent* Comp, double Along, double Proud, double High, const FVector& Size)
	{
		const double AtX = Along * Face;
		const int32 X = FMath::Clamp(static_cast<int32>((AtX + Structure.NX * CellSize * 0.5) / CellSize), 0, Structure.NX - 1);
		AddPiece(Structure.Index(X, bSouth ? 0 : Structure.NY - 1, Z), Comp, FTransform(FRotator::ZeroRotator, FVector(AtX, Wall + Face * Proud, High), Size / 100.0));
	};
	// The board is cut at the blocks behind it, so it breaks along with them.
	const int32 Cuts = FMath::Max(1, FMath::CeilToInt32(static_cast<float>((Wide + 40.0) / CellSize)));
	for (int32 I = 0; I < Cuts; ++I) Put(Board, ((I + 0.5) / Cuts - 0.5) * (Wide + 40.0), 20, Up, FVector((Wide + 40.0) / Cuts, 16, Dot * 7.0));
	for (int32 I = 0; I < Count; ++I) for (int32 Row = 0; Row < 5; ++Row) for (int32 Column = 0; Column < 3; ++Column)
	{
		if (RB::LetterDot(Text[I], Column, Row)) Put(Letters, (I * 4 + Column + 0.5) * Dot - Wide * 0.5, 32, Up + (2 - Row) * Dot, FVector(Dot, 10, Dot));
	}
}

// A wall-sized advert, one letter to a block.
void ARBBuilding::Billboard(const char* Text, const FVector& Out, UInstancedStaticMeshComponent* Board, UInstancedStaticMeshComponent* Letters, UInstancedStaticMeshComponent* Frame)
{
	int32 Count = 0;
	while (Text[Count]) ++Count;
	const bool bAcrossX = Out.Y != 0.0;
	const int32 Room = (bAcrossX ? Structure.NX : Structure.NY) - 1;
	Count = FMath::Min(Count, Room);
	// Left to right for someone looking at it.
	const FVector Right(Out.Y, -Out.X, 0);
	const double Edge = (bAcrossX ? Structure.NY : Structure.NX) * CellSize * 0.5;
	constexpr int32 From = 3, Rows = 3;
	for (int32 I = 0; I < Count; ++I) for (int32 Row = 0; Row < Rows; ++Row)
	{
		const double Along = (I + 0.5 - Count * 0.5) * CellSize;
		const FVector Flat = Right * Along + Out * (Edge - 50.0);
		const int32 X = FMath::Clamp(static_cast<int32>((Flat.X + Structure.NX * CellSize * 0.5) / CellSize), 0, Structure.NX - 1);
		const int32 Y = FMath::Clamp(static_cast<int32>((Flat.Y + Structure.NY * CellSize * 0.5) / CellSize), 0, Structure.NY - 1);
		const int32 Z = From + Row, Index = Structure.Index(X, Y, Z);
		if (!Structure.Cells[Index].Standing()) continue;
		auto Put = [&](UInstancedStaticMeshComponent* Comp, double Off, double Proud, double Up, double Wide, double Thick, double High)
		{
			const FVector At = Right * (Along + Off) + Out * (Edge + Proud) + FVector(0, 0, Up);
			AddPiece(Index, Comp, FTransform(FRotator::ZeroRotator, At, FVector(FMath::Abs(Right.X) * Wide + FMath::Abs(Out.X) * Thick, FMath::Abs(Right.Y) * Wide + FMath::Abs(Out.Y) * Thick, High) / 100.0));
		};
		const double Mid = (Z + 0.5) * CellSize;
		Put(Board, 0, 38, Mid, 200, 24, 200);
		if (Row == 0) Put(Frame, 0, 42, Mid - 96, 200, 34, 14);
		if (Row == Rows - 1) Put(Frame, 0, 42, Mid + 96, 200, 34, 14);
		if (I == 0) Put(Frame, -96, 42, Mid, 14, 34, 200);
		if (I == Count - 1) Put(Frame, 96, 42, Mid, 14, 34, 200);
		// The letter is taller than one block, so each block carries its own squares of it.
		constexpr double Dot = 54.0;
		for (int32 Line = 0; Line < 5; ++Line)
		{
			const double Up = (From + Rows * 0.5) * CellSize + (2 - Line) * 100.0;
			if (Up < Z * CellSize || Up >= (Z + 1) * CellSize) continue;
			for (int32 Column = 0; Column < 3; ++Column) if (RB::LetterDot(Text[I], Column, Line)) Put(Letters, (Column - 1) * Dot, 56, Up, Dot, 14, 100);
		}
	}
}

// Water towers, cooling units and vents, on the roof and on every terrace.
void ARBBuilding::Rooftop()
{
	using RBArt::EShape;
	const FLinearColor Timber(0.32f, 0.17f, 0.08f);
	UInstancedStaticMeshComponent* Tank = Layer(Timber, ELayer::Trim, EShape::Cylinder);
	UInstancedStaticMeshComponent* TankRoof = Layer(Timber * 0.55f, ELayer::Trim, EShape::Cone);
	UInstancedStaticMeshComponent* Metal = Layer(FLinearColor(0.5f, 0.53f, 0.55f), ELayer::Trim);
	UInstancedStaticMeshComponent* Dark = Layer(FLinearColor(0.05f, 0.055f, 0.065f), ELayer::Trim);
	const int32 Top = Structure.NZ - 1, LastX = Structure.SpanX(Top) - 2;
	auto Put = [&](UInstancedStaticMeshComponent* Comp, int32 Index, const FVector& Offset, const FVector& Size)
	{
		AddPiece(Index, Comp, FTransform(FRotator::ZeroRotator, CellLocal(Index) + FVector(0, 0, 100) + Offset, Size / 100.0));
	};
	const bool bWater = Lot.Look == RB::ELook::Brick || Lot.Look == RB::ELook::Loft || (Lot.Look == RB::ELook::Deco && Lot.Place == 0);
	if (bWater)
	{
		const int32 Under = Structure.Index(LastX, 1, Top);
		for (const double SX : { -62.0, 62.0 }) for (const double SY : { -62.0, 62.0 }) Put(Dark, Under, FVector(SX, SY, 110), FVector(12, 12, 220));
		Put(Dark, Under, FVector(0, 0, 214), FVector(176, 176, 12));
		Put(Tank, Under, FVector(0, 0, 320), FVector(190, 190, 200));
		for (const double Hoop : { 250.0, 320.0, 390.0 }) Put(Tank, Under, FVector(0, 0, Hoop), FVector(196, 196, 8));
		Put(TankRoof, Under, FVector(0, 0, 458), FVector(214, 214, 80));
	}
	if (Lot.Look == RB::ELook::Deco)
	{
		// A stepped crown and a mast on the tallest part, over the far end of the roof.
		UInstancedStaticMeshComponent* Crown = Layer(FMath::Lerp(Color, FLinearColor(0.95f, 0.9f, 0.8f), 0.3f), ELayer::Trim);
		const int32 Under = Structure.Index(LastX, Structure.SpanY(Top) - 2, Top);
		Put(Crown, Under, FVector(0, 0, 70), FVector(200, 200, 140));
		Put(Crown, Under, FVector(0, 0, 190), FVector(140, 140, 100));
		Put(Crown, Under, FVector(0, 0, 280), FVector(80, 80, 80));
		Put(Metal, Under, FVector(0, 0, 480), FVector(12, 12, 320));
	}
	const FVector Clear = FVector(Structure.NX, Structure.NY, 0) * 0.5;
	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		if (Structure.Cells[I].Kind != RB::ECell::Slab) continue;
		const int32 X = I % Structure.NX, Y = (I / Structure.NX) % Structure.NY, Z = I / (Structure.NX * Structure.NY);
		if (!Structure.IsTop(X, Y, Z)) continue;
		// The middle of the roof stays open for people to land and stand on.
		if (FMath::Abs(X - Clear.X) < 1.9 && FMath::Abs(Y - Clear.Y) < 1.9) continue;
		if (Z == Top && ((X == LastX && Y == 1) || (X == LastX && Y == Structure.SpanY(Top) - 2))) continue;
		const int32 Pick = (X * 5 + Y * 3 + Z + Lot.BX + Lot.BY * 2 + Lot.Place) % 6;
		if (Pick == 0)
		{
			Put(Metal, I, FVector(0, 0, 46), FVector(130, 110, 80));
			Put(Dark, I, FVector(0, 0, 88), FVector(90, 90, 6));
			Put(Dark, I, FVector(0, -56, 46), FVector(100, 4, 44));
		}
		else if (Pick == 2)
		{
			Put(Metal, I, FVector(30, 20, 40), FVector(26, 26, 80));
			Put(Metal, I, FVector(30, 20, 84), FVector(44, 44, 12));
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
	UInstancedStaticMeshComponent* Wood = Layer(FLinearColor(0.5f, 0.27f, 0.1f), ELayer::InsideSolid);
	UInstancedStaticMeshComponent* Cloth = Layer(FLinearColor(0.62f, 0.09f, 0.1f), ELayer::InsideSolid);
	UInstancedStaticMeshComponent* Pale = Layer(FLinearColor(0.85f, 0.83f, 0.76f), ELayer::InsideSolid);
	UInstancedStaticMeshComponent* Dark = Layer(FLinearColor(0.09f, 0.09f, 0.13f), ELayer::InsideSolid);
	UInstancedStaticMeshComponent* Bright = Layer(FLinearColor(0.12f, 0.65f, 0.8f), ELayer::Inside);
	UInstancedStaticMeshComponent* Gold = Layer(FLinearColor(0.95f, 0.62f, 0.08f), ELayer::Inside);
	UInstancedStaticMeshComponent* Boards = Layer(FLinearColor(0.42f, 0.24f, 0.12f), ELayer::Inside);
	UInstancedStaticMeshComponent* Partition = Layer(FLinearColor(0.72f, 0.6f, 0.42f), ELayer::InsideSolid);

	enum class ERoom : uint8 { Cafe, Laundry, Shelves, Arcade, Bank, Home, Office };
	ERoom Shop = ERoom::Home;
	if (Label == TEXT("Noodle bar") || Label == TEXT("Bakery") || Label == TEXT("Pizzeria") || Label == TEXT("Deli")) Shop = ERoom::Cafe;
	else if (Label == TEXT("Laundromat")) Shop = ERoom::Laundry;
	else if (Label == TEXT("Record shop") || Label == TEXT("Library")) Shop = ERoom::Shelves;
	else if (Label == TEXT("Arcade")) Shop = ERoom::Arcade;
	else if (Label == TEXT("Borough Bank")) Shop = ERoom::Bank;

	for (int32 I = 0; I < Pieces.Num(); ++I)
	{
		if (Structure.Cells[I].Kind != RB::ECell::Room) continue;
		const int32 X = I % Structure.NX, Y = (I / Structure.NX) % Structure.NY, Z = I / (Structure.NX * Structure.NY);
		const int32 EndX = Structure.SpanX(Z), EndY = Structure.SpanY(Z);
		const RB::FRooms Rooms{ EndX, EndY };
		const FVector Floor = CellLocal(I) - FVector(0, 0, 100);
		// Everything is placed by its middle, except that Up is measured from the floor to its underside.
		auto Add = [&](UInstancedStaticMeshComponent* Comp, double AtX, double AtY, double Up, double SizeX, double SizeY, double High)
		{
			AddPiece(I, Comp, FTransform(FRotator::ZeroRotator, Floor + FVector(AtX, AtY, Up + High * 0.5), FVector(SizeX, SizeY, High) / 100.0));
		};
		if (Rooms.HasWall(X, Y))
		{
			// Runs on past the last cell to meet the outer wall.
			const double Low = Y == 1 ? -256 : -100, High = Y == EndY - 2 ? 256 : 100;
			Add(Partition, -100, (Low + High) * 0.5, 0, 12, High - Low, 358);
		}

		const ERoom Room = Z == 0 ? Shop : Z % 4 == 2 ? ERoom::Home : ERoom::Office;
		const int32 Pick = (X * 7 + Y * 13 + Z * 5 + Structure.NX) % 4;
		// The strip along the outer wall is always free for shelves and cabinets, even beside a walkway.
		if (X == EndX - 2)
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
			if (Y == 1 || X == EndX - 3) { Add(Pale, 10, 0, 4, 150, 150, 210); Add(Dark, 10, 78, 40, 90, 8, 130); Add(Gold, 10, 84, 96, 26, 8, 26); }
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
		Lamp->SetRelativeLocation(FVector(0, 0, Z * CellSize + 215));
		Lamp->SetIntensityUnits(ELightUnits::Candelas);
		Lamp->SetIntensity(34.f);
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

bool ARBBuilding::IsShell(const UPrimitiveComponent* Part) { return Part && Part->CastShadow && Cast<ARBBuilding>(Part->GetOwner()); }

bool ARBBuilding::IsInside(const FVector& At) const
{
	const FVector Local = At - GetActorLocation();
	const double X = Local.X / CellSize + Structure.NX * 0.5, Y = Local.Y / CellSize + Structure.NY * 0.5, Z = Local.Z / CellSize;
	// Out on a terrace is outside.
	return !bDown && X > 0.0 && Y > 0.0 && Z > 0.0 && Structure.Within(static_cast<int32>(X), static_cast<int32>(Y), static_cast<int32>(Z));
}

bool ARBBuilding::Covers(const FVector& At) const
{
	const FVector Local = At - GetActorLocation();
	return !bDown && FMath::Abs(Local.X) < Structure.NX * CellSize * 0.5 && FMath::Abs(Local.Y) < Structure.NY * CellSize * 0.5;
}

bool ARBBuilding::IsCrossed(const FVector& From, const FVector& To) const
{
	const FVector Half(Structure.NX * CellSize * 0.5, Structure.NY * CellSize * 0.5, Height() * 0.5);
	const FVector Middle = GetActorLocation() + FVector(0, 0, Half.Z);
	if (bDown || !FMath::LineBoxIntersection(FBox(Middle - Half, Middle + Half), From, To, To - From)) return false;
	const int32 Steps = FMath::CeilToInt32(FVector::Dist(From, To) / 40.0);
	for (int32 I = 1; I <= Steps; ++I) if (IsInside(FMath::Lerp(From, To, static_cast<double>(I) / Steps))) return true;
	return false;
}

FVector ARBBuilding::StandClear(const FVector& At, double Room) const
{
	const FVector Local = At - GetActorLocation() + FVector(Structure.NX * CellSize * 0.5, Structure.NY * CellSize * 0.5, 0);
	const int32 Row = FMath::FloorToInt32(Local.Z / CellSize);
	if (bDown || Row < 0 || Row >= Structure.NZ) return FVector::ZeroVector;
	FVector Move = FVector::ZeroVector;
	RB::StandClear(Local.X, Local.Y, Structure.SpanX(Row) * CellSize, Structure.SpanY(Row) * CellSize, Room, Move.X, Move.Y);
	return Move;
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
			Falls.Add({ I, Push + (Mid - Local).GetSafeNormal() * 350.0 + FVector(0, 0, 150), false });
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

void ARBBuilding::CarryOutFalls()
{
	if (NextFall >= Falls.Num()) return;
	const double Until = FPlatformTime::Seconds() + 0.003;
	while (NextFall < Falls.Num() && FPlatformTime::Seconds() < Until)
	{
		const FFall Fall = Falls[NextFall++];
		Break(Fall.Cell, Fall.Velocity, Fall.bPlain);
	}
	if (NextFall < Falls.Num()) return;
	Falls.Reset();
	NextFall = 0;
	if (!bDown) return;
	// Nothing is left to draw or bump into.
	for (const auto& One : Paints) if (One.Key.IsValid()) One.Key->DestroyComponent();
	Paints.Empty();
}

void ARBBuilding::StartSlump(const TArray<int32>& Cells)
{
	TMap<UInstancedStaticMeshComponent*, TArray<FTransform>> Moving;
	double Low = 1.0e9, High = 0.0;
	for (const int32 Cell : Cells)
	{
		Low = FMath::Min(Low, CellLocal(Cell).Z - CellSize * 0.5);
		High = FMath::Max(High, CellLocal(Cell).Z + CellSize * 0.5);
		for (const FPiece& Piece : Pieces[Cell])
		{
			UInstancedStaticMeshComponent* Comp = Piece.Comp.Get();
			if (!Comp) continue;
			Moving.FindOrAdd(Comp).Add(Piece.Local);
			Comp->UpdateInstanceTransform(Piece.Instance, FTransform(FVector(0, 0, -50000)), false, true, true);
		}
		Pieces[Cell].Empty();
	}
	if (Moving.Num() == 0) return;

	FSlump& Slump = Slumps.AddDefaulted_GetRef();
	const FVector Foot(0, 0, Low);
	Slump.Pivot = RBArt::Pivot(this, GetRootComponent(), Foot);
	Slump.Axis = Lean.IsNearlyZero() ? FVector::ForwardVector : FVector::CrossProduct(FVector::UpVector, Lean).GetSafeNormal();
	Slump.Tall = High;
	for (const auto& One : Moving)
	{
		// The same look, but nothing bumps into it.
		UInstancedStaticMeshComponent* Copy = NewObject<UInstancedStaticMeshComponent>(this);
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetupAttachment(Slump.Pivot.Get());
		Copy->SetRelativeLocation(-Foot);
		Copy->SetStaticMesh(One.Key->GetStaticMesh());
		Copy->SetMaterial(0, One.Key->GetMaterial(0));
		Copy->SetCollisionProfileName(TEXT("NoCollision"));
		Copy->SetCastShadow(One.Key->CastShadow);
		Copy->RegisterComponent();
		Copy->AddInstances(One.Value, false);
		Slump.Parts.Add(Copy);
	}
}

void ARBBuilding::CarryOnSlumps(float DeltaSeconds)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	for (int32 I = Slumps.Num() - 1; I >= 0; --I)
	{
		FSlump& Slump = Slumps[I];
		Slump.Age += DeltaSeconds;
		const double Fallen = 400.0 * Slump.Age * Slump.Age;
		USceneComponent* Pivot = Slump.Pivot.Get();
		if (!Pivot || Fallen > Slump.Tall + 300.0)
		{
			for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& Part : Slump.Parts) if (Part.IsValid()) Part->DestroyComponent();
			if (Pivot) Pivot->DestroyComponent();
			Slumps.RemoveAt(I);
			continue;
		}
		const double Foot = Pivot->GetRelativeLocation().Z + Slump.LastFallen;
		Pivot->SetRelativeLocationAndRotation(FVector(0, 0, Foot - Fallen), FQuat(Slump.Axis, FMath::DegreesToRadians(FMath::Min(13.0, 7.0 * Slump.Age * Slump.Age))));
		Slump.LastFallen = Fallen;
		Slump.PuffIn -= DeltaSeconds;
		if (!Fx || Slump.PuffIn > 0.f || Fallen < 60.0) continue;
		// It grinds itself to pieces where it meets the street.
		Slump.PuffIn = 0.07f;
		const FVector Half = HalfSize();
		const bool bAlongX = FMath::RandBool();
		const double Way = FMath::RandBool() ? 1.0 : -1.0;
		const FVector Out = bAlongX ? FVector(0, Way, 0) : FVector(Way, 0, 0);
		const FVector Edge = GetActorLocation() + Out * (bAlongX ? Half.Y : Half.X) + FVector(bAlongX ? FMath::FRandRange(-1.0, 1.0) * Half.X : 0.0, bAlongX ? 0.0 : FMath::FRandRange(-1.0, 1.0) * Half.Y, 130.0);
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)) + 90.0;
		Fx->Shatter(RBArt::EBlock::Window, FTransform(FRotator(0, Yaw, 0), Edge), Color, Out * FMath::FRandRange(150.0, 420.0) + FVector(0, 0, 200));
		Fx->Dust(Edge, FMath::FRandRange(260.f, 480.f));
	}
}

void ARBBuilding::Break(int32 Cell, const FVector& Velocity, bool bPlain)
{
	ARBWorldFx* Fx = ARBWorldFx::Get(GetWorld());
	for (const FPiece& Piece : Pieces[Cell])
	{
		// Instances are parked far below the city instead of removed, so the other instance numbers stay valid.
		if (Piece.Comp.IsValid()) Piece.Comp->UpdateInstanceTransform(Piece.Instance, FTransform(FVector(0, 0, -50000)), false, true, true);
	}
	if (Fx && bPlain)
	{
		if (FMath::RandRange(0, 5) == 0) Fx->Dust(GetActorLocation() + CellLocal(Cell), FMath::FRandRange(160.f, 320.f));
	}
	else if (Fx)
	{
		// The rules have already emptied this cell, so its part of the building is read from where it sits.
		const int32 X = Cell % Structure.NX, Y = (Cell / Structure.NX) % Structure.NY, Z = Cell / (Structure.NX * Structure.NY);
		FVector Out = Outward(X, Y, Z);
		const bool bEdgeX = Out.X != 0.0, bEdgeY = Out.Y != 0.0;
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
	CarryOutFalls();
	CarryOnSlumps(DeltaSeconds);
	if (SettleIn < 0.f) return;
	SettleIn -= DeltaSeconds;
	if (SettleIn > 0.f) return;

	const std::vector<int> Falling = Structure.Settle();
	SettleIn = Falling.empty() ? -1.f : 0.25f;
	// The rubble pool holds what about a hundred and twenty blocks break into. Past that, new pieces would only take the place of others still in the air.
	const int32 Every = 1 + static_cast<int32>(Falling.size()) / 80;
	int32 Turn = 0;
	TArray<int32> Mass;
	for (int32 Cell : Falling)
	{
		// A full collapse topples: the higher the block, the faster it leans out. Otherwise stacked blocks could stay standing.
		const FVector Topple = Structure.bCollapsed ? Lean * (60.0 + CellLocal(Cell).Z * 0.32) : FVector::ZeroVector;
		const float Scatter = Structure.bCollapsed ? 200.f : 80.f;
		const bool bPlain = Turn++ % Every != 0;
		const int32 X = Cell % Structure.NX, Y = (Cell / Structure.NX) % Structure.NY, Z = Cell / (Structure.NX * Structure.NY);
		// Rooms and stairs are out of sight behind the walls, so they can go a few at a time.
		const bool bOutside = !Outward(X, Y, Z).IsZero() || (Z % 2 == 1 && !RB::FRooms::IsStair(X, Y));
		if (bPlain && bOutside) { Mass.Add(Cell); continue; }
		Falls.Add({ Cell, Topple + FVector(FMath::FRandRange(-Scatter, Scatter), FMath::FRandRange(-Scatter, Scatter), -120.f), bPlain });
	}
	if (Mass.Num() > 0) StartSlump(Mass);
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
