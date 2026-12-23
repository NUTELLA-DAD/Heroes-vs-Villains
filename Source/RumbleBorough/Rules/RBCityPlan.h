#pragma once

// The city plan, after Manhattan: avenues far apart, streets close together, and long blocks between them with the
// buildings standing shoulder to shoulder. No engine dependency, so it is tested in Tests/city_test.cpp.

#include <algorithm>
#include <cstdint>
#include <vector>
#include "RBTraffic.h"

namespace RB
{
constexpr int BlocksX = 4, BlocksY = 4;
constexpr double BlockX = PitchX - 2.0 * HalfAvenue, BlockY = PitchY - 2.0 * HalfStreet; // kerb to kerb
constexpr double HalfX = PitchX * GridHalf, HalfY = PitchY * GridHalf;                   // to the outermost roads
constexpr double Shore = HalfX + HalfAvenue + 620.0;                                     // the water's edge, east and west
constexpr double CellWide = 200.0;                                                       // a building block
constexpr double PartyGap = 20.0;                                                        // between neighbours

inline double BlockMidX(int X) { return (X - (BlocksX - 1) * 0.5) * PitchX; }
inline double BlockMidY(int Y) { return (Y - (BlocksY - 1) * 0.5) * PitchY; }
// The park takes two blocks, with a road through the middle.
inline bool IsPark(int X, int Y) { return X == 1 && Y >= 2; }
inline bool IsBright(int X, int Y) { return X == 2 && Y == 2; } // billboards

enum class ELook : uint8_t { Brownstone, Brick, Loft, Deco, Glass, Bank };

struct FLot
{
	double X = 0.0, Y = 0.0; // the middle
	int NX = 6, NY = 8, Stories = 4;
	int StepStory = 0, StepX = 0, StepY = 0; // where it steps back, and by how many cells on the far sides
	int Low = 0, High = 0;                   // how many stories the neighbour on either side covers
	ELook Look = ELook::Brick;
	int BX = 0, BY = 0, Place = 0;
	bool bBright = false;

