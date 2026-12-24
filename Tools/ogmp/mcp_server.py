"""overgrowth -- Overgrowth Online for the test driver (an MCP server, stdio).

Starts the development build with a write dir of its own, drives it through the engine's test bridge (--test-bridge,
Source/Testing/test_bridge*.cpp), takes pictures, measures, reads the log, and closes it again.

    python Tools/ogmp/mcp_server.py          (Claude Code: .mcp.json -> "overgrowth"; python -m pip install mcp pillow numpy)

    OGMP_EXE        the exe            (default: Build_steam/Release; launch(local_net=True): Build/Release)
    OGMP_WORKDIR    the working dir    (default: this checkout: its Data/GLSL and Data/Scripts are read directly)
    OGMP_GAME_DATA  the game's folder, for the stock files

THE RULES IT KEEPS
  * It drives only games it started itself: their write dirs are test/run/mcp_<name>/ (session.json there holds the process
    id). The player's own game is never touched: nothing here can connect to it, change it or close it.
  * It doesn't start beside the player's own game unless told to (beside_user_game=True).
  * The player's config is only read (their graphics settings, for the same picture); the test game writes its own.

EXACT TESTS: clock(hold=True) stops the game's time; step(...) then takes exactly that many steps of 1/120 s and answers when the
last one is drawn. Pictures between steps show the same moment however slow the PC is. frame_times() is for real time.
"""
from __future__ import annotations

import ctypes
import datetime as dt
import glob
import io
import json
import os
import re
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__)).replace("\\", "/")
sys.path.insert(0, os.path.dirname(HERE))
ROOT = os.path.dirname(os.path.dirname(HERE))
GAME_DATA = os.environ.get("OGMP_GAME_DATA", "R:/SteamLibrary/steamapps/common/Overgrowth/")
STEAM_EXE = f"{ROOT}/Build_steam/Release/OvergrowthOnline.exe"  # (as players have it)
LOCAL_EXE = f"{ROOT}/Build/Release/OvergrowthOnline.exe"  # without Steam's network: several games on one PC can meet
os.environ.setdefault("OGMP_EXE", STEAM_EXE if os.path.exists(STEAM_EXE) else LOCAL_EXE)
os.environ.setdefault("OGMP_WORKDIR", ROOT)

import numpy as np  # noqa: E402
from mcp.server.fastmcp import FastMCP, Image  # noqa: E402
from PIL import Image as PILImage, ImageDraw  # noqa: E402

from ogmp import instance as og  # noqa: E402
from ogmp.bridge import Bridge, BridgeError  # noqa: E402

SHOTS = ROOT + "/test/results/mcp"
MAPS_MOD = ROOT + "/test/gen_mod"
PORTS = og.BASE_PORT + 40  # (the test scripts' own games are below)
STEPS = 120  # a second of the game
LOADING = 150.0  # s: the bridge may not answer while a level loads
WEATHER = ("own", "cloudy", "rain", "storm", "snow", "blizzard", "clear", "fair", "towering", "overcast", "mist")  # cheat_lists.as
GRAPHICS = ("rt_", "dlss", "taa", "upscal", "grass", "bloom", "ssao", "texture_", "anisotropy", "detail", "fsr", "aa_", "multisample",
            "motion", "clouds", "shadow", "simple_", "tet_mesh", "particle", "decal", "tonemap", "brightness", "gamma", "vk_", "render_")

mcp = FastMCP("overgrowth")
_lock = threading.RLock()
_games: dict[str, og.Instance] = {}
_marks: dict[str, int] = {}


# ---- the games ----------------------------------------------------------------------------------------------------------


def _session(name: str) -> str:
    return f"{og.RUN_DIR}/mcp_{name}/session.json"


def _tool(f):
    """A tool: one at a time; a game that refuses or is gone is a plain error."""
    import functools

    @functools.wraps(f)
    def run(*a, **k):
        with _lock:
            try:
                return f(*a, **k)
            except (BridgeError, OSError) as e:
                raise RuntimeError(str(e)) from None

    return mcp.tool()(run)


def _game(name: str = "main") -> og.Instance:
    g = _games.get(name)
    if g is None and os.path.exists(_session(name)):  # (this server was restarted: its game goes on)
        s = json.load(open(_session(name), encoding="utf-8"))
        if any(pid == s["pid"] for pid, _ in og.our_processes()):
            g = og.Instance("mcp_" + name, index=s["index"], width=s["width"], height=s["height"])
            g.pid, g.port = s["pid"], s["port"]
            g.bridge = Bridge(g.port).connect(timeout=10)
            _games[name] = g
    if g is None:
        raise RuntimeError(f"no game \"{name}\" is running: launch() first")
    if not _alive(g.pid):
        _games.pop(name, None)
        tail = "\n".join(g.log().splitlines()[-12:])
        raise RuntimeError(f"the game \"{name}\" is gone (closed or crashed). The end of its log:\n{tail}")
    return g


def _alive(pid: int) -> bool:
    k = ctypes.windll.kernel32
    h = k.OpenProcess(0x1000, False, pid)
    if not h:
        return False
    code = ctypes.c_ulong()
    k.GetExitCodeProcess(h, ctypes.byref(code))
    k.CloseHandle(h)
    return code.value == 259


