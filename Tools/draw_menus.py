# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""Menus as pictures without running the game: the game's own scripts and layout, no window, no GPU.

    python Tools/draw_menus.py <jobs.txt> [name ...] [--under picture.jpg] [--check a.as,b.as]

A line of jobs.txt: name|script.as|code (the code runs in the script and builds the menu). Pictures
land beside it as <jobs.txt>.<name>.png. Only a layout check: the game's own sampling, blending in
linear light and animations aren't in it.
"""

import argparse
import json
import math
import os
import subprocess
import sys

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace("\\", "/")
EXE = ROOT + "/Build_steam/Release/OvergrowthOnline.exe"
GAME = os.environ.get("OGMP_GAME", "R:/SteamLibrary/steamapps/common/Overgrowth")
W, H = 2560, 1440
pictures, fonts = {}, {}


def run(args):
    write = ROOT + "/test/menu_check/write/"
    os.makedirs(write, exist_ok=True)
    out = subprocess.run([EXE, "--write-dir", write, "--working-dir", ROOT, "--game-data", GAME] + args,
                         capture_output=True, text=True, errors="replace", timeout=300, creationflags=0x4000)  # (below normal)
    text = out.stdout + out.stderr
    for line in text.splitlines():
        if line.startswith(("SCRIPT", "MENU")) or "ERR:" in line or "xception" in line:
            print(line[:300])
    if out.returncode not in (0, 1):
        print("the check itself stopped: code", hex(out.returncode & 0xFFFFFFFF), "\n", "\n".join(text.splitlines()[-6:])[:1200])
    return out.returncode


def picture(path):
    if path not in pictures:
        pictures[path] = Image.open(path).convert("RGBA")
    return pictures[path]


def font(path, px):
    if (path, px) not in fonts:
        full = next(p for p in (ROOT + "/" + path, GAME + "/" + path) if os.path.exists(p))
        fonts[(path, px)] = ImageFont.truetype(full, px)
    return fonts[(path, px)]


def tinted(im, color):
    bands = im.split()
    return Image.merge("RGBA", [b.point(lambda v, c=c: min(255, int(v * c + 0.5))) for b, c in zip(bands, color)])


def put(canvas, layer, x, y, job):
    whole = Image.new("RGBA", canvas.size)
    whole.paste(layer, (int(round(x)), int(round(y))))
    if "clip_pos" in job:
        cx, cy = job["clip_pos"]
        cw, ch = job["clip_size"]
        keep = Image.new("RGBA", canvas.size)
        box = [max(0, int(cx)), max(0, int(cy)), min(W, int(cx + cw)), min(H, int(cy + ch))]
        if box[2] <= box[0] or box[3] <= box[1]:
            return
        keep.paste(whole.crop(box), box[:2])
        whole = keep
    canvas.alpha_composite(whole)


def text_layer(job, color):
    w, h = max(1, int(job["size"][0]) + 8), max(1, int(job["size"][1]) + 8)
    layer = Image.new("RGBA", (w, h))
    pen = ImageDraw.Draw(layer)
    big = font(job["font"], job["px"])
    small = font(job["font"], max(1, job["px"] * 2 // 3)) if job["small"] else big
    ascent, descent = big.getmetrics()
    base = ascent / max(1, ascent + descent) * job["px"]
    x = 0.0
    for c in job["text"]:
        f = small if c.isascii() and c.islower() else big
        if "\ue000" <= c <= "\ue0ff":  # (a controller's button)
            f = font("Data/Fonts/gamepad.ttf", job["px"])
        pen.text((x, base), c, font=f, fill=tuple(int(v * 255) for v in color), anchor="ls")
        x += int(f.getlength(c))
    return layer


def paint(jobs, under):
    canvas = Image.new("RGBA", (W, H), (70, 78, 74, 255))
    if under:
        canvas.paste(Image.open(under).convert("RGB").resize((W, H)))
    for job in jobs:
        x, y = job["pos"]
        color = [max(0.0, min(1.0, c)) for c in job["color"]]
        if color[3] <= 0.0:
            continue
        if "file" in job:
            w, h = (max(1, int(round(v))) for v in job["size"])
            if w > 6000 or h > 6000:
                w, h = min(w, W * 2), min(h, H * 2)
            if not os.path.exists(job["file"]):
                continue  # (a picture that isn't there)
            im = picture(job["file"])
            fx, fy = job["from"]
            fw, fh = job["of"]
            if fw > 0 and fh > 0 and (fx or fy or (fw, fh) != im.size) and fx + fw <= im.size[0] and fy + fh <= im.size[1]:
                im = im.crop((int(fx), int(fy), int(fx + fw), int(fy + fh)))
            layer = tinted(im.resize((w, h), Image.LANCZOS if w < im.size[0] else Image.BICUBIC), color)
        elif job["text"]:
            if job["shadow"]:
                put(canvas, text_layer(job, [0, 0, 0, color[3]]), x + 2, y + 2, job)
            layer = text_layer(job, color)
            w, h = layer.size
        else:
            continue
        if job["rot"]:
            turned = layer.rotate(job["rot"], expand=True, resample=Image.BICUBIC)
            x, y, layer = x + (w - turned.size[0]) / 2, y + (h - turned.size[1]) / 2, turned
        put(canvas, layer, x, y, job)
    return canvas.convert("RGB")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("jobs", nargs="?")
    ap.add_argument("names", nargs="*")
    ap.add_argument("--under")
    ap.add_argument("--check")
    a = ap.parse_args()
    code = 0
    if a.check:
        code = run(["--check-scripts", a.check])
    if a.jobs:
        jobs = os.path.abspath(a.jobs).replace("\\", "/")
        lines = [line for line in open(jobs, encoding="utf-8").read().splitlines() if line and not line.startswith("#")]
        lines = [line for line in lines if not a.names or line.split("|")[0] in a.names]
        with open(jobs + ".now", "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        code |= run(["--draw-menus", jobs + ".now"])
        for line in lines:
            name = line.split("|")[0]
            source = jobs + ".now." + name + ".json"
            if os.path.exists(source):
                paint(json.load(open(source, encoding="utf-8")), a.under).save(jobs + "." + name + ".png")
                os.remove(source)
    return code


if __name__ == "__main__":
    sys.exit(main())
