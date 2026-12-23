#pragma once

// The numbers behind Bulk's leap, slam and charge. No engine dependency, so it is tested in Tests/bulk_test.cpp.
// How a slam grows with height is SlamFromFall in RBRules.h, and his throws are in RBCarry.h.

#include <algorithm>

namespace RB
{
	constexpr float SlamPower = 125.f;  // from standing height, before it grows with the fall
	constexpr float DropPower = 46.f;   // landing from high up without slamming
	constexpr float SlamSpeed = 4200.f; // cm/s downwards

	constexpr float LeapLow = 2600.f, LeapHigh = 3500.f; // cm/s upwards, for a tap and for the longest hold
	constexpr float LeapBuildUp = 0.8f;                  // seconds
	inline float LeapCharge(float Held) { return std::min(1.f, std::max(0.f, Held) / LeapBuildUp); }
	inline float LeapSpeed(float Held) { return LeapLow + (LeapHigh - LeapLow) * LeapCharge(Held); }

	constexpr float ChargeSpeed = 1900.f, ChargePower = 120.f;
	constexpr float ChargeLasts = 1.3f, ChargeRest = 2.2f; // seconds

	constexpr float BulkWallop = 1.5f; // how much further his fists send people, and how much more they break
}
