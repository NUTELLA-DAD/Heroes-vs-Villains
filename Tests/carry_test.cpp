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
	for (const float Dt : { 1 / 30.f, 1 / 60.f, 1 / 144.f, 0.4f })
	{
		int G = 0, D = 0;
		FCarry C; C.Take(EHold::Hoist); Run(C, 1.3f, G, D, Dt);
		C.Pitch();
		Check(C.IsRooted() && C.Clip() == EMove::Pitch, "a pitch plays its own move");
		Run(C, 1.3f, G, D, Dt);
		Check(G == 1 && D == 1 && C.IsIdle(), "a pitch opens the hand once");
		C.Take(EHold::Hoist); Run(C, 1.3f, G, D, Dt); C.Spin(); Run(C, 9.f, G, D, Dt);
		Check(C.IsWhirling() && C.bHas && C.Clip() == EMove::Spin, "a spin goes on until told to stop");
		C.Open();
		Check(C.bHas, "and only lets go once it has been told to");
		C.Fling(); Run(C, 1.f, G, D, Dt);
		Check(C.IsWhirling() && C.bHas, "it waits to face the target");
		C.Open();
		Check(!C.bHas && !C.IsWhirling(), "then lets go");
		Run(C, 1.f, G, D, Dt);
		Check(C.IsIdle() && D == 1, "and the hands are free again");

		// Released at any moment, with the target anywhere, the turn comes round to it exactly once per circle.
		FWhirl W;
		for (float T = 0; T < 3.f; T += Dt) W.Step(Dt);
		Check(W.Omega == FWhirl::Fastest && std::fabs(W.Boost() - 2.1f) < 1e-4f, "a full spin more than doubles a throw");
		if (Dt > 0.1f) continue;
		for (float Goal = -9.f; Goal < 9.f; Goal += 0.7f)
		{
			float Yaw = 2.5f; int Times = 0;
			for (float Left = 3.f * FWhirl::Circle; Left > 0.f;)
			{
				const float Turn = std::min(Left, W.Step(Dt));
				Times += FWhirl::Passes(Yaw, Turn, Goal);
				Yaw += Turn; Left -= Turn;
				if (Yaw > 3.1415927f) Yaw -= FWhirl::Circle;
			}
			Check(Times == 3, "each turn passes the target once");
		}
	}
	FWhirl Tap;
	Check(Tap.Boost() < PitchBoost && Tap.Boost() > 1.f, "a spin let go at once is weaker than a pitch");
	int Turns = 0;
	for (int I = 0; I < 600; ++I) { const float Turn = Tap.Step(1 / 60.f); Turns += Tap.IsNewTurn(Turn); }
	Check(Turns == static_cast<int>(Tap.Turned / FWhirl::Circle), "one new turn each time round");

	// Aimed at something level, the loft brings it down right there.
	for (const float Far : { 500.f, 2000.f, 4000.f })
	{
		const float Speed = 4000.f, Up = Loft(Far, Speed, 980.f), Time = Far / Speed;
		Check(std::fabs(Up * Time - 490.f * Time * Time) < 1.f, "throws arrive at the height they were aimed at");
	}
	Check(Loft(60000.f, 1000.f, 1960.f) == 900.f, "but never go up like a mortar");

	FCarry C; C.Throw(); C.Lower(); C.Swing(); C.Pitch(); C.Spin(); C.Fling(); C.Open();
	Check(C.IsIdle(), "empty hands do nothing");
	C.Take(EHold::Hoist); C.Drop();
	Check(C.IsIdle() && !C.bHas && C.Clip() == EMove::Count, "being hit empties the hands");
	std::puts("All carry tests passed");
}
