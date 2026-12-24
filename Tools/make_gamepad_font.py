# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""Draws the controllers' buttons and writes them as a font, Data/Fonts/gamepad.ttf (U+E000 and on: Gamepad::Icon in
Source/UserInput/gamepad.cpp has the same list). All drawn here, from circles, bars and lines.

    python Tools/make_gamepad_font.py [sheet.png]     (with a picture of all of them)

Every icon is painted large, its outline followed and simplified: overlapping strokes need no geometry that way."""
import math, struct, sys, os
import numpy as np
from PIL import Image, ImageDraw

EM = 1000
S = 1                    # pixels of the painting for a unit
W, H = 1700, 1200        # the painting; the baseline at y = 950, x from 100
BASE, LEFT = 950, 100
MID = 340                # the middle of the buttons over the baseline (between a capital's foot and its top)


class Paint:
    def __init__(self):
        self.k = 2
        self.im = Image.new("L", (W * self.k, H * self.k), 0)
        self.d = ImageDraw.Draw(self.im)

    def p(self, x, y):
        return ((x + LEFT) * self.k, (BASE - y) * self.k)

    def disc(self, x, y, r, on=1):
        a, b = self.p(x - r, y + r), self.p(x + r, y - r)
        self.d.ellipse([a, b], fill=255 * on)

    def ring(self, x, y, r, w, on=1):
        self.disc(x, y, r, on)
        self.disc(x, y, r - w, 1 - on)

    def line(self, pts, w, on=1, closed=False):
        if closed:
            pts = list(pts) + [pts[0]]
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            n = math.hypot(x1 - x0, y1 - y0) or 1
            ox, oy = -(y1 - y0) / n * w / 2, (x1 - x0) / n * w / 2
            self.d.polygon([self.p(x0 + ox, y0 + oy), self.p(x1 + ox, y1 + oy), self.p(x1 - ox, y1 - oy), self.p(x0 - ox, y0 - oy)], fill=255 * on)
        for x, y in pts:
            self.disc(x, y, w / 2, on)

    def poly(self, pts, on=1):
        self.d.polygon([self.p(*q) for q in pts], fill=255 * on)

    def bar(self, x0, y0, x1, y1, r, on=1):
        self.d.rounded_rectangle([self.p(x0, y1), self.p(x1, y0)], radius=r * self.k, fill=255 * on)

    # A letter from lines, h high, its left foot at x, y; the width it took comes back
    def letter(self, c, x, y, h, w, on):
        L = {
            "A": (.80, [[(0, 0), (.40, 1), (.80, 0)], [(.16, .34), (.64, .34)]]),
            "B": (.62, [[(0, 0), (0, 1), (.36, 1), (.54, .92), (.58, .77), (.54, .62), (.36, .53), (0, .53)],
                        [(.36, .53), (.58, .43), (.63, .27), (.56, .09), (.38, 0), (0, 0)]]),
            "X": (.70, [[(0, 0), (.70, 1)], [(0, 1), (.70, 0)]]),
            "Y": (.72, [[(0, 1), (.36, .48), (.72, 1)], [(.36, .48), (.36, 0)]]),
            "L": (.46, [[(0, 1), (0, 0), (.46, 0)]]),
            "R": (.60, [[(0, 0), (0, 1), (.36, 1), (.54, .92), (.58, .75), (.54, .58), (.36, .49), (0, .49)], [(.30, .49), (.60, 0)]]),
            "T": (.62, [[(0, 1), (.62, 1)], [(.31, 1), (.31, 0)]]),
            "1": (.26, [[(0, .80), (.26, 1), (.26, 0)]]),
            "2": (.56, [[(0, .78), (.06, .93), (.28, 1), (.50, .92), (.55, .74), (.46, .55), (0, 0), (.56, 0)]]),
            "3": (.56, [[(0, .86), (.12, .97), (.30, 1), (.49, .92), (.53, .77), (.46, .60), (.24, .54)],
                        [(.24, .54), (.48, .46), (.56, .28), (.48, .08), (.28, 0), (.11, .03), (0, .15)]]),
        }[c]
        for stroke in L[1]:
            self.line([(x + a * h, y + b * h) for a, b in stroke], w, on)
        return L[0] * h

    def word(self, text, cx, cy, h, w, on, gap=.24):
        widths = {"A": .80, "B": .62, "X": .70, "Y": .72, "L": .46, "R": .60, "T": .62, "1": .26, "2": .56, "3": .56}
        total = sum(widths[c] * h for c in text) + gap * h * (len(text) - 1)
        x = cx - total / 2
        for c in text:
            x += self.letter(c, x, cy - h / 2, h, w, on) + gap * h


ICONS = {}


def icon(code, advance):
    def deco(f):
        ICONS[code] = (advance, f)
        return f
    return deco


R = 430       # a face button
CX = 470
ADV = 940


def face(code, draw):
    def f(p):
        p.disc(CX, MID, R)
        draw(p)
    ICONS[code] = (ADV, f)


for i, c in enumerate("ABXY"):
    face(0xE000 + i, lambda p, c=c: p.word(c, CX, MID, 430, 92, 0))
q = 178
face(0xE004, lambda p: (p.line([(CX - q, MID - q), (CX + q, MID + q)], 78, 0), p.line([(CX - q, MID + q), (CX + q, MID - q)], 78, 0)))
face(0xE005, lambda p: (p.disc(CX, MID, 252, 0), p.disc(CX, MID, 174, 1)))
q2 = 190
face(0xE006, lambda p: p.line([(CX - q2, MID - q2), (CX + q2, MID - q2), (CX + q2, MID + q2), (CX - q2, MID + q2)], 76, 0, True))
face(0xE007, lambda p: p.line([(CX - 220, MID - 118), (CX + 220, MID - 118), (CX, MID + 262)], 76, 0, True))


def dpad(which):
    def f(p):
        a, b = 145, 420
        w = 60
        cross = [(-a, b), (a, b), (a, a), (b, a), (b, -a), (a, -a), (a, -b), (-a, -b), (-a, -a), (-b, -a), (-b, a), (-a, a)]
        p.line([(CX + x, MID + y) for x, y in cross], w, 1, True)
        arm = {0: (-a, a * .9, a, b), 1: (a * .9, -a, b, a), 2: (-a, -b, a, -a * .9), 3: (-b, -a, -a * .9, a)}[which]
        p.poly([(CX + arm[0], MID + arm[1]), (CX + arm[2], MID + arm[1]), (CX + arm[2], MID + arm[3]), (CX + arm[0], MID + arm[3])])
    return f


for i in range(4):
    ICONS[0xE008 + i] = (ADV, dpad(i))


def shoulder(text, trigger, ps):
    def f(p):
        x0, x1 = 50, 1150
        y0, y1 = MID - 300, MID + 300
        if trigger:   # higher, its inner upper corner round: a trigger from the front
            left = text[0] == "L"
            y0, y1 = MID - 350, MID + 390
            p.bar(x0, y0, x1, y1, 120)
            big = 330
            cx, cy = (x0 + big, y1 - big) if left else (x1 - big, y1 - big)
            ex = x0 if left else x1
            p.poly([(ex, y1 + 5), (cx, y1 + 5), (cx, cy), (ex, cy)], 0)
            p.disc(cx, cy, big)
        else:
            p.bar(x0, y0, x1, y1, 170 if ps else 230)
        p.word(text, (x0 + x1) / 2, MID, 390, 92, 0, .30)
    return f


for i, t in enumerate(("LB", "RB", "LT", "RT", "L1", "R1", "L2", "R2")):
    ICONS[0xE00D + i] = (1200, shoulder(t, t[1] in "T2", t[1] in "12"))


def stick(letter, pressed=False, way=None):
    def f(p):
        if way is None:
            p.ring(CX, MID, R, 62)
            p.disc(CX, MID, 300)
            p.word(letter, CX, MID, 300, 80, 0)
            if pressed:   # an arrow down on it
                p.poly([(CX - 190, MID + 640), (CX + 190, MID + 640), (CX, MID + 470)])
        else:
            dx, dy = ((0, 1), (1, 0), (0, -1), (-1, 0))[way]
            x, y = CX - dx * 90, MID - dy * 90
            p.disc(x, y, 300)
            p.word(letter, x, y, 300, 80, 0)
            tip, foot = 560, 370
            p.poly([(x + dx * tip, y + dy * tip), (x + dx * foot - dy * 210, y + dy * foot + dx * 210), (x + dx * foot + dy * 210, y + dy * foot - dx * 210)])
    return f


ICONS[0xE015] = (ADV, stick("L"))
ICONS[0xE016] = (ADV, stick("R"))
ICONS[0xE017] = (ADV, stick("L", True))
ICONS[0xE018] = (ADV, stick("R", True))
for i in range(4):
    ICONS[0xE020 + i] = (ADV, stick("L", False, i))
    ICONS[0xE024 + i] = (ADV, stick("R", False, i))


@icon(0xE019, ADV)      # the menu button: three lines
def menu(p):
    p.disc(CX, MID, R)
    for y in (-150, 0, 150):
        p.line([(CX - 190, MID + y), (CX + 190, MID + y)], 66, 0)


@icon(0xE01A, ADV)      # the view button: two windows
def view(p):
    p.disc(CX, MID, R)
    p.line([(CX - 210, MID + 210), (CX + 70, MID + 210), (CX + 70, MID - 30), (CX - 210, MID - 30)], 56, 0, True)
    p.bar(CX - 100, MID - 235, CX + 240, MID + 65, 30, 1)
    p.line([(CX - 60, MID + 60), (CX + 210, MID + 60), (CX + 210, MID - 200), (CX - 60, MID - 200)], 56, 0, True)


def small(rays):        # options: a pill with three lines over it; create: with rays
    def f(p):
        p.bar(CX - 130, MID - 380, CX + 130, MID + 130, 130)
        if rays:
            for a in (-38, 0, 38):
                s, c = math.sin(math.radians(a)), math.cos(math.radians(a))
                p.line([(CX + s * 235, MID + c * 235), (CX + s * 400, MID + c * 400)], 60)
        else:
            for y in (225, 325, 425):
                p.line([(CX - 150, MID + y), (CX + 150, MID + y)], 50)
    return f


ICONS[0xE01B] = (ADV, small(False))
ICONS[0xE01C] = (ADV, small(True))


@icon(0xE01D, 1200)     # the touchpad
def touchpad(p):
    p.bar(50, MID - 300, 1150, MID + 300, 120)
    p.bar(120, MID - 230, 1080, MID + 230, 70, 0)
    p.disc(600, MID, 90)


# ---- from the painting to outlines

def follow(mask):
    """The borders of a picture, as closed paths over its pixels' corners, the painted side at the right."""
    m = np.pad(mask, 1)
    edges = {}
    def add(a, b):
        edges.setdefault(a, []).append(b)
    ys, xs = np.nonzero(m & ~np.roll(m, 1, 0))      # nothing above: go right
    for y, x in zip(ys.tolist(), xs.tolist()): add((x, y), (x + 1, y))
    ys, xs = np.nonzero(m & ~np.roll(m, -1, 0))
    for y, x in zip(ys.tolist(), xs.tolist()): add((x + 1, y + 1), (x, y + 1))
    ys, xs = np.nonzero(m & ~np.roll(m, 1, 1))      # nothing at the left: go up
    for y, x in zip(ys.tolist(), xs.tolist()): add((x, y + 1), (x, y))
    ys, xs = np.nonzero(m & ~np.roll(m, -1, 1))
    for y, x in zip(ys.tolist(), xs.tolist()): add((x + 1, y), (x + 1, y + 1))
    paths = []
    while edges:
        start = next(iter(edges))
        at, path = start, []
        while True:
            nexts = edges[at]
            if len(nexts) > 1 and path:             # (a corner touched twice: turn right)
                dx, dy = at[0] - path[-1][0], at[1] - path[-1][1]
                nexts.sort(key=lambda n: -(dx * (n[1] - at[1]) - dy * (n[0] - at[0])))
            to = nexts.pop(0)
            if not nexts: del edges[at]
            path.append(at)
            at = to
            if at == start: break
        paths.append(path)
    return paths


