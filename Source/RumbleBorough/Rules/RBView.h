#pragma once

// How the camera answers the player. No engine dependency, so it is tested in Tests/view_test.cpp.

#include <algorithm>
#include <cmath>

namespace RB
{
	// What the player can change while playing. Kept between games.
	struct FViewChoice
	{
		float Speed = 1.f;     // of the mouse and right stick
		bool bInvert = false;  // up and down
		float Distance = 540.f;

		void Faster(int Steps) { Speed = std::clamp(std::round((Speed + 0.1f * static_cast<float>(Steps)) * 10.f) / 10.f, 0.2f, 4.f); }
		void Closer(int Steps) { Distance = std::clamp(Distance - 60.f * static_cast<float>(Steps), 300.f, 1020.f); }
	};

	constexpr double LowestPitch = -72.0, HighestPitch = 50.0;
	inline double TurnPitch(double Now, double By)
	{
		Now = std::remainder(Now, 360.0);
		return std::clamp(Now + By, LowestPitch, HighestPitch);
	}

	// A stick rests anywhere inside its dead zone, turns gently when nudged, and fast when pushed all the way.
	inline float StickCurve(float Value)
	{
		constexpr float Dead = 0.18f;
		const float Push = (std::min(1.f, std::abs(Value)) - Dead) / (1.f - Dead);
		return Push <= 0.f ? 0.f : std::copysign(Push * Push, Value);
	}

	// Comes in quickly when a wall is in the way, and drifts back out, so passing a lamp or corner never makes it jump.
	inline float FollowDistance(float Now, float Wanted, float Dt)
	{
		const float Rate = Wanted < Now ? 22.f : 3.5f;
		return Now + (Wanted - Now) * (1.f - std::exp(-Rate * Dt));
	}

	// How far to move something beside a building so that it is Room clear of the walls, past the signs and awnings on them.
	// The building covers 0 to WideX and 0 to WideY. Nothing moves when it is inside, or far enough away already.
	inline void StandClear(double X, double Y, double WideX, double WideY, double Room, double& MoveX, double& MoveY)
	{
		const double OffX = X - std::clamp(X, 0.0, WideX), OffY = Y - std::clamp(Y, 0.0, WideY), Off = std::sqrt(OffX * OffX + OffY * OffY);
		const double Share = Off > 0.0 && Off < Room ? Room / Off - 1.0 : 0.0;
		MoveX = OffX * Share;
		MoveY = OffY * Share;
	}

	// With so little room behind the hero, the camera goes through the building there, which drops out of the picture. Room is how much of
	// the way back is free, and Behind how much would be without that building. Only worth it when it gains something.
	inline bool CutsAway(bool bNow, double Room, double Behind) { return Room < Behind * (bNow ? 0.55 : 0.4); }

	// The hero is left out of the picture while the camera is right up against them. Not the same distance both ways, so they never flicker.
	inline bool TooCloseToSee(bool bNow, double Distance, double Scale) { return Distance < (bNow ? 115.0 : 90.0) * Scale; }

	// A smooth rumble instead of a jump every frame. Strength 0 to 1, result in centimetres.
	inline double Rumble(double Seconds, float Strength, int Axis)
	{
		return 16.0 * Strength * Strength * (std::sin(Seconds * (41.0 + 9.0 * Axis) + Axis) * 0.65 + std::sin(Seconds * (67.0 - 11.0 * Axis)) * 0.35);
	}
}
