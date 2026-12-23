#pragma once

// How a leader directs the police. No engine dependency, so it is tested in Tests/squad_test.cpp.

#include <algorithm>
#include <cmath>

namespace RB
{
	enum class ESquadOrder { Hold, Attack, Evacuate };

	// How many officers answer one order, nearest first.
	constexpr int SquadSize = 6;
	// Foes this close to where the leader points make it an attack, and officers sent there deal with everyone this close to it.
	constexpr double AttackPoint = 600.0, AttackArea = 1100.0;
	// Officers holding a point take on whoever comes this near, but are not lured further from it than the leash.
	constexpr double HoldSight = 1200.0, HoldLeash = 700.0;
	// Seconds a point is held before officers go back to their rounds, and for how long they stay where an attack ended.
	constexpr float HoldLasts = 60.f, HoldAfterAttack = 20.f;
	// Holding the order button this long calls everyone back instead.
	constexpr float RallyHold = 0.35f;
	constexpr float RallyRange = 2500.f, RallyLasts = 10.f, RallyRest = 18.f, RallyDamage = 1.35f, RallyHeal = 0.3f;

	// What pointing somewhere means: at a civilian, get people out; at a foe or a spot with foes around it, attack; otherwise, hold.
	inline ESquadOrder OrderFor(bool bFoe, bool bCivilian, int FoesNear)
	{
		if (bFoe) return ESquadOrder::Attack;
		if (bCivilian) return ESquadOrder::Evacuate;
		return FoesNear > 0 ? ESquadOrder::Attack : ESquadOrder::Hold;
	}

	struct FSpot { double X, Y; };

	// Officers holding a point stand in a ring around it. One alone stands on it.
	inline FSpot HoldSpot(int Place, int Of)
	{
		if (Of <= 1) return { 0.0, 0.0 };
		const double Angle = 6.283185307 * Place / Of, Radius = 130.0 + 20.0 * Of;
		return { std::cos(Angle) * Radius, std::sin(Angle) * Radius };
	}

	// Officers following the leader walk in pairs behind them: X is forwards, Y is to the right.
	inline FSpot FollowSpot(int Place) { return { -190.0 - 150.0 * (Place / 2), Place % 2 ? 130.0 : -130.0 }; }

	// Foes sorted by distance are shared out, so the whole squad does not jump on the first one. Two to each while there are enough officers.
	inline int SuspectFor(int Place, int Officers, int Foes)
	{
		if (Foes <= 0) return -1;
		const int Each = std::max(1, std::min(2, Officers / Foes));
		return (Place / Each) % Foes;
	}

	// Whether an officer holding a point should leave a fight and go back to it.
	inline bool TooFarFromPost(double FromPost) { return FromPost > HoldLeash; }
}