def smooth(path, off):
    """Fewer points: the path averaged over its steps first, then Douglas and Peucker."""
    a = np.array(path, float)
    n = len(a)
    if n < 12: return None
    k = 3
    b = sum(np.roll(a, i, 0) for i in range(-k, k + 1)) / (2 * k + 1)
    far = int(np.argmax(((b - b[0]) ** 2).sum(1)))
    keep = {0, far}
    work = [(0, far), (far, n)]
    while work:
        i, j = work.pop()
        if j - i < 2: continue
        p0, p1 = b[i], b[j % n]
        d = p1 - p0
        l = math.hypot(*d) or 1
        s = b[i + 1:j] - p0
        dist = np.abs(s[:, 0] * d[1] - s[:, 1] * d[0]) / l
        m = int(np.argmax(dist))
        if dist[m] > off:
            keep.add(i + 1 + m)
            work += [(i, i + 1 + m), (i + 1 + m, j)]
    return [tuple(b[i]) for i in sorted(keep)]


def outlines(code):
    p = Paint()
    ICONS[code][1](p)
    k = p.k
    mask = np.array(p.im) > 127
    out = []
    for path in follow(mask):
        pts = smooth(path, 1.3)
        if pts and len(pts) > 2:
            # (y turned over: the painted side stays right of the way, as TrueType has it)
            out.append([(round((x - 1) / k - LEFT), round(BASE - (y - 1) / k)) for x, y in pts])
    return out


