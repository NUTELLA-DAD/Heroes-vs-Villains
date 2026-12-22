#pragma once

// Going through a pair of linked portals. No engine dependency, so it is tested in Tests/portal_test.cpp.
//
// Whatever enters one portal leaves the other with the same speed, turned by the angle between them. So a fall becomes a
// launch, a beam comes out wherever the other portal faces, and a portal held up as a shield sends shots back.

#include <algorithm>
#include <cmath>

namespace RB
{
	struct FVec3
	{
		double X = 0, Y = 0, Z = 0;
		FVec3 operator+(const FVec3& V) const { return { X + V.X, Y + V.Y, Z + V.Z }; }
		FVec3 operator-(const FVec3& V) const { return { X - V.X, Y - V.Y, Z - V.Z }; }
		FVec3 operator*(double S) const { return { X * S, Y * S, Z * S }; }
		double Dot(const FVec3& V) const { return X * V.X + Y * V.Y + Z * V.Z; }
		FVec3 Cross(const FVec3& V) const { return { Y * V.Z - Z * V.Y, Z * V.X - X * V.Z, X * V.Y - Y * V.X }; }
		double Size() const { return std::sqrt(Dot(*this)); }
		FVec3 Unit() const { const double L = Size(); return L > 1e-9 ? *this * (1 / L) : FVec3{ 1, 0, 0 }; }
	};

	// Out points away from the surface, towards whoever is about to walk in.
	struct FGate
	{
		FVec3 At, Out, Up, Side;

		static FGate Facing(const FVec3& At, const FVec3& Out, const FVec3& Hint = { 1, 0, 0 })
		{
			FGate G;
			G.At = At;
			G.Out = Out.Unit();
			// On floors and ceilings, "up" is the direction the placer was looking.
			const FVec3 Rough = std::fabs(G.Out.Z) > 0.9 ? Hint : FVec3{ 0, 0, 1 };
			G.Up = (Rough - G.Out * Rough.Dot(G.Out)).Unit();
			G.Side = G.Up.Cross(G.Out);
			return G;
		}
	};

	// A direction or velocity. Into one becomes out of the other, up stays up, and left stays left.
	inline FVec3 Through(const FGate& In, const FGate& Out, const FVec3& V)
	{
		return Out.Out * -V.Dot(In.Out) + Out.Up * V.Dot(In.Up) + Out.Side * -V.Dot(In.Side);
	}
	inline FVec3 PointThrough(const FGate& In, const FGate& Out, const FVec3& P) { return Out.At + Through(In, Out, P - In.At); }

	// Keeps the speed, but slow things always leave fast enough to clear the opening. Floors need a real hop.
	// Anything fast keeps its exact angle, however slanted, so it goes where the view through the portal points.
	inline FVec3 ExitVelocity(const FGate& In, const FGate& Out, const FVec3& V)
	{
		FVec3 Made = Through(In, Out, V);
		const double Least = Out.Out.Z > 0.7 ? 750.0 : 260.0, Now = Made.Dot(Out.Out);
		if (Now > 0.0 && V.Size() >= 1200.0) return Made;
		return Now < Least ? Made + Out.Out * (Least - Now) : Made;
	}

	// Where something that went in at P comes out, already Clear of the surface but still on the line it was travelling.
	inline FVec3 ExitPoint(const FGate& In, const FGate& Out, const FVec3& P, const FVec3& Dir, double Clear)
	{
		const FVec3 Made = PointThrough(In, Out, P), Way = Through(In, Out, Dir).Unit();
		const double Short = Clear - (Made - Out.At).Dot(Out.Out), Lean = Way.Dot(Out.Out);
		if (Short <= 0.0) return Made;
		// Nearly flat along the wall it would take forever to get clear, so it is lifted off instead.
		return Lean > 0.05 && Short / Lean < 1200.0 ? Made + Way * (Short / Lean) : Made + Out.Out * Short;
	}

	// Is something about to go in? Reach is how far it extends towards the portal.
	inline bool IsEntering(const FGate& G, double Radius, const FVec3& P, const FVec3& V, double Reach, double Dt)
	{
		const FVec3 To = P - G.At;
		const double Ahead = To.Dot(G.Out), Closing = -V.Dot(G.Out);
		if ((To - G.Out * Ahead).Size() > Radius * 0.85 || Ahead < -Reach) return false;
		// Standing on a floor portal is enough; you fall in.
		if (G.Out.Z > 0.7 && Closing > -50.0) return Ahead < Reach + 14.0 + std::max(0.0, Closing) * Dt * 2.0;
		// Look two frames ahead, so a fast fall never lands before it goes in.
		return Closing > 40.0 && Ahead < Reach + 14.0 + Closing * Dt * 2.0;
	}

	// Distance along a ray to a portal's front, or -1 if it misses.
	inline double RayHits(const FGate& G, double Radius, const FVec3& From, const FVec3& Dir)
	{
		const double Facing = Dir.Dot(G.Out);
		if (Facing > -1e-4) return -1.0;
		const double T = (G.At - From).Dot(G.Out) / Facing;
		return T >= 0.0 && (From + Dir * T - G.At).Size() <= Radius ? T : -1.0;
	}
}
