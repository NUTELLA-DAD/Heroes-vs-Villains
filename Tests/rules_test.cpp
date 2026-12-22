// Build and run without Unreal:  g++ -std=c++17 -Wall -Wextra -Wshadow rules_test.cpp -o rules_test && ./rules_test
#include "../Source/RumbleBorough/Rules/RBRules.h"
#include <cstdio>
#include <random>
#include <set>

static int Failures = 0;
#define EXPECT(Cond) do { if (!(Cond)) { ++Failures; std::printf("FAIL line %d: %s\n", __LINE__, #Cond); } } while (0)

static void SettleFully(RB::FStructure& S) { while (!S.Settle().empty()) {} }

// Independent check: everything standing must be connected to the ground.
static bool AnythingFloats(const RB::FStructure& S)
{
	std::set<int> Seen; std::vector<int> Stack;
	for (int I = 0; I < S.NX * S.NY; ++I) if (S.Cells[I].Standing()) { Seen.insert(I); Stack.push_back(I); }
	while (!Stack.empty())
	{
		int I = Stack.back(); Stack.pop_back();
		int X = I % S.NX, Y = (I / S.NX) % S.NY, Z = I / (S.NX * S.NY);
		int D[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
		for (auto& V : D) if (S.Inside(X+V[0], Y+V[1], Z+V[2]))
		{
			int J = S.Index(X+V[0], Y+V[1], Z+V[2]);
			if (S.Cells[J].Standing() && Seen.insert(J).second) Stack.push_back(J);
		}
	}
	return int(Seen.size()) != S.StandingCount;
}

int main()
{
	// Height makes slams hit harder and wider.
	auto Ground = RB::SlamFromFall(150, 3, 0), Two = RB::SlamFromFall(150, 3, 800), Six = RB::SlamFromFall(150, 3, 2400);
	EXPECT(Ground.Power == 150); EXPECT(Two.Power == 450); EXPECT(Six.Power > Two.Power); EXPECT(Two.Radius > Ground.Radius);
	EXPECT(RB::SlamFromFall(150, 3, 1e6f).Multiplier == 8);

	// Spinning longer throws further, up to a cap.
	RB::FSwing A, B; for (int I = 0; I < 30; ++I) A.Step(1/60.f, 4); for (int I = 0; I < 120; ++I) B.Step(1/60.f, 4);
	EXPECT(B.ReleaseSpeed(500) > A.ReleaseSpeed(500)); EXPECT(B.Turned > 6.28f); EXPECT(B.ReleaseSpeed(5000) == 7500);

	for (int Stories = 1; Stories <= 7; ++Stories) for (int W = 4; W <= 8; ++W)
	{
		RB::FStructure S; S.Build(W, 8, Stories, 1);
		EXPECT(S.Settle().empty());                         // undamaged buildings stand
		EXPECT(S.Hit(S.Index(1, 0, 0), 1000)); SettleFully(S);
		EXPECT(S.StandingCount == S.StartCount - 1);        // one hole does not bring it down
	}
	{   // Wiping out the ground floor drops the whole building.
		RB::FStructure S; S.Build(6, 6, 4, 1);
		for (int I = 0; I < 36; ++I) S.Hit(I, 1000);
		SettleFully(S); EXPECT(S.StandingCount == 0);
	}
	{   // Losing an upper story leaves the lower ones up.
		RB::FStructure S; S.Build(6, 6, 6, 1);
		for (int I = 8 * 36; I < 9 * 36; ++I) S.Hit(I, 1000);
		SettleFully(S); EXPECT(S.StandingCount > 0); EXPECT(S.Integrity() < 0.8f); EXPECT(!S.bCollapsed);
	}
	{	// Ground: weak hits leave it whole, stronger ones crack it, and craters keep growing with the fall.
		EXPECT(RB::CraterFrom(100, 300).Radius == 0.f);
		EXPECT(!RB::CraterFrom(150, 210).bPit && RB::CraterFrom(150, 210).Radius > 0.f);
		float Last = 0.f; int Chunks = 0;
		for (const float Fall : { 400.f, 1200.f, 2800.f })
		{
			const RB::FSlam Slam = RB::SlamFromFall(130, 3, Fall); const RB::FCrater C = RB::CraterFrom(Slam.Power, Slam.Radius);
			EXPECT(C.bPit); EXPECT(C.Radius > Last); EXPECT(C.Chunks > Chunks); EXPECT(C.Radius < 500.f); Last = C.Radius; Chunks = C.Chunks;
		}
	}
	std::mt19937 Rng(7); double SumLoss = 0;
	for (int Run = 0; Run < 300; ++Run)
	{
		RB::FStructure S; S.Build(4 + Run % 5, 4 + Run % 4, 2 + Run % 5, 1); int Broken = 0;
		while (!S.bCollapsed && S.StandingCount) { if (S.Hit(int(Rng() % S.Cells.size()), 1000)) ++Broken; SettleFully(S); EXPECT(!AnythingFloats(S)); }
		SumLoss += double(Broken) / S.StartCount;
	}
	for (int W = 5; W <= 8; ++W) for (int D = 5; D <= 8; ++D) for (int Stories = 2; Stories <= 6; ++Stories)
	{	// With stairs and furniture inside.
		RB::FStructure S; S.Build(W, D, Stories, 1); S.Furnish(1);
		const RB::FRooms Rooms{ W, D };
		EXPECT(S.Settle().empty());
		EXPECT(!RB::FRooms::IsStair(Rooms.DoorX(true), 1) && !RB::FRooms::IsStair(Rooms.DoorX(false), D - 2));
		for (int Y = 1; Y < D - 1; ++Y) for (int X = 1; X < W - 1; ++X) for (int Z = 0; Z < S.NZ; ++Z)
			EXPECT((S.Cells[S.Index(X, Y, Z)].Kind == RB::ECell::Stair) == RB::FRooms::IsStair(X, Y));
		// Take a floor away and the furniture on it falls, but furniture never holds a floor up.
		RB::FStructure F = S; const int Slab = F.Index(W - 2, D - 2, 1), Above = F.Index(W - 2, D - 2, 2);
		EXPECT(F.Hit(Slab, 1000)); const auto Fell = F.Settle(); EXPECT(Fell.size() == 1 && Fell[0] == Above);
		// Smashing up every room does not bring the building down. Losing the ground floor does.
		RB::FStructure R = S; for (size_t I = 0; I < R.Cells.size(); ++I) if (R.Cells[I].Kind == RB::ECell::Room) R.Hit(int(I), 1000);
		EXPECT(R.Settle().empty() && R.StandingCount == R.StartCount);
		RB::FStructure G = S; for (int I = 0; I < W * D; ++I) if (G.Cells[I].Kind != RB::ECell::Stair) G.Hit(I, 1000);
		SettleFully(G); int Up = 0; for (const auto& C : G.Cells) Up += C.Standing(); EXPECT(Up <= 4);
	}
	std::printf("random damage needed for full collapse: %.0f%% of blocks\n", SumLoss / 3);
	std::printf(Failures ? "%d FAILED\n" : "all rules tests passed\n", Failures);
	return Failures != 0;
}
