#pragma once

// Where traffic drives. Five wide avenues run north and south, five narrower streets cross them, and one more road runs
// east over the bridge.
// Everyone keeps right, stops for the lights, and turns round when the way ahead is gone.

#include <algorithm>
#include <cmath>
#include <vector>

namespace RB
{
constexpr double PitchX = 5800.0;      // from one avenue to the next
constexpr double PitchY = 3400.0;      // from one street to the next
constexpr double HalfAvenue = 780.0;   // from the centre line to the kerb
constexpr double HalfStreet = 560.0;
constexpr double FarSide = 19000.0;    // where the road over the bridge turns round
constexpr int GridHalf = 2;

// 0 is east, then south, west and north, so the odd ones run along the avenues.
// From the centre line to the middle of a lane.
inline double LaneOffset(int Dir) { return Dir % 2 ? 300.0 : 190.0; }
// Where a road leaves its junction, past the road it crosses, and the stop line before the next one's crosswalk.
inline double JunctionOut(int Dir) { return (Dir % 2 ? HalfStreet : HalfAvenue) + 40.0; }
inline double JunctionIn(int Dir) { return (Dir % 2 ? HalfStreet : HalfAvenue) + 260.0; }

struct FPlace { double X = 0.0, Y = 0.0; };
struct FPose { double X = 0.0, Y = 0.0, Yaw = 0.0; };

// 0 is east, then south, west and north: a quarter turn to the right each.
inline double DirX(int Dir) { return Dir == 0 ? 1.0 : Dir == 2 ? -1.0 : 0.0; }
inline double DirY(int Dir) { return Dir == 1 ? 1.0 : Dir == 3 ? -1.0 : 0.0; }
inline double JunctionX(int X) { return X > GridHalf ? FarSide : X * PitchX; }

inline bool RoadOpen(int X, int Y, int Dir)
{
	if (X > GridHalf) return Y == 0 && Dir == 2;
	if (X == GridHalf && Y == 0 && Dir == 0) return true;
	const int NX = X + int(DirX(Dir)), NY = Y + int(DirY(Dir));
	return std::abs(NX) <= GridHalf && std::abs(NY) <= GridHalf;
}

// East-west and north-south take turns, with a pause between for the junction to clear. Neighbours are out of step.
inline bool IsGreen(int X, int Y, int Dir, double Time)
{
	if (X > GridHalf) return true;
	const double Phase = std::fmod(Time + ((X + Y) & 1 ? 8.0 : 0.0), 16.0);
	return Dir % 2 == 0 ? Phase < 6.5 : Phase >= 8.0 && Phase < 14.5;
}

// The road out of one junction, up to the stop line of the next.
struct FLeg
{
	int X = 0, Y = 0, Dir = 0;

	int NextX() const { return X + int(DirX(Dir)); }
	int NextY() const { return Y + int(DirY(Dir)); }
	double Length() const
	{
		const double Whole = DirX(Dir) != 0.0 ? std::fabs(JunctionX(NextX()) - JunctionX(X)) : PitchY;
		return Whole - JunctionOut(Dir) - JunctionIn(Dir);
	}
	FPlace At(double S) const
	{
		const double Along = JunctionOut(Dir) + S, Lane = LaneOffset(Dir);
		// Right of travel is a quarter turn clockwise seen from above.
		return { JunctionX(X) + DirX(Dir) * Along - DirY(Dir) * Lane, Y * PitchY + DirY(Dir) * Along + DirX(Dir) * Lane };
	}
};

// The fastest speed that still stops within Gap.
inline double SafeSpeed(double Gap, double Cruise) { return Gap <= 0.0 ? 0.0 : std::min(Cruise, std::sqrt(2.0 * 900.0 * Gap)); }

class FDrive
{
public:
	FDrive() = default;
	FDrive(const FLeg& InLeg, double InS) : Leg(InLeg), S(InS) {}

	const FLeg& Road() const { return Leg; }
	bool IsTurning() const { return bTurning; }
	double ToLine() const { return Leg.Length() - S; }
	bool HasGreen(double Time) const { return IsGreen(Leg.NextX(), Leg.NextY(), Leg.Dir, Time); }

	// Pick is a random number from 0 to 1 that chooses the way at the next junction.
	void Advance(double Distance, double Pick)
	{
		if (!bTurning)
		{
			S += Distance;
			if (S < Leg.Length()) return;
			Distance = S - Leg.Length();
			S = Leg.Length();
			TakeTurn(Choose(Pick));
		}
		for (int Step = 0; Step < 8; ++Step) T += Distance / 8.0 / std::max(1.0, Slope());
		if (T < 1.0) return;
		if (Stage + 2 < int(Way.size())) { ++Stage; Curve(); return; }
		Leg = Next;
		S = NextS;
		bTurning = false;
	}

