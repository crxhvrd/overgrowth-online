"""The night sky's textures from NASA's Deep Star Maps 2020 (svs.gsfc.nasa.gov/4851; 1.7 billion stars of Hipparcos-2, Tycho-2 and Gaia DR2):
    python build.py <folder with milkyway_2020_8k.exr and hiptyc_2020_8k.exr>
Writes Data/Textures/OvergrowthOnline/night_glow.png (the Milky Way's light), night_tone.png (its colour) and night_stars.png (the bright stars, one to a
cell), all in galactic coordinates; Data/GLSL/night_sky.glsl reads them. numpy, Pillow and OpenCV (opencv-python)."""
import os, struct, sys, zlib
import cv2
import numpy as np
from concurrent.futures import ThreadPoolExecutor
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Data", "Textures", "OvergrowthOnline")
W, H = 8192, 4096          # the maps'
GW, GH = 8192, 2048        # the glow's: finest along the band
CELLS = 512                # the stars', an octahedral map
GLOW_TOP = 0.30            # the glow's 255
LUMA = np.array([0.2126, 0.7152, 0.0722], np.float32)
TO_GALACTIC = np.array([[-0.0548755604, -0.8734370902, -0.4838350155], [0.4941094279, -0.4448296300, 0.7469822445], [-0.8676661490, -0.1980763734, 0.4559837762]])


