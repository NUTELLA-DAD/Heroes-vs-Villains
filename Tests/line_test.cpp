// g++ -std=c++17 -I../Source/RumbleBorough line_test.cpp -o line_test && ./line_test
#include "Rules/RBLine.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

struct FRun { double Lowest, Top, Farthest, WorstStep; FVec3 At, V; };
static FRun Swing(double Dt, double Seconds, const FVec3& Push)
{
	FLine L; FVec3 At{ 0, 0, 900 }; L.Attach({ 1300, 0, 1900 }, At, { 700, 0, -500 }, 0);
	FRun R{ 1e9, 0, 0, 0, At, {} };
	for (double T = 0; T < Seconds; T += Dt)
	{
		const FVec3 Next = L.Step(At, Push, Dt);
		R.WorstStep = std::max(R.WorstStep, (Next - At).Size() / Dt); At = Next;
		R.Lowest = std::min(R.Lowest, At.Z); R.Top = std::max(R.Top, L.Velocity.Size()); R.Farthest = std::max(R.Farthest, At.X);
	}
	R.At = At; R.V = L.Velocity; return R;
}

int main()
{
	const FRun A = Swing(1 / 60.0, 1.6, { 1, 0, 0 });
	std::printf("     lowest %.0f, top speed %.0f, reached %.0f\n", A.Lowest, A.Top, A.Farthest);
	Check(A.Lowest > 200, "the arc never scrapes the street");
	Check(A.Top > 1900 && A.Top <= FLine::TopSpeed + 1, "a swing is far quicker than running");
	Check(A.Farthest > 2200, "and carries well past the hook");
	Check(A.WorstStep < FLine::TopSpeed * 1.35, "with no jerk when the line goes tight");
	const FRun B = Swing(1 / 25.0, 1.6, { 1, 0, 0 });
	Check((A.At - B.At).Size() < 160, "the same swing at 25 and 60 frames a second");
	FLine L; L.Attach({ 0, 0, 1500 }, { 0, 0, 300 }, { 1500, 0, 0 }, 0);
	const FVec3 V = L.Release(false);
	Check(V.X > 1500 && V.Z >= 330, "letting go keeps the speed and adds a hop");
	Check(L.Release(true).Z > V.Z, "jumping off goes higher");
	const FVec3 Up = FLine::Level({ 900, 0, 3000 }, 400, 2000);
	Check(std::fabs(Up.Z * Up.Z / 4000 - 400) < 1 && Up.X > 900 && Up.X <= 2600, "a throw straight up is capped, and part of it goes forwards");
	const FVec3 Low = FLine::Level({ 3000, 0, 500 }, 400, 2000);
	Check(Low.X == 3000 && Low.Z == 500, "a low throw is left alone");
	const FVec3 F{ 1, 0, 0 };
	Check(HookScore({ 1100, 300, 1300 }, F, F) > HookScore({ 200, 0, 2600 }, F, F), "ahead and above beats straight up");
	Check(HookScore({ 1000, 0, 100 }, F, F) < 0 && HookScore({ -900, 0, 1200 }, F, F) < 0, "too low or behind is no use");
	Check(HookScore({ 1100, 500, 1300 }, F, FVec3{ 1100, 500, 1300 }.Unit()) > HookScore({ 1100, -500, 1300 }, F, FVec3{ 1100, 500, 1300 }.Unit()), "the crosshair decides between equals");
	std::puts("All line tests passed");
}