	// Swings round into the lane going the other way.
	void TurnBack()
	{
		if (bTurning) return;
		Next = { Leg.NextX(), Leg.NextY(), (Leg.Dir + 2) % 4 };
		const double Whole = Leg.Length() + JunctionOut(Leg.Dir) + JunctionIn(Leg.Dir);
		NextS = std::min(Next.Length() - 1.0, std::max(0.0, Whole - (S + JunctionOut(Leg.Dir)) - JunctionOut(Leg.Dir) + 200.0));
		Way = { Pose(), NextStart() };
		Handle = 1.0;
		Stage = 0;
		Curve();
	}

	FPose Pose() const
	{
		if (!bTurning)
		{
			const FPlace At = Leg.At(S);
			return { At.X, At.Y, Leg.Dir * 90.0 };
		}
		const double U = 1.0 - T;
		const double A = U * U * U, B = 3.0 * U * U * T, C = 3.0 * U * T * T, D = T * T * T;
		const FPlace V = Speed();
		return { A * P[0].X + B * P[1].X + C * P[2].X + D * P[3].X, A * P[0].Y + B * P[1].Y + C * P[2].Y + D * P[3].Y, std::atan2(V.Y, V.X) * 180.0 / 3.14159265358979 };
	}

private:
	FLeg Choose(double Pick) const
	{
		const int X = Leg.NextX(), Y = Leg.NextY(), Back = (Leg.Dir + 2) % 4;
		// Straight on is three times as likely as either turn.
		const int Dirs[3] = { Leg.Dir, (Leg.Dir + 1) % 4, (Leg.Dir + 3) % 4 };
		const double Odds[3] = { 3.0, 1.0, 1.0 };
		double Sum = 0.0;
		for (int I = 0; I < 3; ++I) if (RoadOpen(X, Y, Dirs[I])) Sum += Odds[I];
		double Left = Pick * Sum;
		int Best = Back;
		for (int I = 0; I < 3; ++I)
		{
			if (!RoadOpen(X, Y, Dirs[I])) continue;
			Best = Dirs[I];
			Left -= Odds[I];
			if (Left < 0.0) break;
		}
		return { X, Y, Best };
	}

	void TakeTurn(const FLeg& To)
	{
		Next = To;
		NextS = 0.0;
		Way = { Pose(), NextStart() };
		Handle = Leg.Dir == Next.Dir ? 1.0 / 3.0 : 0.5;
		Stage = 0;
		if ((Leg.Dir + 2) % 4 == Next.Dir)
		{
			// The loop at the far end of the bridge road: swing out, half a circle, and back in.
			Way.insert(Way.begin() + 1, { { FarSide, 520.0, 0.0 }, { FarSide, -520.0, 180.0 } });
		}
		Curve();
	}

	FPose NextStart() const { const FPlace At = Next.At(NextS); return { At.X, At.Y, Next.Dir * 90.0 }; }

	// A smooth curve from one waypoint to the next that sets off and arrives facing the right way.
	void Curve()
	{
		const FPose& A = Way[size_t(Stage)];
		const FPose& B = Way[size_t(Stage) + 1];
		const double Reach = std::hypot(B.X - A.X, B.Y - A.Y) * (Way.size() > 2 && Stage == 1 ? 2.0 / 3.0 : Handle);
		const double Rad = 3.14159265358979 / 180.0;
		P[0] = { A.X, A.Y };
		P[1] = { A.X + std::cos(A.Yaw * Rad) * Reach, A.Y + std::sin(A.Yaw * Rad) * Reach };
		P[2] = { B.X - std::cos(B.Yaw * Rad) * Reach, B.Y - std::sin(B.Yaw * Rad) * Reach };
		P[3] = { B.X, B.Y };
		T = 0.0;
		bTurning = true;
	}

	FPlace Speed() const
	{
		const double Now = std::min(T, 1.0), U = 1.0 - Now;
		const double A = 3.0 * U * U, B = 6.0 * U * Now, C = 3.0 * Now * Now;
		return { A * (P[1].X - P[0].X) + B * (P[2].X - P[1].X) + C * (P[3].X - P[2].X), A * (P[1].Y - P[0].Y) + B * (P[2].Y - P[1].Y) + C * (P[3].Y - P[2].Y) };
	}
	double Slope() const { const FPlace V = Speed(); return std::hypot(V.X, V.Y); }

	FLeg Leg, Next;
	std::vector<FPose> Way;
	int Stage = 0;
	double Handle = 0.5;
	FPlace P[4];
	double S = 0.0, NextS = 0.0, T = 0.0;
	bool bTurning = false;
};
}
