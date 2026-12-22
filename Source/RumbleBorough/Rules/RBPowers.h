#pragma once

// The numbers behind the powers anyone can be given: magnet, ice and size.
// No engine dependency, so it is tested in Tests/powers_test.cpp. Lengths are in centimetres.

#include <algorithm>
#include <cmath>

namespace RB
{
	// ---- Magnet

	// How much metal can hang in the air at once. A car weighs 3 and a bus 4; see LoadWeight.
	inline int MagnetLimit(int Stars) { return 2 * std::max(1, Stars); }

	struct FOrbit { double X, Y, Z; };
	// Where the Index-th of Count things circles its owner. Big things circle wider and higher,
	// so they never meet the owner or scrape the road as they tumble.
	inline FOrbit OrbitSpot(int Index, int Count, double Seconds, double Reach, double OwnerSize)
	{
		const double Angle = 2.0 * 3.14159265358979 * Index / std::max(1, Count) + Seconds * 1.1;
		const double Wide = 150.0 * OwnerSize + Reach;
		return { std::cos(Angle) * Wide, std::sin(Angle) * Wide, 100.0 * OwnerSize + 0.75 * Reach + 22.0 * std::sin(Seconds * 2.3 + Index * 1.7) };
	}

	// Speed towards a spot: quick from afar, easing in, and slower for heavy things.
	inline double PullSpeed(double Distance, int Weight) { return std::min(2100.0 / std::sqrt(static_cast<double>(std::max(1, Weight))) + 500.0, Distance * 5.0); }

	// ---- Ice

	// Cold builds up while someone is sprayed. Full means frozen solid, except for five stars, who only slow down.
	struct FChill
	{
		float Cold = 0.f;
		float FrozenLeft = 0.f;

		bool IsFrozen() const { return FrozenLeft > 0.f; }
		// Returns true at the moment of freezing.
		bool Add(float Amount, int Stars)
		{
			if (IsFrozen()) return false;
			Cold = std::min(1.f, Cold + Amount / (1.f + 0.35f * static_cast<float>(Stars)));
			if (Cold < 1.f || Stars >= 5) return false;
			FrozenLeft = 5.f - 0.7f * static_cast<float>(Stars);
			return true;
		}
		void Update(float Dt)
		{
			if (IsFrozen())
			{
				FrozenLeft -= Dt;
				if (FrozenLeft <= 0.f) { FrozenLeft = 0.f; Cold = 0.5f; }
			}
			else Cold = std::max(0.f, Cold - 0.25f * Dt);
		}
		void Shatter() { FrozenLeft = 0.f; Cold = 0.f; }
		// How fast the chilled person moves and acts.
		float Pace() const { return IsFrozen() ? 1.f : 1.f - 0.65f * Cold; }
	};
	constexpr float ShatterDamage = 2.f;

	// A slide follows the aim, but never too steep to stand on.
	inline double SlidePitch(double Degrees) { return std::clamp(Degrees, -38.0, 30.0); }
	constexpr double SlidePiece = 190.0;

	// ---- Size

	struct FSize
	{
		static constexpr float Tiny = 0.35f, Usual = 1.f, Giant = 2.4f;
		float Scale = Usual;
		float Goal = Usual;

		// Asking for the size it already has goes back to normal.
		void Toggle(float Wanted) { Goal = Goal == Wanted ? Usual : Wanted; }
		// The size after this step, if there is room for it.
		float Next(float Dt) const
		{
			const float Step = Dt * (Goal > Scale ? 5.5f : 4.f) * std::max(0.35f, Scale);
			return Goal > Scale ? std::min(Goal, Scale + Step) : std::max(Goal, Scale - Step);
		}
		float Muscle() const { return Scale > 1.f ? 1.f + 0.6f * (Scale - 1.f) : 0.3f + 0.7f * Scale; }
		// Small legs hurry, long legs stride.
		float Pace() const { return Scale > 1.f ? 1.f + 0.2f * (Scale - 1.f) : 1.f; }
		int ExtraStrength() const { return Scale > 1.8f ? 1 : Scale < 0.6f ? -3 : 0; }
		// How far away foes notice them.
		float Notice() const { return std::clamp(Scale, 0.25f, 1.f); }
		float Mass() const { return std::max(0.3f, Scale * Scale); }
		// Growing shoves everyone back; more so from tiny.
		float GrowShove(float From) const { return 65.f * std::max(0.f, Scale - From); }
	};
}
