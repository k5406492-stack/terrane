"""Works out how the bare arm stands and swings (src/arm_pose.h): a box of 4 x 4 x 12 texels
in front of the eye, posed as in a picture of the arm we want it to be like, at 13 moments of
a swing. For each: the fist's corner nearest the eye, the edges from it (across the left side,
across the right side, down to the shoulder), and how far what it holds is turned."""
import math, itertools
import numpy as np

KEYS = 12
DIP = .1       # how low it goes on the way back: a deeper one is hidden by the hotbar
F = 120 / math.tan(math.radians(35))
SEEN = [((-3, 10, -2), (276, 170)), ((1, 10, -2), (248, 187)), ((-3, 10, 2), (315, 191))]   # measured


def move(x, y, z):
    m = np.eye(4); m[:3, 3] = x, y, z
    return m


def turn(axis, deg):
    c, s, m = math.cos(math.radians(deg)), math.sin(math.radians(deg)), np.eye(4)
    i, j = {"x": (1, 2), "y": (2, 0), "z": (0, 1)}[axis]
    m[i, i] = m[j, j] = c
    m[i, j], m[j, i] = -s, s
    return m


def pose(p, fit):
    q, pi = math.sqrt(p), math.pi
    m = move(*fit) @ move(-.3 * math.sin(q * pi) + .64, (.4 if q < .5 else DIP) * math.sin(q * 2 * pi) - .6,
                          -.4 * math.sin(p * pi) - .72)
    m = m @ turn("y", 45 + 70 * math.sin(q * pi)) @ turn("z", -20 * math.sin(p * p * pi))
    m = m @ move(-1, 3.6, 3.5) @ turn("z", 120) @ turn("x", 200) @ turn("y", -135) @ move(5.6, 0, 0)
    return m @ move(-5 / 16, 2 / 16, 0)


def at(m, c):
    return (m @ np.array([c[0] / 16, c[1] / 16, c[2] / 16, 1]))[:3]


def screen(v):
    return 160 + F * v[0] / -v[2], 120 - F * v[1] / -v[2]


def miss(fit):
    m = pose(0, fit)
    return sum((a - b) ** 2 for c, s in SEEN for a, b in zip(screen(at(m, c)), s))


fit, step = [0., 0., 0.], .05
while step > .0005:
    best = min((tuple(f + step * d for f, d in zip(fit, k)) for k in itertools.product((-1, 0, 1), repeat=3)), key=miss)
    if miss(best) < miss(fit) - 1e-9:
        fit = best
    else:
        step /= 2

rows, lean0 = [], None
for k in range(KEYS + 1):
    m = pose(k / KEYS, fit)
    o, a, b, s = (at(m, c) for c in ((-3, 10, -2), (1, 10, -2), (-3, 10, 2), (-3, -2, -2)))
    f, e = screen(at(m, (-1, 10, 0))), screen(at(m, (-1, 0, 0)))
    lean = math.degrees(math.atan2(e[0] - f[0], e[1] - f[1]))
    lean0 = lean if lean0 is None else lean0
    ends = [screen(at(m, (x, -2, z))) for x in (-3, 1) for z in (-2, 2)]
    print(k, "fist %.0f %.0f" % screen(o), "left %.0f %.0f" % screen(a), "right %.0f %.0f" % screen(b),
          "lean %.0f" % (lean - lean0), "shoulder's top %.0f" % min(e[1] for e in ends),
          "nearest %.2f" % min(-at(m, (x, y, z))[2] for x in (-3, 1) for y in (-2, 10) for z in (-2, 2)))
    v = [round(c * 4096) for e in (o, a - o, b - o, s - o) for c in (e[0], -e[1], -e[2])]
    rows.append("    {%s}," % ", ".join(map(str, v + [round(lean0 - lean)])))
print("fit", [round(f, 3) for f in fit], "off by %.1f pixels" % math.sqrt(miss(fit) / 3))
open("src/arm_pose.h", "w", newline="\n").write(
    "/* Made by tools/arm_pose.py: how the bare arm stands through a swing. x right, y down, z away,\n"
    " * 1/4096ths: the fist's nearest corner; the edges from it across the left side, across the\n"
    " * right side and down to the shoulder; then the turn of what it holds, in degrees. */\n"
    "#pragma once\n#include <stdint.h>\n#define ARM_KEYS %d\nstatic const int16_t ARM_POSE[ARM_KEYS + 1][13] = {\n%s\n};\n"
    % (KEYS, "\n".join(rows)))
