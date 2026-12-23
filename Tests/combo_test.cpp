// g++ -std=c++17 -I../Source/RumbleBorough combo_test.cpp -o combo_test && ./combo_test
#include "Rules/RBCombo.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

// Taps every Gap seconds. A negative Heavy never presses heavy, otherwise the tap with that number is heavy.
static std::vector<int> Play(float Gap, int Taps, int Heavy, float Dt, int* Landed = nullptr, bool bAir = false)
{
	FCombo C; std::vector<int> Made; int Tap = 0, Hits = 0;
	for (float T = 0; T < Gap * Taps + 1.5f; T += Dt)
	{
		if (Tap < Taps && T >= Gap * Tap) { C.Press(Tap == Heavy); ++Tap; }
		const FCombo::FStep S = C.Step(Dt, bAir);
		if (S.bStarted) Made.push_back(C.Now);
		Hits += S.bLands;
	}
	if (Landed) *Landed = Hits;
	return Made;
}

int main()
{
	int Hits = 0;
	Check(Play(.22f, 4, -1, 1 / 60.f, &Hits) == std::vector<int>({ SJab, SCross, SHook, SKick }) && Hits == 4, "four taps make jab, cross, hook, kick, and all four land");
	Check(Play(.45f, 4, -1, 1 / 60.f) == std::vector<int>({ SJab, SCross, SHook, SKick }), "slow tapping still chains");
	Check(Play(.9f, 3, -1, 1 / 60.f) == std::vector<int>({ SJab, SJab, SJab }), "waiting starts again from the jab");
	Check(Play(.22f, 2, 1, 1 / 60.f) == std::vector<int>({ SJab, SUppercut }), "heavy after a jab launches");
	Check(Play(.22f, 1, 0, 1 / 60.f) == std::vector<int>({ SHeavy }), "heavy on its own is the haymaker");
	Check(Play(.25f, 2, 1, 1 / 60.f, nullptr, true) == std::vector<int>({ SAirKick, SAirSmash }), "in the air it is a kick, then a smash downwards");
	Play(.22f, 4, -1, 1 / 12.f, &Hits);
	Check(Hits >= 3, "blows still land at 12 frames a second");
	FCombo C; C.Press(false); C.Step(.016f, false);
	Check(!C.CanLeave() && C.IsWindingUp(), "committed until the blow is thrown");
	for (int I = 0; I < 12; ++I) C.Step(.016f, false);
	Check(C.CanLeave(), "free to block or dodge right after it");
	for (int I = 0; I < StrikeCount; ++I) { const FStrike& S = StrikeAt(I); Check(S.Hit < S.Cancel && S.Cancel < S.End && S.Hit <= .30f, "each strike hits, then frees you, then ends"); }

	FGuard G; G.Update(.016f, true);
	Check(G.Take(20, false, true) == FGuard::Parried, "a block raised just in time is a parry");
	for (int I = 0; I < 20; ++I) G.Update(.016f, true);
	Check(G.Take(20, false, false) == FGuard::Open, "no protection from behind");
	Check(G.Take(20, false, true) == FGuard::Blocked, "a held block holds");
	int Blows = 1; while (G.Take(25, true, true) == FGuard::Blocked) ++Blows;
	Check(Blows <= 3 && G.BrokenLeft > 1.f, "heavy blows break a guard within three");
	G.Update(.5f, true); Check(!G.bUp, "a broken guard cannot go straight back up");
	G.Update(.7f, true); G.Update(.1f, true); Check(G.bUp, "but recovers");
	Check(MostKnocked(0, 800) == 2600 && MostKnocked(0, 4500) == 4500, "one blow throws as far as it always did");
	double Speed = 0; for (int I = 0; I < 4; ++I) Speed = std::min(Speed + 3200, MostKnocked(Speed, 3200));
	Check(Speed == 3200, "four at once throw no further than one");
	std::puts("All combo tests passed");
}
