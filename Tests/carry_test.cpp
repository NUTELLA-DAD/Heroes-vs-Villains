// g++ -std=c++17 -I../Source/RumbleBorough carry_test.cpp -o carry_test && ./carry_test
#include "Rules/RBCarry.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

// Runs for a while and counts each event.
static void Run(FCarry& C, float Seconds, int& Grabs, int& Drops, float Dt = 1 / 60.f)
{
	for (float T = 0; T < Seconds; T += Dt)
	{
		const ECarryEvent E = C.Update(Dt);
		Grabs += E == ECarryEvent::Grabbed;
		Drops += E == ECarryEvent::LetGo;
	}
}

int main()
{
	Check(CanLift(3, 3) && !CanLift(2, 3) && !CanLift(4, 99) && !CanLift(4, 0), "only the strong lift cars and street lights");
	Check(ChooseHold(ELoad::Person, true, true) == EHold::Cradle, "civilians are carried in both arms");
	Check(ChooseHold(ELoad::Person, false, true) == EHold::Hoist && ChooseHold(ELoad::Light, false, false) == EHold::Front, "only oversize bodies hold things overhead");
	Check(ThrowSpeed(3, 1) > ThrowSpeed(3, 3) && ThrowSpeed(4, 1) <= 4200.f, "lighter things fly faster, within a limit");

	for (const float Dt : { 1 / 30.f, 1 / 60.f, 1 / 144.f, 0.4f })
	{
		for (const EHold H : { EHold::Hoist, EHold::Front, EHold::Cradle })
		{
			int G = 0, D = 0;
			FCarry C; C.Take(H);
			Run(C, 1.3f, G, D, Dt);
			Check(G == 1 && D == 0 && C.IsHolding() && C.bHas, "taking closes the hands once, then holds");
			C.Lower(); Run(C, 1.3f, G, D, Dt);
			Check(G == 1 && D == 1 && C.IsIdle(), "setting down opens the hands once");
			C.Take(H); Run(C, 1.3f, G, D, Dt); C.Throw(); Run(C, 1.3f, G, D, Dt);
			Check(G == 2 && D == 2 && C.IsIdle(), "throwing opens the hands once");
		}
		int G = 0, D = 0;
		FCarry C; C.Take(EHold::Bat); Run(C, 1.6f, G, D, Dt);
		C.Swing(); Run(C, 1.3f, G, D, Dt);
		Check(C.IsHolding() && C.bHas && D == 0, "a swing keeps hold of the pole");
		C.Throw(); Run(C, 1.3f, G, D, Dt);
		Check(C.IsIdle() && D == 1, "throwing a pole lets go mid-swing");
	}
	FCarry C; C.Throw(); C.Lower(); C.Swing();
	Check(C.IsIdle(), "empty hands do nothing");
	C.Take(EHold::Hoist); C.Drop();
	Check(C.IsIdle() && !C.bHas && C.Clip() == EMove::Count, "being hit empties the hands");
	std::puts("All carry tests passed");
}
