# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""The HUD's own pictures (Data/Textures/OvergrowthOnline/ui/hud_*.png), drawn from numbers: white,
tinted by Data/Scripts/gameplay/hud_art.as.

    python Tools/make_hud_textures.py
"""

import math
import os

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

from make_menu_textures import OUT, arc, noise, save

S = 8  # drawn this many times as big


def canvas(size=128):
    return Image.new("L", (size * S, size * S))


def both(half):
    """A face's left half (top to chin), and the same mirrored."""
    return half + [(128 - x, y) for x, y in reversed(half)]


def fill(im, points, value=255, soft=0.0):
    """A filled outline, its corners rounded by about `soft` units."""
    layer = Image.new("L", im.size)
    ImageDraw.Draw(layer).polygon([(x * S, y * S) for x, y in points], fill=255)
    if soft:
        layer = layer.filter(ImageFilter.GaussianBlur(soft * S)).point(lambda v: 255 if v > 127 else 0)
    im.paste(value, (0, 0), layer)


def disc(im, x, y, rx, ry=None, value=255):
    ry = rx if ry is None else ry
    ImageDraw.Draw(im).ellipse(((x - rx) * S, (y - ry) * S, (x + rx) * S, (y + ry) * S), fill=value)


def line(im, points, width, value=255):
    pen = ImageDraw.Draw(im)
    points = [(x * S, y * S) for x, y in points]
    pen.line(points, fill=value, width=int(width * S), joint="curve")
    for x, y in (points[0], points[-1]):
        r = width * S / 2
        pen.ellipse((x - r, y - r, x + r, y + r), fill=value)


def done(im, name, size=128):
    save("hud_" + name, np.asarray(im.resize((size, size), Image.LANCZOS)) / 255.0)


def eyes(im, points):
    for side in (points, [(128 - x, y) for x, y in points]):
        fill(im, side, 0, 0.6)


def nose(im, y, w):
    fill(im, [(64 - w, y), (64 + w, y), (64, y + w * 1.1)], 0, 0.5)


def heads():
    im = canvas()
    fill(im, both([(64, 60), (57, 56), (59, 40), (57, 20), (49, 3), (40, 8), (36, 28), (40, 54), (33, 68), (31, 84), (38, 101), (50, 115), (64, 120)]), soft=2.2)
    eyes(im, [(40, 76), (54, 85), (43, 87)])
    for side in (0, 1):
        slit = [(49, 13), (53, 28), (52, 48), (46, 48), (43, 26)]
        fill(im, [(128 - x, y) for x, y in slit] if side else slit, 0, 1.6)
    nose(im, 101, 5)
    done(im, "rabbit")

    im = canvas()
    fill(im, both([(64, 38), (51, 34), (44, 22), (27, 4), (23, 24), (25, 46), (10, 66), (22, 70), (15, 84), (29, 86), (26, 98), (41, 98), (50, 116), (64, 123)]), soft=1.2)
    eyes(im, [(33, 60), (53, 71), (39, 74)])
    nose(im, 104, 7)
    fill(im, [(30, 14), (40, 27), (33, 38), (29, 34)], 0, 0.8)
    fill(im, [(98, 14), (88, 27), (95, 38), (99, 34)], 0, 0.8)
    done(im, "wolf")

    im = canvas()
    fill(im, both([(64, 24), (48, 25), (36, 32), (22, 34), (11, 50), (9, 74), (17, 90), (27, 86), (33, 68), (37, 88), (44, 108), (54, 117), (64, 119)]), soft=2.0)
    line(im, [(36, 36), (32, 50), (33, 68)], 3.2, 0)
    line(im, [(92, 36), (96, 50), (95, 68)], 3.2, 0)
    eyes(im, [(41, 60), (55, 66), (45, 71)])
    nose(im, 92, 8)
    done(im, "dog")

    im = canvas()
    disc(im, 29, 38, 23)
    disc(im, 99, 38, 23)
    fill(im, both([(64, 32), (48, 36), (36, 52), (36, 72), (47, 96), (57, 115), (64, 121)]), soft=2.0)
    disc(im, 27, 38, 12, value=0)
    disc(im, 101, 38, 12, value=0)
    fill(im, both([(64, 32), (48, 36), (38, 52), (37, 70), (47, 96), (64, 110)]), soft=2.0)
    eyes(im, [(43, 64), (55, 71), (46, 74)])
    for k in (-1, 1):
        for dy in (-7, 3):
            line(im, [(64 + k * 14, 101), (64 + k * 40, 101 + dy)], 2.4)
    nose(im, 108, 4.5)
    done(im, "rat")

    im = canvas()
    fill(im, both([(64, 42), (52, 40), (43, 30), (25, 10), (21, 32), (20, 54), (16, 74), (25, 94), (42, 108), (64, 113)]), soft=1.8)
    eyes(im, [(32, 66), (43, 63), (54, 74), (40, 77)])
    fill(im, [(29, 21), (38, 33), (30, 42)], 0, 0.8)
    fill(im, [(99, 21), (90, 33), (98, 42)], 0, 0.8)
    nose(im, 88, 5)
    for k in (-1, 1):
        for dy in (-5, 4):
            line(im, [(64 + k * 38, 92), (64 + k * 60, 92 + dy)], 2.2)
            line(im, [(64 + k * 18, 95), (64 + k * 36, 95 + dy * 0.6)], 2.0, 0)
    done(im, "cat")


