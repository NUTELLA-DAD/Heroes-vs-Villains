// g++ -std=c++17 -I../Source/RumbleBorough lightning_test.cpp -o lightning_test && ./lightning_test
#include "Rules/RBLightning.h"
#include "Rules/RBBulk.h"
#include "Rules/RBCombo.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;
using EAct = FMallet::EAct;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

// How often a swing does its thing, and when, at some frame rate.
static int Fires(EAct Act, float Dt, float& When)
{
	FMallet M;
	int Count = 0;
	M.Begin(Act);
	for (float Clock = Dt; Clock < 2.f; Clock += Dt) if (M.Step(Dt) == Act) { ++Count; When = Clock; }
	return Count;
}

int main()
{
	for (const EAct Act : { EAct::Shoot, EAct::Leap, EAct::Toss }) for (const float Dt : { 1 / 240.f, 1 / 60.f, 1 / 20.f, 0.7f })
	{
		float When = 0.f;
		Check(Fires(Act, Dt, When) == 1, "a swing does its thing once at any frame rate");
		Check(When >= FMallet::When(Act) - 1e-4f && When <= FMallet::When(Act) + Dt + 1e-4f, "and does it as the mallet arrives");
	}

	FMallet M;
	Check(M.Begin(EAct::Shoot) && !M.Begin(EAct::Leap), "nothing cuts into a swing on its way");
	M.Step(0.2f);
	Check(!M.Begin(EAct::Shoot), "shots have a moment between them");
	Check(M.Begin(EAct::Leap), "but he can leap out of the end of a shot");
	M.Stop();
	M.Step(1.f);
	Check(M.Begin(EAct::Shoot), "and shoot again after that");

	FMallet Late;
	Late.Ask(EAct::Leap);
	for (int I = 0; I < 10; ++I) Late.Step(1 / 60.f);
	Check(Late.Wanted == EAct::Leap, "a swing asked for while stunned waits out a small knock");
	Check(Late.Begin(EAct::Leap) && Late.Wanted == EAct::None, "and is only thrown once");
	Check(Late.IsSet(), "a small knock does not stop a swing on its way");
	Late.Step(0.3f);
	Check(Late.IsSet(), "nor the leap once he is off the ground");
	Late.Step(1.f);
	Check(!Late.IsSet(), "and he can be knocked about again afterwards");
	Late.Begin(EAct::Shoot);
	Late.Step(FMallet::ShootAt + 0.01f);
	Check(Late.IsBusy() && !Late.IsSet(), "or once a shot has left");
	Late.Ask(EAct::Leap);
	Late.Step(1.f);
	Check(Late.Wanted == EAct::None, "and an old wish is forgotten");

	const float Gravity = 1960.f, Jump = 1000.f * 1000.f / (2 * Gravity), Leap = MalletLeap * MalletLeap / (2 * Gravity);
	Check(Leap > 3.5f * Jump, "the mallet throws him far higher than a jump");
	Check(MalletLeap < LeapLow, "but Bulk still leaps highest");
	Check(BoltRest > StrikeAt(SHeavy).Cancel, "large strikes in a row do not all bring lightning");
	Check(BoltPower > ShotPower, "a bolt from the sky beats a shot");
	bool bWeaker = true;
	for (int I = 1; I <= ArcMost; ++I) bWeaker &= ArcPower(I) < ArcPower(I - 1);
	Check(bWeaker && ArcPower(0) == ShotPower, "every jump is weaker than the last");

	bool bEnds = true, bInside = true, bZigzag = true;
	for (unsigned Seed = 0; Seed < 500; ++Seed)
	{
		const int Corners = BoltCorners(100.0 * (Seed % 60));
		bEnds &= Stray(0, Corners, Seed) == 0.0 && Stray(Corners, Corners, Seed) == 0.0;
		for (int I = 1; I < Corners; ++I)
		{
			const double A = Stray(I, Corners, Seed), B = Stray(I + 1, Corners, Seed);
			bInside &= std::fabs(A) <= 1.0 && std::fabs(A) >= 0.35;
			if (I + 1 < Corners) bZigzag &= A * B < 0.0;
		}
	}
	Check(bEnds, "a bolt starts and ends where it should");
	Check(bInside, "and never strays too far");
	Check(bZigzag, "and zigzags all the way");

	bool bShort = true, bTrue = true;
	for (double From = -7; From < 7; From += 0.37) for (double To = -7; To < 7; To += 0.41)
	{
		const double Turn = TurnHead(From, To);
		bShort &= std::fabs(Turn) <= 1.5708;
		bTrue &= std::fabs(std::sin(From + Turn - To)) < 1e-9;
	}
	Check(bShort && bTrue, "the head takes the shortest turn that points either end along the swing");
	std::puts("All lightning tests passed");
}
