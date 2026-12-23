#pragma once

// Gecko's grip and tongue. No engine dependency, so it is tested in Tests/crawl_test.cpp.
//
// A wall is climbed by turning the push of the stick or keys onto it: pushing at the wall goes up it, pulling back goes
// down, and sideways stays sideways. The tongue is a length that shoots out, touches once, then holds on or comes back.

#include <algorithm>
#include <cmath>
#include "RBPortal.h"

namespace RB
{
	struct FCrawl
	{
		static constexpr double Speed = 360.0;
		// Wall covered by one cycle of the crawl, and how far the middle of the body stays off the wall. Both come from gecko.py, at Gecko's size.
		static constexpr double Cycle = 89.6, Belly = 34.6;
		// How far the middle of the capsule stays off the wall.
		static constexpr double Perch = 45.0;
		// Half the width he feels for the wall with, which must bridge the gap between neighbouring buildings.
		static constexpr double Palm = 28.0;
		// How far he leans out to get past a ledge.
		static constexpr double Step = 70.0;
		// Hits that would throw anyone else back slower than this, in cm/s, do not shake him off.
		static constexpr double Grip = 700.0;
	};

	// Which way along a wall a flat push goes, as long as the push itself. Out is the wall's normal.
	inline FVec3 CrawlWay(const FVec3& Push, const FVec3& Out)
	{
		const double Flat = std::sqrt(Out.X * Out.X + Out.Y * Out.Y);
		if (Flat < 0.3) return { 0, 0, 0 };
		const FVec3 Off{ Out.X / Flat, Out.Y / Flat, 0 };
		const double Into = -(Push.X * Off.X + Push.Y * Off.Y);
		return { Push.X + Off.X * Into, Push.Y + Off.Y * Into, Into };
	}

	// Going round the outside corner of a building, always the same distance from its edge. Turn runs from 0 on the old wall to pi/2 on the new one.
	inline FVec3 CrawlRound(const FVec3& Edge, const FVec3& From, const FVec3& To, double Turn)
	{
		return Edge + (From * std::cos(Turn) + To * std::sin(Turn)) * FCrawl::Perch;
	}

	struct FTongue
	{
		// 150 metres a second on the way out, up to 26 metres away.
		static constexpr double Reach = 2600.0, OutSpeed = 15000.0, BackSpeed = 11000.0;
		// Before it leaves the mouth, as in the clip, and before the next one.
		static constexpr double Windup = 0.07, Rest = 0.42;
		// Someone caught is pulled in this fast, and Gecko pulls himself to what will not budge this fast.
		static constexpr double ReelSpeed = 2600.0, ZipSpeed = 2800.0;

		enum class EState { In, Winding, Out, Stuck, Back };
		EState State = EState::In;
		double Length = 0.0;
		double Wait = 0.0;

		bool IsReady() const { return State == EState::In && Wait <= 0.0; }
		bool IsShowing() const { return State == EState::Out || State == EState::Stuck || State == EState::Back; }
		bool Flick()
		{
			if (!IsReady()) return false;
			State = EState::Winding;
			Wait = Windup;
			Length = 0.0;
			return true;
		}
		void Stick() { State = EState::Stuck; }
		void Return() { if (State != EState::In) State = EState::Back; }
		// Away is how far off the thing it is after is now. Returns true once, the moment it gets there.
		bool Step(double Dt, double Away)
		{
			switch (State)
			{
			case EState::In: Wait = std::max(0.0, Wait - Dt); return false;
			case EState::Winding:
				Wait -= Dt;
				if (Wait > 0.0) return false;
				State = EState::Out;
				Dt = -Wait;
				[[fallthrough]];
			case EState::Out:
				Length += OutSpeed * Dt;
				if (Length < Away) return false;
				Length = Away;
				State = EState::Back;
				return true;
			case EState::Stuck: Length = Away; return false;
			case EState::Back:
				Length -= BackSpeed * Dt;
				if (Length <= 0.0) { Length = 0.0; State = EState::In; Wait = Rest; }
				return false;
			}
			return false;
		}
	};

	// Like a whip, it stings most at the tip: the share of a punch it does from this far away.
	inline double LashHurt(double Away) { return 0.8 + 0.5 * std::clamp(Away / FTongue::Reach, 0.0, 1.0); }

	struct FHide
	{
		static constexpr double Lasts = 6.0, Rest = 7.0;
		// Shots already on their way when he vanishes do not give him away.
		static constexpr double Settle = 1.0;
		// Foes only spot someone hidden from this share of the usual distance.
		static constexpr float Notice = 0.12f;
		// What the blow that ends it is worth.
		static constexpr float Ambush = 2.f;

		double Left = 0.0, Wait = 0.0;
		bool IsOn() const { return Left > 0.0; }
		bool IsSettled() const { return IsOn() && Lasts - Left >= Settle; }
		bool Begin() { if (IsOn() || Wait > 0.0) return false; Left = Lasts; return true; }
		// Returns whether there was anything to end.
		bool End() { if (!IsOn()) return false; Left = 0.0; Wait = Rest; return true; }
		// Returns true at the moment it runs out by itself.
		bool Step(double Dt)
		{
			Wait = std::max(0.0, Wait - Dt);
			if (!IsOn() || (Left -= Dt) > 0.0) return false;
			Left = 0.0;
			Wait = Rest;
			return true;
		}
	};
}