def read_exr(path):  # (half floats, ZIP, B G R: as these are)
    b = open(path, "rb").read()
    i = 8
    while b[i]:
        j = b.index(0, i); k = b.index(0, j + 1)
        i = k + 5 + struct.unpack("<i", b[k + 1:k + 5])[0]
    out = np.empty((H, W, 3), np.float32)

    def block(at):
        y, size = struct.unpack("<ii", b[at:at + 8])
        raw = b[at + 8:at + 8 + size]
        if size < 16 * W * 6:
            d = np.frombuffer(zlib.decompress(raw), np.uint8).astype(np.int64)
            d[1:] -= 128
            d = (np.cumsum(d) & 255).astype(np.uint8)
            half = (d.size + 1) // 2
            r = np.empty_like(d)
            r[0::2], r[1::2] = d[:half], d[half:]
            raw = r.tobytes()
        out[y:y + 16] = np.frombuffer(raw, "<f2").reshape(16, 3, W).transpose(0, 2, 1)[..., ::-1]

    with ThreadPoolExecutor(8) as pool:
        list(pool.map(block, struct.unpack("<%dQ" % (H // 16), b[i + 1:i + 1 + 8 * (H // 16)])))
    return out


def direction(x, y):  # a pixel's of the maps (0 h in the middle, growing to the left), in galactic axes
    ra, dec = (0.5 - x / W) * 2 * np.pi, (0.5 - y / H) * np.pi
    d = np.stack([np.cos(dec) * np.cos(ra), np.cos(dec) * np.sin(ra), np.sin(dec)], -1)
    return d @ TO_GALACTIC.T


def pixel(d):
    d = d @ TO_GALACTIC
    return ((0.5 - np.arctan2(d[..., 1], d[..., 0]) / (2 * np.pi)) * W) % W, (0.5 - np.arcsin(np.clip(d[..., 2], -1, 1)) / np.pi) * H


def oct_encode(d):
    p = d[..., :2] / np.abs(d).sum(-1, keepdims=True)
    s = np.where(p >= 0, 1.0, -1.0)
    return np.where(d[..., 2:3] >= 0, p, (1 - np.abs(p[..., ::-1])) * s) * 0.5 + 0.5


def take_stars(tyc, count):
    """The brightest: their places, brightness by rank (as many of each magnitude as the real sky has: the maps' are cut off), how blue or
    red; taken out of the map"""
    l = tyc @ LUMA
    peak = l > 0.02
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            if dy or dx:
                n = np.roll(l, (dy, dx), (0, 1))
                peak &= (l > n) if (dy, dx) > (0, 0) else (l >= n)
    ys, xs = np.nonzero(peak)
    cos = np.cos((0.5 - (ys + 0.5) / H) * np.pi)
    keep = (cos > 0.02) & (ys > 8) & (ys < H - 9)
    ys, xs, cos = ys[keep], xs[keep], cos[keep]
    order = np.argsort(-l[ys, xs] * cos)[:count * 3]
    flux, tone, px, py = [], [], [], []
    used = np.zeros((H, W), bool)
    for i in order:
        y, x, r = ys[i], xs[i], int(np.ceil(3 / cos[i]))
        if used[y, x]:
            flux.append(0); tone.append(0); px.append(0); py.append(0)
            continue
        rows, cols = np.arange(y - 3, y + 4), np.arange(x - r, x + r + 1)
        part = np.ix_(rows, cols % W)
        v = np.where(used[part], 0, l[part]); c = tyc[part]
        s = v.sum()
        flux.append(s * cos[i]); px.append((v * (cols + 0.5)).sum() / s); py.append((v * (rows + 0.5)[:, None]).sum() / s)
        w = ((v < 0.7) & (v > 0.002))[..., None] * c
        w = w.sum((0, 1)) if w.sum() > 0 else c.sum((0, 1))
        tone.append(np.log2(max(w[0], 1e-6) / max(w[2], 1e-6)))
        used[part] = True
    flux = np.array(flux)
    best = np.argsort(-flux)[:count]
    print("stars:", len(best), "of", len(ys), "peaks; the tone's 5/50/95%:", np.percentile(np.array(tone)[best], [5, 50, 95]))
    for n, i in enumerate(best):  # out of the map: what is left is the many faint ones
        y, x = int(py[i]), int(px[i]) % W
        wide = 12 if n < 60 else 7 if n < 1200 else 3  # (the brightest are drawn with wide skirts)
        r = int(np.ceil(wide / np.cos((0.5 - (y + 0.5) / H) * np.pi)))
        tyc[np.ix_(np.clip(np.arange(y - wide, y + wide + 1), 0, H - 1), np.arange(x - r, x + r + 1) % W)] = 0
    magnitude = np.interp(np.log10(np.arange(len(best)) + 1.0), np.log10([1, 4, 22, 93, 283, 893, 2822, 8768, 26533]), [-1.4, 0.0, 1.5, 2.5, 3.5, 4.5, 5.5, 6.5, 7.5])
    return direction(np.array(px)[best], np.array(py)[best]), magnitude, np.array(tone)[best]


def clean(v):
    """The glow without its grain: thousands of stars too faint to be drawn, counted into pixels. `v`: the light's root, 0..1"""
    edge = 48  # (it goes round)
    v = np.concatenate([v[:, -edge:], v, v[:, :edge]], 1).astype(np.float32)
    for _ in range(2):  # single stars out
        middle = cv2.medianBlur(v, 5)
        off = np.abs(v - middle)
        grain = cv2.blur(np.minimum(off, cv2.blur(off, (31, 31)) * 2), (31, 31)) * 1.25
        v = np.where(v > middle + 1.5 * grain, middle, v).astype(np.float32)
    # patches that look alike averaged, measured in the grain of the place: the dust's edges stay
    grain = cv2.GaussianBlur(grain, (0, 0), 12) + 0.3 / 255
    base = cv2.GaussianBlur(v, (0, 0), 40)
    whole = np.clip((v - base) / grain * 400 + 32768, 0, 65535).astype(np.uint16)
    whole = cv2.fastNlMeansDenoising(whole, h=[220.0], templateWindowSize=5, searchWindowSize=21, normType=cv2.NORM_L1)
    whole = (whole.astype(np.float32) - 32768) / 400 * grain + base
    # where there is nothing but grain (no lanes some pixels wide stand out of it): plainly smooth, or it looks brushed
    lanes = cv2.GaussianBlur(v, (0, 0), 2.5) - cv2.GaussianBlur(v, (0, 0), 9)
    shown = np.sqrt(cv2.GaussianBlur(lanes * lanes, (0, 0), 9)) / grain
    least = np.percentile(shown, 15)
    shown = np.clip((shown / least - 1.3) / 1.5, 0, 1)
    shown = cv2.GaussianBlur(shown * shown * (3 - 2 * shown), (0, 0), 4)
    plain = cv2.GaussianBlur(whole, (0, 0), 4.5)
    # (the faint skirts, far from the band: wider still, or they end in a ragged line)
    faint = np.clip((0.20 - cv2.GaussianBlur(whole, (0, 0), 16)) / 0.08, 0, 1)
    plain = plain * (1 - faint) + cv2.GaussianBlur(whole, (0, 0), 16) * faint
    v = whole * shown + plain * (1 - shown)
    print("glow: structure in %.0f%% of it" % (shown.mean() * 100))
    # its fine contrast back
    out = v.copy()
    for size, more in ((1.6, 0.35), (5, 0.35), (20, 0.2)):
        fine = cv2.GaussianBlur(v, (0, 0), size * 0.5) - cv2.GaussianBlur(v, (0, 0), size * 1.6)
        out += more * np.where(fine < 0, fine * (0.35 if size < 10 else 1), fine)  # (dark specks are ugly)
    return np.clip(out, 0, 1)[:, edge:-edge]


def main():
    src = sys.argv[1]
    milky, tyc = read_exr(os.path.join(src, "milkyway_2020_8k.exr")), read_exr(os.path.join(src, "hiptyc_2020_8k.exr"))
    d, magnitude, tone = take_stars(tyc, 24000)

    # One star to a cell, the brightest: where in it, its brightness, its colour
    cells = np.zeros((CELLS, CELLS, 4), np.uint8)
    at = oct_encode(d) * CELLS
    lost = 0
    for p, m, t in zip(at, magnitude, tone):
        x, y = min(int(p[0]), CELLS - 1), min(int(p[1]), CELLS - 1)
        if cells[y, x, 3]:
            lost += 1
            continue
        cells[y, x] = (int((p[0] - x) * 255 + 0.5), int((p[1] - y) * 255 + 0.5), int(np.clip(0.5 + (t - np.median(tone)) * 0.22, 0, 1) * 255), int(np.clip((8.0 - m) / 9.5, 0.01, 1) * 255))
    print("cells: lost", lost)
    Image.fromarray(cells).save(os.path.join(OUT, "night_stars.png"), optimize=True)

    milky += tyc
    milky = np.minimum(milky, 0.6)
    t = (np.arange(GH) + 0.5) / GH * 2 - 1
    b = -(0.5 * t + 0.5 * t ** 3) * np.pi / 2           # (the top row: the galactic north)
    lon = (np.arange(GW) + 0.5) / GW * 2 * np.pi
    glow = np.empty((GH, GW, 3), np.float32)

    def row(y):
        # (rows are further apart toward the poles: several of them in one)
        high = (0.5 + 1.5 * t[y] ** 2) * np.pi / GH
        n = max(1, int(np.ceil(high / (np.pi / H))))
        total = 0
        for k in range(n):
            bb = b[y] + high * ((k + 0.5) / n - 0.5)
            x, yy = pixel(np.stack([np.cos(bb) * np.cos(lon), np.cos(bb) * np.sin(lon), np.full(GW, np.sin(bb))], -1))
            x, yy = x - 0.5, np.clip(yy - 0.5, 0, H - 1.001)
            ix, iy = np.floor(x).astype(int), yy.astype(int)
            fx, fy = (x - ix)[:, None], (yy - iy)[:, None]
            total = total + (milky[iy, ix % W] * (1 - fx) + milky[iy, (ix + 1) % W] * fx) * (1 - fy) + (milky[iy + 1, ix % W] * (1 - fx) + milky[iy + 1, (ix + 1) % W] * fx) * fy
        total = total / n
        # (... and as much along the row, or the faint stars there would be streaks)
        side = min(GW // 4 - 1, int(round(high / (max(np.cos(b[y]), 1e-3) * 2 * np.pi / GW))) // 2 * 2 + 1)
        if side > 1:
            run = np.cumsum(np.concatenate([np.zeros((1, 3)), total[-(side // 2):], total, total[:side // 2]]).astype(np.float64), 0)
            total = (run[side:] - run[:-side]) / side
        glow[y] = total

    with ThreadPoolExecutor(8) as pool:
        list(pool.map(row, range(GH)))
    l = glow @ LUMA
    code = clean(np.sqrt(np.clip(l / GLOW_TOP, 0, 1))) * 255
    code += np.random.default_rng(1).random(code.shape) - 0.5
    Image.fromarray(np.clip(code + 0.5, 0, 255).astype(np.uint8)).save(os.path.join(OUT, "night_glow.png"), optimize=True)
    small = glow.reshape(GH // 4, 4, GW // 8, 8, 3).mean((1, 3))
    small = np.stack([cv2.GaussianBlur(cv2.medianBlur(np.ascontiguousarray(small[..., k], np.float32), 3), (0, 0), 1.1) for k in range(3)], -1)
    small = small / (small @ LUMA)[..., None].clip(1e-6)
    Image.fromarray((np.clip(small / 2, 0, 1) * 255 + 0.5).astype(np.uint8)).save(os.path.join(OUT, "night_tone.png"), optimize=True)
    for f in ("night_glow", "night_tone", "night_stars"):
        print(f, os.path.getsize(os.path.join(OUT, f + ".png")) // 1024, "KB")


main()
