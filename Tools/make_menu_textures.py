# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""The menus' own pictures (Data/Textures/OvergrowthOnline/ui), drawn from numbers: white, tinted by
the scripts (Data/Scripts/ink_menu.as), except the day's colours.

    python Tools/make_menu_textures.py
"""

import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Data", "Textures", "OvergrowthOnline", "ui")


def save(name, alpha, rgb=None):
    a = np.clip(np.asarray(alpha, float), 0, 1)
    out = np.full(a.shape + (4,), 255, np.uint8)
    if rgb is not None:
        out[..., :3] = np.clip(np.asarray(rgb) * 255 + 0.5, 0, 255)
    out[..., 3] = (a * 255 + 0.5).astype(np.uint8)
    Image.fromarray(out).save(os.path.join(OUT, name + ".png"), optimize=True)


def noise(rng, n, step):
    knots = rng.random(n // step + 3)
    x = np.arange(n) / step
    i = x.astype(int)
    f = x - i
    f = f * f * (3 - 2 * f)
    return knots[i] * (1 - f) + knots[i + 1] * f


def brush():
    """A broad stroke, laid down at the left with dry bristles, lifted at the right."""
    rng = np.random.default_rng(11)
    w, h, s = 1024, 160, 2
    W, H = w * s, h * s
    y = np.arange(H)[:, None] / H
    x = np.arange(W)[None, :] / W
    top = 0.10 + 0.05 * noise(rng, W, 260) + 0.02 * noise(rng, W, 40) + 0.05 * np.abs(x[0] - 0.45)
    low = 0.90 - 0.06 * noise(rng, W, 300) - 0.02 * noise(rng, W, 36) + 0.04 * (x[0] - 0.5)
    body = np.clip((y - top) * H / 2.5, 0, 1) * np.clip((low - y) * H / 2.5, 0, 1)
    # each bristle starts and ends where it likes
    start = 0.012 + 0.055 * noise(rng, H, 9) ** 1.6 + 0.02 * noise(rng, H, 3)
    end = 0.985 - 0.018 * noise(rng, H, 22) - 0.006 * noise(rng, H, 5)
    body *= np.clip((x - start[:, None]) * W / 5, 0, 1) * np.clip((end[:, None] - x) * W / 4, 0, 1)
    # dry streaks that die out along the stroke
    for _ in range(46):
        at, length, thick = rng.random() * 0.9 + 0.05, 0.05 + 0.20 * rng.random() ** 2, 0.8 + 2.2 * rng.random()
        line = np.exp(-(((y - at - 0.01 * np.sin(x * 5 + at * 20)) * H / thick) ** 2))
        body *= 1 - line * np.clip(1 - x / length, 0, 1) ** 0.7 * 0.9
    for _ in range(14):
        at, thick = rng.random() * 0.8 + 0.1, 0.7 + 1.3 * rng.random()
        line = np.exp(-(((y - at) * H / thick) ** 2))
        body *= 1 - line * np.clip((x - 0.93 + 0.05 * rng.random()) / 0.07, 0, 1) * 0.8
    im = Image.fromarray((body * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)
    save("brush", np.asarray(im) / 255.0)


def shade():
    x = np.linspace(0, 1, 512)
    fade = np.clip((x - 0.5) / 0.5, 0, 1)
    fade = fade * fade * (3 - 2 * fade)
    a = (0.94 - 0.08 * np.clip(x / 0.5, 0, 1)) * (1 - fade)
    save("shade", np.repeat(a[None, :], 8, 0))


def day():
    """Midnight to midnight."""
    hours = [0, 4.8, 6, 7.2, 9, 12, 15, 16.8, 18, 19.2, 24]
    colours = ["1a1a33", "23223f", "8a4a38", "d58a52", "8fb7dc", "c5e2f2", "8fb7dc", "dd9a55", "a24730", "26244a", "1a1a33"]
    rgb = np.array([[int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)] for c in colours])
    x = np.linspace(0, 24, 512)
    line = np.stack([np.interp(x, hours, rgb[:, i]) for i in range(3)], -1)
    save("day", np.ones((8, 512)), np.repeat(line[None], 8, 0))


def drawn(name, size, draw, soft=0.0):
    s = 8
    im = Image.new("L", (size[0] * s, size[1] * s))
    draw(ImageDraw.Draw(im), s)
    im = im.resize(size, Image.LANCZOS)
    if soft:
        im = im.filter(ImageFilter.GaussianBlur(soft))
    save(name, np.asarray(im) / 255.0)


def lines(pen, s, points, width):
    points = [(x * s, y * s) for x, y in points]
    pen.line(points, fill=255, width=int(width * s), joint="curve")
    r = width * s / 2
    for x, y in (points[0], points[-1]):
        pen.ellipse((x - r, y - r, x + r, y + r), fill=255)


def arc(cx, cy, r, a, b, n=40):
    return [(cx + r * math.cos(math.radians(a + (b - a) * i / n)), cy + r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]


def leaf(x0, y0, x1, y1, wide, n=40):
    """An outline from the stalk to the tip and back"""
    dx, dy = x1 - x0, y1 - y0
    far = math.hypot(dx, dy)
    out = []
    for side in (1, -1):
        part = []
        for i in range(n + 1):
            t = i / n
            w = side * wide * math.sin(math.pi * t ** 0.75) ** 0.9
            part.append((x0 + dx * t - dy / far * w, y0 + dy * t + dx / far * w))
        out += part if side == 1 else part[::-1]
    return out


CLOUD = arc(41, 74, 16, 90, 262) + arc(64, 52, 25, 200, 338) + arc(89, 72, 18, 270, 450) + [(41, 90)]
LOW = [(x, y - 14) for x, y in CLOUD]
WAVE = [(x, 8 * math.sin((x - 18) / 92 * 4 * math.pi)) for x in range(18, 111, 2)]
ICONS = {
    "own": [[(20, 98), (48, 46), (66, 78), (80, 58), (108, 98), (20, 98)]],
    "clear": [arc(64, 64, 21, 0, 360)] + [[(64 + r * math.cos(k * math.pi / 4), 64 + r * math.sin(k * math.pi / 4)) for r in (33, 45)] for k in range(8)],
    "fair": [arc(42, 42, 16, 100, 370)] + [[(64 + (x - 64) * 0.86 + 8, 66 + (y - 66) * 0.86 + 12) for x, y in CLOUD]],
    "cloudy": [CLOUD],
    "towers": [arc(36, 88, 17, 90, 250) + arc(43, 58, 18, 160, 268) + arc(64, 42, 21, 200, 340) + arc(86, 58, 18, 272, 380) + arc(92, 88, 17, 290, 450) + [(36, 105)]],
    "overcast": [[(x, y + at) for x, y in WAVE] for at in (40, 64, 88)],
    "mist": [[(24, 38), (104, 38)], [(38, 56), (104, 56)], [(24, 74), (86, 74)], [(44, 92), (104, 92)]],
    "rain": [LOW] + [[(x, 88), (x - 7, 106)] for x in (44, 66, 88)],
    "storm": [LOW, [(68, 66), (54, 90), (72, 90), (60, 114)]],
    "snow": [LOW] + [[(x, y), (x + 0.3, y)] for x, y in ((42, 94), (64, 104), (86, 94))],
    "blizzard": [[(20, 46), (78, 46)] + arc(78, 32, 14, 90, -120), [(20, 66), (106, 66)], [(20, 86), (66, 86)] + arc(66, 100, 14, -90, 120)],
    "spring": [arc(64, 64, 9, 0, 360)] + [arc(64 + 25 * math.cos(math.radians(a)), 64 + 25 * math.sin(math.radians(a)), 16, a - 152, a + 152)
                                          for a in range(-90, 270, 72)],
    "summer": [arc(64, 47, 31, 0, 360), [(64, 62), (64, 112)], [(64, 78), (78, 62)], [(46, 112), (82, 112)]],
    "autumn": [[(26, 104), (84, 44)], leaf(38, 92, 104, 24, 30), [(60, 69), (61, 50)], [(60, 69), (80, 69)]],
    "winter": [[(64 + r * math.cos(math.radians(a)), 64 + r * math.sin(math.radians(a))) for r in (0, 45)] for a in range(-90, 270, 60)] +
              [[(64 + 40 * math.cos(math.radians(a - 17)), 64 + 40 * math.sin(math.radians(a - 17))), (64 + 25 * math.cos(math.radians(a)), 64 + 25 * math.sin(math.radians(a))),
                (64 + 40 * math.cos(math.radians(a + 17)), 64 + 40 * math.sin(math.radians(a + 17)))] for a in range(-90, 270, 60)],
    "itself": [arc(64, 64, 36, 200, 345), arc(64, 64, 36, 20, 165), [(26, 30), (28, 52), (50, 50)], [(102, 98), (100, 76), (78, 78)]],
}


def icons():
    for name, strokes in ICONS.items():
        def draw(pen, s, strokes=strokes, name=name):
            for stroke in strokes:
                lines(pen, s, stroke, 11 if name == "snow" and len(stroke) == 2 else 5.5)
        drawn("weather_" + name, (128, 128), draw)


def small():
    drawn("knob", (48, 72), lambda p, s: p.polygon([(16 * s, 4 * s), (44 * s, 4 * s), (32 * s, 68 * s), (4 * s, 68 * s)], fill=255))
    drawn("chevron", (64, 64), lambda p, s: lines(p, s, [(24, 12), (44, 32), (24, 52)], 8))
    drawn("arrow", (64, 64), lambda p, s: [lines(p, s, [(32, 54), (32, 10)], 6), lines(p, s, [(18, 25), (32, 10), (46, 25)], 6)])

    def box(p, s):
        p.rectangle((6 * s, 6 * s, 58 * s, 58 * s), fill=255)
        p.rectangle((10 * s, 10 * s, 54 * s, 54 * s), fill=30)
    drawn("box", (64, 64), box)

    def tick(p, s):  # (a stroke of the brush: thin, thick, thin)
        points = [(15, 33), (28, 50), (57, 9)]
        for (x0, y0), (x1, y1), w0, w1 in ((points[0], points[1], 5, 9), (points[1], points[2], 10, 3)):
            for i in range(120):
                t = i / 119
                r = (w0 + (w1 - w0) * t) * s / 2
                x, y = (x0 + (x1 - x0) * t) * s, (y0 + (y1 - y0) * t) * s
                p.ellipse((x - r, y - r, x + r, y + r), fill=255)
    drawn("tick", (64, 64), tick)
    save("plate", np.full((16, 16), 1.0))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    brush()
    shade()
    day()
    icons()
    small()
    print(sorted(os.listdir(OUT)))