	// Which avenue it stands on: -1 west, 1 east, 0 none.
	int Corner() const { return Place - 1; }
};

// Rand(A, B) gives a whole number from A to B.
template <class TRand>
std::vector<FLot> PlanCity(TRand&& Rand)
{
	static const int Widths[6][3] = { { 6, 6, 6 }, { 5, 7, 6 }, { 6, 7, 5 }, { 7, 5, 6 }, { 6, 5, 7 }, { 7, 6, 5 } };
	std::vector<FLot> Lots;
	for (int BX = 0; BX < BlocksX; ++BX)
		for (int BY = 0; BY < BlocksY; ++BY)
		{
			if (IsPark(BX, BY)) continue;
			const int* Row = Widths[Rand(0, 5)];
			int Wide[3] = { Row[0], Row[1], Row[2] };
			const bool bBank = BX == 2 && BY == 1;
			if (bBank) { Wide[0] = 5; Wide[1] = 8; Wide[2] = 5; }
			// Midtown is the two lower rows and the billboard corner; the rest is quieter.
			const bool bMidtown = BY <= 1 || IsBright(BX, BY);
			double Left = BlockMidX(BX) - ((Wide[0] + Wide[1] + Wide[2]) * CellWide + 2.0 * PartyGap) * 0.5;
			const size_t First = Lots.size();
			for (int Place = 0; Place < 3; ++Place)
			{
				FLot Lot;
				Lot.BX = BX; Lot.BY = BY; Lot.Place = Place;
				Lot.NX = Wide[Place];
				Lot.X = Left + Lot.NX * CellWide * 0.5;
				Lot.Y = BlockMidY(BY);
				Left += Lot.NX * CellWide + PartyGap;
				const bool bCorner = Place != 1;
				Lot.Stories = bMidtown ? (bCorner ? Rand(6, 9) : Rand(4, 6)) : (bCorner ? Rand(5, 7) : Rand(3, 4));
				if (Lot.Stories >= 7)
				{
					// Towers step back on the way up.
					Lot.Look = Rand(0, 3) == 0 ? ELook::Glass : ELook::Deco;
					Lot.StepStory = Lot.Stories - Rand(2, 3);
					Lot.StepY = Rand(2, 3);
					Lot.StepX = Place == 2 && Lot.NX >= 7 ? 2 : 0;
				}
				else if (Lot.Stories <= 4) Lot.Look = ELook::Brownstone;
				else Lot.Look = Rand(0, 2) == 0 ? ELook::Loft : ELook::Brick;
				Lot.bBright = IsBright(BX, BY) && bCorner;
				if (bBank && Place == 1) { Lot.Look = ELook::Bank; Lot.Stories = 3; }
				Lots.push_back(Lot);
			}
			// A side wall is only bare as far up as the lower part next door reaches.
			for (int Place = 0; Place < 3; ++Place)
			{
				auto Reach = [&](const FLot& Next, bool bItsHighSide) { return Next.StepStory > 0 && (Next.StepY > 0 || (bItsHighSide && Next.StepX > 0)) ? Next.StepStory : Next.Stories; };
				FLot& Lot = Lots[First + size_t(Place)];
				if (Place > 0) Lot.Low = Reach(Lots[First + size_t(Place) - 1], true);
				if (Place < 2) Lot.High = Reach(Lots[First + size_t(Place) + 1], false);
			}
		}
	return Lots;
}

// ---------- Finding the way on foot ----------
constexpr double RowHalfX = 1820.0, RowHalfY = 800.0; // the row of buildings on a block, from its middle

struct FRow { double X = 0.0, Y = 0.0; };

inline bool InRow(const FRow& Row, const FPlace& At, double Room) { return std::fabs(At.X - Row.X) < RowHalfX + Room && std::fabs(At.Y - Row.Y) < RowHalfY + Room; }

// Whether a straight walk is cut off by a row of buildings. Hit is how far along the walk it starts, from 0 to 1.
inline bool Cuts(const FRow& Row, const FPlace& A, const FPlace& B, double& Hit)
{
	double In = 0.0, Out = 1.0;
	const double From[2] = { A.X - Row.X, A.Y - Row.Y }, Go[2] = { B.X - A.X, B.Y - A.Y }, Half[2] = { RowHalfX, RowHalfY };
	for (int I = 0; I < 2; ++I)
	{
		if (std::fabs(Go[I]) < 1e-6) { if (std::fabs(From[I]) >= Half[I]) return false; continue; }
		const double T0 = (-Half[I] - From[I]) / Go[I], T1 = (Half[I] - From[I]) / Go[I];
		In = std::max(In, std::min(T0, T1));
		Out = std::min(Out, std::max(T0, T1));
	}
	Hit = In;
	return In < Out;
}

// Where to head for next to get from A to B: B itself, or the corner of the row of buildings that is in the way.
// Someone who is inside, or wants to be, goes straight there.
inline FPlace WayRound(const FPlace& A, const FPlace& B, int Depth = 0)
{
	const FRow* Block = nullptr;
	FRow Rows[BlocksX * BlocksY];
	double First = 2.0;
	int Count = 0;
	for (int X = 0; X < BlocksX; ++X) for (int Y = 0; Y < BlocksY; ++Y)
	{
		if (IsPark(X, Y)) continue;
		FRow& Row = Rows[Count++];
		Row = { BlockMidX(X), BlockMidY(Y) };
		if (InRow(Row, A, 0.0) || InRow(Row, B, 0.0)) continue;
		double Hit = 0.0;
		if (Cuts(Row, A, B, Hit) && Hit < First) { First = Hit; Block = &Row; }
	}
	if (!Block) return B;
	FPlace Best = B;
	double Least = 1e12;
	for (const double SX : { -1.0, 1.0 }) for (const double SY : { -1.0, 1.0 })
	{
		const FPlace Corner{ Block->X + SX * (RowHalfX + 130.0), Block->Y + SY * (RowHalfY + 130.0) };
		double Hit = 0.0;
		if (Cuts(*Block, A, Corner, Hit)) continue;
		const double Near = std::hypot(Corner.X - A.X, Corner.Y - A.Y);
		if (Near < 60.0) continue; // already there: on to the next
		// Going on from a corner on the wrong side costs another walk along the wall.
		const double Rest = std::hypot(B.X - Corner.X, B.Y - Corner.Y) + (Cuts(*Block, Corner, B, Hit) ? 2.0 * RowHalfY : 0.0);
		if (Near + Rest < Least) { Least = Near + Rest; Best = Corner; }
	}
	// Another block may stand between here and that corner.
	return Depth < 3 && (Best.X != B.X || Best.Y != B.Y) ? WayRound(A, Best, Depth + 1) : Best;
}
}
