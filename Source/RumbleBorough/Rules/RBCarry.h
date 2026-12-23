#pragma once

// Who can lift what, how they hold it, and when in each move their hands close and open.
// No engine dependency, so it is tested in Tests/carry_test.cpp. The timings match the clips in Art/Bodies.

#include "RBMotion.h"

namespace RB
{
	enum class ELoad { Person, Vehicle, Pole, Light };
	// Hoist: overhead. Front: against the chest. Cradle: a person in both arms. Bat: a pole over the shoulder.
	enum class EHold { None, Hoist, Front, Cradle, Bat };

	// Strength comes from the character's stars.
	inline bool CanLift(int Strength, int Weight) { return Weight > 0 && Weight <= Strength; }

	// Only oversize arms reach over the head.
	inline EHold ChooseHold(ELoad Load, bool bGently, bool bOversize)
	{
		if (Load == ELoad::Pole) return EHold::Bat;
		if (Load == ELoad::Person && bGently) return EHold::Cradle;
		return bOversize ? EHold::Hoist : EHold::Front;
	}

	// Lighter things fly faster, up to a limit.
	inline float ThrowSpeed(int Strength, int Weight)
	{
		return std::min(4200.f, 3000.f * std::pow(static_cast<float>(Strength) / static_cast<float>(std::max(1, Weight)), 0.25f));
	}

	constexpr float PitchBoost = 1.3f; // a pitch, against an ordinary throw

	// A spin throw: round and round on the spot, faster and faster, and it leaves the harder for it.
	struct FWhirl
	{
		static constexpr float Slowest = 5.f, Fastest = 13.f; // radians a second
		static constexpr float WindUp = 1.6f;                 // seconds to get up to full speed

		float Omega = Slowest;
		float Turned = 0.f;

		// Returns how far round to turn this frame.
		float Step(float Dt)
		{
			Omega = std::min(Fastest, Omega + (Fastest - Slowest) / WindUp * Dt);
			Turned += Omega * Dt;
			return Omega * Dt;
		}
		float Charge() const { return (Omega - Slowest) / (Fastest - Slowest); }
		float Boost() const { return 1.2f + 0.9f * Charge(); }
		// Hits everything in reach once each time round.
		bool IsNewTurn(float Turn) const { return std::floor(Turned / Circle) > std::floor((Turned - Turn) / Circle); }
		// Whether turning this far from one heading passes another. Angles are in radians, any number of times round.
		static bool Passes(float From, float Turn, float Goal)
		{
			const float Ahead = std::fmod(std::fmod(Goal - From, Circle) + Circle, Circle);
			return Ahead <= Turn;
		}
		static constexpr float Circle = 6.2831853f;
	};

	// How much to throw upwards so that something arrives at the height it was aimed at.
	inline float Loft(float Distance, float Speed, float Gravity) { return std::min(900.f, 0.5f * Gravity * Distance / std::max(1.f, Speed)); }

	// Spinning goes on until told to stop, Flinging waits to face the right way, and Slowing is the follow-through.
	enum class ECarryStep { Empty, Taking, Holding, Throwing, Swinging, Lowering, Pitching, Spinning, Flinging, Slowing };
	enum class ECarryEvent { None, Grabbed, LetGo };

	// Walks through take, hold, then throw, swing or set down. Update reports the moments the hands close and open.
	struct FCarry
	{
		EHold Hold = EHold::None;
		ECarryStep Step = ECarryStep::Empty;
		float Time = 0.f;
		bool bHas = false;
		bool bFling = false; // let go of the pole at the end of this swing

		bool IsIdle() const { return Step == ECarryStep::Empty; }
		bool IsHolding() const { return Step == ECarryStep::Holding; }
		// Feet stay put while the whole body is doing the work.
		bool IsRooted() const { return !IsIdle() && !IsHolding(); }

