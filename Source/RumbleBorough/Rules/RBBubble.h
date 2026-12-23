#pragma once

// The POW, KLAM and POP bubbles: which word, how it jumps out, and its shape as plain triangles. No engine dependency, so it
// is tested in Tests/bubble_test.cpp. The lettering is in RBInkLetters.h.

#include <algorithm>
#include <cmath>
#include <vector>
#include "RBInkLetters.h"

namespace RB
{
	enum class EHit : int { Light, Heavy, Finish };
	// Whose blow it was decides the colors, so a glance tells good news from bad.
	enum class EInkSide : int { Ours, Theirs };

	struct FHitLook { float Life; float Cap; }; // seconds on screen, and the height of a capital in cm
	inline FHitLook HitLook(EHit Kind)
	{
		constexpr FHitLook All[] = { { 0.5f, 42.f }, { 0.8f, 62.f }, { 1.05f, 78.f } };
		return All[static_cast<int>(Kind)];
	}

	inline constexpr const char* HitWords[3][6] =
	{
		{ "POP!", "POW!", "BIFF!", "BOP!", "SMACK!", "BAP!" },
		{ "KLAM!", "POW!", "WHAM!", "KRAK!", "BLAM!", "KAPOW!" },
		{ "KA-POW!", "KLAM!", "KABLAM!", "KA-BOOM!", "WHAM!", "KRUNCH!" },
	};
	// Roll is any number from 0. Never the same word twice running.
	inline const char* HitWord(EHit Kind, unsigned Roll, const char* Last)
	{
		const char* const* Words = HitWords[static_cast<int>(Kind)];
		auto Same = [Last](const char* A) { const char* B = Last; if (!B) return false; while (*A && *A == *B) { ++A; ++B; } return *A == *B; };
		return Same(Words[Roll % 6]) ? Words[(Roll + 1) % 6] : Words[Roll % 6];
	}

	// Jumps out past full size, settles, swells a little, and snaps shut. No fading: ink does not fade.
	inline float BubbleScale(float Age, float Life)
	{
		if (Age < 0.f || Age >= Life) return 0.f;
		constexpr float Out = 0.055f, Settle = 0.13f, Shut = 0.09f;
		const float Grown = Age < Out ? 0.35f + 0.93f * Age / Out : Age < Settle ? 1.28f - 0.28f * (Age - Out) / (Settle - Out) : 1.f + 0.05f * (Age - Settle) / Life;
		return Grown * std::min(1.f, (Life - Age) / Shut);
	}

	enum class EInk : int { Black, Rim, Fill, Dot, Letter };
	struct FInkTri { FInkPoint P[3]; float Alpha[3]; EInk Ink; };
	struct FInkColor { unsigned char R, G, B; };

	inline FInkColor InkColor(EInk Ink, EHit Kind, EInkSide Side, unsigned Seed)
	{
		//                                       black         rim              fill             dots             letters
		static constexpr FInkColor Sunny[]  = { {16,12,24}, {255,255,255}, {255,214,10},  {255,160,0},   {237,28,36} };
		static constexpr FInkColor Sky[]    = { {16,12,24}, {255,255,255}, {0,174,239},   {0,120,205},   {255,230,0} };
		static constexpr FInkColor Fire[]   = { {16,12,24}, {255,222,0},   {240,40,30},   {190,10,30},   {255,255,255} };
		static constexpr FInkColor Blaze[]  = { {16,12,24}, {240,40,30},   {255,205,0},   {255,140,0},   {255,255,255} };
		static constexpr FInkColor Bruise[] = { {16,12,24}, {255,255,255}, {126,44,190},  {86,20,150},   {170,255,60} };
		const FInkColor* Set = Side == EInkSide::Theirs ? Bruise : Kind == EHit::Finish ? Blaze : Kind == EHit::Heavy ? Fire : Seed % 3 == 0 ? Sky : Sunny;
		return Set[static_cast<int>(Ink)];
	}

	class FBubbleArt
	{
	public:
		std::vector<FInkTri> Tris;

		// Half the size of the finished bubble, in pixels.
		static FInkPoint Half(const char* Word, float Cap)
		{
			const float Wide = WordWidth(Word), Full = Cap * Fit(Wide);
			return { Full * (Wide * 0.5f + RoomX + 0.55f), Full * (RoomY + 0.55f) };
		}