def _call(name: str, cmd: str, timeout: float = 30.0, **args) -> dict:
    g = _game(name)
    try:
        r = g.bridge.call(cmd, timeout=timeout, **args)
    except (BridgeError, OSError) as e:
        if not _alive(g.pid):
            _game(name)  # (says so, with the log's end)
        if "closed" in str(e) or isinstance(e, OSError):
            g.bridge.close()
            g.bridge = Bridge(g.port).connect(timeout=10)
        raise RuntimeError(str(e)) from None
    return {k: v for k, v in r.items() if k not in ("id", "ok")}


def _user_settings() -> dict:
    buf = ctypes.create_unicode_buffer(300)
    ctypes.windll.shell32.SHGetFolderPathW(None, 5, None, 0, buf)
    path = os.environ.get("OGMP_USER_CONFIG", buf.value + "/Wolfire/OvergrowthOnline/Data/config.txt")
    found = {}
    if os.path.exists(path):
        for line in open(path, encoding="utf-8", errors="replace"):
            k, _, v = line.partition(":")
            if k.strip().startswith(GRAPHICS):
                found[k.strip()] = v.strip()
    return found


def _level_path(level: str) -> str:
    if not level:
        return level
    if "/" in level:
        if not any(os.path.exists(f"{f}/{level}") for f in (MAPS_MOD, ROOT, GAME_DATA)):
            raise RuntimeError(f"no level {level}: levels(\"part of its name\")")
        return level
    base = level[:-4] if level.endswith(".xml") else level
    for folder, rel in ((MAPS_MOD, f"Data/Levels/_gen/{base}.xml"), (ROOT, f"Data/Levels/{base}.xml"), (GAME_DATA, f"Data/Levels/{base}.xml")):
        if os.path.exists(f"{folder}/{rel}"):
            return rel
    raise RuntimeError(f"no level \"{level}\": levels(\"part of its name\")")


def _log_new(name: str) -> str:
    return _game(name).log()[_marks.get(name, 0):]


def _wait_level(name: str, level: str, timeout_s: float) -> dict:
    end = time.time() + timeout_s
    want = os.path.basename(level)
    while time.time() < end:
        s = _call(name, "status", timeout=LOADING)
        if s["level_loaded"] and want in s["level"] and not s["waiting_for_input"]:
            return s
        time.sleep(0.25)
    raise RuntimeError(f"{level} did not load in {timeout_s:.0f} s; errors: {_errors(_log_new(name))[:5]}")


def _settle(name: str, quiet_s: float = 1.5, timeout_s: float = 60.0) -> bool:
    """Shaders no longer compiling, new pictures being drawn."""
    g = _game(name)
    seen, since, end = -1, time.time(), time.time() + timeout_s
    while time.time() < end:
        _call(name, "frames", wait=4, timeout=LOADING, wait_s=LOADING - 5)
        n = g.log().count("Vulkan: compiled")
        if n != seen:
            seen, since = n, time.time()
        elif time.time() - since > quiet_s:
            return True
        time.sleep(0.1)
    return False


# (at every start of a healthy game)
KNOWN = re.compile(r"No extra_data_path|machine.translations|soundtrack\.cpp:\d+: Unable to stream|Missing file for navmesh|\.png\.cache\"|"
                   r"Found no match for the string Type|orphaned before it was destroyed|Unable to find \"Data/Mods/\"|engine\.cpp:\d+: No state")


def _errors(text: str) -> list[str]:
    counts: dict[str, int] = {}
    for line in text.splitlines():
        if re.search(r"\[e\]|\[f\]|ERR:|[Aa]ssert|Unhandled|VUID-", line) and not KNOWN.search(line):
            key = re.sub(r"^[0-9/: .]+", "", line)[:260]
            counts[key] = counts.get(key, 0) + 1
    return [f"{n}x {k}" if n > 1 else k for k, n in counts.items()]


def _short(s: dict) -> dict:
    o = s["online"]
    r = {k: s[k] for k in ("level_loaded", "level", "menu", "paused", "waiting_for_input", "clock_held", "game_time", "camera_pos", "my_avatar", "renderer") if k in s}
    if o["active"]:
        r["online"] = {"hosting": o["hosting"], "players": [p["name"] for p in o["players"]], "peers": len(o["peers"])}
    return r


