// g++ -std=c++20 -I../Source/RumbleBorough bubble_test.cpp -o bubble_test && ./bubble_test
#include "Rules/RBBubble.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }

int main()
{
	bool bFits = true;
	for (const FInkLetter& L : InkLetters)
	{
		const int Points = std::accumulate(InkRings + L.Ring, InkRings + L.Ring + L.Rings, 0);
		bFits &= Points <= 64 && L.Corners % 3 == 0;
		for (int I = 0; I < L.Corners; ++I) bFits &= InkCorners[L.Corner + I] < Points;
	}
	Check(bFits, "every letter fits the space set aside for it");

	bool bSpelled = true, bFresh = true, bInside = true, bSmall = true;
	auto Try = [&](const char* Word, EHit Kind)
	{
		for (const char* C = Word; *C; ++C) bSpelled &= FBubbleArt::Find(*C) != nullptr;
		for (unsigned Seed = 0; Seed < 60; ++Seed) for (const float Age : { 0.02f, 0.2f })
		{
			FBubbleArt Art;
			Art.Draw(Word, Kind, Seed, Age, HitLook(Kind).Life, 500, 400, 60);
			const FInkPoint Half = FBubbleArt::Half(Word, 60);
			bSmall &= Art.Tris.size() < 6000;
			// Leaning lets the tips of a wide bubble poke out a little.
			if (Age > 0.1f) for (const FInkTri& T : Art.Tris) for (const FInkPoint& P : T.P) bInside &= std::abs(P.X - 500) < Half.X * 1.15f && std::abs(P.Y - 400) < Half.Y * 1.4f;
		}
	};
	for (int Kind = 0; Kind < 3; ++Kind) for (unsigned I = 0; I < 6; ++I)
	{
		Try(HitWords[Kind][I], static_cast<EHit>(Kind));
		for (const char* Last : HitWords[Kind]) bFresh &= std::strcmp(HitWord(static_cast<EHit>(Kind), I, Last), Last) != 0;
	}
	for (const char* Word : { "CLANG!", "CLONK!", "THWACK!", "CRUNCH!", "KRUNCH!", "KA-BOOM!", "WHAM!" }) Try(Word, EHit::Heavy);
	Check(bSpelled, "there is a letter for everything a bubble says");
	Check(bFresh, "no word comes up twice running");
	Check(bInside, "bubbles stay about the size they claim, so they can be kept on the screen");
	Check(bSmall, "a bubble is cheap to draw");

	for (int Kind = 0; Kind < 3; ++Kind)
	{
		const float Life = HitLook(static_cast<EHit>(Kind)).Life;
		float Top = 0.f, Jump = 0.f;
		for (float T = 0.001f; T < Life; T += 0.001f) { Top = std::max(Top, BubbleScale(T, Life)); Jump = std::max(Jump, std::abs(BubbleScale(T, Life) - BubbleScale(T - 0.001f, Life))); }
		Check(Top > 1.2f && Top < 1.35f && Jump < 0.03f, "jumps out past full size, with no jerks");
		Check(BubbleScale(Life - 0.002f, Life) < 0.05f && BubbleScale(Life, Life) == 0.f, "and shuts completely");
	}
	FBubbleArt A, B;
	A.Draw("POW!", EHit::Light, 7, 0.20f, 0.5f, 0, 0, 50);
	B.Draw("POW!", EHit::Light, 7, 0.20f, 0.5f, 0, 0, 50);
	bool bSame = A.Tris.size() == B.Tris.size();
	for (size_t I = 0; bSame && I < A.Tris.size(); ++I) bSame = A.Tris[I].P[2].X == B.Tris[I].P[2].X;
	Check(bSame, "a bubble keeps its shape from frame to frame");
	std::puts("All bubble tests passed");
}
