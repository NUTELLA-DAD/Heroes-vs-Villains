#pragma once

// Hand to hand: strikes that chain, blocks, and parries. No engine dependency, so it is tested in Tests/combo_test.cpp.
//
// A press is remembered for a moment, so tapping early or late still flows into the next blow. Timings are in seconds and
// match the clips made by bodies.py: Hit is when the fist arrives, Cancel is when the next move may take over.

#include <algorithm>
#include "RBMotion.h"

namespace RB
{
	struct FStrike
	{
		EMove Clip;
		float Hit, Cancel, End;
		float Hurt;   // share of the fighter's punch power
		float Reach;  // cm, for a normal-sized body
		float Push;   // cm/s away from the fighter
		float Lift;   // cm/s upwards
		float Lunge;  // cm the fighter will step in to reach someone
		float Stop;   // seconds both of them freeze when it lands
		float Smash;  // how hard it hits walls and cars, as a share of punch power; 0 leaves them alone
		bool bHeavy;  // breaks a guard faster, and knocks people off their feet
		int Light, Heavy; // which strike follows
	};

	enum : int { NoStrike = -1, SJab, SCross, SHook, SKick, SUppercut, SHeavy, SAirKick, SAirSmash, StrikeCount };

	inline const FStrike& StrikeAt(int I)
	{
		static const FStrike All[StrikeCount] =
		{
			//  clip              hit   cancel end   hurt  reach push  lift  lunge stop  smash heavy  light    heavy
			{ EMove::Jab,       .09f, .17f, .30f, .17f, 185.f, 140.f,   0.f, 230.f, .035f, .35f, false, SCross,   SUppercut },
			{ EMove::Cross,     .12f, .21f, .38f, .20f, 190.f, 170.f,   0.f, 230.f, .045f, .45f, false, SHook,    SUppercut },
			{ EMove::Attack,    .13f, .25f, .52f, .24f, 190.f, 200.f,   0.f, 230.f, .055f, .60f, false, SKick,    SHeavy },
			{ EMove::Kick,      .20f, .40f, .62f, .40f, 215.f, 950.f, 420.f, 260.f, .090f, 1.0f, true,  SJab,     SHeavy },
			{ EMove::Uppercut,  .17f, .30f, .56f, .30f, 190.f,  60.f, 980.f, 230.f, .085f, .70f, true,  SAirKick, SHeavy },
			{ EMove::Heavy,     .30f, .50f, .78f, .55f, 215.f, 1150.f, 520.f, 320.f, .110f, 1.3f, true, SJab,     SHeavy },
			{ EMove::Kick,      .16f, .28f, .50f, .22f, 215.f, 160.f, 380.f, 300.f, .050f, .50f, false, SAirKick, SAirSmash },
			{ EMove::Heavy,     .26f, .45f, .70f, .50f, 225.f, 500.f, -1500.f, 300.f, .110f, 1.2f, true, SJab,    SHeavy },
		};
		return All[I];
	}

	struct FCombo
	{
		int Now = NoStrike;
		float Clock = 0.f;
		int Chain = 0;     // blows in a row, for the counter on screen

		static constexpr float Remember = 0.28f, Grace = 0.32f;

		void Press(bool bHeavy) { Wanted = bHeavy ? 2 : 1; WantedFor = Remember; }
		bool IsBusy() const { return Now != NoStrike; }
		const FStrike& Strike() const { return StrikeAt(Now); }
		// Free to walk off, block or dodge out of the end of a blow.
		bool CanLeave() const { return Now == NoStrike || Clock >= Strike().Cancel; }
		bool IsWindingUp() const { return Now != NoStrike && Clock < Strike().Hit; }
		void Stop() { Now = Last = NoStrike; Wanted = 0; Since = 0.f; }

		struct FStep { bool bStarted = false, bLands = false, bEnded = false; };
		FStep Step(float Dt, bool bAir)
		{
			FStep Out;
			WantedFor -= Dt;
			if (WantedFor <= 0.f) Wanted = 0;
			if (Now != NoStrike)
			{
				const float Before = Clock;
				Clock += Dt;
				Out.bLands = Before < Strike().Hit && Clock >= Strike().Hit;
				if (Clock >= Strike().End) { Last = Now; Now = NoStrike; Since = 0.f; Out.bEnded = true; }
			}
			else if (Last != NoStrike && (Since += Dt) > Grace) { Last = NoStrike; Chain = 0; }

			// A blow always lands before the next one may start, however long the frame was.
			if (Wanted == 0 || !CanLeave() || Out.bLands) return Out;
			const int From = Now != NoStrike ? Now : Last;
			const bool bHeavy = Wanted == 2;
			int Next = From == NoStrike ? (bHeavy ? SHeavy : SJab) : bHeavy ? StrikeAt(From).Heavy : StrikeAt(From).Light;
			const bool bAirStrike = Next == SAirKick || Next == SAirSmash;
			if (bAir && !bAirStrike) Next = bHeavy ? SAirSmash : SAirKick;
			else if (!bAir && bAirStrike) Next = Next == SAirSmash ? SHeavy : SJab;
			Chain = From == NoStrike ? 1 : Chain + 1;
			Now = Next;
			Last = NoStrike;
			Clock = 0.f;
			Wanted = 0;
			Out.bStarted = true;
			return Out;
		}

	private:
		int Wanted = 0, Last = NoStrike;
		float WantedFor = 0.f, Since = 0.f;
	};

	// The fastest a knock may leave someone going, in cm/s, given how fast they already were and how fast the knock alone would send them.
	inline double MostKnocked(double Before, double Knock) { return std::max({ Before, Knock, 2600.0 }); }

	struct FGuard
	{
		enum EResult { Open, Blocked, Parried, Broken };
		static constexpr float ParryWindow = 0.16f, Full = 100.f, BrokenFor = 1.1f;

		float Strength = Full;
		float Held = 0.f;      // how long it has been up
		float BrokenLeft = 0.f;
		bool bUp = false;

		void Update(float Dt, bool bWanted)
		{
			BrokenLeft = std::max(0.f, BrokenLeft - Dt);
			Rested += Dt;
			if (Rested > 0.8f) Strength = std::min(Full, Strength + 45.f * Dt);
			const bool bNow = bWanted && BrokenLeft <= 0.f;
			Held = bNow && bUp ? Held + Dt : 0.f;
			bUp = bNow;
		}
		EResult Take(float Amount, bool bHeavy, bool bFromAhead)
		{
			if (!bUp || !bFromAhead) return Open;
			Rested = 0.f;
			if (Held <= ParryWindow) return Parried;
			Strength -= Amount * 0.8f + (bHeavy ? 35.f : 8.f);
			if (Strength > 0.f) return Blocked;
			Strength = Full * 0.5f;
			BrokenLeft = BrokenFor;
			bUp = false;
			return Broken;
		}

	private:
		float Rested = 10.f;
	};

	constexpr float BlockedShare = 0.12f; // of the damage gets through a block
}
