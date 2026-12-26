# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""The ground's materials from scans (Poly Haven, CC0: Diffuse, nor_gl, arm and Displacement .jpg in <scans>/<name>):

    python -I Tools/materials/make_ground.py <scans> <out>

<out>/<ours>_<cm>cm_c.png (colour), _n.png (normals, green down as the game has them) and _c.png_pbr.png (red
occlusion, green how rough, alpha the height: 1 the top, 0 five centimetres below it, envobject.frag's POM_GROUND).
The centimetres are how much ground one picture shows (Source/Graphics/pbr_material.cpp reads them from the name).
The game's own .dds of these (made when it first loads them) are what is kept in Data."""
import os, sys
import numpy as np
from PIL import Image

RELIEF = 0.05  # (metres: H in envobject.frag)
GROUND = {  # ours: the scan, the metres it shows (rock and strata: twice as large as they were, a cliff's, not a hand's)
    "turf": ("forrest_ground_01", 2.0), "litter": ("forest_leaves_03", 2.3), "soil": ("brown_mud_dry", 1.3),
    "gravel": ("river_small_rocks", 2.9), "sand": ("dense_sand", 1.8), "rock": ("rock_face_03", 5.4),
    "pebbles": ("ganges_river_pebbles", 2.2), "strata": ("cliff_side", 3.6), "red_sand": ("red_sand", 3.0),
    "cracked_mud": ("mud_cracked_dry_03", 1.5)}


def deep(normal, height, metres):
    """The metres between black and white of the height map: what fits the slopes of the normal map best"""
    cells = 256
    small = lambda a: a.reshape(cells, a.shape[0] // cells, cells, a.shape[1] // cells).mean((1, 3))
    up = np.maximum(normal[..., 2], 0.2)
    slopes = small(-normal[..., 0] / up), small(normal[..., 1] / up)
    h, step = small(height), 2 * metres / cells
    grads = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / step, (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / step
    return sum((s * g).sum() for s, g in zip(slopes, grads)) / sum((g * g).sum() for g in grads)


def calm(colour):
    """The land's colour map tints the ground: the picture over its mean, times the map (envobject.frag). A leaf greyer than the
    brown about it came out lilac so, and a picture of strong light and dark brighter than the map (its mean is taken before the
    curve is undone): a third of the difference in hue, and less contrast where it is that strong"""
    light = np.maximum(colour, 0.004) ** 2.2
    mean = light.mean((0, 1))
    much = light / mean
    lum = much @ np.array([0.3, 0.6, 0.1], np.float32)
    hue = (much / lum[..., None]) ** 0.35
    for contrast in np.arange(1.0, 0.75, -0.05):
        new = np.clip((mean * hue * (lum ** contrast)[..., None]), 0, None)
        new *= mean / new.mean((0, 1))
        shown = np.clip(new, 0, 1) ** (1 / 2.2)
        if (new.mean((0, 1)) / shown.mean((0, 1)) ** 2.2).mean() < 1.16:
            break
    return shown, contrast


def main(scans, out):
    os.makedirs(out, exist_ok=True)
    for ours, (scan, metres) in GROUND.items():
        load = lambda m, mode="RGB": np.asarray(Image.open(os.path.join(scans, scan, m + ".jpg")).convert(mode), np.float32) / 255
        colour, normal, arm, height = load("Diffuse"), load("nor_gl"), load("arm"), load("Displacement", "L")
        colour, contrast = calm(colour)
        full = deep(normal * 2 - 1, height, metres)
        below = (np.percentile(height, 99) - height) * full / RELIEF
        below = np.where(below > 0.7, 0.7 + 0.3 * np.tanh((below - 0.7) / 0.3), below)  # (what is deeper: gently to the bottom)
        name = os.path.join(out, "%s_%dcm" % (ours, round(metres * 100)))
        image = lambda *planes: Image.fromarray((np.clip(np.dstack(planes), 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA")
        one = np.ones_like(height)
        image(colour, one * 2 / 255).save(name + "_c.png")
        image(normal[..., 0], 1 - normal[..., 1], normal[..., 2], one).save(name + "_n.png")
        rough = arm[..., 1] * 0.5 + 0.47 if ours == "litter" else arm[..., 1]  # (dry leaves: they shone like pebbles)
        # (the hollows' shade, against the open places: whole pictures of it at a half made the ground half as light under a cloudy sky)
        shade = 1 - 0.6 * (1 - np.clip(arm[..., 0] / np.percentile(arm[..., 0], 85), 0, 1))
        image(shade, rough, one * 0, 1 - below).save(name + "_c.png_pbr.png")
        print(ours, "deep %.3f m, contrast %.2f, shade %.2f" % (full, contrast, shade.mean()))


main(*sys.argv[1:3])
