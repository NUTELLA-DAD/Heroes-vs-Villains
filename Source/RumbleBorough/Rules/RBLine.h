#pragma once

// Swinging on a line. No engine dependency, so it is tested in Tests/line_test.cpp.
//
// The whole swing is worked out here rather than by nudging a falling body: the speed always runs along the arc, so
// nothing is lost to the line snapping tight, and letting go keeps all of it.

#include <algorithm>
#include <cmath>
#include "RBPortal.h"

namespace RB
{
	struct FLine
	{
		static constexpr double Gravity = 2100.0, Shortest = 350.0, Longest = 3600.0, TopSpeed = 3600.0;

		FVec3 Pivot;
		double Length = 0.0; // now
		double Goal = 0.0;   // reeling towards this
		FVec3 Velocity;

		// Ground is the height of the street below. The line is reeled in until the bottom of the arc clears it.
		void Attach(const FVec3& Hook, const FVec3& At, const FVec3& V, double Ground)
		{
			Pivot = Hook;
			Length = std::clamp((At - Hook).Size(), Shortest, Longest);
			Goal = std::clamp(std::min(Length, Hook.Z - Ground - 230.0), Shortest, Longest);
			// Falling speed is turned along the arc instead of being thrown away.
			const FVec3 Out = (At - Hook).Unit();
			const double Outward = V.Dot(Out), Speed = V.Size();
			Velocity = V;
			if (Outward > 0.0)
			{
				const FVec3 Along = V - Out * Outward;
				Velocity = Along.Size() > 60.0 ? Along.Unit() * (Along.Size() + (Speed - Along.Size()) * 0.85) : Along;
			}
		}

		// Push is where the player steers, up to 1 long. Returns where the body should be after Dt; Velocity is its speed there.
		FVec3 Step(FVec3 At, const FVec3& Push, double Dt)
		{
			const int Parts = std::max(1, static_cast<int>(std::ceil(Dt / 0.008)));
			const double H = Dt / Parts;
			for (int I = 0; I < Parts; ++I)
			{
				Velocity = Velocity + FVec3{ 0, 0, -Gravity } * H + Push * (1150.0 * H);
				const double Was = Length;
				Length += std::clamp(Goal - Length, -1100.0 * H, 500.0 * H);
				FVec3 Next = At + Velocity * H;
				const FVec3 Off = Next - Pivot;
				if (Off.Size() > Length)
				{
					const FVec3 Out = Off.Unit();
					Next = Pivot + Out * Length;
					// Pulled in by the reel if it is winding, otherwise nothing along the line.
					const double Reel = (Length - Was) / H, Outward = Velocity.Dot(Out);
					if (Outward > Reel) Velocity = Velocity - Out * (Outward - Reel);
				}
				const double Speed = Velocity.Size();
				if (Speed > TopSpeed) Velocity = Velocity * (TopSpeed / Speed);
				At = Next;
			}
			return At;
		}

		// Letting go on the way up throws you further; the hop makes even a badly timed one feel good.
		FVec3 Release(bool bJump) const
		{
			FVec3 V = Velocity;
			const double Flat = std::sqrt(V.X * V.X + V.Y * V.Y), Boost = Flat < 2600.0 ? (bJump ? 1.15 : 1.08) : 1.0;
			V.X *= Boost;
			V.Y *= Boost;
			V.Z = std::max(V.Z, 0.0) + (bJump ? 620.0 : 330.0);
			return V;
		}

		// Keeps a throw from rising more than Rise, so it does not end up above everything there is to hook. The speed taken off goes forwards.
		static FVec3 Level(FVec3 V, double Rise, double Fall)
		{
			const double Most = std::sqrt(2.0 * std::max(1.0, Fall) * std::max(0.0, Rise));
			if (V.Z <= Most) return V;
			const double Flat = std::sqrt(V.X * V.X + V.Y * V.Y);
			if (Flat > 1.0)
			{
				const double Faster = std::max(Flat, std::min(Flat + (V.Z - Most) * 0.5, 2600.0));
				V.X *= Faster / Flat;
				V.Y *= Faster / Flat;
			}
			V.Z = Most;
			return V;
		}
	};

	// How good a spot is to swing from, for someone at the origin heading along Ahead (flat, unit length). Higher is better; below 0 is no use.
	// Aim is the direction of the view: a spot under the crosshair wins, but a near miss is fine.
	inline double HookScore(const FVec3& Spot, const FVec3& Ahead, const FVec3& Aim)
	{
		const double Far = Spot.Size(), Flat = Spot.X * Ahead.X + Spot.Y * Ahead.Y, Aside = std::fabs(Spot.X * Ahead.Y - Spot.Y * Ahead.X);
		if (Spot.Z < 320.0 || Far < 450.0 || Flat < -100.0) return -1.0;
		// About 50 degrees up and a dozen or so metres away gives a long, low arc.
		const double Climb = std::atan2(Spot.Z, std::max(1.0, std::sqrt(Far * Far - Spot.Z * Spot.Z))) * 57.29578;
		return 1.0 + 1.2 * (1.0 - std::min(1.0, std::fabs(Climb - 50.0) / 45.0)) + 1.0 * (1.0 - std::min(1.0, std::fabs(Far - 1700.0) / 1700.0)) + 1.4 * std::max(0.0, Spot.Unit().Dot(Aim)) - 0.8 * std::min(1.0, Aside / 1500.0);
	}
}
