"""Turns the letters of a comic font into plain triangles, for the hit bubbles. Only needed to change the font.

  pip install fonttools shapely mapbox_earcut numpy
  python Tools/bake_lettering.py Bangers-Regular.ttf Source/RumbleBorough/Rules/RBInkLetters.h

The font is Bangers, https://github.com/googlefonts/bangers, under the licence in Art/Lettering/OFL.txt.
"""
import sys
import mapbox_earcut as earcut
import numpy as np
from fontTools.pens.recordingPen import DecomposingRecordingPen
from fontTools.ttLib import TTFont
from shapely.geometry import Polygon
from shapely.geometry.polygon import orient

LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!-"
STEPS = 3  # pieces per curve


def outline(font, letter):
    pen = DecomposingRecordingPen(font.getGlyphSet())
    font.getGlyphSet()[font.getBestCmap()[ord(letter)]].draw(pen)
    rings, ring = [], []
    for name, args in pen.value:
        if name == "moveTo":
            ring = [args[0]]
        elif name == "lineTo":
            ring.append(args[0])
        elif name in ("qCurveTo", "curveTo"):
            if name == "curveTo":
                a, b, c, d = ring[-1], *args
                ring += [tuple(a[k] * (1 - t) ** 3 + 3 * b[k] * t * (1 - t) ** 2 + 3 * c[k] * t * t * (1 - t) + d[k] * t ** 3 for k in (0, 1))
                         for t in (i / (STEPS + 1) for i in range(1, STEPS + 2))]
                continue
            points = list(args)
            for i, control in enumerate(points[:-1]):
                last = i == len(points) - 2
                end = points[-1] if last else tuple((control[k] + points[i + 1][k]) / 2 for k in (0, 1))
                start = ring[-1]
                ring += [tuple(start[k] * (1 - t) ** 2 + 2 * control[k] * t * (1 - t) + end[k] * t * t for k in (0, 1))
                         for t in (j / STEPS for j in range(1, STEPS + 1))]
        elif name in ("closePath", "endPath"):
            rings.append(ring)
    shape = Polygon()
    for ring in rings:  # overlapping parts join, holes cut out
        shape = shape.symmetric_difference(Polygon(ring).buffer(0))
    return shape


def main(source, target):
    font = TTFont(source)
    cap = font["OS/2"].sCapHeight or outline(font, "H").bounds[3]
    points, sizes, corners, table = [], [], [], []
    for letter in LETTERS:
        shape = outline(font, letter).simplify(cap * 0.006)
        first = (len(points), len(sizes), len(corners))
        for part in getattr(shape, "geoms", [shape]):
            part = orient(part)  # outsides one way round, holes the other, so "outwards" is always on the same side
            rings = [list(r.coords)[:-1] for r in (part.exterior, *part.interiors)]
            flat = np.array([p for r in rings for p in r], dtype=np.float64)
            corners += [int(i) + len(points) - first[0] for i in earcut.triangulate_float64(flat, np.cumsum([len(r) for r in rings], dtype=np.uint32))]
            points += [(x / cap, 1 - y / cap) for x, y in flat]  # one unit tall, y down like the screen
            sizes += [len(r) for r in rings]
        wide = font["hmtx"][font.getBestCmap()[ord(letter)]][0] / cap
        table.append(f"\t\t{{ '{letter}', {wide:.3f}f, {first[0]}, {first[1]}, {len(sizes) - first[1]}, {first[2]}, {len(corners) - first[2]} }},")

    def rows(items, per):
        return "\n".join("\t\t" + " ".join(items[i:i + per]) for i in range(0, len(items), per))

    with open(target, "w", newline="\n") as out:
        out.write(f"""#pragma once

// Made by Tools/bake_lettering.py; do not edit. Letter shapes from the font Bangers, Copyright 2010 The Bangers Project
// Authors (https://github.com/googlefonts/bangers), under the SIL Open Font License in Art/Lettering/OFL.txt.

namespace RB
{{
	struct FInkPoint {{ float X, Y; }};
	// Capitals are one unit tall, with the top at 0 and the baseline at 1.
	struct FInkLetter {{ char Letter; float Wide; int Point, Ring, Rings, Corner, Corners; }};

	inline constexpr FInkLetter InkLetters[] =
	{{
{chr(10).join(table)}
	}};
	// How many points each closed outline has. Outsides and holes run opposite ways.
	inline constexpr unsigned char InkRings[] =
	{{
{rows([f"{n}," for n in sizes], 30)}
	}};
	// Triangles, counted from the first point of their letter.
	inline constexpr unsigned char InkCorners[] =
	{{
{rows([f"{n}," for n in corners], 36)}
	}};
	inline constexpr FInkPoint InkPoints[] =
	{{
{rows([f"{{{x:.3f}f,{y:.3f}f}}," for x, y in points], 9)}
	}};
}}
""")
    print(len(points), "points,", len(corners) // 3, "triangles")


main(*sys.argv[1:])
