#pragma once

// Where doors, stairs and furniture go inside a building. A story is two cells tall, and cells are 200 across.
// The stairs always fill the same four cells near one corner, so they line up from the street to the roof.

#include <cstdint>

namespace RB
{
struct FRooms
{
	int NX = 0, NY = 0;

	static constexpr int StairFrom = 1, StairTo = 2; // in both directions
	static constexpr int Hall = 3;                   // the row the stairs open onto, kept clear on every story
	static constexpr double StepRise = 20.0, StepRun = 29.0, Landing = 110.0;
	static constexpr int StepsPerFlight = 10;

	static bool IsStair(int X, int Y) { return X >= StairFrom && X <= StairTo && Y >= StairFrom && Y <= StairTo; }
	bool IsInterior(int X, int Y) const { return X > 0 && Y > 0 && X < NX - 1 && Y < NY - 1; }

	// One door at the front and one at the back, both clear of the stairs.
	int DoorX(bool bFront) const { return bFront ? NX - 2 : NX / 2; }
	bool IsDoor(int X, int Y, int Z) const { return Z == 0 && ((Y == 0 && X == DoorX(true)) || (Y == NY - 1 && X == DoorX(false))); }

	// Wide buildings get a wall across, on the near side of this column of cells. Zero means there is none.
	int WallX() const { return NX >= 7 ? 4 : 0; }
	bool HasWall(int X, int Y) const { return WallX() > 0 && X == WallX() && Y != Hall; }

	// Kept free of furniture, so there is always a way from both doors to the stairs.
	bool IsWay(int X, int Y) const { return Y == Hall || (X == DoorX(true) && Y <= Hall) || (X == DoorX(false) && Y >= Hall); }
};
}
