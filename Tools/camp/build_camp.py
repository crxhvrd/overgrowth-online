# Copyright (c) 2026 crxhvrd. All rights reserved except as licensed.
# SPDX-License-Identifier: LicenseRef-PolyForm-Strict-1.0.0
# Not open source. PolyForm Strict 1.0.0 with additional permissions: see LICENSES/README.md
# Do not copy, port or rewrite this file, in any programming language, for another project without permission.
"""Make the online camp's level, Data/Levels/OvergrowthOnline/camp_lake.xml: a fire by a lake, in one of the game's own landscapes.

    cmd /c Tools\\camp\\build_land.bat                 (once: camp_land.exe, the land's generator)
    python Tools/camp/build_camp.py [seed x z]          (another place: camp_land.exe --find <first seed> <count>)

camp_land.exe makes the land with a level place for the camp; this lays the camp's things and the markers camp_level.as reads, leaves out what
nobody sees from there (nobody walks in the camp) and packs the pictures. It overwrites the level: changes made in the editor are lost.
"""
import json
import math
import os
import re
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NAME = "camp_lake"
SITE = (3020, 118, -38)
SEASON, HOUR = 2.35, 16.1  # (early autumn; the clock goes on from here: gameplay/weather.as, "Hour")
BEHIND, BACK, UP = 6.2, 2.1, 1.68  # (the camera: metres behind the fire and above it, as camp_level.as CameraSpot)
SEATS = ["log", "rug", "hide", "stump", "stump", "ground", "bedroll", "ground"]  # (camp_level.as kSeatFurniture)

CAMP = "Data/Objects/Environment/camp/"
TREES = "Data/Objects/Plants/Trees/temperate/"
ENV = "Data/Objects/Environment/"
BOAT = -1  # (which of its ends is the bow)
GAME = "R:/SteamLibrary/steamapps/common/Overgrowth/"


def turned(yaw, pitch, roll):
    """The rotation (radians) as a matrix and as a quaternion: about y, then the model's own z, then its own x"""
    def times(p, q):
        (a, b, c, d), (e, f, g, h) = p, q
        return (d * e + a * h + b * g - c * f, d * f - a * g + b * h + c * e, d * g + a * f - b * e + c * h, d * h - a * e - b * f - c * g)
    q = times(times((0, math.sin(yaw / 2), 0, math.cos(yaw / 2)), (0, 0, math.sin(pitch / 2), math.cos(pitch / 2))), (math.sin(roll / 2), 0, 0, math.cos(roll / 2)))
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]), q


def shape(path, known={}):
    """A model's points as the game holds them: about the middle of their box"""
    if path not in known:
        model = re.search(r"<Model>\s*([^<]+?)\s*</Model>", open(GAME + path, encoding="utf-8", errors="replace").read()).group(1)
        points = np.array([[float(v) for v in line.split()[1:4]] for line in open(GAME + model, errors="replace") if line.startswith("v ")])
        known[path] = points - (points.min(0) + points.max(0)) / 2
    return known[path]


