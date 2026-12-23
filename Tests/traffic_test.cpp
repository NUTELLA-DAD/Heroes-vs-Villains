// g++ -std=c++17 -I../Source/RumbleBorough traffic_test.cpp -o traffic_test && ./traffic_test
#include "Rules/RBSpan.h"
#include "Rules/RBTraffic.h"
#include <cstdio>
#include <cstdlib>
#include <random>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	const FLeg East{ 0, 0, 0 };
	Check(East.At(0).Y > 0 && FLeg{ 1, 0, 2 }.At(0).Y < 0, "traffic keeps right, so opposite lanes never meet");

	std::mt19937 Rng(5);
	std::uniform_real_distribution<double> Roll(0.0, 0.999999);
	bool bCrossed = false, bSmooth = true, bOnRoad = true;
	double Steepest = 0.0;
	for (int Car = 0; Car < 40; ++Car)
	{
		FDrive Drive({ Car % 5 - 2, 0, Car % 5 == 4 ? 2 : 0 }, 100.0);
		FPose Was = Drive.Pose();
		for (int I = 0; I < 20000; ++I)
		{
			Drive.Advance(12.0, Roll(Rng));
			const FPose Now = Drive.Pose();
			const double Moved = std::hypot(Now.X - Was.X, Now.Y - Was.Y);
			double Turned = std::fabs(std::fmod(Now.Yaw - Was.Yaw + 540.0, 360.0) - 180.0);
			Steepest = std::max(Steepest, Turned);
			bSmooth &= Moved < 26.0 && Turned < 6.0;
			// On a road: near a north-south or an east-west line, or out over the bridge.
			const double OffX = std::fabs(Now.X - std::round(Now.X / PitchX) * PitchX), OffY = std::fabs(Now.Y - std::round(Now.Y / PitchY) * PitchY);
			const bool bGrid = std::fabs(Now.X) < PitchX * 2 + 500 && std::fabs(Now.Y) < PitchY * 2 + 500 && (OffX < 400 || OffY < 400);
			const bool bBridge = Now.X > PitchX * 2 && Now.X < FarSide + 600 && std::fabs(Now.Y) < (Now.X > FarSide - 1600 ? 700 : 400);
			bOnRoad &= bGrid || bBridge;
			bCrossed |= Now.X > FarSide - 600;
			Was = Now;
		}
	}
	std::printf("     sharpest turn %.1f degrees a frame\n", Steepest);
	Check(bSmooth, "nobody jumps or snaps round");
	Check(bOnRoad, "nobody leaves the road");
	Check(bCrossed, "some of them cross the bridge and come back");

	FDrive Back({ 2, 0, 0 }, 1500.0);
	const double X = Back.Pose().X;
	Back.TurnBack();
	for (int I = 0; I < 400 && Back.IsTurning(); ++I) Back.Advance(10.0, 0.5);
	Check(!Back.IsTurning() && Back.Road().Dir == 2 && Back.Pose().Y < 0 && std::fabs(Back.Pose().X - X) < 500, "a blocked car turns round where it is and goes home");

	for (double Time = 0; Time < 32; Time += 0.1)
		if (IsGreen(1, 0, 0, Time) && IsGreen(1, 0, 1, Time)) Check(false, "both ways never have green together");
	Check(true, "both ways never have green together");
	Check(SafeSpeed(-5, 900) == 0 && SafeSpeed(5000, 900) == 900 && SafeSpeed(50, 900) < 310, "cars slow down for what is ahead");

	FSpan Bridge;
	Bridge.Build(20, 6, { 6, 13 });
	Check(Bridge.Settle().empty(), "the bridge stands on its own");
	Bridge.HitDeck(Bridge.Index(9, 2), 1000);
	Check(Bridge.Settle().size() < 3, "one hole does not bring it down");
	Bridge.Build(20, 6, { 6, 13 });
	Check(!Bridge.HitTower(0, 300) && Bridge.HitTower(0, 400), "a tower takes more than one hit");
	const size_t Lost = Bridge.Settle().size();
	Check(Lost == 36 && Bridge.Settle().empty(), "losing a tower drops the span it held, and no more");
	Bridge.HitTower(1, 1000);
	Bridge.Settle();
	int Left = 0;
	for (int I = 0; I < 120; ++I) Left += Bridge.Standing(I);
	Check(Left == 48, "without towers only the ends are left");
	std::puts("All traffic tests passed");
}
