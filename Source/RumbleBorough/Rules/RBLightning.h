#pragma once

// The numbers behind Lightning Man's mallet: when it fires, how high it throws him, and how lightning looks and spreads.
// No engine dependency, so it is tested in Tests/lightning_test.cpp. His ordinary blows use the timings in RBCombo.h.

#include <algorithm>
#include <cmath>

namespace RB
{
	// A swing that does something other than hit: shoots a bolt, throws him into the air, or throws Bulk.
	struct FMallet
	{
		enum class EAct { None, Shoot, Leap, Toss };
		// Seconds into the swing when it happens, and when the swing is over. These match the Mallet and Upswing clips.
		static constexpr float ShootAt = 0.12f, ShootEnd = 0.46f, LeapAt = 0.18f, LeapEnd = 0.58f;
		static constexpr float ShootRest = 0.55f, TossRest = 4.f; // from one to the next
		static constexpr float Remember = 0.3f; // how long an asked for swing waits until he is able; longer than a small knock stuns

		EAct Act = EAct::None;
		float Clock = 0.f;
		float ShootIn = 0.f, TossIn = 0.f;
		EAct Wanted = EAct::None;
		float WantedFor = 0.f;

		static float When(EAct A) { return A == EAct::Shoot ? ShootAt : LeapAt; }
		static float End(EAct A) { return A == EAct::Shoot ? ShootEnd : LeapEnd; }
		bool IsBusy() const { return Act != EAct::None; }
		// Too far into a swing for a small knock to stop it: until it arrives, and all the way for one that lifts him off the ground.
		bool IsSet() const { return IsBusy() && (Act == EAct::Leap || Clock < When(Act)); }
		void Ask(EAct A) { Wanted = A; WantedFor = Remember; }
		bool Begin(EAct A)
		{
			// A shot may follow the last one early, but nothing cuts into a swing that has not arrived yet.
			if (IsBusy() && Clock < When(Act)) return false;
			if ((A == EAct::Shoot && ShootIn > 0.f) || (A == EAct::Toss && TossIn > 0.f)) return false;
			if (A == EAct::Shoot) ShootIn = ShootRest;
			if (A == EAct::Toss) TossIn = TossRest;
			if (Wanted == A) Wanted = EAct::None;
			Act = A;
			Clock = 0.f;
			return true;
		}
		void Stop() { Act = EAct::None; }
		// Returns what happens now, once per swing, however long the frame was.
		EAct Step(float Dt)
		{
			ShootIn = std::max(0.f, ShootIn - Dt);
			TossIn = std::max(0.f, TossIn - Dt);
			if ((WantedFor -= Dt) <= 0.f) Wanted = EAct::None;
			if (!IsBusy()) return EAct::None;
			const float Before = Clock;
			const EAct Now = Act;
			Clock += Dt;
			if (Clock >= End(Act)) Stop();
			return Before < When(Now) && Clock >= When(Now) ? Now : EAct::None;
		}
	};

	constexpr float MalletLeap = 2150.f;        // cm/s upwards; an ordinary jump is 1000
	constexpr float MalletLeapForward = 450.f;  // cm/s the way he is pushing

	constexpr float ShotPower = 70.f;
	constexpr int ArcMost = 3;            // how many more people a shot jumps to
	constexpr double ArcReach = 650.0;    // cm between one and the next
	inline float ArcPower(int Jump) { return ShotPower * std::pow(0.65f, static_cast<float>(Jump)); } // Jump counts from 1

	// Called down by the large strike.
	constexpr float BoltPower = 165.f, BoltRadius = 320.f, BoltRest = 1.1f;
	constexpr double BoltHeight = 2400.0;

	// How far a bolt strays from a straight line at one of its corners, from -1 to 1. Both ends stay put.
	inline double Stray(int Corner, int Corners, unsigned Seed)
	{
		if (Corner <= 0 || Corner >= Corners) return 0.0;
		unsigned H = Seed * 2654435761u + static_cast<unsigned>(Corner) * 40503u;
		H ^= H >> 15; H *= 2246822519u; H ^= H >> 13; H *= 3266489917u; H ^= H >> 16;
		// Always to the other side of the last corner, and never close to the middle, so it zigzags.
		const double Far = 0.35 + 0.65 * (H % 1000u) / 999.0;
		return (Corner + static_cast<int>(Seed & 1u)) % 2 ? Far : -Far;
	}
	inline int BoltCorners(double Length) { return std::clamp(static_cast<int>(Length / 170.0), 3, 14); }

	// A barrel head looks the same from both ends. The shortest turn, in radians, that points either end along the swing.
	inline double TurnHead(double From, double To)
	{
		constexpr double Pi = 3.14159265358979323846;
		const double Turn = std::fmod(To - From, Pi);
		return Turn > Pi / 2 ? Turn - Pi : Turn < -Pi / 2 ? Turn + Pi : Turn;
	}
}
