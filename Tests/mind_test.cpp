// g++ -std=c++17 -I../Source/RumbleBorough mind_test.cpp -o mind_test && ./mind_test
#include "Rules/RBMind.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	Check(AttackersAllowed(true, 4) == 3 && AttackersAllowed(true, 2) == 2 && AttackersAllowed(false, 5) == 2, "a strong player draws three attackers, everyone else two");
	Check(BlockChance(1, false) < BlockChance(4, false) && BlockChance(5, false) <= .6f, "better fighters block more, but never always");
	Check(DodgeChance(2, true) > DodgeChance(2, false) && BlockChance(2, true) < BlockChance(2, false), "a heavy blow is dodged rather than blocked");
	double Gap = 10;
	for (int I = 0; I < 5; ++I) for (int J = 0; J < I; ++J) Gap = std::min(Gap, std::fabs(std::remainder(RingAngle(I, 5, 1.0) - RingAngle(J, 5, 1.0), 6.283185307)));
	Check(Gap > 1.2, "five people waiting stand all the way round");
	Check(TargetCost(1500, true, false) < TargetCost(900, false, false), "the player is worth walking further for");
	Check(LeadTime(1000, 2000, 1) > LeadTime(1000, 2000, .4) && LeadTime(1000, 2000, 0) == 0, "skill leads the target");
	std::puts("All mind tests passed");
}