class Camp:
    def __init__(self, site):
        self.fire = site["fire"]
        self.ahead = site["ahead"]
        self.right = [-self.ahead[1], self.ahead[0]]
        n = 2 * site["half"] + 1
        self.ground, self.step, self.half = np.array(site["ground"]).reshape(n, n), site["step"], site["half"]
        self.land, self.land_step = np.array(site["land"]).reshape(1024 // site["land_step"], -1), site["land_step"]
        self.water = site["water"]
        self.out = []

    def place(self, r, f):
        return self.fire[0] + self.right[0] * r + self.ahead[0] * f, self.fire[2] + self.right[1] * r + self.ahead[1] * f

    def height(self, x, z):
        u = min(max((x - self.fire[0]) / self.step + self.half, 0), 2 * self.half - .001)
        v = min(max((z - self.fire[2]) / self.step + self.half, 0), 2 * self.half - .001)
        i, j, a, b = int(u), int(v), u % 1, v % 1
        g = self.ground
        return (g[j, i] * (1 - a) + g[j, i + 1] * a) * (1 - b) + (g[j + 1, i] * (1 - a) + g[j + 1, i + 1] * a) * b

    def add(self, tag, path, at, scale, yaw=0.0, pitch=0.0, roll=0.0, camp="", extra="", tint=1.0):
        """yaw: degrees from "ahead" (the model's +x along it); pitch and roll: its own z and x after that"""
        q = turned(-math.atan2(self.ahead[1], self.ahead[0]) - math.radians(yaw), math.radians(pitch), math.radians(roll))[1]
        s = scale if isinstance(scale, tuple) else (scale,) * 3
        params = f'<parameters><parameter name="Camp" type="string" val="{camp}" /></parameters>' if camp else extra or "<parameters />"
        special = ' special_type="0"' if tag == "PlaceholderObject" else ""
        self.out.append(f'    <{tag} id="%d" t0="{at[0]:.5f}" t1="{at[1]:.5f}" t2="{at[2]:.5f}" s0="{s[0]:.6f}" s1="{s[1]:.6f}" s2="{s[2]:.6f}" '
                        f'q0="{q[0]:.8f}" q1="{q[1]:.8f}" q2="{q[2]:.8f}" q3="{q[3]:.8f}" type_file="{path}"{special} '
                        f'color_r="{tint}" color_g="{tint}" color_b="{tint}">{params}</{tag}>\n')

    def rug(self, path, r, f, yaw, scale, tint=1.0):
        x, z = self.place(r, f)
        self.add("Decal", "Data/Objects/Decals/rugs/" + path, (x, self.height(x, z), z), scale, yaw, tint=tint)

    def prop(self, path, r, f, yaw=0.0, scale=1.0, pitch=0.0, roll=0.0, into=.01, on=None):
        """Something that stands on the ground, or `on` a height: by its own shape, its lowest point `into` it. Gives the height of its top"""
        x, z = self.place(r, f)
        s = scale if isinstance(scale, tuple) else (scale,) * 3
        points = shape(path) * s @ turned(-math.atan2(self.ahead[1], self.ahead[0]) - math.radians(yaw), math.radians(pitch), math.radians(roll))[0].T
        under = np.array([on if on is not None else self.height(x + p[0], z + p[2]) for p in points])
        y = float((under - points[:, 1]).max()) - into
        clear = y + points[:, 1] - under
        top = y + float(points[:, 1].max())
        print(f"    {os.path.basename(path):36} {top - (on if on is not None else self.height(x, z)):5.2f} m high, {max(0, -float(clear.min())) * 100:4.1f} cm into the ground, at most {float(clear[points[:, 1] < points[:, 1].min() + .04].max()) * 100:4.1f} cm under its lowest edge")
        self.add("EnvObject", path, (x, y, z), scale, yaw, pitch, roll)
        return top

    def mark(self, what, r, f, up=0.0, kind="empty"):
        x, z = self.place(r, f)
        self.add("PlaceholderObject", f"Data/Objects/placeholder/{kind}_placeholder.xml", (x, self.height(x, z) + up, z), .3, camp=what)

    def seat(self, k):
        turn = math.radians((1 if k % 2 else -1) * ((k + 1) // 2) * 220 / 7)
        return turn, 2 * math.sin(turn), 2 * math.cos(turn)

    def lay(self, flames):
        # The fire
        self.prop(CAMP + "fire_pit.xml", 0, 0, into=.04)
        self.prop(CAMP + "fire_wood_hot.xml", 0, 0)
        x, z = self.place(0, 0)
        self.add("Hotspot", "Data/Objects/Hotspots/fire_test.xml", (x, self.height(x, z) - .32, z), (.28, .2, .26), extra=flames)
        self.mark("fire", 0, 0)
        # The seats round its far side
        for k, what in enumerate(SEATS):
            turn, r, f = self.seat(k)
            out = lambda m: (r + m * math.sin(turn), f + m * math.cos(turn))
            deg = math.degrees(turn)
            if what == "log":
                self.prop("Data/Objects/Forest/small_evergreen_log_rotting.xml", *out(.05), deg + 90, (.2, .33, .33), into=.03)
            elif what == "stump":
                self.prop("Data/Objects/Forest/small_evergreen_log_rotting.xml", *out(.05), deg + 90, (.11, .27, .27), into=.03)
            elif what == "rug":
                self.rug("thick_tan_rug.xml", r, f, deg + 90, (1.5, .3, 1.), .6)
            elif what == "hide":
                self.rug("bloody_furry_skin.xml", r, f, deg, (1.3, .3, 1.))
            elif what == "bedroll":
                self.prop(CAMP + "bed_roll.xml", *out(.5), deg + 90, 1.6)
            self.mark(f"seat {k} {what if what in ('log', 'stump') else 'ground'}", r, f)
        self.mark("camera", 0, -BEHIND, 0, "camera")
        self.out[-1] = re.sub(r't1="[^"]*"', f't1="{self.fire[1] + BACK:.5f}"', self.out[-1])
        # (no lamp, no roast by the fire: the user took them out of the old camp)
        # Firewood to the left; what they carry with them to the right; where they sleep
        self.prop(CAMP + "wood_pile.xml", -3.1, .3, 80, 1.8)
        self.prop(CAMP + "wood_pile.xml", -3.45, 1., 60, 1.6)
        self.prop(TREES + "small_evergreen_log_bleached.xml", -3.7, -.5, 75, (.12, .14, .14))
        self.prop(CAMP + "stick.xml", -2.7, -.9, 10, 1, 80)
        self.prop(CAMP + "bed_roll.xml", -2.2, 3.7, 25, 1.6)
        self.prop(CAMP + "bed_roll.xml", 2.0, 3.8, -20, 1.6)
        self.prop(ENV + "baskets/basket_tall.xml", 3.2, .8, 10)
        self.prop(ENV + "baskets/basket_covered.xml", 3.7, 1.5, -20, .9)
        self.prop(ENV + "baskets/basket_bowl.xml", 2.9, 1.7, 40)
        self.prop(ENV + "pots/large_pot.xml", 3.5, .1, 0, .9)
        self.prop(ENV + "LitterLoads/LargeGourd.xml", 3.0, -.2)
        self.prop(ENV + "LitterLoads/SmallGourd.xml", 2.7, .2)
        self.prop("Data/Objects/Gear/RatJunk/RatJunkSack.xml", 4.1, .7, 30, 2.4)
        # The boat they came in: its bow drawn up on the shore, lying as the shore does
        for f in np.arange(6, 28, .25):
            x, z = self.place(2.6, f)
            if self.height(x, z) < self.water - .12:
                near, far = (self.height(*self.place(2.6, f + s)) for s in (-1.4, 1.4))
                self.prop("Data/Objects/therium/boat.xml", 2.6, f, 110, 1., roll=math.degrees(math.atan2(near - max(far, self.water - .3), 2.8)) * BOAT, into=.03)
                print(f"the boat {f:.1f} m ahead, the shore from {near - self.water:.2f} to {far - self.water:.2f} m over the water")
                break
        else:
            raise SystemExit("no shore ahead")

    def seen(self, x, z, y, height, small):
        """Whether what stands there shows from the camp: near it whatever way one looks, farther only over the water, above the hills before it"""
        dx, dz = x - self.fire[0], z - self.fire[2]
        d = math.hypot(dx, dz)
        if d < (60 if small else 170):
            return True
        ahead = (dx + self.ahead[0] * BEHIND) * self.ahead[0] + (dz + self.ahead[1] * BEHIND) * self.ahead[1]
        if ahead < d * math.cos(math.radians(80)) or (small and d > 130):
            return False
        eye = self.fire[1] + BACK + 1
        rise = (y + height - eye) / d
        for s in np.arange(16, d - 12, 8):
            i, j = int((self.fire[0] + dx * s / d + 512) / self.land_step), int((self.fire[2] + dz * s / d + 512) / self.land_step)
            if (self.land[j, i] - 1.5 - eye) / s > rise:
                return False
        return True


def pack(source, dest):
    image = Image.open(source)
    image.save(dest, optimize=True)
    if not np.array_equal(np.asarray(image), np.asarray(Image.open(dest))):
        raise SystemExit("not the same picture: " + dest)


def main():
    seed, x, z = SITE if len(sys.argv) < 4 else map(int, sys.argv[1:4])
    work = f"{ROOT}/test/camp_land/{seed}"
    os.makedirs(work, exist_ok=True)
    subprocess.run([f"{ROOT}/Tools/camp/bin/camp_land.exe", work, str(seed), str(x), str(z)], check=True, creationflags=0x4000)
    site = json.load(open(work + "/camp.json", encoding="utf-8"))
    camp = Camp(site)
    level = open(f"{work}/Data/Levels/_gen/l_{seed}.xml", encoding="utf-8").read()
    head, rest = level.split("<ActorObjects>\n")

    # What stays of the land
    kept, dropped, last = [], 0, ("", True)
    for line in rest.splitlines(keepends=True):
        if "<EnvObject " not in line:
            continue
        at = [float(v) for v in re.search(r't0="([^"]+)" t1="([^"]+)" t2="([^"]+)"', line).groups()]
        path = re.search(r'type_file="([^"]+)"', line).group(1)
        if "invisibleblock" in path:
            continue
        if "_water.xml" not in path and "_brook" not in path:
            tree = "/Forest/" in path and "_mossy." not in path and "_rotting." not in path
            small = not tree and "Rocks" not in path and "Cliff" not in path
            key = f"{at[0]:.0f} {at[2]:.0f} {small}"
            if key != last[0]:
                last = (key, camp.seen(at[0], at[2], at[1], 16 if tree else 3, small))
            if not last[1]:
                dropped += 1
                continue
        kept.append(re.sub(r'\bid="\d+"', 'id="%d"', line.replace("%", "%%")))
    old = open(f"{ROOT}/Data/Levels/OvergrowthOnline/camp_ruins.xml", encoding="utf-8").read()
    flames = re.search(r'<Hotspot [^>]*fire_test\.xml[^>]*>\s*(<parameters>.*?</parameters>)', old, re.S).group(1)
    camp.lay(re.sub(r"\s*\n\s*", "", flames))
    sx, sz = camp.place(0, 2.6)
    q = -math.atan2(camp.ahead[1], camp.ahead[0]) / 2
    spawn = (f'    <ActorObject id="%d" t0="{sx:.5f}" t1="{camp.height(sx, sz) + 1.2:.5f}" t2="{sz:.5f}" s0="1" s1="1" s2="1" q0="0" q1="{math.sin(q):.8f}" q2="0" q3="{math.cos(q):.8f}" '
             'type_file="Data/Objects/IGF_Characters/IGF_TurnerActor.xml" color_r="1" color_g="1" color_b="1" is_player="1"><parameters /></ActorObject>\n')
    cx, cz = camp.place(0, -BEHIND)
    camera = f'    <CameraObject id="%d" t0="{cx:.5f}" t1="{camp.fire[1] + BACK:.5f}" t2="{cz:.5f}" s0="1" s1="1" s2="1" q0="0" q1="0" q2="0" q3="1"><parameters /></CameraObject>\n'

    head = re.sub(r"<Name>[^<]*</Name>", f"<Name>{NAME}</Name>", head)
    head = re.sub(r"<Title>[^<]*</Title>", "<Title>The camp</Title>", head)
    head = re.sub(r'(name="Season" type="float" val=")[^"]*', rf"\g<1>{SEASON}", head)
    head = head.replace("<LevelScriptParameters>\n", f'<LevelScriptParameters>\n    <parameter name="Hour" type="float" val="{HOUR}" />\n')
    head = re.sub(r"<NavMeshParameters generate=\"true\"", '<NavMeshParameters generate="false"', head)
    text = head + "<ActorObjects>\n" + "".join(line % i for i, line in enumerate([camera, spawn] + camp.out + kept, 1)) + "</ActorObjects>\n<RecentItems />\n"
    text = text.replace(f"/_gen/l_{seed}", f"/OvergrowthOnline/{NAME}")

    # Its files, by their new names
    size = 0
    for folder in ("Data/Textures/Terrain", "Data/Models", "Data/Objects", "Data/Levels"):
        dest = f"{ROOT}/{folder}/OvergrowthOnline"
        os.makedirs(dest, exist_ok=True)
        for file in sorted(os.listdir(f"{work}/{folder}/_gen")):
            if not file.startswith(f"l_{seed}_"):
                continue
            to = f"{dest}/{NAME}{file[len(f'l_{seed}'):]}"
            source = f"{work}/{folder}/_gen/{file}"
            if file.endswith(".png"):
                pack(source, to)
            elif file.endswith(".xml"):
                open(to, "w", encoding="utf-8", newline="\n").write(open(source, encoding="utf-8").read().replace(f"/_gen/l_{seed}", f"/OvergrowthOnline/{NAME}"))
            else:
                shutil.copyfile(source, to)
            size += os.path.getsize(to)
    to = f"{ROOT}/Data/Levels/OvergrowthOnline/{NAME}.xml"
    open(to, "w", encoding="utf-8", newline="\n").write(text)
    print(f"{to}: {len(kept)} of the land's objects ({dropped} never seen), {len(camp.out)} of the camp's; {(size + len(text)) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