# ---- the font file

def table_checksum(b):
    b += b"\0" * (-len(b) % 4)
    return sum(struct.unpack(">%dI" % (len(b) // 4), b)) & 0xFFFFFFFF


def write_font(path):
    codes = sorted(ICONS)
    glyphs = [(600, [[(80, 0), (80, 700), (520, 700), (520, 0)]])]
    glyphs += [(ICONS[c][0], outlines(c)) for c in codes]
    glyf, loca, hmtx = b"", [0], b""
    boxes, max_points, max_contours = [], 0, 0
    for advance, contours in glyphs:
        pts = [q for c in contours for q in c]
        box = (min(x for x, _ in pts), min(y for _, y in pts), max(x for x, _ in pts), max(y for _, y in pts))
        boxes.append(box)
        max_points, max_contours = max(max_points, len(pts)), max(max_contours, len(contours))
        g = struct.pack(">hhhhh", len(contours), *box)
        end = -1
        for c in contours:
            end += len(c)
            g += struct.pack(">H", end)
        g += struct.pack(">H", 0) + b"\x01" * len(pts)
        for axis in (0, 1):
            last = 0
            for q in pts:
                g += struct.pack(">h", q[axis] - last)
                last = q[axis]
        g += b"\0" * (-len(g) % 4)
        glyf += g
        loca.append(len(glyf))
        hmtx += struct.pack(">Hh", advance, box[0])
    n = len(glyphs)
    box = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
    up, down = 950, -250
    segs = []
    for i, c in enumerate(codes):
        if segs and segs[-1][1] == c - 1: segs[-1][1] = c
        else: segs.append([c, c, i + 1])
    ends = [s[1] for s in segs] + [0xFFFF]
    starts = [s[0] for s in segs] + [0xFFFF]
    deltas = [(s[2] - s[0]) & 0xFFFF for s in segs] + [1]
    sc = len(ends)
    log = int(math.log2(sc))
    sub = struct.pack(">HHHH", sc * 2, 2 * 2 ** log, log, sc * 2 - 2 * 2 ** log) + struct.pack(">%dH" % sc, *ends) + b"\0\0" + \
        struct.pack(">%dH" % sc, *starts) + struct.pack(">%dH" % sc, *deltas) + b"\0\0" * sc
    cmap = struct.pack(">HHHHI", 0, 1, 3, 1, 12) + struct.pack(">HHH", 4, len(sub) + 6, 0) + sub
    names = {0: "Copyright (c) 2026 crxhvrd", 1: "Overgrowth Online Gamepad", 2: "Regular", 3: "Overgrowth Online Gamepad", 4: "Overgrowth Online Gamepad",
             5: "Version 1.0", 6: "OvergrowthOnlineGamepad", 13: "LicenseRef-PolyForm-Strict-1.0.0"}
    recs, strs = b"", b""
    for i, t in sorted(names.items()):
        t = t.encode("utf-16-be")
        recs += struct.pack(">HHHHHH", 3, 1, 0x409, i, len(t), len(strs))
        strs += t
    tables = {
        b"OS/2": struct.pack(">HhHHHhhhhhhhhhhh10sIIII4sHHHhhhHHIIhhHHH", 4, 940, 400, 5, 0, 650, 600, 0, 75, 650, 600, 0, 350, 50, 300, 0, b"\0" * 10,
                             0, 1 << 28, 0, 0, b"CRXH", 0x40, codes[0], codes[-1], up, down, 0, up, -down, 1, 0, 500, 700, 0, 32, 1),
        b"cmap": cmap, b"glyf": glyf,
        b"head": struct.pack(">IIIIHHqqhhhhHHhhh", 0x10000, 0x10000, 0, 0x5F0F3CF5, 3, EM, 3860000000, 3860000000, *box, 0, 8, 2, 1, 0),
        b"hhea": struct.pack(">IhhhHhhhhhhhhhhhH", 0x10000, up, down, 0, max(g[0] for g in glyphs), box[0], 0, box[2], 1, 0, 0, 0, 0, 0, 0, 0, n),
        b"hmtx": hmtx, b"loca": struct.pack(">%dI" % len(loca), *loca),
        b"maxp": struct.pack(">IHHHHHHHHHHHHHH", 0x10000, n, max_points, max_contours, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0),
        b"name": struct.pack(">HHH", 0, len(names), 6 + len(recs)) + recs + strs,
        b"post": struct.pack(">IIhhIIIII", 0x30000, 0, -75, 50, 0, 0, 0, 0, 0),
    }
    log = int(math.log2(len(tables)))
    head = struct.pack(">IHHHH", 0x10000, len(tables), 16 * 2 ** log, log, 16 * len(tables) - 16 * 2 ** log)
    at = 12 + 16 * len(tables)
    body = b""
    for tag, b in sorted(tables.items()):
        head += struct.pack(">4sIII", tag, table_checksum(b), at + len(body), len(b))
        if tag == b"head": head_at = at + len(body)
        body += b + b"\0" * (-len(b) % 4)
    f = bytearray(head + body)
    f[head_at + 8:head_at + 12] = struct.pack(">I", (0xB1B0AFBA - table_checksum(bytes(f))) & 0xFFFFFFFF)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(f)
    print(path, len(f), "bytes,", n - 1, "icons, at most", max_points, "points")


if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Data", "Fonts", "gamepad.ttf")
    write_font(os.path.normpath(out))
    if len(sys.argv) > 1:
        from PIL import ImageFont
        im = Image.new("RGB", (1500, 640), (24, 21, 18))
        d = ImageDraw.Draw(im)
        for size, y in ((90, 20), (34, 420), (22, 500)):
            f = ImageFont.truetype(out, size)
            x = 20
            for c in sorted(ICONS):
                if x + size * 1.3 > 1480: x, y = 20, y + int(size * 1.4)
                d.text((x, y), chr(c), font=f, fill=(233, 225, 210))
                x += d.textlength(chr(c), font=f) + size * .2
        im.save(sys.argv[1])
