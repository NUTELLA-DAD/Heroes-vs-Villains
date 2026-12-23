// g++ -std=c++20 -o view_test view_test.cpp && ./view_test
#include "../Source/RumbleBorough/Rules/RBView.h"
#include <cassert>
#include <cstdio>
#include <utility>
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

	// Beside a wall the camera moves straight out to where the signs end, and round a corner it moves away from the corner.
	auto Clear = [](double X, double Y) { double MX = 9, MY = 9; StandClear(X, Y, 1000, 800, 110, MX, MY); return std::pair(X + MX, Y + MY); };
	assert(Clear(500, -20) == std::pair(500.0, -110.0) && Clear(1040, 300) == std::pair(1110.0, 300.0));
	assert(Clear(500, -110) == std::pair(500.0, -110.0) && Clear(500, -400) == std::pair(500.0, -400.0));
	assert(Clear(500, 400) == std::pair(500.0, 400.0) && Clear(0, 0) == std::pair(0.0, 0.0));
	const auto Corner = Clear(1030, 840);
	assert(std::abs(std::hypot(Corner.first - 1000, Corner.second - 800) - 110) < 1e-9 && Corner.first < Corner.second + 200);

	// Left out of the picture up close, and not back until there is a bit more room.
	assert(TooCloseToSee(false, 80, 1) && !TooCloseToSee(false, 100, 1) && TooCloseToSee(true, 100, 1) && !TooCloseToSee(true, 120, 1));
	assert(!TooCloseToSee(false, 80, 0.5) && TooCloseToSee(false, 150, 2));

	// Through the building with a wall right behind, not for one further off or when something else is just as close, and it does not dither.
	assert(CutsAway(false, 60, 1000) && !CutsAway(false, 500, 1000) && !CutsAway(false, 60, 60));
	assert(CutsAway(true, 500, 1000) && !CutsAway(true, 600, 1000));
	puts("view ok");
}