		void Take(EHold InHold) { Hold = InHold; Go(ECarryStep::Taking); bHas = false; bFling = false; }
		void Throw() { if (IsHolding()) { bFling = Hold == EHold::Bat; Go(bFling ? ECarryStep::Swinging : ECarryStep::Throwing); } }
		void Pitch() { if (IsHolding()) Go(ECarryStep::Pitching); }
		void Spin() { if (IsHolding()) Go(ECarryStep::Spinning); }
		void Fling() { if (Step == ECarryStep::Spinning) Go(ECarryStep::Flinging); }
		// The moment a spin throw leaves the hands. Whoever turns the body decides when.
		void Open() { if (Step == ECarryStep::Flinging) { bHas = false; Go(ECarryStep::Slowing); } }
		bool IsWhirling() const { return Step == ECarryStep::Spinning || Step == ECarryStep::Flinging; }
		void Swing() { if (IsHolding() && Hold == EHold::Bat) { bFling = false; Go(ECarryStep::Swinging); } }
		void Lower() { if (IsHolding()) Go(ECarryStep::Lowering); }
		void Drop() { *this = FCarry(); }

		// Which whole-body clip is playing. Count means none.
		EMove Clip() const
		{
			switch (Step)
			{
			case ECarryStep::Taking: return Hold == EHold::Bat ? EMove::Rip : Hold == EHold::Cradle ? EMove::Scoop : EMove::Lift;
			case ECarryStep::Throwing: return EMove::Throw;
			case ECarryStep::Swinging: return EMove::Swing;
			case ECarryStep::Pitching: return EMove::Pitch;
			case ECarryStep::Spinning: case ECarryStep::Flinging: case ECarryStep::Slowing: return EMove::Spin;
			case ECarryStep::Lowering: return Hold == EHold::Cradle ? EMove::SetDown : EMove::Lower;
			default: return EMove::Count;
			}
		}
		// What the arms do while the legs walk, run or jump.
		EMove Arms() const
		{
			if (!IsHolding()) return EMove::Count;
			return Hold == EHold::Bat ? EMove::Bat : Hold == EHold::Cradle ? EMove::Cradle : EMove::Hold;
		}
		// The part of a swing in which the pole hurts.
		bool IsStriking() const { return Step == ECarryStep::Swinging && Time > 0.17f && Time < 0.36f; }

		ECarryEvent Update(float Dt)
		{
			if (IsIdle()) return ECarryEvent::None;
			const float Before = Time;
			Time += Dt;
			ECarryEvent Event = ECarryEvent::None;
			switch (Step)
			{
			case ECarryStep::Taking:
				if (!bHas && Passed(Before, Hold == EHold::Bat ? 0.21f : Hold == EHold::Cradle ? 0.32f : 0.29f)) { bHas = true; Event = ECarryEvent::Grabbed; }
				if (Time >= (Hold == EHold::Bat ? 1.05f : Hold == EHold::Cradle ? 0.80f : 0.72f)) Go(ECarryStep::Holding);
				break;
			case ECarryStep::Throwing:
				if (bHas && Passed(Before, 0.26f)) { bHas = false; Event = ECarryEvent::LetGo; }
				if (Time >= 0.62f) Drop();
				break;
			case ECarryStep::Swinging:
				if (bHas && bFling && Passed(Before, 0.245f)) { bHas = false; Event = ECarryEvent::LetGo; }
				if (Time >= 0.66f) { if (bHas) Go(ECarryStep::Holding); else Drop(); }
				break;
			case ECarryStep::Pitching:
				if (bHas && Passed(Before, 0.36f)) { bHas = false; Event = ECarryEvent::LetGo; }
				if (Time >= 0.74f) Drop();
				break;
			case ECarryStep::Slowing:
				if (Time >= 0.3f) Drop();
				break;
			case ECarryStep::Lowering:
				if (bHas && Passed(Before, 0.38f)) { bHas = false; Event = ECarryEvent::LetGo; }
				if (Time >= (Hold == EHold::Cradle ? 0.74f : 0.62f)) Drop();
				break;
			default:
				break;
			}
			return Event;
		}

	private:
		void Go(ECarryStep Next) { Step = Next; Time = 0.f; }
		bool Passed(float Before, float Moment) const { return Before < Moment && Time >= Moment; }
	};
}