SHIELD = [(64, 8), (84, 18), (108, 22), (108, 58), (100, 84), (84, 106), (64, 121), (44, 106), (28, 84), (20, 58), (20, 22), (44, 18)]


def inside(points, k, cx=64, cy=62):
    return [(cx + (x - cx) * k, cy + (y - cy) * k) for x, y in points]


def shields():
    im = canvas()
    fill(im, SHIELD, soft=1.5)
    right = Image.new("L", im.size, 255)  # (its far half in shade: it reads at a dozen pixels)
    fill(right, [(64, 0), (128, 0), (128, 128), (64, 128)], 165)
    im = ImageChops.multiply(im, right)
    done(im, "shield")

    im = canvas()  # (gone: its rim, cracked through)
    fill(im, SHIELD, soft=1.5)
    fill(im, inside(SHIELD, 0.76), 0, 1.5)
    crack = [(72, 0), (58, 34), (74, 52), (54, 78), (66, 98), (58, 128)]
    line(im, crack, 15, 0)
    done(im, "shield_gone")


def glyphs():
    im = canvas()  # a fist
    for k in range(4):
        fill(im, [(22 + 21 * k, 34 + abs(k - 1.3) * 3), (41 + 21 * k, 34 + abs(k - 1.3) * 3), (41 + 21 * k, 70), (22 + 21 * k, 70)], 255, 4)
    fill(im, [(22, 74), (105, 74), (105, 90), (92, 110), (38, 110), (22, 92)], 255, 4)
    fill(im, [(14, 60), (62, 74), (60, 88), (22, 90)], 0, 3)
    fill(im, [(16, 66), (60, 77), (57, 86), (24, 90), (14, 80)], 255, 3)
    done(im, "fist")

    im = canvas()  # a skull
    disc(im, 64, 54, 45, 42)
    fill(im, [(38, 80), (90, 80), (88, 114), (40, 114)], 255, 3)
    fill(im, [(33, 50), (57, 56), (54, 72), (38, 72)], 0, 3)
    fill(im, [(95, 50), (71, 56), (74, 72), (90, 72)], 0, 3)
    fill(im, [(64, 72), (70, 86), (58, 86)], 0, 1)
    for x in (52, 64, 76):
        line(im, [(x, 100), (x, 118)], 4, 0)
    done(im, "skull")

    im = canvas()  # a blade
    fill(im, [(114, 10), (116, 24), (58, 84), (44, 70)], 255, 0.8)
    line(im, [(32, 66), (62, 96)], 9)
    line(im, [(43, 85), (20, 108)], 12)
    disc(im, 17, 111, 9)
    done(im, "blade")

    im = canvas()  # down: a fall, lava, water
    fill(im, [(48, 10), (80, 10), (76, 62), (106, 60), (64, 118), (22, 60), (52, 62)], 255, 1.5)
    done(im, "fall")

    im = canvas()  # up again: a heart
    fill(im, [(64 + 3.0 * 16 * math.sin(t) ** 3, 58 - 3.0 * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)))
              for t in np.linspace(0, 2 * math.pi, 120)])
    done(im, "heart")

    im = canvas()  # blood
    fill(im, [(64, 6), (78, 40)] + arc(64, 80, 36, -35, 215) + [(50, 40)], 255, 2)
    disc(im, 51, 86, 6, 13, 0)
    done(im, "drop")

    im = canvas()  # the guard: two crossed arms' bars
    line(im, [(28, 100), (96, 24)], 19)
    line(im, [(100, 100), (32, 24)], 27, 0)
    line(im, [(100, 100), (32, 24)], 19)
    done(im, "guard")

    im = canvas()  # an attacker out of view: a stroke bent round the middle, pointing out (up)
    fill(im, [(64, 14), (120, 84), (116, 92), (64, 48), (12, 92), (8, 84)], 255, 1.0)
    fill(im, [(64, 66), (98, 98), (95, 103), (64, 84), (33, 103), (30, 98)], 150, 0.8)
    done(im, "threat")

    im = canvas()  # an objective
    fill(im, [(64, 6), (104, 64), (64, 122), (24, 64)], 255, 1.2)
    fill(im, [(64, 24), (92, 64), (64, 104), (36, 64)], 0, 1.0)
    fill(im, [(64, 38), (82, 64), (64, 90), (46, 64)], 255, 0.8)
    done(im, "goal")

    im = canvas()  # over an enemy to beat: a stroke down
    fill(im, [(20, 34), (64, 58), (108, 34), (64, 106)], 255, 1.2)
    done(im, "target")

    im = canvas()  # you, on the map
    fill(im, [(64, 8), (106, 114), (64, 90), (22, 114)], 255, 1.5)
    done(im, "you")


