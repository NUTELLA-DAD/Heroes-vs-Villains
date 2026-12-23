// g++ -std=c++17 -I../Source/RumbleBorough motion_test.cpp -o motion_test && ./motion_test
#include "Rules/RBMotion.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }
static FMotionMix Full() { FMotionMix M; const float L[] = { 2.4f, 1.f, .6f, .6f, .8f, .45f, 1.f, .38f, .52f, .52f, 1.6f, .42f }; for (int I = 0; I < static_cast<int>(sizeof L / sizeof *L); ++I) M.Length[I] = L[I]; return M; }
static float W(const FMotionMix& M, EMove E) { return M.Weight[static_cast<int>(E)]; }

int main()
{
	// Drive through everything the game asks for and watch for jumps.
	struct FAsk { EMove Move; float Speed; float For; };
	const FAsk Asks[] = { {EMove::Idle, 0, 1}, {EMove::Run, 170, 1.5f}, {EMove::Run, 750, 1.5f}, {EMove::Jump, 750, .42f}, {EMove::Fall, 750, .5f}, {EMove::Land, 100, .3f}, {EMove::Attack, 0, .45f}, {EMove::AttackB, 0, .45f}, {EMove::Guard, 300, 1}, {EMove::Hit, 0, .35f}, {EMove::Wave, 0, 1}, {EMove::Panic, 480, 1}, {EMove::Idle, 0, 1} };
	FMotionMix M = Full();
	float Biggest = 0, WorstSum = 0;
	for (const FAsk& A : Asks) for (float T = 0; T < A.For; T += 1 / 60.f)
	{
		FMotionMix Before = M;
		M.Update(A.Move, A.Speed, 1 / 60.f);
		float Sum = 0;
		for (int I = 0; I < MoveCount; ++I) { Biggest = std::max(Biggest, std::fabs(M.Weight[I] - Before.Weight[I])); Sum += M.Weight[I]; }
		WorstSum = std::max(WorstSum, std::fabs(Sum - 1));
	}
	Check(WorstSum < 1e-4f, "weights always add up to one");
	Check(Biggest < 0.40f, "no clip ever snaps in or out in one frame");

	M = Full();
	for (int I = 0; I < 240; ++I) M.Update(EMove::Run, 170, 1 / 60.f);
	Check(W(M, EMove::Walk) > 0.95f, "town speed is a walk");
	float Start = M.Phase, Steps = 0;
	for (int I = 0; I < 60; ++I) { const float P = M.Phase; M.Update(EMove::Run, 170, 1 / 60.f); Steps += M.Phase - P + (M.Phase < P ? 1 : 0); }
	(void)Start;
	Check(std::fabs(Steps - 170 / 90.f) < 0.02f, "steps match the distance walked, so feet do not slide");
	for (int I = 0; I < 240; ++I) M.Update(EMove::Run, 750, 1 / 60.f);
	Check(W(M, EMove::Run) > 0.99f, "hero speed is a run");

	FMotionMix Slow = Full(), Fast = Full();
	for (int I = 0; I < 6; ++I) Slow.Update(EMove::Guard, 0, 1 / 30.f);
	for (int I = 0; I < 48; ++I) Fast.Update(EMove::Guard, 0, 1 / 240.f);
	Check(std::fabs(W(Slow, EMove::Guard) - W(Fast, EMove::Guard)) < 0.01f, "blends look the same at 30 and 240 frames a second");

	FMotionMix Sparse; Sparse.Length[0] = 1; Sparse.Length[static_cast<int>(EMove::Run)] = .6f;
	for (int I = 0; I < 120; ++I) Sparse.Update(EMove::Guard, 0, 1 / 60.f);
	Check(W(Sparse, EMove::Idle) > 0.99f, "a design with few clips falls back to idle");
	for (int I = 0; I < 240; ++I) Sparse.Update(EMove::Run, 170, 1 / 60.f);
	Check(W(Sparse, EMove::Run) > 0.9f, "a design with no walk uses its run");

	M = Full();
	for (int I = 0; I < 60; ++I) M.Update(EMove::Attack, 0, 1 / 60.f);
	Check(M.Time[static_cast<int>(EMove::Attack)] <= 0.52f, "a punch plays once");

	FMotionMix Plain = Full();
	Plain.Length[static_cast<int>(EMove::Throw)] = .6f; Plain.Length[static_cast<int>(EMove::Hold)] = 1.f;
	for (int I = 0; I < 120; ++I) Plain.Update(EMove::Pitch, 0, 1 / 60.f);
	Check(W(Plain, EMove::Throw) > 0.99f, "a body that can not pitch throws instead");
	for (int I = 0; I < 120; ++I) Plain.Update(EMove::Spin, 0, 1 / 60.f);
	Check(W(Plain, EMove::Hold) > 0.99f, "a body that can not spin holds on instead");
	for (int I = 0; I < 120; ++I) Plain.Update(EMove::Crawl, 360, 1 / 60.f);
	Check(W(Plain, EMove::Fall) > 0.99f, "a body that can not crawl just hangs in the air");

	for (int I = 0; I < 120; ++I) Plain.Update(EMove::Mallet, 0, 1 / 60.f);
	Check(W(Plain, EMove::Attack) > 0.99f, "a body with no mallet swing punches instead");

	FMotionMix Climber = Full();
	Climber.CrawlCycle = 89.6f;
	const int Crawl = static_cast<int>(EMove::Crawl);
	Climber.Length[Crawl] = .8f; Climber.Length[static_cast<int>(EMove::Cling)] = 2.f;
	for (int I = 0; I < 120; ++I) Climber.Update(EMove::Crawl, 360, 1 / 60.f);
	float Cycles = 0;
	for (int I = 0; I < 60; ++I) { const float T = Climber.Time[Crawl]; Climber.Update(EMove::Crawl, 360, 1 / 60.f); Cycles += (Climber.Time[Crawl] - T) / .8f + (Climber.Time[Crawl] < T ? 1 : 0); }
	Check(std::fabs(Cycles - 360 / 89.6f) < 0.06f, "hands and feet match the wall crawled, so they do not slide");
	std::puts("All motion tests passed");
}
