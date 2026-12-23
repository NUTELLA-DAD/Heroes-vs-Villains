// g++ -std=c++17 -I../Source/RumbleBorough crawl_test.cpp -o crawl_test && ./crawl_test
#include "Rules/RBCityPlan.h"
#include "Rules/RBCrawl.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }
static bool Near(const FVec3& A, const FVec3& B) { return (A - B).Size() < 1e-6; }

// Seconds until the tongue touches something this far off, or less than 0 if it never does.
static double TouchTime(double Away, double Dt)
{
	FTongue T;
	T.Flick();
	for (double Clock = Dt; Clock < 2; Clock += Dt) if (T.Step(Dt, Away)) return Clock;
	return -1;
}

int main()
{
	// A wall to the north: its normal points south.
	const FVec3 Out{ -1, 0, 0 };
	Check(Near(CrawlWay({ 1, 0, 0 }, Out), { 0, 0, 1 }), "pushing at the wall goes up it");
	Check(Near(CrawlWay({ -1, 0, 0 }, Out), { 0, 0, -1 }), "pulling back goes down");
	Check(Near(CrawlWay({ 0, 1, 0 }, Out), { 0, 1, 0 }), "sideways stays sideways");
	Check(Near(CrawlWay({ 0, 0, 0 }, Out), { 0, 0, 0 }), "no push, no movement");
	Check(Near(CrawlWay({ 1, 0, 0 }, { 0, 0, 1 }), { 0, 0, 0 }), "a floor is not a wall");
	bool bLong = true, bOn = true;
	for (double A = 0; A < 6.28; A += .1) for (double B = 0; B < 6.28; B += .1)
	{
		const FVec3 Wall{ std::cos(B), std::sin(B), 0 }, Way = CrawlWay({ std::cos(A), std::sin(A), 0 }, Wall);
		bLong &= std::fabs(Way.Size() - 1) < 1e-6;
		bOn &= std::fabs(Way.Dot(Wall)) < 1e-6;
	}
	Check(bLong, "every direction crawls at the same speed");
	Check(bOn, "and never into or off the wall");

	const FVec3 Edge{ 100, 200, 500 }, To{ 0, 1, 0 };
	Check(Near(CrawlRound(Edge, Out, To, 0), Edge + Out * FCrawl::Perch), "a corner starts on the old wall");
	Check(Near(CrawlRound(Edge, Out, To, std::acos(-1.0) / 2), Edge + To * FCrawl::Perch), "and ends on the new one");
	bool bRound = true;
	for (double T = 0; T < 1.57; T += .05) bRound &= std::fabs((CrawlRound(Edge, Out, To, T) - Edge).Size() - FCrawl::Perch) < 1e-6;
	Check(bRound, "the same distance from the edge all the way round");
	Check(FCrawl::Perch > 42, "the capsule fits between him and the wall");

	// Resting a ball against two edges, how far it sinks into the gap between them.
	const double Sinks = FCrawl::Palm - std::sqrt(FCrawl::Palm * FCrawl::Palm - PartyGap * PartyGap / 4);
	Check(PartyGap < FCrawl::Palm && Sinks < 3, "the gap between two buildings does not make him fall or dip");
	Check(FCrawl::Step + FCrawl::Perch - 30 > 40, "leaning out clears the widest ledge");

	std::printf("     touches at 5 m after %.2f s, at 26 m after %.2f s\n", TouchTime(500, 1 / 240.), TouchTime(FTongue::Reach, 1 / 240.));
	Check(TouchTime(FTongue::Reach, 1 / 60.) > 0 && TouchTime(FTongue::Reach, 1 / 60.) < 0.3, "the furthest strike lands in under a third of a second");
	Check(std::fabs(TouchTime(2000, 1 / 30.) - TouchTime(2000, 1 / 240.)) < 0.04, "and about as fast at 30 frames a second as at 240");
	FTongue T;
	Check(T.Flick() && !T.Flick(), "one strike at a time");
	int Touches = 0;
	double Longest = 0, Back = 0;
	for (double Clock = 0; Clock < 2; Clock += 1 / 60.)
	{
		Touches += T.Step(1 / 60., 1500);
		Longest = std::max(Longest, T.Length);
		if (Back == 0 && T.IsReady()) Back = Clock;
	}
	Check(Touches == 1, "it touches once");
	Check(Longest == 1500, "and goes no further than what it hits");
	Check(Back > 0.4 && Back < 1.0, "ready again within a second");
	T.Flick();
	while (!T.Step(1 / 60., 900)) {}
	T.Stick();
	for (int I = 0; I < 200; ++I) T.Step(1 / 60., 300);
	Check(T.IsShowing() && T.Length == 300, "stuck to something, it stays out and follows it");
	T.Return();
	for (int I = 0; I < 60; ++I) T.Step(1 / 60., 0);
	Check(T.IsReady(), "let go of, it comes back");
	T.Return();
	Check(T.IsReady(), "calling it back when it is already in does nothing");
	Check(LashHurt(0) < 1 && LashHurt(FTongue::Reach) > 1.2 && LashHurt(9e9) == LashHurt(FTongue::Reach), "it stings most at the tip");

	FHide H;
	Check(H.Begin() && H.IsOn() && !H.Begin(), "hidden");
	Check(!H.IsSettled(), "a shot already on its way does not give him away");
	for (int I = 0; I < 61; ++I) H.Step(1 / 60.);
	Check(H.IsSettled(), "but later ones do");
	H = FHide();
	H.Begin();
	int Ended = 0;
	double Hidden = 0;
	for (int I = 0; I < 600; ++I) { Hidden += H.IsOn() / 60.; Ended += H.Step(1 / 60.); }
	Check(Ended == 1 && std::fabs(Hidden - FHide::Lasts) < 0.05, "it wears off by itself, once");
	Check(!H.Begin(), "then needs a rest");
	for (int I = 0; I < 300; ++I) H.Step(1 / 60.);
	Check(H.Begin() && H.End() && !H.End() && !H.IsOn(), "and a blow ends it early");
	std::puts("All crawl tests passed");
}
