"""Pictures of the night sky without the game: python preview.py out.png [height of the look in degrees] [hour]. As Data/GLSL/night_sky.glsl draws it."""
import os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); T = os.path.join(HERE, "..", "..", "Data", "Textures", "OvergrowthOnline")
load = lambda f: np.asarray(Image.open(os.path.join(T, f + ".png"))).astype(np.float32) / 255
glow, tone, stars = load("night_glow"), load("night_tone"), load("night_stars")
norm = lambda v: v / np.linalg.norm(v, axis=-1, keepdims=True)
smooth = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))

def axes(hour):  # LiveSky::Turn
    noon = np.array([0.97, 0, 0.245]); up = np.array([0, 1.0, 0]); side = norm(np.cross(up, noon)); r = np.radians
    high = noon * np.cos(1.134) + up * np.sin(1.134); q = up * np.cos(1.134) - noon * np.sin(1.134)
    a = (hour + 6) / 12 * np.pi; m = -side * np.cos(a) + high * np.sin(a)
    sky = np.stack([m, np.cross(-q, m), -q])  # (the moon at 0 h, the sun at 12 h of right ascension: September)
    g = np.array([[-0.0548755604, -0.8734370902, -0.4838350155], [0.4941094279, -0.4448296300, 0.7469822445], [-0.8676661490, -0.1980763734, 0.4559837762]]) @ sky
    return m, g[0], g[1], g[2]

def tex(t, u, v):
    h, w = t.shape[:2]; x, y = u * w - .5, np.clip(v * h - .5, 0, h - 1.001); ix, iy = np.floor(x).astype(int), y.astype(int); fx, fy = x - ix, y - iy
    if t.ndim == 3: fx, fy = fx[..., None], fy[..., None]
    return (t[iy, ix % w] * (1 - fx) + t[iy, (ix + 1) % w] * fx) * (1 - fy) + (t[iy + 1, ix % w] * (1 - fx) + t[iy + 1, (ix + 1) % w] * fx) * fy

def sky(d, frame, wide):
    moon, *ax = frame; q = d @ np.stack(ax, 1)
    c = np.arcsin(np.clip(q[..., 2], -1, 1)) / (np.pi / 2) * 2; t = 2 / np.sqrt(3) * np.sinh(np.arcsinh(1.5 * np.sqrt(3) * c) / 3)
    u, v = np.arctan2(q[..., 1], q[..., 0]) / (2 * np.pi), 0.5 - 0.5 * t
    l = tex(glow, u, v) ** 2 * 0.30; k = tex(tone, u, v) * 2
    milky = np.maximum(k, 0) ** 1.35 * (l * 0.0 + 3.3 * np.maximum(l - 0.0030, 0) ** 1.12)[..., None]
    # stars
    p = q[..., :2] / np.abs(q).sum(-1, keepdims=True); s = np.where(p >= 0, 1.0, -1.0); o = (np.where(q[..., 2:] >= 0, p, (1 - np.abs(p[..., ::-1])) * s) * .5 + .5) * 512
    base = np.floor(o - .5).astype(int); light = np.zeros(d.shape)
    for dy in (0, 1):
        for dx in (0, 1):
            cell = np.clip(base + [dx, dy], 0, 511); e = stars[cell[..., 1], cell[..., 0]]
            f = (cell + e[..., :2]) / 512 * 2 - 1; z = 1 - np.abs(f).sum(-1); g = np.maximum(-z, 0)[..., None]
            sd = norm(np.concatenate([f + np.where(f >= 0, -g, g), z[..., None]], -1)); r = np.linalg.norm(np.cross(q, sd), axis=-1)
            mag = 8.0 - 9.5 * e[..., 3]; flux = 2.512 ** -(mag - 2.0)
            size = wide * (0.62 + 0.10 * np.clip(3.5 - mag, 0, 5)); peak = 2.4 * flux ** 0.62
            b = e[..., 2:3]; col = np.where(b < .5, np.array([.62, .78, 1.0]) + (1 - np.array([.62, .78, 1.0])) * (b * 2), 1 + (np.array([1.0, .70, .42]) - 1) * (b * 2 - 1))
            fall = np.exp(-(r / size) ** 2) * peak + 0.012 * peak * np.exp(-r / (wide * 1.6)) ; fall *= smooth(0.0024, 0.0012, r) * (e[..., 3] > 0)
            light += col * fall[..., None]
    y = d[..., 1:2]; air = np.exp(-0.10 / np.maximum(y + 0.03, 0.01))
    away = np.arccos(np.clip(d @ moon, -1, 1))[..., None]
    near = smooth(0.03, 0.75, away)
    back = np.array([.0105, .0155, .030]) + np.array([.035, .055, .085]) * np.exp(-np.maximum(y, 0) * 7)
    c = back + milky * air * (0.25 + 0.75 * near) + light * air * (0.3 + 0.7 * near)
    c += np.array([.72, .86, 1.1]) * (0.10 * np.exp(-away * 30) + 0.030 * np.exp(-away * 6)) + (away < 0.0135) * 1.1
    return c

if __name__ == "__main__":
    w, h = 1600, 900; pitch = np.radians(float((sys.argv[2:3] or ["32"])[0])); hour = float((sys.argv[3:4] or ["24"])[0]); turn = np.radians(float((sys.argv[4:5] or ["0"])[0]))
    f = np.tan(np.radians(37.5)); x, y = np.meshgrid(((np.arange(w) + .5) / w * 2 - 1) * f, (1 - (np.arange(h) + .5) / h * 2) * f * h / w)
    fwd = -np.array([0.97, 0, 0.245]); fwd = np.array([fwd[0] * np.cos(turn) - fwd[2] * np.sin(turn), 0, fwd[0] * np.sin(turn) + fwd[2] * np.cos(turn)]); r = np.cross(fwd, [0, 1, 0])
    a = fwd * np.cos(pitch) + np.array([0, np.sin(pitch), 0]); b = -fwd * np.sin(pitch) + np.array([0, np.cos(pitch), 0])
    d = norm(a + x[..., None] * r + y[..., None] * b)
    c = np.where(d[..., 1:2] > 0, sky(d, axes(hour), 2 * f / w), 0.004) * 0.62
    c = np.clip(c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14), 0, 1) ** (1 / 2.2)
    Image.fromarray((c * 255 + .5).astype(np.uint8)).save(sys.argv[1])