		// Cap is the height of a capital in pixels, X and Y the middle.
		void Draw(const char* Word, EHit Kind, unsigned Seed, float Age, float Life, float X, float Y, float Cap)
		{
			Tris.clear();
			const float Wide = WordWidth(Word);
			const float Full = Cap * Fit(Wide), Grow = BubbleScale(Age, Life);
			const float RX = Wide * 0.5f + RoomX, RY = RoomY;
			if (Grow <= 0.f) return;
			Scale = Full * Grow;
			MidX = X; MidY = Y;
			const float Lean = (Noise(Seed, 1) - 0.5f) * 0.34f, Kick = std::max(0.f, 1.f - Age / 0.13f) * 0.35f * (Seed & 1 ? 1.f : -1.f);
			Cos = std::cos(Lean + Kick);
			Sin = std::sin(Lean + Kick);
			Feather = 1.f / std::max(1.f, Scale); // one pixel

			const std::vector<FInkPoint> Edge = Kind == EHit::Light && Seed % 2 == 0 ? Cloud(RX, RY, Seed) : Burst(RX, RY, Kind, Seed);
			std::vector<FInkPoint> Inner = Edge, Shadow = Edge;
			for (FInkPoint& P : Inner) { P.X *= 0.84f; P.Y *= 0.82f; }
			for (FInkPoint& P : Shadow) { P.X += 0.09f; P.Y += 0.11f; }
			constexpr float Line = 0.075f;
			Blob(Shadow, { 0.09f, 0.11f }, EInk::Black, Line);
			Blob(Edge, { 0.f, 0.f }, EInk::Black, Line);
			Blob(Edge, { 0.f, 0.f }, EInk::Rim, 0.f);
			Blob(Inner, { 0.f, 0.f }, EInk::Fill, 0.f);
			Dots(RX, RY);
			// All the ink first, so no letter's outline cuts into the letter before it.
			for (const float Drop : { 0.12f, 0.06f, 0.f }) Letters(Word, Wide, Seed, Drop, EInk::Black, 0.085f);
			Letters(Word, Wide, Seed, 0.f, EInk::Letter, 0.f);
		}

		static const FInkLetter* Find(char C)
		{
			for (const FInkLetter& L : InkLetters) if (L.Letter == C) return &L;
			return nullptr;
		}

	private:
		// The space around the word, in capitals.
		static constexpr float RoomX = 0.52f, RoomY = 1.14f;
		// Long words are set smaller, so none of them cover the fight.
		static float Fit(float Wide) { return std::min(1.f, 2.8f / Wide); }
		float Scale = 1.f, MidX = 0.f, MidY = 0.f, Cos = 1.f, Sin = 0.f, Feather = 0.01f;

		// The same bubble must look the same every frame, so its unevenness comes from its seed. 0 to 1.
		static float Noise(unsigned Seed, unsigned I)
		{
			unsigned H = Seed * 374761393u + I * 668265263u;
			H = (H ^ (H >> 13)) * 1274126177u;
			return static_cast<float>((H ^ (H >> 16)) & 0xffffu) / 65535.f;
		}
		// The letters are drawn up to a fifth bigger, and need room for ink between them.
		static float Advance(const FInkLetter& L) { return L.Wide * 1.1f + 0.06f; }
		static float WordWidth(const char* Word)
		{
			float Wide = 0.f;
			for (; *Word; ++Word) if (const FInkLetter* L = Find(*Word)) Wide += Advance(*L);
			return std::max(0.5f, Wide);
		}

		void Add(const FInkPoint& A, const FInkPoint& B, const FInkPoint& C, EInk Ink, float AlphaA = 1.f, float AlphaB = 1.f, float AlphaC = 1.f)
		{
			auto Place = [this](const FInkPoint& P) { return FInkPoint{ MidX + (P.X * Cos - P.Y * Sin) * Scale, MidY + (P.X * Sin + P.Y * Cos) * Scale }; };
			Tris.push_back({ { Place(A), Place(B), Place(C) }, { AlphaA, AlphaB, AlphaC }, Ink });
		}

		// A line of ink around a closed outline, then one pixel of fade so the edge is smooth. Turn is 1 or -1, for which side is out.
		void Band(const FInkPoint* Ring, int Count, float Width, float Turn, EInk Ink)
		{
			auto Out = [&](int I)
			{
				const FInkPoint A = Ring[(I + Count - 1) % Count], B = Ring[I % Count], C = Ring[(I + 1) % Count];
				float X1 = B.Y - A.Y, Y1 = A.X - B.X, X2 = C.Y - B.Y, Y2 = B.X - C.X;
				const float L1 = std::max(1e-6f, std::hypot(X1, Y1)), L2 = std::max(1e-6f, std::hypot(X2, Y2));
				X1 /= L1; Y1 /= L1; X2 /= L2; Y2 /= L2;
				// Sharp corners stay sharp, up to a point.
				const float Stretch = Turn / std::max(0.45f, 1.f + X1 * X2 + Y1 * Y2);
				return FInkPoint{ (X1 + X2) * Stretch, (Y1 + Y2) * Stretch };
			};
			auto At = [](const FInkPoint& P, const FInkPoint& N, float D) { return FInkPoint{ P.X + N.X * D, P.Y + N.Y * D }; };
			for (int I = 0; I < Count; ++I)
			{
				const FInkPoint A = Ring[I], B = Ring[(I + 1) % Count], NA = Out(I), NB = Out(I + 1);
				const FInkPoint A1 = At(A, NA, Width), B1 = At(B, NB, Width), A2 = At(A, NA, Width + Feather), B2 = At(B, NB, Width + Feather);
				if (Width > 0.f) { Add(A, B, B1, Ink); Add(A, B1, A1, Ink); }
				Add(A1, B1, B2, Ink, 1.f, 1.f, 0.f);
				Add(A1, B2, A2, Ink, 1.f, 0.f, 0.f);
			}
		}

