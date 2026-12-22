#pragma once

// What holds a bridge up. The deck hangs from towers and rests on both banks, and can only reach so far past either.

#include <queue>
#include <vector>

namespace RB
{
class FSpan
{
public:
	struct FTower { int X = 0; float Hp = 0.f; bool Standing() const { return Hp > 0.f; } };

	static constexpr int Reach = 3;       // how many blocks the deck can stretch from its nearest support
	static constexpr float DeckHp = 170.f;
	static constexpr float TowerHp = 650.f;

	int NX = 0, NY = 0;
	std::vector<float> Deck;
	std::vector<FTower> Towers;

	void Build(int InX, int InY, std::vector<int> TowersAt)
	{
		NX = InX; NY = InY;
		Deck.assign(size_t(NX * NY), DeckHp);
		Towers.clear();
		for (int X : TowersAt) Towers.push_back({ X, TowerHp });
	}

	int Index(int X, int Y) const { return X + NX * Y; }
	bool Standing(int I) const { return Deck[size_t(I)] > 0.f; }

	// Both return true if this hit was the last it could take.
	bool HitDeck(int I, float Damage) { return Hurt(Deck[size_t(I)], Damage); }
	bool HitTower(int I, float Damage) { return Hurt(Towers[size_t(I)].Hp, Damage); }

	// Removes and returns every deck block that nothing holds up any more. Call until it returns nothing.
	std::vector<int> Settle()
	{
		std::vector<int> Far(Deck.size(), 1 << 20), Falling;
		std::queue<int> Open;
		for (int I = 0; I < int(Deck.size()); ++I)
		{
			const int X = I % NX;
			bool bHeld = X == 0 || X == NX - 1;
			for (const FTower& Tower : Towers) bHeld |= Tower.Standing() && Tower.X == X;
			if (bHeld && Standing(I)) { Far[size_t(I)] = 0; Open.push(I); }
		}
		while (!Open.empty())
		{
			const int I = Open.front(), X = I % NX, Y = I / NX;
			Open.pop();
			for (const auto& Step : { std::pair<int, int>(1, 0), { -1, 0 }, { 0, 1 }, { 0, -1 } })
			{
				const int NextX = X + Step.first, NextY = Y + Step.second;
				if (NextX < 0 || NextY < 0 || NextX >= NX || NextY >= NY) continue;
				const int N = Index(NextX, NextY);
				if (Standing(N) && Far[size_t(I)] + 1 < Far[size_t(N)]) { Far[size_t(N)] = Far[size_t(I)] + 1; Open.push(N); }
			}
		}
		for (int I = 0; I < int(Deck.size()); ++I)
			if (Standing(I) && Far[size_t(I)] > Reach) Falling.push_back(I);
		for (int I : Falling) Deck[size_t(I)] = 0.f;
		return Falling;
	}

private:
	static bool Hurt(float& Hp, float Damage)
	{
		if (Hp <= 0.f) return false;
		Hp -= Damage;
		return Hp <= 0.f;
	}
};
}
