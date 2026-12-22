#pragma once

// Stars: one number per character sets how tough, strong and destructive they are.
// No engine dependency, so it is tested in Tests/stars_test.cpp.
//
// 0 civilians. 1 police and thugs. 2 fighters. 3 one strong power. 4 heavy hitters. 5 takes a full team.

namespace RB
{
	constexpr int MaxStars = 5;

	struct FRank
	{
		float Health;
		int Strength;  // the heaviest load it can lift: 1 trash can or person, 2 planter, 3 car, 4 bus
		float Punch;   // melee power before Damage
		float Damage;  // multiplies every hit, to people and buildings
	};

	inline const FRank& RankOf(int Stars)
	{
		static const FRank Ranks[MaxStars + 1] =
		{
			{ 50.f, 0, 20.f, 0.4f },
			{ 80.f, 1, 40.f, 0.6f },
			{ 170.f, 2, 90.f, 0.85f },
			{ 220.f, 3, 100.f, 1.f },
			{ 320.f, 4, 115.f, 1.3f },
			{ 450.f, 5, 140.f, 1.7f },
		};
		return Ranks[Stars < 0 ? 0 : Stars > MaxStars ? MaxStars : Stars];
	}
}
