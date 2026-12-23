// Game rules with no engine dependency, so they can be unit tested outside Unreal.
// Units are centimetres, seconds and kilograms-as-a-ratio (1.0 = an average person).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <utility>
#include <vector>
#include "RBRooms.h"

namespace RB
{
constexpr float StoryHeight = 400.f;

// ---------- Height-scaled slams ----------
struct FSlam
{
	float Multiplier;
	float Power;
	float Radius;
};

// Every story fallen adds one full helping of the base power. Two stories = 3x a standing slam.
inline FSlam SlamFromFall(float BasePower, float MassRatio, float FallHeight)
{
	const float Multiplier = std::min(8.f, 1.f + std::max(0.f, FallHeight) / StoryHeight);
	return { Multiplier, BasePower * Multiplier, 250.f * std::sqrt(Multiplier) * std::cbrt(std::max(0.1f, MassRatio)) };
}

// ---------- Broken ground ----------
struct FCrater
{
	float Radius; // to the rim; 0 means the ground holds
	bool bPit;    // a pit ringed with heaved-up slabs, or only surface cracks
	int Chunks;   // loose pieces of road thrown up
	float Fling;  // how big and fast those pieces are
};

inline FCrater CraterFrom(float Power, float BlastRadius)
{
	if (Power < 130.f) return { 0.f, false, 0, 0.f };
	const bool bPit = Power >= 230.f;
	return { BlastRadius * (bPit ? 0.42f : 0.55f), bPit, std::min(26, std::max(4, int(Power / 45.f))), std::min(1.5f, 0.55f + Power / 900.f) };
}

// ---------- Swinging a teammate on their own line ----------
struct FSwing
{
	float Angle = 0.f;
	float Omega = 2.5f; // rad/s
	float Turned = 0.f;

	void Step(float Dt, float Strength)
	{
		Omega = std::min(11.f, Omega + Strength * Dt);
		Angle += Omega * Dt;
		Turned += Omega * Dt;
	}
	// Hitting something mid-swing costs speed but does not end the swing.
	void Scrub() { Omega = std::max(2.f, Omega * 0.8f); }
	float ReleaseSpeed(float LineLength) const { return std::min(7500.f, Omega * LineLength); }
};

// ---------- Beams bouncing off mirrors ----------
constexpr int MaxBeamBounces = 6;
inline float BouncedBeamPower(float Power) { return Power * 1.35f; }

// ---------- Buildings ----------
// Room is furniture and inside walls: it stands on the floor below and holds nothing up.
enum class ECell : uint8_t { Empty, Wall, Column, Slab, Stair, Room };

class FStructure
{
public:
	struct FCell
	{
		ECell Kind = ECell::Empty;
		float Hp = 0.f;
		float MaxHp = 0.f;
		bool Standing() const { return Kind != ECell::Empty; }
		bool Bears() const { return Standing() && Kind != ECell::Room; }
	};

	int NX = 0, NY = 0, NZ = 0;
	// From this level up the building is narrower: it steps back from the far sides and leaves a terrace. The stairs' corner goes all the way up.
	int StepZ = 0, StepX = 0, StepY = 0;
	std::vector<FCell> Cells;
	int StartCount = 0;
	int StandingCount = 0;
	bool bCollapsed = false;

	int Index(int X, int Y, int Z) const { return X + NX * (Y + NY * Z); }
	bool Inside(int X, int Y, int Z) const { return X >= 0 && Y >= 0 && Z >= 0 && X < NX && Y < NY && Z < NZ; }
	int SpanX(int Z) const { return Z >= StepZ ? NX - StepX : NX; }
	int SpanY(int Z) const { return Z >= StepZ ? NY - StepY : NY; }
	bool Within(int X, int Y, int Z) const { return Inside(X, Y, Z) && X < SpanX(Z) && Y < SpanY(Z); }
	// Open to the sky, whether it is the roof or a terrace.
	bool IsTop(int X, int Y, int Z) const { return Within(X, Y, Z) && !Within(X, Y, Z + 1); }
	float Integrity() const { return StartCount ? float(StandingCount) / float(StartCount) : 0.f; }

	// A hollow shell with a floor slab at the top of each story. A story is two cells tall.
	void Build(int InX, int InY, int Stories, float Toughness, int StepStory = 0, int InStepX = 0, int InStepY = 0)
	{
		NX = InX; NY = InY; NZ = Stories * 2;
		const bool bStep = StepStory > 0 && StepStory < Stories;
		StepZ = bStep ? StepStory * 2 : NZ; StepX = bStep ? InStepX : 0; StepY = bStep ? InStepY : 0;
		Cells.assign(size_t(NX * NY * NZ), FCell());
		for (int Z = 0; Z < NZ; ++Z)
			for (int Y = 0; Y < NY; ++Y)
				for (int X = 0; X < NX; ++X)
				{
					if (!Within(X, Y, Z)) continue;
					const bool bEdgeX = X == 0 || X == SpanX(Z) - 1;
					const bool bEdgeY = Y == 0 || Y == SpanY(Z) - 1;
					FCell& Cell = Cells[size_t(Index(X, Y, Z))];
					if (bEdgeX && bEdgeY) { Cell.Kind = ECell::Column; Cell.MaxHp = 220.f; }
					else if (bEdgeX || bEdgeY) { Cell.Kind = ECell::Wall; Cell.MaxHp = 100.f; }
					else if (Z % 2 == 1) { Cell.Kind = ECell::Slab; Cell.MaxHp = 70.f; }
					Cell.MaxHp *= Toughness;
					Cell.Hp = Cell.MaxHp;
				}
		StartBearing.assign(size_t(NZ), 0.f);
		for (int Z = 0; Z < NZ; ++Z) StartBearing[size_t(Z)] = Bearing(Z);
		StartCount = StandingCount = int(std::count_if(Cells.begin(), Cells.end(), [](const FCell& C) { return C.Bears(); }));
		bCollapsed = false;
	}