@_tool
def launch(level: str = "", name: str = "main", width: int = 1920, height: int = 1080, settings: dict | None = None,
           user_graphics: bool = True, mods: list[str] | None = None, renderer: str = "vulkan", mute: bool = True,
           local_net: bool = False, beside_user_game: bool = False, timeout_s: float = 240.0) -> dict:
    """Start the development build (a window without the focus) and wait until the level is played and its shaders are ready.
    level: a path (Data/Levels/...) or a short name (l_710, g_404: the generated maps in test/gen_mod); "": the main menu.
    settings: config keys for this run, over the player's own graphics settings (user_graphics). name: several games at once for
    online tests ("main", "guest", ...; a small window each, and local_net=True for all of them: the build without Steam's network,
    where games on one PC can meet)."""
    if local_net and os.path.exists(STEAM_EXE) and os.path.getmtime(LOCAL_EXE) < os.path.getmtime(STEAM_EXE) - 1800:
        raise RuntimeError(f"{LOCAL_EXE} is older than the Steam build: build it first (Tools/build.bat)")
    if name in _games or os.path.exists(_session(name)):
        try:
            _game(name)
        except RuntimeError:
            pass
        else:
            raise RuntimeError(f"\"{name}\" runs already: load_level(), or quit() first")
    if not beside_user_game and og.user_game_running():
        raise RuntimeError("the player's own game is running: wait until it is closed (or beside_user_game=True)")
    keys = {"renderer": renderer, "mute": "true" if mute else "false", "ow_kind": "0", "ow_time_on": "false"}
    if user_graphics:
        keys = {**_user_settings(), **keys}
    keys.update({k: str(v).lower() if isinstance(v, bool) else str(v) for k, v in (settings or {}).items()})
    taken = {g.index for g in _games.values()}
    index = next(i for i in range(16) if i not in taken)
    path = _level_path(level)
    use = [m for m in (mods or [])]
    if os.path.exists(MAPS_MOD + "/mod.xml") and MAPS_MOD not in use:  # (always: load_level may ask for one of its maps later)
        use.append(MAPS_MOD)
    g = og.Instance("mcp_" + name, index=index, level=path, keys=keys, width=width, height=height, mods=use,
                    extra_args=f"--game-data \"{GAME_DATA}\"")
    g.port = PORTS + index
    g.link_mods = True
    began = time.time()
    usual = os.environ["OGMP_EXE"]
    os.environ["OGMP_EXE"] = LOCAL_EXE if local_net else usual
    try:
        g.start()
    finally:
        os.environ["OGMP_EXE"] = usual
    _games[name] = g
    _marks[name] = 0
    json.dump({"pid": g.pid, "port": g.port, "index": index, "width": width, "height": height}, open(_session(name), "w", encoding="utf-8"))
    if path:
        s = _wait_level(name, path, timeout_s)
        ready = _settle(name)
    else:
        s, ready = _call(name, "status", timeout=LOADING), True
    return {"seconds": round(time.time() - began, 1), "shaders_ready": ready, "exe": LOCAL_EXE if local_net else usual,
            **_short(s), "errors": _errors(g.log())[:10]}


@_tool
def quit(name: str = "") -> dict:
    """Close a game this server started ("": all of them). Answers with the errors its log ended with."""
    names = [name] if name else sorted(set(_games) | {os.path.basename(os.path.dirname(p))[4:] for p in glob.glob(og.RUN_DIR + "/mcp_*/session.json")})
    done = {}
    for n in names:
        try:
            g = _game(n)
        except RuntimeError as e:
            done[n] = str(e).split("\n")[0]
        else:
            began = time.time()
            asked = True
            try:
                g.bridge.call("quit", timeout=5)
            except (BridgeError, OSError):
                asked = False
            while _alive(g.pid) and time.time() - began < 15:
                time.sleep(0.2)
            forced = _alive(g.pid)
            if forced:
                subprocess.run(["taskkill.exe", "/F", "/PID", str(g.pid)], stdin=subprocess.DEVNULL, capture_output=True)
            g.bridge.close()
            done[n] = {"seconds": round(time.time() - began, 1), "clean": asked and not forced, "errors": _errors(g.log())[:10]}
            _games.pop(n, None)
        if os.path.exists(_session(n)):
            os.remove(_session(n))
    return done or {"nothing": "no game of this server's is running"}


@_tool
def status(name: str = "main", full: bool = False) -> dict:
    """What the game is doing now (full: every counter of the bridge). Without a game: whether one could be started."""
    try:
        s = _call(name, "status", timeout=LOADING)
    except RuntimeError as e:
        return {"running": False, "why": str(e), "player_game_running": og.user_game_running(), "exe": os.environ.get("OGMP_EXE", og.EXE)}
    return s if full else {"running": True, "games": sorted(_games), **_short(s)}


@_tool
def levels(match: str = "") -> list[str]:
    """Level names for launch and load_level: the generated maps, this build's own and the stock ones."""
    found = []
    for folder in (MAPS_MOD, ROOT, GAME_DATA):
        for p in glob.glob(folder + "/Data/Levels/**/*.xml", recursive=True):
            rel = p.replace("\\", "/")[len(folder.rstrip("/")) + 1:]
            if match.lower() in rel.lower() and rel not in found:
                found.append(rel)
    return found[:200]


@_tool
def load_level(level: str, name: str = "main", timeout_s: float = 240.0) -> dict:
    """Load another level in the running game, and wait until it is played and its shaders are ready."""
    path = _level_path(level)
    began = time.time()
    _call(name, "clock", hold=False, pause=False)
    before = _call(name, "status", timeout=LOADING)
    _call(name, "load_level", path=path, discard=True)
    if os.path.basename(path) in before["level"]:  # (the same again: first it goes)
        end = time.time() + 20
        while time.time() < end and _call(name, "status", timeout=LOADING)["level_loaded"]:
            time.sleep(0.05)
    s = _wait_level(name, path, timeout_s)
    return {"seconds": round(time.time() - began, 1), "shaders_ready": _settle(name), **_short(s), "errors": _errors(_log_new(name))[:10]}


# ---- time ---------------------------------------------------------------------------------------------------------------


@_tool
def clock(hold: bool | None = None, speed: float | None = None, pause: bool | None = None, seed: int | None = None, name: str = "main") -> dict:
    """The game's time. hold=True: it stands until step() (exact, the same however slow the PC); hold=False: real time.
    speed: the game's speed in real time (0.1 slow motion). pause: the game's own pause. seed: random numbers from here on."""
    return _call(name, "clock", **{k: v for k, v in dict(hold=hold, speed=speed, pause=pause, seed=seed).items() if v is not None})