def bar():
    """A stroke seen close: its long edges rough, the ends cut by the shape it is drawn in."""
    rng = np.random.default_rng(5)
    w, h, s = 512, 32, 4
    W, H = w * s, h * s
    y = np.arange(H)[:, None] / H
    top = 0.05 + 0.10 * noise(rng, W, 170) + 0.05 * noise(rng, W, 22)
    low = 0.95 - 0.10 * noise(rng, W, 200) - 0.05 * noise(rng, W, 18)
    body = np.clip((y - top) * H / 4, 0, 1) * np.clip((low - y) * H / 4, 0, 1)
    grain = np.ones((H, W))
    for _ in range(34):  # dry bristles, faint
        at, x0, length = rng.random(), rng.random() * W, (0.08 + 0.3 * rng.random()) * W
        x = np.arange(W)[None, :]
        along = np.clip((x - x0) / 60, 0, 1) * np.clip((x0 + length - x) / 60, 0, 1)
        grain *= 1 - 0.30 * along * np.exp(-(((y - at) * H / (1.5 + 3 * rng.random())) ** 2))
    im = Image.fromarray((body * grain * 255).astype(np.uint8)).resize((w, h), Image.LANCZOS)
    save("hud_bar", np.asarray(im) / 255.0)


def round_things():
    """The map's ink and its rim, laid down with a brush going round once; a head's place."""
    n = 512
    rng = np.random.default_rng(8)
    y, x = np.mgrid[0:n, 0:n] / (n / 2) - 1 + 1 / n
    r = np.hypot(x, y)
    turn = (np.arctan2(y, x) / (2 * math.pi) + 0.30) % 1.0

    def around(step):
        line = noise(rng, 4096, step)
        ease = np.linspace(0, 1, 400)
        line[:400] = line[:400] * ease + line[-1] * (1 - ease)
        return line[(turn * 4095).astype(int)]

    edge = 0.965 - 0.03 * around(500) - 0.012 * around(60)
    save("hud_disc", np.asarray(Image.fromarray((np.clip((edge - r) * n / 3, 0, 1) * 255).astype(np.uint8)).resize((256, 256), Image.LANCZOS)) / 255.0)

    thick = (0.014 + 0.025 * np.sin(np.clip(turn, 0, 1) * math.pi) ** 0.7) * (0.75 + 0.5 * around(300))
    middle = 0.945 - 0.012 * around(700)
    ring = np.clip((thick - np.abs(r - middle)) * n / 4, 0, 1)
    ring *= 1 - 0.7 * np.clip((turn - 0.80) / 0.2, 0, 1) * (around(24) > 0.45)  # the brush runs dry
    save("hud_ring", np.asarray(Image.fromarray((ring * 255).astype(np.uint8)).resize((512, 512), Image.LANCZOS)) / 255.0)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    heads()
    shields()
    glyphs()
    bar()
    round_things()
    names = sorted(f for f in os.listdir(OUT) if f.startswith("hud_"))
    print(names, sum(os.path.getsize(os.path.join(OUT, f)) for f in names) // 1024, "KB")
