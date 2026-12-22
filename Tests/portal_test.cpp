// g++ -std=c++17 -I../Source/RumbleBorough portal_test.cpp -o portal_test && ./portal_test
#include "Rules/RBPortal.h"
#include <cstdio>
#include <cstdlib>
using namespace RB;

static void Check(bool bOk, const char* What) { std::printf("%s %s\n", bOk ? "ok  " : "FAIL", What); if (!bOk) std::exit(1); }
static bool Near(const FVec3& A, const FVec3& B) { return (A - B).Size() < 1e-6; }

int main()
{
	const FGate Floor = FGate::Facing({ 0, 0, 0 }, { 0, 0, 1 }), Ceiling = FGate::Facing({ 5000, 0, 3000 }, { 0, 0, -1 });
	const FGate East = FGate::Facing({ 100, 0, 150 }, { 1, 0, 0 }), West = FGate::Facing({ -900, 40, 150 }, { -1, 0, 0 }), North = FGate::Facing({ 0, 700, 150 }, { 0, 1, 0 });

	Check(Near(Through(Floor, East, { 0, 0, -2000 }), { 2000, 0, 0 }), "a fall into the floor becomes a launch out of a wall");
	Check(Near(Through(Floor, Ceiling, { 0, 0, -2000 }), { 0, 0, -2000 }), "floor to ceiling keeps you falling");
	Check(Near(Through(East, West, { -800, 0, 0 }), { -800, 0, 0 }), "walls back to back let you walk straight on");
	Check(Near(Through(East, East, { -800, 0, 0 }), { 800, 0, 0 }), "the same facing sends a shot straight back");
	Check(Near(Through(East, North, { -800, 0, 100 }), { 0, 800, 100 }), "a corner turns you and keeps up as up");

	for (const FGate* A : { &Floor, &Ceiling, &East, &West, &North }) for (const FGate* B : { &Floor, &Ceiling, &East, &West, &North })
	{
		const FVec3 V{ 320, -870, 140 }, P{ 12, 34, 56 };
		if (std::fabs(Through(*A, *B, V).Size() - V.Size()) > 1e-6) Check(false, "speed is kept at every angle");
		if (!Near(Through(*B, *A, Through(*A, *B, V)), V) || !Near(PointThrough(*B, *A, PointThrough(*A, *B, P)), P)) Check(false, "going back undoes going in");
		if (ExitVelocity(*A, *B, A->Out * -1.0).Dot(B->Out) < 259.9) Check(false, "nothing gets stuck in the opening");
		const FVec3 R = Through(*A, *B, A->Side).Cross(Through(*A, *B, A->Out)) - Through(*A, *B, A->Side.Cross(A->Out));
		if (R.Size() > 1e-6) Check(false, "left never becomes right");
	}
	Check(true, "every pair of angles keeps speed, reverses cleanly and is never mirrored");

	Check(IsEntering(Floor, 170, { 20, 0, 90 }, { 0, 0, 0 }, 90, 1 / 60.0), "standing on a floor portal drops you in");
	Check(IsEntering(Floor, 170, { 0, 0, 240 }, { 0, 0, -6000 }, 90, 1 / 60.0), "a fast fall is caught before it lands");
	Check(!IsEntering(Floor, 170, { 0, 0, 95 }, { 0, 0, 900 }, 90, 1 / 60.0), "popping out does not drop you back in");
	Check(IsEntering(East, 170, { 150, 0, 90 }, { -600, 0, 0 }, 42, 1 / 60.0) && !IsEntering(East, 170, { 150, 0, 90 }, { 0, 600, 0 }, 42, 1 / 60.0), "walking past a wall portal is safe, walking into it is not");
	Check(!IsEntering(East, 170, { 150, 200, 90 }, { -600, 0, 0 }, 42, 1 / 60.0), "missing the opening means hitting the wall");
	Check(std::fabs(RayHits(East, 170, { 1100, 0, 150 }, { -1, 0, 0 }) - 1000) < 1e-6 && RayHits(East, 170, { -500, 0, 150 }, { 1, 0, 0 }) < 0 && RayHits(East, 170, { 1100, 200, 150 }, { -1, 0, 0 }) < 0, "beams only enter from the front, inside the ring");

	// What you see is what you hit: a slanted shot stays on the line the view through the portal shows.
	for (const FGate* A : { &Floor, &Ceiling, &East, &West, &North }) for (const FGate* B : { &Floor, &Ceiling, &East, &West, &North })
	{
		const FVec3 Eye = A->At + A->Out * 400 + A->Side * 900 + A->Up * 60, Hole = A->At + A->Side * -80 + A->Up * 40, Dir = (Hole - Eye).Unit();
		const FVec3 SeenEye = PointThrough(*A, *B, Eye), SeenDir = Through(*A, *B, Dir);
		for (const double Clear : { 25.0, 260.0 })
		{
			const FVec3 From = ExitPoint(*A, *B, Hole, Dir, Clear) - SeenEye;
			if ((From - SeenDir * From.Dot(SeenDir)).Size() > 1e-6) Check(false, "a slanted shot comes out on the line you see");
		}
		if ((ExitVelocity(*A, *B, Dir * 3000).Unit() - SeenDir).Size() > 1e-6) Check(false, "a slanted throw keeps its angle");
	}
	Check(true, "slanted shots and throws follow the line you see, at every pair of angles");
	std::puts("All portal tests passed");
}
