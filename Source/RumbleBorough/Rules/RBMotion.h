#pragma once

// Chooses how much of each animation clip shows at any moment. No engine dependency, so it is tested in Tests/motion_test.cpp.
//
// Three things keep movement clean: nothing ever switches instantly, it blends; walking and running advance by distance
// covered rather than by time, so planted feet stay put at any speed; and the body above the hips has its own weights, so
// anyone can walk, run or jump with their hands full.

#include <algorithm>
#include <cmath>

namespace RB
{
	enum class EMove { Idle, Walk, Run, Panic, Wave, Jump, Fall, Land, Attack, AttackB, Guard, Hit, Lift, Hold, Throw, Lower, Scoop, Cradle, SetDown, Held, Cradled, Rip, Bat, Swing, Aim, Shoot,
		Stance, Jab, Cross, Uppercut, Kick, Heavy, Block, BlockHit, Dodge, HitB, Down, GetUp, Pitch, Spin, Dangle, Lash, Cling, Crawl,
		Mallet, MalletB, Smash, Upswing, Count };
	constexpr int MoveCount = static_cast<int>(EMove::Count);

	// Walk, Run and Panic share one step cycle.
	inline bool IsStep(EMove M) { return M == EMove::Walk || M == EMove::Run || M == EMove::Panic; }
	// These play once and hold their last frame.
	inline bool IsOnce(EMove M)
	{
		switch (M)
		{
		case EMove::Jump: case EMove::Land: case EMove::Attack: case EMove::AttackB: case EMove::Hit: case EMove::Lift: case EMove::Throw:
		case EMove::Lower: case EMove::Scoop: case EMove::SetDown: case EMove::Rip: case EMove::Swing: case EMove::Shoot:
		case EMove::Jab: case EMove::Cross: case EMove::Uppercut: case EMove::Kick: case EMove::Heavy: case EMove::BlockHit: case EMove::Dodge: case EMove::HitB: case EMove::Down: case EMove::GetUp: case EMove::Pitch: case EMove::Lash:
		case EMove::Mallet: case EMove::MalletB: case EMove::Smash: case EMove::Upswing: return true;
		default: return false;
		}
	}

	struct FMotionMix
	{
		// Filled in from the clips a body has. A length of 0 means the clip is missing.
		float Length[MoveCount] = {};
		// Distance covered by one full step cycle, in the same units as speed.
		float WalkCycle = 90.f, RunCycle = 308.f;
		// The same for crawling up a wall. The one body that can sets its own.
		float CrawlCycle = 90.f;

		float Weight[MoveCount] = {}; // hips and legs
		float Upper[MoveCount] = {};  // everything above the hips
		float Time[MoveCount] = {};
		float Phase = 0.f;
		float Pace = 0.f;
		EMove Current = EMove::Idle;

		FMotionMix() { Weight[0] = Upper[0] = 1.f; }

		void Restart(EMove M, float At = 0.f) { Time[static_cast<int>(M)] = At; }

		// Speed is at normal body size, in cm/s. Ask for Run to walk or run as speed requires, or Panic to flee.
		// Arms, unless it is Count, replaces the move above the hips.
		void Update(EMove Wanted, float Speed, float Dt, EMove Arms = EMove::Count)
		{
			if (Wanted != Current)
			{
				Current = Wanted;
				if (IsOnce(Wanted)) Restart(Wanted);
			}
			Pace += (Speed - Pace) * Ease(14.f, Dt);

			float Goal[MoveCount] = {};
			if (IsStep(Wanted))
			{
				const float Running = Clamp01((Pace - 200.f) / 240.f);
				const float Walking = (1.f - Running) * Clamp01(Pace / 90.f);
				Goal[static_cast<int>(EMove::Walk)] = Walking;
				Goal[static_cast<int>(Wanted == EMove::Panic ? EMove::Panic : EMove::Run)] = Running;
				Goal[static_cast<int>(EMove::Idle)] = 1.f - Walking - Running;
			}
			else
			{
				Goal[static_cast<int>(Wanted)] = 1.f;
			}
			float UpperGoal[MoveCount] = {};
			if (Arms != EMove::Count) UpperGoal[static_cast<int>(Arms)] = 1.f;
			else std::copy(Goal, Goal + MoveCount, UpperGoal);
			FillGaps(Goal);
			FillGaps(UpperGoal);

			// Strikes and landings cut in fast; everything else eases over about a fifth of a second.
			for (int I = 0; I < MoveCount; ++I)
			{
				// A held pose starts from its beginning, which is where picking up leaves off.
				if (static_cast<EMove>(I) == Arms && Upper[I] <= 0.f && Weight[I] <= 0.f) Time[I] = 0.f;
			}
			Approach(Weight, Goal, Ease(IsOnce(Wanted) ? 26.f : 11.f, Dt));
			Approach(Upper, UpperGoal, Ease(IsOnce(Wanted) || Arms != EMove::Count ? 26.f : 11.f, Dt));

			const float Walk = Weight[static_cast<int>(EMove::Walk)];
			const float Run = Weight[static_cast<int>(EMove::Run)] + Weight[static_cast<int>(EMove::Panic)];
			const float Cycle = Walk + Run > 0.001f ? (WalkCycle * Walk + RunCycle * Run) / (Walk + Run) : WalkCycle;
			Phase = std::fmod(Phase + Pace * Dt / std::max(Cycle, 1.f), 1.f);

			for (int I = 0; I < MoveCount; ++I)
			{
				const EMove M = static_cast<EMove>(I);
				if (Length[I] <= 0.f) continue;
				if (IsStep(M)) Time[I] = Phase * Length[I];
				else if (M == EMove::Crawl) Time[I] = std::fmod(Time[I] + Pace * Dt / std::max(CrawlCycle, 1.f) * Length[I], Length[I]);
				else if (IsOnce(M)) Time[I] = std::min(Time[I] + Dt, Length[I]);
				else Time[I] = std::fmod(Time[I] + Dt, Length[I]);
			}
		}

