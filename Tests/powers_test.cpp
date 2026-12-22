// g++ -std=c++20 -o powers_test powers_test.cpp && ./powers_test
#include "../Source/RumbleBorough/Rules/RBPowers.h"
#include <cassert>
#include <cstdio>
using namespace RB;

int main()
{
	// Magnet: three stars hold two cars. Things keep clear of the owner and of each other.
	assert(MagnetLimit(3) == 6 && MagnetLimit(5) == 10 && MagnetLimit(0) == 2);
	for (double T = 0; T < 20; T += 0.1)
	{
		const FOrbit A = OrbitSpot(0, 2, T, 230, 1), B = OrbitSpot(1, 2, T, 230, 1);
		assert(std::hypot(A.X, A.Y) > 230 + 100);
		assert(OrbitSpot(0, 1, T, 190, 1).Z + 90 > 190 + 60 && OrbitSpot(0, 1, T, 380, 1).Z + 90 > 380);
		assert(std::hypot(A.X - B.X, A.Y - B.Y) > 2 * 230);
	}
	// A pulled thing arrives and settles instead of overshooting.
	for (int Weight = 1; Weight <= 4; ++Weight)
	{
		double Gap = 1500;
		int Frames = 0;
		while (Gap > 5 && Frames < 300) { Gap -= PullSpeed(Gap, Weight) / 60; ++Frames; assert(Gap >= 0); }
		assert(Frames < 150);
	}

	// Ice: a thug freezes in about a second, a leader takes longer, five stars only slow down.
	auto FreezeTime = [](int Stars) { FChill C; for (int I = 0; I < 1200; ++I) { if (C.Add(1.1f / 60, Stars)) return I / 60.f; C.Update(1.f / 60); } return -1.f; };
	assert(FreezeTime(1) > 0.8f && FreezeTime(1) < 2.f);
	assert(FreezeTime(4) > FreezeTime(1) && FreezeTime(4) < 6.f);
	assert(FreezeTime(5) < 0.f);
	FChill C;
	while (!C.Add(0.1f, 1)) {}
	assert(C.IsFrozen() && !C.Add(1.f, 1));
	float Held = 0;
	while (C.IsFrozen()) { C.Update(1.f / 60); Held += 1.f / 60; }
	assert(Held > 4.f && Held < 4.6f && C.Pace() < 1.f);
	for (int I = 0; I < 300; ++I) C.Update(1.f / 60);
	assert(C.Pace() == 1.f);
	assert(SlidePitch(80) == 30 && SlidePitch(-80) == -38 && SlidePitch(10) == 10);

	// Size: both ways reach their goal in under a second, and pressing again returns to normal.
	auto Run = [](FSize& S) { int N = 0; while (S.Scale != S.Goal && N < 600) { S.Scale = S.Next(1.f / 60); ++N; } return N / 60.f; };
	FSize S;
	S.Toggle(FSize::Giant); assert(Run(S) < 1.f && S.Scale == FSize::Giant && S.Muscle() > 1.7f && S.ExtraStrength() == 1);
	S.Toggle(FSize::Tiny); assert(Run(S) < 1.5f && S.Scale == FSize::Tiny && S.Muscle() < 0.6f && S.Notice() < 0.4f);
	S.Toggle(FSize::Tiny); assert(Run(S) < 1.f && S.Scale == 1.f && S.Muscle() == 1.f && S.Pace() == 1.f && S.ExtraStrength() == 0);
	S.Scale = FSize::Giant;
	assert(S.GrowShove(FSize::Tiny) > S.GrowShove(1.f) && S.GrowShove(FSize::Giant) == 0.f);
	puts("powers ok");
}
