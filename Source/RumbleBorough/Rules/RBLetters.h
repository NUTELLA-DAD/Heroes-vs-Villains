#pragma once

// Block letters for shop signs and billboards: three wide, five high, one bit for each square, top row first.

#include <cstdint>

namespace RB
{
inline uint16_t LetterBits(char C)
{
	switch (C)
	{
	case 'A': return 0b111101111101101; case 'B': return 0b111101110101111; case 'C': return 0b111100100100111;
	case 'D': return 0b110101101101110; case 'E': return 0b111100110100111; case 'F': return 0b111100110100100;
	case 'G': return 0b111100101101111; case 'H': return 0b101101111101101; case 'I': return 0b111010010010111;
	case 'J': return 0b001001001101010; case 'K': return 0b101101110101101; case 'L': return 0b100100100100111;
	case 'M': return 0b101111111101101; case 'N': return 0b110101101101101; case 'O': return 0b111101101101111;
	case 'P': return 0b111101111100100; case 'Q': return 0b111101101111001; case 'R': return 0b111101110101101;
	case 'S': return 0b111100111001111; case 'T': return 0b111010010010010; case 'U': return 0b101101101101111;
	case 'V': return 0b101101101101010; case 'W': return 0b101101111111101; case 'X': return 0b101101010101101;
	case 'Y': return 0b101101010010010; case 'Z': return 0b111001010100111; case '!': return 0b010010010000010;
	default: return 0;
	}
}
// Row 0 is the top.
inline bool LetterDot(char C, int Column, int Row) { return (LetterBits(C) >> (14 - (Row * 3 + Column))) & 1; }
}
