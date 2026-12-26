# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""The trees' bark from scans (Poly Haven, CC0: Diffuse, nor_gl, arm and Displacement .jpg in <scans>/<name>):

    python -I Tools/materials/make_bark.py <scans> <out>

<out>/<ours>_c.png (colour), _n.png (normals, green down) and _c.png_pbr.png (red occlusion, green how rough, alpha the
height: 1 the top, 0 eight centimetres below it, envobject.frag's POM_SINGLE). The metres each shows: Source/MapGen/bark.cpp.
Each gets about the mean colour the game's own bark had where the models used it, as measured in the game (our relief shades itself):
the levels' tints and the far trees' cards fit it."""
import os, sys
import numpy as np
from PIL import Image

RELIEF = 0.08  # (metres: H in envobject.frag)
BARK = {  # ours: the scan, the metres it shows, its mean colour in linear light, how much of the scan's own spread of hues, how much darker its cracks, its contrast
    "elm": ("bark_willow_02", (2.15, 2.15), (0.200, 0.172, 0.150), 0.55, 0.45, 1.1),
    "fir": ("trident_maple_bark", (1.8, 1.8), (0.047, 0.040, 0.029), 0.60, 0.65, 1.7),
    "pine": ("pine_bark", (2.0, 2.0), (0.100, 0.075, 0.048), 0.45, 0.80, 1.3),
    "log": ("jolcham_oak_bark_01", (1.0, 2.0), (0.064, 0.052, 0.027), 0.85, 0.35, 1.0)}


def small(a, cells):
    return a.reshape(cells[1], a.shape[0] // cells[1], cells[0], a.shape[1] // cells[0]).mean((1, 3))


def blurred(a, times):
    for _ in range(times):
        for axis in (0, 1):
            a = (np.roll(a, 1, axis) + a * 2 + np.roll(a, -1, axis)) / 4
    return a


def deep(normal, height, metres):
    """The metres between black and white of the height map: what fits the slopes of the normal map best"""
    cells = [256, 256 * height.shape[0] // height.shape[1]]
    up = np.maximum(normal[..., 2], 0.2)
    slopes = small(-normal[..., 0] / up, cells), small(normal[..., 1] / up, cells)
    h = small(height, cells)
    grads = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * metres[0] / cells[0]), (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * metres[1] / cells[1])
    return sum((s * g).sum() for s, g in zip(slopes, grads)) / sum((g * g).sum() for g in grads)


def toned(light, mean, hues, contrast, cracks):
    """The picture's light and dark, its hues drawn together, about our mean. (The scans were lit from all round: their cracks are pale)"""
    much = light / light.mean((0, 1))
    lum = much @ np.array([0.3, 0.6, 0.1], np.float32)
    new = np.array(mean, np.float32) * (much / lum[..., None]) ** hues * (lum ** contrast * cracks)[..., None]
    for _ in range(3):
        new *= np.array(mean, np.float32) / np.clip(new, 0, 1).mean((0, 1))
    return new


def mossed(light, below):
    """The same log under moss: on the green parts of the scan and out from them, less in the cracks"""
    small_ = light[::8, ::8]
    green = blurred(small_[..., 1] / (small_[..., 0] + 0.004), 24)
    low, high = np.percentile(green, (18, 62))
    where = np.clip((green - low) / (high - low), 0, 1)
    where = np.asarray(Image.fromarray((where * 255).astype(np.uint8)).resize((light.shape[1], light.shape[0]), Image.BICUBIC), np.float32) / 255
    lum = light @ np.array([0.3, 0.6, 0.1], np.float32)
    tufts = lum / np.maximum(np.asarray(Image.fromarray(lum[::16, ::16]).resize((light.shape[1], light.shape[0]), Image.BICUBIC)), 0.004)
    where = np.clip(where * 1.5 - 0.25 + 0.35 * (tufts - 1) - 0.5 * np.clip(below - 0.12, 0, 0.5), 0, 1)
    moss = np.array((0.052, 0.066, 0.014), np.float32) * np.clip(tufts, 0.3, 2.2)[..., None]
    return light + (moss - light) * (where * 0.88)[..., None]


def main(scans, out):
    os.makedirs(out, exist_ok=True)
    for ours, (scan, metres, mean, hues, dark, contrast) in BARK.items():
        def load(m, mode="RGB"):
            picture = Image.open(os.path.join(scans, scan, m + ".jpg")).convert(mode)
            if picture.height > picture.width:
                picture = picture.resize((1024, 2048), Image.LANCZOS)
            return np.asarray(picture, np.float32) / 255
        colour, normal, arm, height = load("Diffuse") ** 2.2, load("nor_gl"), load("arm"), load("Displacement", "L")
        full = deep(normal * 2 - 1, height, metres)
        below = (np.percentile(height, 99) - height) * full / RELIEF
        below = np.where(below > 0.5, 0.5 + 0.3 * np.tanh((below - 0.5) / 0.3), below)
        image = lambda *planes: Image.fromarray((np.clip(np.dstack(planes), 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")
        one = np.ones_like(height)
        name = os.path.join(out, ours)
        # (how far a place lies below what is within a few centimetres of it: 0 .. 1)
        near = small(below, (512, 512 * below.shape[0] // below.shape[1]))
        near = np.asarray(Image.fromarray((blurred(near, 60)).astype(np.float32)).resize((below.shape[1], below.shape[0]), Image.BICUBIC))
        sunk = np.clip(below - near, 0, None)
        colour = toned(colour, mean, hues, contrast, 1 - dark * np.clip(sunk / np.percentile(sunk, 97), 0, 1))
        show = lambda light: np.clip(light, 0, 1) ** (1 / 2.2)
        image(show(colour), one * 2 / 255).save(name + "_c.png")
        if ours == "log":
            image(show(mossed(colour, below)), one * 2 / 255).save(name + "_moss_c.png")
        image(normal[..., 0], 1 - normal[..., 1], normal[..., 2], one).save(name + "_n.png")
        shade = 1 - 0.75 * (1 - np.clip(arm[..., 0] / np.percentile(arm[..., 0], 85), 0, 1))
        half = lambda i: i.resize((i.width // 2, i.height // 2), Image.BOX)
        half(image(shade, np.clip(arm[..., 1], 0.6, 1), one * 0, 1 - below)).save(name + "_c.png_pbr.png")
        print(ours, "deep %.3f m, shade %.2f" % (full, shade.mean()), "lowest", below.max().round(2))


main(*sys.argv[1:3])
