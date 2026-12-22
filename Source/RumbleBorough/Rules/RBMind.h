#pragma once

// How a crowd fights without everyone piling on at once. No engine dependency, so it is tested in Tests/mind_test.cpp.

#include <algorithm>
#include <cmath>

namespace RB
{
	// How many may trade blows with one target at the same time. The rest circle, and step in when someone falls back.
	inline int AttackersAllowed(bool bPlayer, int TargetStars) { return bPlayer ? 2 + (TargetStars >= 4 ? 1 : 0) : 2; }

	// Chances for each star of skill, rolled once per blow aimed at them.
	inline float BlockChance(int Stars, bool bHeavy) { return std::clamp((0.14f + 0.11f * static_cast<float>(Stars)) * (bHeavy ? 0.6f : 1.f), 0.f, 0.6f); }
	inline float DodgeChance(int Stars, bool bHeavy) { return std::clamp((0.05f + 0.06f * static_cast<float>(Stars)) * (bHeavy ? 1.8f : 1.f), 0.f, 0.5f); }

	// Everyone waiting gets their own place on a ring around the target, spread so that some end up behind it.
	inline double RingAngle(int Place, int Of, double Turn) { return Turn + 6.283185307 * Place / std::max(1, Of); }

	// Aim where a moving target will be by the time a shot arrives. Skill 0 aims at where it is now, 1 leads it fully.
	inline double LeadTime(double Distance, double ShotSpeed, double Skill) { return std::min(0.8, Distance / std::max(1.0, ShotSpeed)) * Skill; }

	// Who to go for: near, preferably the player, and preferably whoever they are already fighting. Lower is better.
	inline double TargetCost(double Distance, bool bPlayer, bool bCurrent) { return Distance * (bPlayer ? 0.5 : 1.0) * (bCurrent ? 0.75 : 1.0); }
}
