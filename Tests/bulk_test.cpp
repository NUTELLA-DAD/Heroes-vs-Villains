// g++ -std=c++17 -I../Source/RumbleBorough bulk_test.cpp -o bulk_test && ./bulk_test
#include "Rules/RBBulk.h"
#include "Rules/RBRules.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	Check(LeapSpeed(0.f) == LeapLow && LeapSpeed(9.f) == LeapHigh, "a tap leaps, and holding never goes past the highest leap");
	Check(LeapSpeed(0.4f) > LeapSpeed(0.1f), "holding longer leaps higher");
	float Before = 0.f;
	for (float Fall = 0.f; Fall <= 7.f * StoryHeight; Fall += StoryHeight)
	{
		const FSlam S = SlamFromFall(SlamPower, 5.f, Fall);
		Check(S.Power > Before && S.Radius > 0.f, "every story fallen makes the slam harder");
		Before = S.Power;
	}
	Check(SlamFromFall(SlamPower, 5.f, 1000.f).Power > SlamFromFall(DropPower, 5.f, 1000.f).Power, "a slam beats just landing");
	Check(ChargeLasts > 0.f && ChargeRest > ChargeLasts, "he can not charge all the time");
	std::puts("All Bulk tests passed");
}