		// Every point of the outline can be seen from the middle.
		void Blob(const std::vector<FInkPoint>& Edge, const FInkPoint& Middle, EInk Ink, float Width)
		{
			const int Count = static_cast<int>(Edge.size());
			for (int I = 0; I < Count; ++I) Add(Middle, Edge[I], Edge[(I + 1) % Count], Ink);
			Band(Edge.data(), Count, Width, 1.f, Ink);
		}

		static std::vector<FInkPoint> Burst(float RX, float RY, EHit Kind, unsigned Seed)
		{
			const int Spikes = (Kind == EHit::Light ? 10 : 13) + static_cast<int>(Seed % 3);
			const float Long = Kind == EHit::Light ? 0.24f : 0.36f;
			std::vector<FInkPoint> Edge;
			for (int I = 0; I < Spikes * 2; ++I)
			{
				const float Angle = 6.2831853f * (static_cast<float>(I) + (Noise(Seed, 20 + I) - 0.5f) * 0.55f) / static_cast<float>(Spikes * 2);
				// Spikes are as long at the ends of a wide bubble as at the top.
				const float Out = I % 2 == 0 ? Long + 0.2f * (Noise(Seed, 60 + I) - 0.5f) : -0.09f + 0.08f * Noise(Seed, 60 + I);
				Edge.push_back({ std::cos(Angle) * (RX + Out), std::sin(Angle) * (RY + Out) });
			}
			return Edge;
		}

		static std::vector<FInkPoint> Cloud(float RX, float RY, unsigned Seed)
		{
			const int Puffs = 9 + static_cast<int>(Seed / 2 % 3);
			constexpr int Steps = 6;
			std::vector<FInkPoint> Edge;
			for (int I = 0; I < Puffs * Steps; ++I)
			{
				const float Along = static_cast<float>(I % Steps) / Steps, Angle = 6.2831853f * static_cast<float>(I) / static_cast<float>(Puffs * Steps);
				const float R = 0.97f + (0.17f + 0.06f * Noise(Seed, 90 + I / Steps)) * std::sin(3.1415927f * Along);
				Edge.push_back({ std::cos(Angle) * RX * R, std::sin(Angle) * RY * R });
			}
			return Edge;
		}

		// Printed dots, small at the top and fat at the bottom.
		void Dots(float RX, float RY)
		{
			constexpr float Gap = 0.21f;
			for (int Row = -5; Row <= 5; ++Row) for (int Column = -12; Column <= 12; ++Column)
			{
				const FInkPoint At{ (static_cast<float>(Column) + (Row & 1 ? 0.5f : 0.f)) * Gap, static_cast<float>(Row) * Gap * 0.87f };
				const float Size = Gap * (0.27f + 0.2f * At.Y / RY);
				if (std::hypot(At.X / RX, At.Y / RY) > 0.76f || Size < 0.02f) continue;
				FInkPoint Rim[8];
				for (int I = 0; I < 8; ++I) Rim[I] = { At.X + Size * std::cos(0.7853982f * static_cast<float>(I)), At.Y + Size * std::sin(0.7853982f * static_cast<float>(I)) };
				for (int I = 1; I < 7; ++I) Add(Rim[0], Rim[I], Rim[I + 1], EInk::Dot);
			}
		}

		void Letters(const char* Word, float Wide, unsigned Seed, float Drop, EInk Ink, float Width)
		{
			float Pen = -Wide * 0.5f;
			for (unsigned N = 0; Word[N]; ++N)
			{
				const FInkLetter* L = Find(Word[N]);
				if (!L) continue;
				// Letters in the middle are bigger, and each sits a little crooked.
				const float Middle = Pen + Advance(*L) * 0.5f, Off = Middle / (Wide * 0.5f);
				const float Big = 1.2f - 0.2f * Off * Off, Tilt = (Noise(Seed, 120 + N) - 0.5f) * 0.16f, Hop = (Noise(Seed, 140 + N) - 0.5f) * 0.12f;
				const float C = std::cos(Tilt) * Big, S = std::sin(Tilt) * Big;
				auto Place = [&](const FInkPoint& P)
				{
					const float PX = P.X - L->Wide * 0.5f, PY = P.Y - 0.5f;
					return FInkPoint{ Middle + PX * C - PY * S + Drop * 0.8f, Hop + PX * S + PY * C + Drop };
				};
				FInkPoint Points[64];
				int Count = 0;
				for (int R = 0; R < L->Rings; ++R) for (int I = 0; I < InkRings[L->Ring + R]; ++I, ++Count) Points[Count] = Place(InkPoints[L->Point + Count]);
				for (int I = 0; I < L->Corners; I += 3) Add(Points[InkCorners[L->Corner + I]], Points[InkCorners[L->Corner + I + 1]], Points[InkCorners[L->Corner + I + 2]], Ink);
				for (int R = 0, From = 0; R < L->Rings; From += InkRings[L->Ring + R], ++R) Band(Points + From, InkRings[L->Ring + R], Width, -1.f, Ink);
				Pen += Advance(*L);
			}
		}
	};
}