	// Stairs from the street to the roof, and something in every room. Call straight after Build.
	void Furnish(float Toughness)
	{
		for (int Z = 0; Z < NZ; ++Z)
			for (int Y = 1; Y < SpanY(Z) - 1; ++Y)
				for (int X = 1; X < SpanX(Z) - 1; ++X)
				{
					FCell& Cell = Cells[size_t(Index(X, Y, Z))];
					if (FRooms::IsStair(X, Y)) Cell = { ECell::Stair, 80.f * Toughness, 80.f * Toughness };
					else if (Z % 2 == 0) Cell = { ECell::Room, 30.f * Toughness, 30.f * Toughness };
				}
		StartCount = StandingCount = int(std::count_if(Cells.begin(), Cells.end(), [](const FCell& C) { return C.Bears(); }));
	}

	// Returns true if this hit broke the cell.
	bool Hit(int CellIndex, float Damage)
	{
		FCell& Cell = Cells[size_t(CellIndex)];
		if (!Cell.Standing()) return false;
		Cell.Hp -= Damage;
		if (Cell.Hp > 0.f) return false;
		Remove(CellIndex);
		return true;
	}

	// Removes and returns every cell that can no longer stay up. Call until it returns nothing.
	std::vector<int> Settle()
	{
		std::vector<int> Falling;
		if (StandingCount == 0) return Falling;

		if (Integrity() < 0.55f)
		{
			bCollapsed = true;
			TakeAbove(0, Falling);
			return Falling;
		}
		// A story that has lost most of its walls and columns pancakes everything above it.
		for (int Z = 0; Z < NZ - 1; ++Z)
			if (Bearing(Z) < 0.45f * StartBearing[size_t(Z)])
			{
				TakeAbove(Z + 1, Falling);
				if (!Falling.empty()) return Falling;
			}

		const std::vector<int> Strain = SupportStrain();
		for (int I = 0; I < int(Cells.size()); ++I)
			if (Cells[size_t(I)].Standing() && Strain[size_t(I)] > MaxStrain) Falling.push_back(I);
		for (int I : Falling) Remove(I);
		return Falling;
	}

private:
	static constexpr int MaxStrain = 4;
	std::vector<float> StartBearing;

	void Remove(int I)
	{
		if (Cells[size_t(I)].Bears()) --StandingCount;
		Cells[size_t(I)].Kind = ECell::Empty;
	}

	void TakeAbove(int FromZ, std::vector<int>& Out)
	{
		for (int I = FromZ * NX * NY; I < int(Cells.size()); ++I)
			if (Cells[size_t(I)].Standing()) { Out.push_back(I); Remove(I); }
	}

	float Bearing(int Z) const
	{
		float Sum = 0.f;
		for (int I = Z * NX * NY; I < (Z + 1) * NX * NY; ++I)
		{
			if (Cells[size_t(I)].Kind == ECell::Column) Sum += 3.f;
			else if (Cells[size_t(I)].Kind == ECell::Wall) Sum += 1.f;
		}
		return Sum;
	}

	// Cheapest path to the ground: resting on something is free, hanging sideways costs 1, hanging from above costs 2.
	std::vector<int> SupportStrain() const
	{
		std::vector<int> Best(Cells.size(), 1 << 20);
		using FNode = std::pair<int, int>;
		std::priority_queue<FNode, std::vector<FNode>, std::greater<FNode>> Open;
		for (int I = 0; I < NX * NY; ++I)
			if (Cells[size_t(I)].Standing()) { Best[size_t(I)] = 0; Open.push({ 0, I }); }
		static const int Steps[6][4] = { {0,0,1,0}, {1,0,0,1}, {-1,0,0,1}, {0,1,0,1}, {0,-1,0,1}, {0,0,-1,2} };
		while (!Open.empty())
		{
			const FNode Node = Open.top();
			Open.pop();
			if (Node.first > Best[size_t(Node.second)]) continue;
			if (!Cells[size_t(Node.second)].Bears()) continue;
			const int X = Node.second % NX, Y = (Node.second / NX) % NY, Z = Node.second / (NX * NY);
			for (const int* S : Steps)
			{
				if (!Inside(X + S[0], Y + S[1], Z + S[2])) continue;
				const int Next = Index(X + S[0], Y + S[1], Z + S[2]);
				// Furniture only ever stands on what is under it.
				if (Cells[size_t(Next)].Kind == ECell::Room && S[2] != 1) continue;
				const int Cost = Node.first + S[3];
				if (Cells[size_t(Next)].Standing() && Cost < Best[size_t(Next)]) { Best[size_t(Next)] = Cost; Open.push({ Cost, Next }); }
			}
		}
		return Best;
	}
};
}