@_tool
def step(seconds: float = 0.0, steps: int = 0, per_frame: int = 2, timeout_s: float = 120.0, name: str = "main") -> dict:
    """Take exactly this much game time (steps are 1/120 s), per_frame of them (1-4) a drawn frame, then hold the clock again.
    Answers when the last step is on screen. clock(hold=False) goes back to real time."""
    n = steps or round(seconds * STEPS)
    if n <= 0:
        raise RuntimeError("step: seconds or steps")
    return {"steps": n, **_call(name, "step", timeout=timeout_s + 5, wait_s=timeout_s, steps=n, per_frame=per_frame)}


@_tool
def wait(seconds: float = 0.0, frames: int = 0, until: str = "", target: str | int = "level", timeout_s: float = 60.0, name: str = "main") -> dict:
    """Wait: real seconds, drawn frames, or until a script's condition holds (until="this_mo.position.y < 10", target=3: as in script())."""
    if until:
        end = time.time() + timeout_s
        while time.time() < end:
            if _call(name, "eval", target=target, expr=until).get("value") == "true":
                return _call(name, "clock")
            time.sleep(0.1)
        raise RuntimeError(f"still false after {timeout_s:.0f} s: {until}")
    if seconds:
        time.sleep(min(seconds, 300.0))
    return _call(name, "frames", wait=max(1, frames), timeout=timeout_s + 5, wait_s=timeout_s)


# ---- the camera ---------------------------------------------------------------------------------------------------------


@_tool
def view(pos: list[float] | None = None, target: list[float] | None = None, fov: float = 75.0, pause: bool = False,
         freeze_time: bool = False, hud: bool = False, release: bool = False, name: str = "main") -> dict:
    """Hold the camera at pos, looking at target ([x, y, z], y up). pause stops the game; freeze_time stops the shaders' time (grass,
    water, sky the same in every picture). release=True gives the camera back to the game."""
    if release:
        return _call(name, "view", clear=True)
    if pos is None or target is None:
        return _call(name, "camera")
    return _call(name, "view", pos=pos, target=target, fov=fov, pause=pause, freeze=freeze_time, gui=hud)


@_tool
def camera_path(keys: list[dict], loop: bool = False, hud: bool = False, name: str = "main") -> dict:
    """Fly the camera through keys [{"t": seconds of game time, "pos": [..], "target": [..], "fov": 75}, ...]; straight between them.
    It follows the game's time, so with the clock held every step() moves it by exactly the same."""
    return _call(name, "camera_path", keys=keys, loop=loop, gui=hud)


@_tool
def camera_follow(character: int = -1, offset: list[float] | None = None, look: list[float] | None = None, fov: float = 60.0,
                  turn: bool = True, hud: bool = False, name: str = "main") -> dict:
    """Tie the camera to a character (-1: the player's). turn: offset and look are [to its right, up, ahead of it]; else world axes."""
    who = character if character >= 0 else _call(name, "status")["my_avatar"]
    return {"character": who, **_call(name, "camera_follow", obj=who, offset=offset or [0.6, 0.6, -2.2], look=look or [0.0, 0.3, 0.0],
                                      fov=fov, turn=turn, gui=hud)}


# ---- pictures -----------------------------------------------------------------------------------------------------------


def _file(tag: str) -> str:
    now = dt.datetime.now()
    folder = f"{SHOTS}/{now:%Y-%m-%d}"
    os.makedirs(folder, exist_ok=True)
    return f"{folder}/{now:%H%M%S}_{re.sub(r'[^A-Za-z0-9_.-]+', '_', tag).strip('_') or 'shot'}.png"


def _take(name: str, path: str) -> PILImage.Image:
    if os.path.exists(path):
        os.remove(path)
    _call(name, "picture", path=path, timeout=60)
    end = time.time() + 5
    while True:
        try:
            p = PILImage.open(path)
            p.load()
            return p.convert("RGB")
        except OSError:
            if time.time() > end:
                raise RuntimeError(f"no picture was written to {path}") from None
            time.sleep(0.05)


def _show(p: PILImage.Image, max_width: int = 1600) -> Image:
    if p.width > max_width:
        p = p.resize((max_width, max(1, round(p.height * max_width / p.width))), PILImage.LANCZOS)
    buffer = io.BytesIO()
    p.save(buffer, "JPEG", quality=90)
    return Image(data=buffer.getvalue(), format="jpeg")


def _cut(p: PILImage.Image, crop: list[int] | None, zoom: int) -> PILImage.Image:
    if crop:
        x, y, w, h = crop
        p = p.crop((x, y, x + w, y + h))
    if zoom > 1:
        p = p.resize((p.width * zoom, p.height * zoom), PILImage.NEAREST)
    return p


@_tool
def screenshot(tag: str = "", crop: list[int] | None = None, zoom: int = 1, show: bool = True, max_width: int = 1600, name: str = "main"):
    """The next frame as a PNG in test/results/mcp/<date>/, and shown (crop [x, y, w, h] and zoom: only what is shown, the
    pixels as they are). The HUD is in it only while the game has its own camera, or with view(hud=True)."""
    path = _file(tag)
    p = _take(name, path)
    info = {"path": path, "size": [p.width, p.height]}
    return [json.dumps(info), _show(_cut(p, crop, zoom), max_width)] if show else info


