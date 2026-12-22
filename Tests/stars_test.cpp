// g++ -std=c++17 -I../Source/RumbleBorough stars_test.cpp -o stars_test && ./stars_test
#include "Rules/RBCarry.h"
#include "Rules/RBStars.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	bool bRises = true;
	for (int T = 1; T <= MaxStars; ++T)
	{
		const FRank &A = RankOf(T - 1), &B = RankOf(T);
		bRises &= B.Health > A.Health && B.Strength > A.Strength && B.Punch > A.Punch && B.Damage > A.Damage;
	}
	Check(bRises, "every star is tougher, stronger and more destructive than the last");
	Check(!CanLift(RankOf(0).Strength, 1) && CanLift(RankOf(1).Strength, 1) && !CanLift(RankOf(1).Strength, 2), "police and thugs only manage light things");
	Check(!CanLift(RankOf(2).Strength, 3) && CanLift(RankOf(3).Strength, 3), "cars take 3 stars");
	Check(!CanLift(RankOf(3).Strength, 4) && CanLift(RankOf(4).Strength, 4), "buses take 4 stars");
	Check(RankOf(9).Strength == 5 && RankOf(-2).Strength == 0, "a mistyped number of stars is brought back into range");
	std::puts("All star tests passed");
}
