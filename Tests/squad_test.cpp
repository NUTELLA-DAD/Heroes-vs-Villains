// g++ -std=c++17 -I../Source/RumbleBorough squad_test.cpp -o squad_test && ./squad_test
#include "Rules/RBSquad.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	Check(OrderFor(true, false, 0) == ESquadOrder::Attack && OrderFor(false, false, 3) == ESquadOrder::Attack, "pointing at a foe, or a spot with foes around it, is an attack");
	Check(OrderFor(false, false, 0) == ESquadOrder::Hold, "pointing at quiet ground means hold it");
	Check(OrderFor(false, true, 2) == ESquadOrder::Evacuate, "pointing at a civilian means get people out, even with foes about");
	double Gap = 1e9;
	for (int I = 0; I < SquadSize; ++I) for (int J = 0; J < I; ++J) { const FSpot A = HoldSpot(I, SquadSize), B = HoldSpot(J, SquadSize); Gap = std::min(Gap, std::hypot(A.X - B.X, A.Y - B.Y)); }
	Check(Gap > 150, "officers holding a point do not stand on each other");
	Check(HoldSpot(0, 1).X == 0 && std::hypot(HoldSpot(0, 6).X, HoldSpot(0, 6).Y) < HoldLeash, "a post is inside its own leash");
	bool bBehind = true;
	for (int I = 0; I < SquadSize; ++I) bBehind &= FollowSpot(I).X < -150;
	Check(bBehind && FollowSpot(0).Y == -FollowSpot(1).Y, "officers follow in pairs, behind the leader");
	Check(SuspectFor(0, 6, 3) == 0 && SuspectFor(1, 6, 3) == 0 && SuspectFor(5, 6, 3) == 2, "six officers go two to each of three foes");
	Check(SuspectFor(3, 4, 9) == 3 && SuspectFor(5, 6, 1) == 0 && SuspectFor(0, 6, 0) == -1, "outnumbered they spread out, and nobody is sent after nothing");
	Check(TooFarFromPost(HoldLeash + 1) && !TooFarFromPost(200), "officers are not lured away from their post");
	Check(RallyRest > RallyLasts, "the rally cannot be kept up all the time");
	std::puts("All squad tests passed");
}
