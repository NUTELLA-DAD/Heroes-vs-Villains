// g++ -std=c++17 -I../Source/RumbleBorough city_test.cpp -o city_test && ./city_test
#include "Rules/RBCityPlan.h"
#include "Rules/RBRules.h"
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	std::mt19937 Rng(3);
	auto Rand = [&](int A, int B) { return A + int(Rng() % unsigned(B - A + 1)); };
	bool bFit = true, bApart = true, bStand = true, bHole = true, bBase = true, bFloat = true, bParty = true, bNeeds = true;
	int Tall = 0, Low = 0, Total = 0;
	for (int City = 0; City < 40; ++City)
	{
		const std::vector<FLot> Lots = PlanCity(Rand);
		int Banks = 0, Escapes = 0;
		for (size_t I = 0; I < Lots.size(); ++I)
		{
			const FLot& L = Lots[I];
			Banks += L.Look == ELook::Bank;
			Escapes += L.Stories <= 4 && L.Look != ELook::Bank;
			Tall = std::max(Tall, L.Stories);
			++Total; Low += L.Stories <= 4;
			// Leaves a sidewalk of at least 2.5 m all round.
			bFit &= std::fabs(L.X - BlockMidX(L.BX)) + L.NX * CellWide * 0.5 <= BlockX * 0.5 - 250.0 && L.NY * CellWide * 0.5 <= BlockY * 0.5 - 250.0;
			for (size_t J = I + 1; J < Lots.size(); ++J)
				bApart &= std::fabs(L.X - Lots[J].X) >= (L.NX + Lots[J].NX) * CellWide * 0.5 + PartyGap - 1.0 || std::fabs(L.Y - Lots[J].Y) >= (L.NY + Lots[J].NY) * CellWide * 0.5;
			bParty &= (L.Place > 0) == (L.Low > 0) && (L.Place < 2) == (L.High > 0);

			FStructure S;
			S.Build(L.NX, L.NY, L.Stories, 1.f, L.StepStory, L.StepX, L.StepY);
			S.Furnish(1.f);
			bStand &= S.Settle().empty();
			for (int K = 0; K < int(S.Cells.size()); ++K)
				if (S.Cells[size_t(K)].Standing()) bFloat &= S.Within(K % L.NX, K / L.NX % L.NY, K / (L.NX * L.NY));
			// Stairs reach the roof, and there is a flat spot beside them.
			bBase &= S.Cells[size_t(S.Index(1, 1, S.NZ - 1))].Kind == ECell::Stair && S.SpanX(S.NZ - 1) >= 5 && S.SpanY(S.NZ - 1) >= 5;
			FStructure H = S;
			H.Hit(H.Index(0, 3, 0), 1000.f);
			size_t Fell = 0;
			for (std::vector<int> F = H.Settle(); !F.empty(); F = H.Settle()) Fell += F.size();
			bHole &= Fell == 0;
			FStructure G = S;
			for (int K = 0; K < L.NX * L.NY; ++K) if (G.Cells[size_t(K)].Kind != ECell::Stair) G.Hit(K, 1000.f);
			while (!G.Settle().empty()) {}
			bBase &= G.StandingCount <= 4;
		}
		bNeeds &= Banks == 1 && Escapes >= 3;
	}
	std::printf("     tallest %d stories, %d%% are 4 or lower\n", Tall, Low * 100 / Total);
	Check(bNeeds, "one bank, and a few low roofs for rescues");
	Check(bFit, "every building leaves room for the sidewalk");
	Check(bApart, "no two buildings overlap");
	Check(bParty, "only buildings with a neighbour have a bare side wall");
	Check(bStand, "stepped buildings stand on their own");
	Check(bFloat, "nothing is built over a terrace");
	Check(bHole, "one hole in the wall does not bring anything down");
	Check(bBase, "the stairs reach the roof, and losing the ground floor drops the lot");
	Check(Shore > HalfX + HalfAvenue && Shore < FarSide, "the water starts past the last avenue");

	// People find their way between any two places outdoors without walking into a wall.
	int Stuck = 0, Through = 0;
	double Longest = 0.0;
	std::uniform_real_distribution<double> AtX(-HalfX, HalfX), AtY(-HalfY, HalfY);
	auto Indoors = [](const FPlace& P, double Room)
	{
		for (int X = 0; X < BlocksX; ++X) for (int Y = 0; Y < BlocksY; ++Y) if (!IsPark(X, Y) && InRow({ BlockMidX(X), BlockMidY(Y) }, P, Room)) return true;
		return false;
	};
	for (int Walk = 0; Walk < 3000; ++Walk)
	{
		FPlace A{ AtX(Rng), AtY(Rng) }, B{ AtX(Rng), AtY(Rng) };
		if (Indoors(A, 45.0) || Indoors(B, 45.0)) continue;
		const double Straight = std::hypot(B.X - A.X, B.Y - A.Y);
		double Gone = 0.0;
		while (std::hypot(B.X - A.X, B.Y - A.Y) > 40.0 && Gone < 60000.0)
		{
			const FPlace To = WayRound(A, B);
			const double Left = std::max(1.0, std::hypot(To.X - A.X, To.Y - A.Y)), Step = std::min(25.0, Left);
			A.X += (To.X - A.X) / Left * Step; A.Y += (To.Y - A.Y) / Left * Step;
			Gone += Step;
			Through += Indoors(A, -1.0);
		}
		Stuck += Gone >= 60000.0;
		if (Straight > 2000.0) Longest = std::max(Longest, Gone / Straight);
	}
	std::printf("     longest way round is %.1f times the straight line, %d stuck, %d steps indoors\n", Longest, Stuck, Through);
	Check(Stuck == 0 && Through == 0, "everyone gets where they are going without walking through a wall");
	std::puts("All city tests passed");
}
