// g++ -std=c++17 -I../Source/RumbleBorough shield_test.cpp -o shield_test && ./shield_test
#include "Rules/RBShield.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	FShieldFlight F;
	Check(F.Throw() && !F.Throw(), "it cannot be thrown again until it is back");
	const float First = F.Hurt();
	F.Hit();
	Check(F.Hurt() < First && !F.bBack, "it carries on after a hit, a little softer");
	while (F.Hits < FShieldFlight::MostHits) F.Hit();
	Check(F.bBack && F.Hurt() > 10.f, "after the last hit it turns back");
	F.Catch();
	Check(F.Throw() && F.Hits == 0 && !F.bBack, "a caught shield is as good as new");
	F.HitWall();
	Check(!F.bBack, "it glances off a wall");
	F.HitWall();
	Check(F.bBack, "but does not batter its way through two");
	F.Catch();
	F.Throw();
	float Away = 0.f, Time = 0.f;
	while (!F.bBack && Time < 10.f) { Away += F.Step(1.f / 60.f); Time += 1.f / 60.f; }
	Check(Time < 3.f && Away > FShieldFlight::Reach, "hitting nothing, it still turns round, after going the whole way");
	// Straight away from it at the speed of the fastest dive.
	float Gap = Away;
	for (Time = 0.f; Gap > 0.f && Time < 10.f; Time += 1.f / 60.f) Gap += 2600.f / 60.f - F.Step(1.f / 60.f);
	Check(Gap <= 0.f && Time < 3.f, "it catches up with its owner, however fast they leave");
	std::puts("All shield tests passed");
}
