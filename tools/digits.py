#!/usr/bin/env python3
"""Writes src/digits.inc: the sign's digits as lines.

A line is given by its middle, in tenths of a point, in a box of WIDTH x HEIGHT;
the display draws it in the width it is told.
Usage: python3 tools/digits.py > src/digits.inc
"""
import math

WIDTH, ONE_WIDTH, HEIGHT = 80.0, 36.0, 140.0
R, Q = WIDTH / 2, HEIGHT / 4


def arc(cx, cy, rx, ry, start, end, steps):
    """Degrees, 0 to the right, 90 up."""
    out = []
    for i in range(steps + 1):
        a = math.radians(start + (end - start) * i / steps)
        out.append((cx + rx * math.cos(a), cy - ry * math.sin(a)))
    return out


SIX = [arc(R, HEIGHT - 1.15 * Q, R, 1.15 * Q, 180, -180, 12),
       [(0, HEIGHT - 1.15 * Q), (0.1 * WIDTH, 0.38 * HEIGHT), (0.75 * WIDTH, 0)]]


def turned(lines):
    return [[(WIDTH - x, HEIGHT - y) for x, y in line] for line in lines]


DIGITS = [
    [arc(R, R, R, R, 180, 0, 6) + arc(R, HEIGHT - R, R, R, 0, -180, 6) + [(0, R)]],
    [[(0, 0.22 * HEIGHT), (ONE_WIDTH, 0), (ONE_WIDTH, HEIGHT)]],
    [arc(R, R, R, R, 170, -30, 7) + [(0, HEIGHT), (WIDTH, HEIGHT)]],
    [arc(R, 0.95 * Q, 0.92 * R, 0.95 * Q, 150, -90, 7) + arc(R, HEIGHT - 1.05 * Q, R, 1.05 * Q, 90, -150, 7)],
    [[(0.7 * WIDTH, HEIGHT), (0.7 * WIDTH, 0), (0, 0.68 * HEIGHT), (WIDTH, 0.68 * HEIGHT)]],
    [[(0.95 * WIDTH, 0), (0.12 * WIDTH, 0), (0, 0.48 * HEIGHT)] +
     arc(R, HEIGHT - 1.15 * Q, R, 1.15 * Q, 135, -150, 8)],
    SIX,
    [[(0, 0), (WIDTH, 0), (0.35 * WIDTH, HEIGHT)]],
    [arc(R, 0.92 * Q, 0.9 * R, 0.92 * Q, 90, -270, 10), arc(R, HEIGHT - 1.08 * Q, R, 1.08 * Q, 90, -270, 10)],
    turned(SIX),
]

lines = [line for digit in DIGITS for line in digit]
first = [sum(len(d) for d in DIGITS[:i]) for i in range(11)]

print("// Made by tools/digits.py: lines through x, y in tenths of a point.")
print("const int DIGIT_WIDTH = %d, ONE_WIDTH = %d, DIGIT_HEIGHT = %d;" % (WIDTH, ONE_WIDTH, HEIGHT))
print("const struct {\n    unsigned char points;\n    unsigned char at[%d][2];\n} DIGIT_LINES[] = {" % max(map(len, lines)))
for line in lines:
    print("    {%d, {%s}}," % (len(line), ", ".join("{%d, %d}" % (round(x), round(y)) for x, y in line)))
print("};")
print("// Lines of digit n: FIRST_LINE[n] to FIRST_LINE[n + 1].")
print("const unsigned char FIRST_LINE[] = {%s};" % ", ".join(map(str, first)))