	private:
		static float Clamp01(float V) { return std::min(1.f, std::max(0.f, V)); }
		// The same feel at any frame rate.
		static float Ease(float Rate, float Dt) { return 1.f - std::exp(-Rate * Dt); }
		static void Approach(float (&W)[MoveCount], const float (&Goal)[MoveCount], float Blend)
		{
			float Sum = 0.f;
			for (int I = 0; I < MoveCount; ++I)
			{
				W[I] += (Goal[I] - W[I]) * Blend;
				if (Goal[I] <= 0.f && W[I] < 0.002f) W[I] = 0.f;
				Sum += W[I];
			}
			for (float& One : W) One /= std::max(Sum, 1e-6f);
		}
		void FillGaps(float (&Goal)[MoveCount]) const
		{
			Redirect(Goal, EMove::Pitch, EMove::Throw);
			Redirect(Goal, EMove::Spin, EMove::Hold);
			Redirect(Goal, EMove::Dangle, EMove::Fall);
			Redirect(Goal, EMove::Lash, EMove::Attack);
			Redirect(Goal, EMove::Crawl, EMove::Cling);
			Redirect(Goal, EMove::Cling, EMove::Fall);
			Redirect(Goal, EMove::Mallet, EMove::Attack);
			Redirect(Goal, EMove::MalletB, EMove::AttackB);
			Redirect(Goal, EMove::Smash, EMove::Heavy);
			Redirect(Goal, EMove::Upswing, EMove::Uppercut);
			Redirect(Goal, EMove::Jab, EMove::AttackB);
			for (const EMove M : { EMove::Cross, EMove::Uppercut, EMove::Kick, EMove::Heavy }) Redirect(Goal, M, EMove::Attack);
			Redirect(Goal, EMove::BlockHit, EMove::Block);
			Redirect(Goal, EMove::Block, EMove::Guard);
			Redirect(Goal, EMove::Dodge, EMove::Run);
			Redirect(Goal, EMove::HitB, EMove::Hit);
			Redirect(Goal, EMove::Down, EMove::Hit);
			Redirect(Goal, EMove::GetUp, EMove::Land);
			Redirect(Goal, EMove::Panic, EMove::Run);
			Redirect(Goal, EMove::Walk, EMove::Run);
			Redirect(Goal, EMove::AttackB, EMove::Attack);
			Redirect(Goal, EMove::Swing, EMove::Attack);
			Redirect(Goal, EMove::Shoot, EMove::Aim);
			Redirect(Goal, EMove::Aim, EMove::Guard);
			Redirect(Goal, EMove::Throw, EMove::Attack);
			Redirect(Goal, EMove::Held, EMove::Fall);
			Redirect(Goal, EMove::Fall, EMove::Jump);
			for (int I = 1; I < MoveCount; ++I) Redirect(Goal, static_cast<EMove>(I), EMove::Idle);
		}
		// A missing clip hands its share to the next best one.
		void Redirect(float (&Goal)[MoveCount], EMove From, EMove To) const
		{
			const int F = static_cast<int>(From), T = static_cast<int>(To);
			if (Length[F] > 0.f || Goal[F] <= 0.f) return;
			Goal[T] += Goal[F];
			Goal[F] = 0.f;
		}
	};
}
