#pragma once

// The thrown shield: out, from villain to villain, and back to the hand. No engine dependency, so it is tested in Tests/shield_test.cpp.

#include <algorithm>

namespace RB
{
	struct FShieldFlight
	{
		static constexpr float Speed = 3600.f;     // cm/s on the way out
		static constexpr float Reach = 3500.f;     // how far the first throw goes
		static constexpr float SkipRange = 1200.f; // how far apart two villains can be for it to bounce between them
		static constexpr float Width = 110.f;      // how near its path someone has to be to get hit
		static constexpr float LongestOut = 2.5f;  // seconds before it turns back whatever happens
		static constexpr int MostHits = 5;

		bool bOut = false, bBack = false;
		float Clock = 0.f, BackFor = 0.f;
		int Hits = 0, Walls = 0;

		bool Throw() { if (bOut) return false; *this = FShieldFlight(); bOut = true; return true; }
		void TurnBack() { bBack = true; }
		void Catch() { bOut = bBack = false; }
		// Later hits are a little softer.
		float Hurt() const { return 30.f - 3.f * static_cast<float>(std::min(Hits, MostHits)); }
		void Hit() { if (++Hits >= MostHits) TurnBack(); }

		// It glances off one wall. A second means the way is blocked.
		void HitWall() { if (++Walls >= 2) TurnBack(); }

		// How far it flies this frame. Coming home it keeps getting faster, so nobody can outrun it.
		float Step(float Seconds)
		{
			Clock += Seconds;
			if (Clock >= LongestOut) TurnBack();
			if (!bBack) return Speed * Seconds;
			BackFor += Seconds;
			return (Speed + 3000.f * BackFor) * Seconds;
		}
	};
}