@_tool
def burst(count: int = 6, steps: int = 4, crop: list[int] | None = None, zoom: int = 1, tag: str = "burst", threshold: int = 24, name: str = "main"):
    """Pictures with exactly `steps` game steps between them (0: the same moment drawn again: anything that differs is noise or
    flicker), on one sheet, and how much changes from one to the next. Leaves the clock held."""
    count = max(2, min(24, count))
    _call(name, "clock", hold=True)
    path = _file(tag)
    pictures = []
    for i in range(count):
        if i and steps > 0:
            _call(name, "step", steps=steps, timeout=60)
        pictures.append(_take(name, path[:-4] + f"_{i:02d}.png"))
    cut = [_cut(p, crop, zoom) for p in pictures]
    cols = min(count, 3 if cut[0].width >= cut[0].height else 6)
    w = min(cut[0].width, 1800 // cols)
    h = max(1, round(cut[0].height * w / cut[0].width))
    sheet = PILImage.new("RGB", (cols * w, -(-count // cols) * h))
    for i, p in enumerate(cut):
        sheet.paste(p.resize((w, h), PILImage.LANCZOS if w < p.width else PILImage.NEAREST), (i % cols * w, i // cols * h))
        ImageDraw.Draw(sheet).text((i % cols * w + 6, i // cols * h + 4), str(i), fill=(255, 255, 0))
    sheet.save(path)
    a = np.stack([np.asarray(_cut(p, crop, 1), dtype=np.int16) for p in pictures])
    apart = np.abs(np.diff(a, axis=0)).max(axis=3)
    swing = (a.max(axis=0) - a.min(axis=0)).max(axis=2)
    ys, xs = np.nonzero(swing > threshold)
    info = {"sheet": path, "changed_percent": [round(float((d > threshold).mean() * 100), 3) for d in apart],
            "mean_change": [round(float(d.mean()), 3) for d in apart], "pixels_over_threshold": int(len(xs)),
            "where": [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())] if len(xs) else None}
    return [json.dumps(info), _show(sheet, 1800)]


@_tool
def compare(a: str, b: str, crop: list[int] | None = None, gain: int = 6, threshold: int = 24):
    """Two pictures from screenshot(): how much differs, and a sheet: a, b, the difference (times gain)."""
    pa, pb = (_cut(PILImage.open(p).convert("RGB"), crop, 1) for p in (a, b))
    if pa.size != pb.size:
        raise RuntimeError(f"not the same size: {pa.size} {pb.size}")
    d = np.abs(np.asarray(pa, dtype=np.int16) - np.asarray(pb, dtype=np.int16))
    m = d.max(axis=2)
    ys, xs = np.nonzero(m > threshold)
    info = {"mean": round(float(d.mean()), 4), "max": int(m.max()), "changed_percent": round(float((m > threshold).mean() * 100), 3),
            "where": [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())] if len(xs) else None}
    sheet = PILImage.new("RGB", (pa.width * 3, pa.height))
    for i, p in enumerate((pa, pb, PILImage.fromarray(np.clip(d * gain, 0, 255).astype(np.uint8)))):
        sheet.paste(p, (i * pa.width, 0))
    return [json.dumps(info), _show(sheet, 1800)]


# ---- the player and the world ---------------------------------------------------------------------------------------------


@_tool
def input(hold: dict | None = None, seconds: float = 0.0, release: list[str] | None = None, release_all: bool = False,
          look: list[float] | None = None, name: str = "main") -> dict:
    """Hold the player's controls, as the game names them: up down left right jump crouch attack grab item drop walk ..., each 0-1
    ({"up": 1}). seconds of game time, 0: until released. look: [x, y] mouse movement for the camera."""
    args: dict = {"steps": round(seconds * STEPS) if seconds > 0 else -1}
    if hold:
        args["hold"] = hold
    if release:
        args["release"] = release
    if release_all:
        args["release_all"] = True
    if look:
        args["look"] = look
    return _call(name, "input", **args)


@_tool
def key(key: str = "", text: str = "", frames: int = 4, name: str = "main") -> dict:
    """Press a key as the keyboard does (SDL's names: "F1", "Escape", "Return", "V"), held for some frames, and/or type text into the field in use."""
    r = {}
    if key:
        r = _call(name, "press", key=key, frames=frames)
    if text:
        r = _call(name, "type", text=text)
    _call(name, "frames", wait=4)
    return r


@_tool
def mouse(pos: list[float] | None = None, click: int = 0, wheel: int = 0, off: bool = False, name: str = "main") -> dict:
    """The mouse in the menus: move to pos (pixels of the screenshot, from the top left), then click 1 left, 2 middle, 3 right, or
    turn the wheel. off=True gives the pointer back to the real mouse."""
    args: dict = {"off": True} if off else {}
    if pos:
        args["pos"] = pos
    if click:
        args["click"] = click
    if wheel:
        args["wheel"] = wheel
    return _call(name, "mouse", **args)


@_tool
def characters(ids: list[int] | None = None, items: bool = False, full: bool = False, name: str = "main") -> dict:
    """The characters (position, speed, health, what they do) and, on request, the weapons and items. full: every field."""
    s = _call(name, "state")
    keep = ("id", "controlled", "is_player", "teams", "pos", "vel", "visible", "knocked_out", "state", "on_ground", "temp_health", "blood_health", "char_path")
    rows = [c for c in s["characters"] if not ids or c["id"] in ids]
    r = {"my_avatar": s["my_avatar"], "characters": rows if full else [{k: c[k] for k in keep if k in c} for c in rows]}
    if items:
        r["items"] = s.get("items", [])
    return r


@_tool
def teleport(pos: list[float], character: int = -1, on_ground: bool = True, name: str = "main") -> dict:
    """Put a character (-1: the player's) at [x, y, z]; on_ground: onto the ground under it."""
    who = character if character >= 0 else _call(name, "status")["my_avatar"]
    x, y, z = pos
    if on_ground:
        hit = _call(name, "raycast", **{"from": [x, y + 3, z], "to": [x, y - 500, z]})
        if not hit["hit"]:
            hit = _call(name, "raycast", ground=[x, z])
        if hit["hit"]:
            y = hit["pos"][1] + 1.0
    _call(name, "eval", target=who, code=f"this_mo.position = vec3({x:.4f}f, {y:.4f}f, {z:.4f}f); this_mo.velocity = vec3(0.0f);")
    return {"character": who, "pos": [x, y, z]}


@_tool
def spawn(path: str, pos: list[float], teams: str = "", name: str = "main") -> dict:
    """Put a character from an object file (Data/Objects/IGF_Characters/IGF_GuardActor.xml) into the level."""
    args = {"teams": teams} if teams else {}
    return _call(name, "spawn", path=path, pos=pos, **args)


@_tool
def objects(pos: list[float] | None = None, radius: float = 0.0, match: str = "", type: str = "", limit: int = 20, name: str = "main") -> dict:
    """The level's objects, the nearest to pos first: within radius, whose file has `match` in it, of a type. Counts are of all."""
    args: dict = {"match": match, "type": type, "limit": limit}
    if pos:
        args["pos"] = pos
    if radius > 0:
        args["radius"] = radius
    return _call(name, "objects", **args)


@_tool
def raycast(pixel: list[int] | None = None, ground: list[float] | None = None, start: list[float] | None = None, end: list[float] | None = None,
            name: str = "main") -> dict:
    """What is there: at a pixel of the screenshot, on the ground at [x, z], or between two points: position, normal, object."""
    if pixel:
        return _call(name, "raycast", pixel=pixel)
    if ground:
        return _call(name, "raycast", ground=ground)
    return _call(name, "raycast", **{"from": start, "to": end})


@_tool
def weather(kind: str = "", hour: float | None = None, amount: float | None = None, settle: bool = True, name: str = "main") -> dict:
    """The dynamic weather: own cloudy rain storm snow blizzard (sets winter) clear fair towering overcast mist; hour 0-24 (-1: the level's own time);
    amount 0.2-2. settle: wait until the change is over (32-45 s of the game; faster with the clock held: stepped through)."""
    change = {}
    if kind:
        if kind not in WEATHER:
            raise RuntimeError("kind: " + " ".join(WEATHER))
        change["ow_kind"] = str(WEATHER.index(kind))
        if kind in ("snow", "blizzard"):  # (on generated maps snow falls in winter only, and no rain then)
            change.update(ow_year_on="true", ow_year="3.5")
        elif kind in ("rain", "storm"):
            change.update(ow_year_on="false")
    if hour is not None:
        change["ow_time_on"] = "true" if hour >= 0 else "false"
        if hour >= 0:
            change["ow_hour"] = str(hour)
    if amount is not None:
        change["ow_amount"] = str(amount)
    if change:
        _call(name, "config", set=change)
    if settle and change:  # (the clouds take 30 s of the game, the light and the rain follow them)
        need = 45.0 if kind in ("rain", "storm", "snow", "blizzard") else 32.0
        now = _call(name, "clock")
        if now["held"]:
            _call(name, "step", steps=round(need * STEPS), per_frame=4, timeout=125, wait_s=120)
        else:
            end = time.time() + need * 3
            while _call(name, "clock")["game_time"] < now["game_time"] + need:
                if time.time() > end:
                    raise RuntimeError("the game's time does not pass: paused, or a menu is open")
                time.sleep(0.25)
    if change and not settle:
        time.sleep(1.0)  # (the script reads its settings now and then)
    return {"now": _call(name, "eval", target="gameplay", expr="WeatherSummary()").get("value")}


# ---- settings, scripts, files ---------------------------------------------------------------------------------------------


@_tool
def settings(get: list[str] | None = None, set: dict | None = None, name: str = "main") -> dict:
    """Read config keys, or change them in the running game as its settings menu does (this test game's own config)."""
    args: dict = {"get": list(get or []) + list(set or [])}
    if set:
        args["set"] = {k: str(v).lower() if isinstance(v, bool) else str(v) for k, v in set.items()}
    r = _call(name, "config", **args)
    if set:
        _call(name, "frames", wait=3)
    return r["values"]


@_tool
def script(expr: str = "", code: str = "", target: str | int = "level", name: str = "main") -> dict:
    """Run AngelScript in the game: expr answers with its value (string, number, bool, vec3); code are statements (to answer:
    TestResult(value);). target: "level" (level.as), "gameplay" (this build's own: weather, cheats, AI...), "level_specific", "menu", or a character's id (there: this_mo, its own variables)."""
    if not expr and not code:
        raise RuntimeError("script: expr or code")
    return _call(name, "eval", target=target, **({"expr": expr} if expr else {"code": code}))


@_tool
def reload(what: str = "shaders", force: bool = False, name: str = "main") -> dict:
    """Read changed files again without a restart: "shaders" (Data/GLSL) or "scripts". Answers with the new errors in the log."""
    at = len(_game(name).log())
    _call(name, "reload", what=what, force=force, timeout=LOADING)
    ready = _settle(name)
    new = _game(name).log()[at:]
    return {"ready": ready, "compiled": new.count("Vulkan: compiled"), "errors": _errors(new)[:10]}


@_tool
def log(pattern: str = "", lines: int = 40, new_only: bool = False, errors: bool = False, name: str = "main") -> str:
    """The game's log: the last lines that match, only the errors, or only what came since the last log() call."""
    g = _game(name)
    text = g.log()
    part = text[_marks.get(name, 0):] if new_only else text
    _marks[name] = len(text)
    if errors:
        return "\n".join(_errors(part)[:lines]) or "no errors"
    rows = [r[:400] for r in part.splitlines() if not pattern or re.search(pattern, r)]
    return "\n".join(rows[-lines:]) or "nothing"


# ---- measuring ----------------------------------------------------------------------------------------------------------


@_tool
def frame_times(frames: int = 600, timeout_s: float = 60.0, name: str = "main") -> dict:
    """Every frame's time over the next `frames` frames in real time: average, percentiles, spikes and how regularly they come."""
    held = _call(name, "clock")["held"]
    if held:
        raise RuntimeError("the clock is held: clock(hold=False) first (these are real times)")
    r = _call(name, "frames", record=frames, timeout=timeout_s + 5, wait_s=timeout_s)
    ms = np.array(r["frame_ms"])
    if len(ms) < 10:
        raise RuntimeError(f"only {len(ms)} frames in {timeout_s:.0f} s")
    mid = float(np.median(ms))
    spikes = np.nonzero(ms > max(mid * 2, mid + 4))[0]
    return {"frames": len(ms), "fps": round(1000 / float(ms.mean()), 1), "mean_ms": round(float(ms.mean()), 2), "median_ms": round(mid, 2),
            "p95_ms": round(float(np.percentile(ms, 95)), 2), "p99_ms": round(float(np.percentile(ms, 99)), 2), "max_ms": round(float(ms.max()), 2),
            "spikes": len(spikes), "spike_at": [[int(i), round(float(ms[i]), 1)] for i in spikes[:20]],
            "frames_between_spikes": [int(v) for v in np.diff(spikes)[:20]]}


@_tool
def perf(match: str = "", top: int = 25, cpu_zones: bool = False, name: str = "main") -> dict:
    """GPU and CPU time per frame of each part of the frame (a full second begun after this call). cpu_zones: finer CPU parts, at
    a small cost of their own."""
    _call(name, "perf", enable=True, cpu_zones=cpu_zones)
    first = _call(name, "perf")["window_id"]
    end = time.time() + 15
    while True:
        r = _call(name, "perf")
        if r["window_id"] >= first + 2:
            break
        if time.time() > end:
            raise RuntimeError("no new window of frame times")
        time.sleep(0.1)
    zones = [{"path": z["path"].replace("Draw frame #/Draw screen/Draw scene/", ""), "gpu_ms": round(z["gpu_ms"], 3), "cpu_ms": round(z["cpu_ms"], 3)}
             for z in r["zones"] if match.lower() in z["path"].lower()]
    zones.sort(key=lambda z: max(z["gpu_ms"], z["cpu_ms"]), reverse=True)
    return {k: round(r[k], 2) for k in ("frame_ms", "frame_ms_p99", "frame_ms_max", "frames", "worker_busy_ms")} | {"zones": zones[:top]}


def _spike_report(path: str, top: int) -> dict:
    with open(path, encoding="utf-8") as f:
        t = json.load(f)
    rows, n = t["frames"], len(t["zones"])
    if len(rows) < 10:
        raise RuntimeError(f"only {len(rows)} frames")
    wall = np.array([r["wall_ms"] for r in rows])
    gpu = np.array([r["gpu_end_ms"] - r["gpu_begin_ms"] for r in rows])
    mid = float(np.median(wall))
    out = {"frames": len(rows), "median_ms": round(mid, 2), "median_gpu_ms": round(float(np.median(gpu)), 2), "trace": path}
    table = {k: np.array([r[k] + [0.0] * (n - len(r[k])) for r in rows]) for k in ("gpu", "cpu")}
    waits = [k for k in rows[0] if k.endswith("_ms") and k not in ("wall_ms", "gpu_begin_ms", "gpu_end_ms")]
    # (by the wall and by the GPU: the frame that waits isn't always the one that made the GPU late)
    for what, v in (("slow_by_wall", wall), ("slow_by_gpu", gpu)):
        m = float(np.median(v))
        slow = v > max(m * 1.7, m + 3)
        if not slow.any() or slow.all():
            out[what] = "none"
            continue
        parts = []
        for k, a in table.items():
            d = a[slow].mean(0) - a[~slow].mean(0)
            parts += [{"part": t["zones"][i].replace("Draw frame #/Draw screen/Draw scene/", ""), "on": k, "slow_ms": round(float(a[slow][:, i].mean()), 2),
                       "usual_ms": round(float(a[~slow][:, i].mean()), 2), "more": round(float(d[i]), 2)} for i in np.argsort(-d)[:top] if d[i] > 0.1]
        parts.sort(key=lambda p: -p["more"])
        out[what] = {"count": int(slow.sum()), "slow_ms": round(float(v[slow].mean()), 2), "at": [int(i) for i in np.nonzero(slow)[0][:24]], "parts": parts[:top],
                     "waits": {k: [round(float(np.mean([r[k] for r, q in zip(rows, slow) if q])), 2), round(float(np.mean([r[k] for r, q in zip(rows, slow) if not q])), 2)] for k in waits}}
    return out


@_tool
def spikes(frames: int = 400, top: int = 14, timeout_s: float = 60.0, name: str = "main") -> dict:
    """What the slow frames spend their time on: every part of the frame (GPU and CPU) in the slow frames against the usual ones, the
    parts that grow the most first. For stutter: perf() only has averages."""
    if _call(name, "clock")["held"]:
        raise RuntimeError("the clock is held: clock(hold=False) first (these are real times)")
    _call(name, "perf_trace", frames=frames)
    end = time.time() + timeout_s
    while _call(name, "perf_trace")["left"] > 0:
        if time.time() > end:
            break
        time.sleep(0.1)
    path = f"{SHOTS}/{dt.date.today()}/{time.strftime('%H%M%S')}_trace.json"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    _call(name, "perf_trace", path=path)
    _call(name, "perf", enable=False, cpu_zones=False)
    return _spike_report(path, top)


@_tool
def profile(seconds: float = 5.0, top: int = 30, focus: str = "", name: str = "main") -> dict:
    """The sampling profiler on the main thread: where the CPU time goes, engine and scripts."""
    _call(name, "profile", seconds=seconds)
    time.sleep(seconds)
    end = time.time() + 60
    while time.time() < end:
        r = _call(name, "profile", top=top, focus=focus, timeout=60)
        if not r.get("running"):
            return r
        time.sleep(0.5)
    raise RuntimeError("the profiler did not finish")


# ---- several games, everything else ---------------------------------------------------------------------------------------


@_tool
def online(op: str, level: str = "", ip: str = "127.0.0.1", text: str = "", timeout_s: float = 120.0, name: str = "main") -> dict:
    """Online play between games of this server (launched with local_net=True): "host" (level: waits until it is loaded), "connect"
    (name: the guest's; waits until its character is in the level), "start" (the host's "press any key"; connect does it), "disconnect", "chat" (text),
    "status"."""
    end = time.time() + timeout_s
    if op == "host":
        path = _level_path(level)
        _call(name, "host", level=path)
        while True:
            s = _call(name, "status", timeout=LOADING)
            if s["level_loaded"] and os.path.basename(path) in s["level"]:
                if not s["waiting_for_input"] or _call(name, "start_session")["started"]:
                    break
            if time.time() > end:
                raise RuntimeError(f"the host's level did not load; errors: {_errors(_log_new(name))[:5]}")
            time.sleep(0.25)
    elif op == "connect":
        if not _call(name, "connect", ip=ip)["active"]:
            raise RuntimeError("no connection: were both games launched with local_net=True?")
        while True:
            s = _call(name, "status", timeout=LOADING)
            if not s["online"]["active"]:
                raise RuntimeError(f"the connection ended; errors: {_errors(_log_new(name))[:5]}")
            if s["level_loaded"] and s["waiting_for_input"]:  # (loaded: the host's "press any key" lets it in)
                for host in [n for n in _games if n != name]:
                    if _call(host, "status", timeout=LOADING)["online"]["hosting"]:
                        _call(host, "start_session")
            if s["level_loaded"] and not s["waiting_for_input"] and any(p["avatar_id"] >= 0 for p in s["online"]["players"]) and s["my_avatar"] >= 0:
                break
            if time.time() > end:
                raise RuntimeError(f"the guest is not in the level after {timeout_s:.0f} s: {_short(s)}")
            time.sleep(0.25)
    elif op == "start":
        return _call(name, "start_session")
    elif op == "disconnect":
        _call(name, "disconnect")
    elif op == "chat":
        _call(name, "chat", text=text)
    elif op != "status":
        raise RuntimeError("op: host connect start disconnect chat status")
    s = _call(name, "status", timeout=LOADING)
    keep = ("active", "hosting", "client", "peers", "players", "bytes_out", "bytes_in", "out_queue", "dropped")
    return {"level": s["level"], "my_avatar": s["my_avatar"], **{k: s["online"][k] for k in keep if k in s["online"]}}


@_tool
def bridge(cmd: str, args: dict | None = None, timeout_s: float = 30.0, name: str = "main") -> dict:
    """Any command of the test bridge itself (Source/Testing/test_bridge.cpp): edit, lobby, track, light_probes, texture_list, net_sim,
    level_messages, build ..."""
    return _call(name, cmd, timeout=timeout_s, **(args or {}))


@_tool
def batch(commands: list[dict], name: str = "main") -> list[dict]:
    """Several bridge commands in a row, stopping at the first that fails: [{"cmd": "step", "args": {"steps": 12}}, ...]."""
    done = []
    for c in commands:
        try:
            done.append({"cmd": c["cmd"], "result": _call(name, c["cmd"], timeout=c.get("timeout_s", 30.0), **(c.get("args") or {}))})
        except RuntimeError as e:
            done.append({"cmd": c.get("cmd"), "error": str(e)})
            break
    return done


if __name__ == "__main__":
    mcp.run()
