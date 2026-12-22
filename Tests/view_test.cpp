// g++ -std=c++20 -o view_test view_test.cpp && ./view_test
#include "../Source/RumbleBorough/Rules/RBView.h"
#include <cassert>
#include <cstdio>
using namespace RB;

int main()
{
	FViewChoice Choice;
	Choice.Faster(-100); assert(Choice.Speed == 0.2f);
	Choice.Faster(100); assert(Choice.Speed == 4.f);
	Choice.Closer(100); assert(Choice.Distance == 300.f);
	Choice.Closer(-100); assert(Choice.Distance == 1020.f);

	// Unreal may report looking down as 350 degrees.
	assert(std::abs(TurnPitch(350, 2) + 8) < 1e-9);
	assert(TurnPitch(0, 200) == HighestPitch && TurnPitch(0, -200) == LowestPitch);

	assert(StickCurve(0.1f) == 0.f && StickCurve(-0.1f) == 0.f);
	assert(StickCurve(1.f) == 1.f && StickCurve(-1.f) == -1.f && StickCurve(0.5f) < 0.25f);

	// In fast, out slowly, never past the goal, and the same at 30 and 120 frames a second.
	auto Go = [](float From, float To, float Rate) { for (int I = 0; I < static_cast<int>(Rate * 0.2f); ++I) From = FollowDistance(From, To, 1.f / Rate); return From; };
	assert(Go(540, 200, 60) < 210 && Go(540, 200, 60) >= 200);
	assert(Go(200, 540, 60) < 400);
	assert(std::abs(Go(200, 540, 30) - Go(200, 540, 120)) < 1.f);

	// Neighbouring frames of a full shake stay close together.
	for (double T = 0; T < 5; T += 1.0 / 60) for (int Axis = 0; Axis < 3; ++Axis) assert(std::abs(Rumble(T, 1, Axis)) <= 16 && std::abs(Rumble(T + 1.0 / 60, 1, Axis) - Rumble(T, 1, Axis)) < 16);
	puts("view ok");
}
