"""Steam performance runs. See Tools/ogmp/perf.md for the matrix and counter units."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
from unittest.mock import patch

from .instance import EXE_NAME, ROOT, TEST_DIR, TOOLS, exe_and_dir
from .scenarios import join, wait_loaded

REFS = Path(TEST_DIR) / "references/perf_plan"
SIZE = (1920, 1080)
STORY = {"slaver_path": "og_story/02_Slaver_Camp.xml", "raider_camp": "LugaruStory/Raider_camp.xml"}
LAND = "_gen/l_19.xml"
ARENA = "aio_testkit/perf_arena.xml"
STUCCO = "arenas/stucco_courtyard_arena.xml"
TESTKIT = Path(TOOLS) / "aifight/aio_testkit"
GENERATED = ("land", "land_high", "land_walk", "forest", "online", "rt_off", "rt_on")
COUNT = {"battle_16": 16, "battle_48": 48, "battle_96": 96, "ragdolls": 48, "particles": 1}
RT_KEYS = ("rt_shadows", "rt_ao", "rt_gi", "rt_light_shadows", "rt_reflections")


def _fixture(folder, name):
    """Private mod copied into each instance. Keep the original testkit and generator output intact."""
    if name not in GENERATED and name not in COUNT:
        if name == "coop_host":
            return "og_story/01_Slaver_Camp_Landing.xml", []
        return STORY.get(name, STUCCO), []
    mod = Path(folder) / "perf_fixture"
    data = mod / "Data"
    shutil.copytree(TESTKIT / "Data/Images", data / "Images")
    meta = (TESTKIT / "mod.xml").read_text(encoding="utf-8")
    (mod / "mod.xml").write_text(meta.replace("aio-testkit", "ogmp-perf-fixture"), encoding="utf-8")
    if name in GENERATED:
        case = "land_forest_case" if name == "forest" else "land_case"
        source = Path(os.environ.get("OGMP_MAPGEN_DIR", TOOLS + "/mapgen/bin")) / case / "Data"
        level = data / "Levels" / LAND
        level.parent.mkdir(parents=True)
        shutil.copyfile(source / "Levels" / LAND, level)
        textures = Path("Textures/Terrain/_gen")
        (data / textures).mkdir(parents=True)
        for f in (source / textures).glob("l_19_*"):
            shutil.copyfile(f, data / textures / f.name)
        if not (data / textures / "l_19_hm.png").is_file():
            raise ValueError(f"Missing seed 19 heightmap in {source}")
        return LAND, [mod.as_posix()]

    # Use the testkit's flat arena and neutral spectator, without its automatic two-fighter rounds.
    xml = (TESTKIT / "Data/Levels/aio_testkit/arena.xml").read_text(encoding="utf-8")
    level = data / "Levels" / ARENA
    level.parent.mkdir(parents=True)
    level.write_text(xml.replace("<Script>aio_testkit_arena.as</Script>", "<Script></Script>"), encoding="utf-8")
    return ARENA, [mod.as_posix()]


def _setup(inst, name):
    call = inst.bridge.call
    if name in GENERATED:
        eye = [-324, 62, 20] if name == "land_high" else [-350, 43, -3.17906]
        call("view", pos=eye, target=[-319, 39, -3.17906], fov=75,
             walk=name == "land_walk", pause=name not in ("land_walk", "online"))
    if name not in COUNT:
        return

    view = dict(pos=[0, 7, 13], target=[0, -1, 0], fov=80)
    call("view", **view)
    fighters = []
    for i in range(COUNT[name] - 1):
        row, col = divmod(i // 2, 10)
        x = (3 + row * 1.35) * (-1 if i % 2 else 1)
        pos = [x, 2 + row * 0.75 if name == "ragdolls" else -1.5, (col - 4.5) * 1.45]
        r = call("spawn", pos=pos, teams="blue" if i % 2 else "red")
        fighters.append(r["object_id"])
    if fighters:
        # As in the testkit, give the two teams opponents to notice before releasing the pause.
        code = []
        for i, actor in enumerate(fighters):
            if name == "ragdolls":
                action = 'Execute("SetKnockedOut(_dead); Ragdoll(_RGDL_LIMP);")'
            else:
                opponent = fighters[(i ^ 1) if (i ^ 1) < len(fighters) else 1]
                action = f'ReceiveScriptMessage("notice {opponent}")'
            code.append(f"ReadCharacterID({actor}).{action};")
        call("exec", target="level", code="\n".join(code))
    call("view", pause=False, blood_bursts=name == "particles", drop_ragdolls=name == "ragdolls", **view)


def _windows(inst, count, cpu=False, jobs=False):
    call = inst.bridge.call
    last = call("perf", cpu_zones=cpu, job_stats=jobs)["window_id"]
    result = []
    for i in range(count + 1):
        deadline = time.monotonic() + 30
        time.sleep(0.9)
        while True:
            p = call("perf", frame_list=True)
            if not p["on"]:
                raise ValueError("frame timers unavailable")
            if p["window_id"] > last:
                last = p["window_id"]
                break
            if time.monotonic() > deadline:
                raise TimeoutError(f"frame timer stuck on window {last}")
            time.sleep(0.12)
        if i:  # discard the transition window
            if not p["frame_list"]:
                raise ValueError(f"no wall frames in window {last}")
            result.append(p)
    return result


def _frames(windows):
    frames = sorted(ms for p in windows for ms in p["frame_list"])
    p99 = frames[int(len(frames) * 0.99)]
    busy = sum(p["worker_busy_ms"] * len(p["frame_list"]) for p in windows)
    return {"frames": len(frames), "frame_ms": round(sum(frames) / len(frames), 3), "p99_ms": round(p99, 3),
            "max_ms": round(frames[-1], 3), "fps": round(1000.0 * len(frames) / sum(frames), 1),
            "low1_fps": round(1000.0 / p99, 1), "worker_busy_ms": round(busy / len(frames), 3)}


# A zone's cost per call, by its name (the last part of its path): what a battle compares fairly
PER = {"char_update_ms": "_movement_object # update", "script_call_ms": "Angelscript Update()",
       "animation_ms": "RiggedObject Update()", "step_ms": "Timestep", "physics_step_ms": "Bullet world update",
       "bullet_solve_ms": "stepSimulation", "contact_scripts_ms": "Collision effects", "particles_step_ms": "Looping through all particles"}


def _per(acc):
    """Cost per call of the zones in PER, and how many characters update per step."""
    out = {}
    for key, leaf in PER.items():
        ms = sum(v[0] for p, v in acc.items() if p.split("/")[-1] == leaf)
        calls = sum(v[2] for p, v in acc.items() if p.split("/")[-1] == leaf)
        if calls > 0:
            out[key] = round(ms / calls, 4)
    steps = sum(v[2] for p, v in acc.items() if p.split("/")[-1] == "Timestep")
    updates = sum(v[2] for p, v in acc.items() if p.split("/")[-1] == PER["char_update_ms"])
    if steps > 0:
        out["steps_per_frame"] = round(steps, 2)
        out["characters"] = round(updates / steps, 1)
    return out


def _zones(windows, top=18):
    acc = {}
    for p in windows:
        for z in p["zones"]:
            a = acc.setdefault(z["path"], [0.0, 0.0, 0.0])
            for i, key in enumerate(("cpu_ms", "gpu_ms", "calls")):
                a[i] += z[key] / len(windows)
    rows = [{"path": p, "cpu_ms": round(v[0], 4), "gpu_ms": round(v[1], 4), "calls": round(v[2], 2)}
            for p, v in acc.items()]
    return {"by_cpu": sorted(rows, key=lambda r: -r["cpu_ms"])[:top],
            "by_gpu": sorted(rows, key=lambda r: -r["gpu_ms"])[:8], "per": _per(acc)}


def _profile(inst, seconds=5.0, top=25):
    inst.bridge.call("profile", seconds=seconds, interval_ms=1.0)
    time.sleep(seconds + 1.0)
    r = inst.bridge.call("profile", top=top)
    while r.get("running"):
        time.sleep(0.5)
        r = inst.bridge.call("profile", top=top)
    return {k: r.get(k) for k in ("samples", "seconds", "in_script_percent", "native_self", "native_inclusive",
                                  "script_self", "script_inclusive", "script_lines")}


def _threads(inst, seconds=5.0):
    """How busy each thread is (share of one core, by cycle counts), and the whole process in cores."""
    out = os.path.join(TEST_DIR, "run", f"threads_{inst.pid}.json")
    subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", TOOLS + "/thread_cycles.ps1",
                    "-ProcessId", str(inst.pid), "-Seconds", str(seconds), "-Out", out], capture_output=True, timeout=120)
    try:
        r = json.load(open(out, encoding="utf-8-sig"))
        os.remove(out)
    except (OSError, ValueError):
        return {}
    busy = [{"core_percent": t["Core"], "module": t["Module"]} for t in r.get("Threads", []) if t["Core"] >= 0.5]
    return {"cores": round(r.get("Cores", 0.0), 2), "busy_threads": busy}


def _line(name, renderer, r):
    if not r.get("frames"):
        return f"  {name:12} {renderer:6}  no frames"
    line = (f"  {name:12} {renderer:6}  {r['frame_ms']:8.2f} ms  {r['fps']:7.1f} fps   1% low {r['low1_fps']:7.1f} fps"
            f"   worst {r['max_ms']:7.2f} ms")
    per = r.get("per") or {}
    if "char_update_ms" in per:
        line += (f"   per char update {per['char_update_ms']:.4f} ms, per script call {per.get('script_call_ms', 0):.4f} ms,"
                 f" step {per.get('step_ms', 0):.2f} ms ({per.get('characters', 0):.0f} chars)")
    return line


def _verify(windows, name, level, renderer, workers, reference):
    errors = set()
    for p in windows:
        w = p["workload"]
        if not p["level"].replace("\\", "/").lower().endswith("/" + level.lower()) and p["level"].lower() != level.lower():
            errors.add(f"wrong level {p['level']!r}, expected {level}")
        if p["renderer"] != renderer or p["workers"] != workers or p["full_scans"] != reference:
            errors.add(f"unexpected renderer/workers/reference: {p['renderer']}/{p['workers']}/{p['full_scans']}")
        if p["job_violations"]:
            errors.add(f"{p['job_violations']} job violations")
        if w["characters"] != w["active"] + w["incapacitated"] + w["unknown"] or w["characters"] < 1:
            errors.add("missing or inconsistent characters")
        if name in COUNT and (w["characters"] != COUNT[name] or w["unknown"]):
            errors.add(f"expected {COUNT[name]} characters with known vitals, got {w}")
        if name.startswith("battle_") and w["active"] < 2:
            errors.add("no active fighters left")
        if name == "ragdolls" and (w["awake_ragdolls"] < 24 or w["incapacitated"] < 24):
            errors.add("fewer than 24 incapacitated ragdolls")
        if name == "particles" and not w["particles"]:
            errors.add("no particle steps")
        if name in ("online", "stucco", "coop_host"):
            if p["full_scans"] and not w["env_visited"]:
                errors.add("online reference loop did not visit any meshes")
            if not 0 < w["proxies"] < w["characters"]:
                errors.add("expected a local player and remote proxies")
        elif w["proxies"]:
            errors.add("unexpected offline proxies")
        if not w["environment"] or not w["visible_meshes"]:
            errors.add("no environment or visible opaque meshes")
        if name in GENERATED and (not w["grass_tiles"] or not w["grass_instances"]):
            errors.add("no grass workload")
        if name == "forest" and w["environment"] < 15000:
            errors.add("dense seed 19 fixture missing")
        if bool(w["rt_instances"]) != (name == "rt_on"):
            errors.add("unexpected RT instance count")
    if name == "land_walk" and max(p["camera_pos"][0] for p in windows) - min(p["camera_pos"][0] for p in windows) < 5:
        errors.add("camera did not move across tiles")
    if (name in COUNT or name in ("online", "stucco", "coop_host")) and windows[-1]["game_time"] <= windows[0]["game_time"]:
        errors.add("simulation did not advance")
    return sorted(errors)


def _measure(inst, name, level, renderer, reference, profile):
    workers = int(inst.keys["jobs"])
    frames = _windows(inst, 6)
    zones = _windows(inst, 3, cpu=True)
    jobs = _windows(inst, 3, jobs=True)
    inst.bridge.call("perf", cpu_zones=False, job_stats=False)
    errors = _verify(frames + zones + jobs, name, level, renderer, workers, reference)
    if workers and name.startswith("battle_") and not any(p["jobs"] for p in jobs):
        errors.append("no job counters for the battle")
    if not any(z["cpu_only"] for p in zones for z in p["zones"]):
        errors.append("no CPU zones")
    out = dict(_frames(frames), **_zones(zones), renderer=renderer, workers=workers,
               job_violations=jobs[-1]["job_violations"], version=frames[0]["version"], level=level,
               keys=inst.keys, full_scans=reference, errors=errors,
               cpu_zones_frame_ms=_frames(zones)["frame_ms"], job_stats_frame_ms=_frames(jobs)["frame_ms"],
               windows={"baseline": frames, "cpu_zones": zones, "job_stats": jobs})
    if name in GENERATED:
        out["seed"] = 19
    if name.startswith("battle_"):
        out["fighters"] = COUNT[name] - 1
        chars = inst.bridge.state()
        out["teams"] = {team: sum(c["teams"] == team for c in chars) for team in ("red", "blue")}
        out["damaged"] = sum(c.get("temp_health", 1) < 0.99 or c.get("blood_health", 1) < 0.99
                             or c.get("knocked_out", 0) != 0 for c in chars)
        if sum(out["teams"].values()) != out["fighters"] or not min(out["teams"].values()):
            errors.append("expected two opposing NPC teams and a spectator")
        if not out["damaged"]:
            errors.append("no evidence of combat damage")
    if profile:
        out["threads"] = _threads(inst)
        out["profile"] = _profile(inst)
        if not out["profile"]["samples"]:
            errors.append("no profiler samples")
        after = inst.bridge.call("perf")
        out["after_profile"] = after["workload"]
        if after["job_violations"] or after["workload"]["characters"] != COUNT[name]:
            errors.append("workload changed or job violation during profiling")
    if not inst.alive():
        errors.append("game exited")
    return out


def _case(ctx, folder, name, renderer, profile):
    level, mods = _fixture(folder, name)
    paused = name in COUNT or (name in GENERATED and name not in ("online", "land_walk"))
    keys = dict(aio_debug_log="false", frame_timers="1", frame_timers_cpu="0", renderer=renderer,
                limit_fps_in_game="false", vsync="0", jobs=os.environ.get("OGMP_JOBS", "7"),
                test_start_paused="1" if paused else "0", detail_objects="1")
    keys.update({k: "1" if name == "rt_on" and k in ("rt_shadows", "rt_ao") else "0" for k in RT_KEYS})
    reference = os.environ.get("OGMP_FULL_SCANS") == "1"
    online = name in ("online", "stucco", "coop_host")
    tag = f"perf_{renderer}_{name}"
    instances = []
    try:
        host = ctx.instance(tag, level="" if online else level, keys=keys, mods=mods, width=SIZE[0], height=SIZE[1])
        instances.append(host)
        if online:
            campaign = {"campaign": "com-wolfire-arena"} if name == "stucco" else {}
            if name == "coop_host":
                host.bridge.call("host", level="load_campaign_level river_village_intro", campaign="com-wolfire-overgrowth-campaign")
            else:
                host.bridge.call("host", level=level, **campaign)
        wait_loaded(host)
        if online:
            for i in range(2 if name == "online" else 1):
                guest = ctx.instance(f"{tag}_guest{i}", keys=keys, mods=mods, width=SIZE[0], height=SIZE[1])
                instances.append(guest)
                join(ctx, host, guest)
        for inst in instances:
            inst.bridge.call("perf", enable=True, full_scans=reference, cpu_zones=False, job_stats=False)
            _setup(inst, name)
        time.sleep(2 if name in COUNT else 8)
        out = _measure(host, name, level, renderer, reference, profile)
        for guest in instances[1:]:
            sample = _measure(guest, name, level, renderer, reference, False)
            out.setdefault("guests", []).append(sample)
            out["errors"].extend(f"{guest.name}: {e}" for e in sample["errors"])
        return out
    finally:
        for inst in reversed(instances):
            inst.stop()


def benchmark(ctx, case):
    """Keep an explicit Steam build for perf runs, scoped to this scenario."""
    cases = {"land": ["land", "land_high"], "story": list(STORY), "rt": ["rt_off", "rt_on"], "profile": ["battle_96"],
             "scenes": [*STORY, "battle_16", "battle_48", "battle_96", "coop_host", "online"]}
    env = {"OGMP_EXE": os.environ.get("OGMP_EXE", f"{ROOT}/Build_steam/Release/{EXE_NAME}"),
           "OGMP_WORKDIR": os.environ.get("OGMP_WORKDIR", ROOT)}
    path = Path(ctx.out_dir) / f"perf_{case}.json"
    results, table, errors = {}, [], []
    with patch.dict(os.environ, env):
        exe, workdir = exe_and_dir()
        if not Path(exe).is_file():
            raise FileNotFoundError(f"set OGMP_EXE to the tested executable: {exe}")
        for name in cases.get(case, [case]):
            renderers = ("vulkan",) if case in ("profile", "rt") or name in ("online", "stucco", "coop_host") else ("gl", "vulkan")
            if os.environ.get("OGMP_PERF_RENDERERS"):  # e.g. "vulkan": Vulkan-only work (render thread) needn't run GL
                renderers = tuple(r for r in renderers if r in os.environ["OGMP_PERF_RENDERERS"].split(",")) or renderers
            for renderer in renderers:
                key = f"{renderer}/{name}"
                profile = name == "battle_96" and renderer == "vulkan" and case in ("profile", "scenes")
                with tempfile.TemporaryDirectory(dir=ctx.out_dir) as folder:
                    r = _case(ctx, folder, name, renderer, profile)
                r.update(executable=str(Path(exe).resolve()), workdir=workdir)
                results[key] = r
                table.append(_line(name, renderer, r))
                errors.extend(f"{key}: {e}" for e in r["errors"])
                path.write_text(json.dumps(results, indent=1), encoding="utf-8")
    if case == "scenes" and not errors:
        REFS.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(path, REFS / "perf_scenes_latest.json")
    return {"passed": not errors, "metrics": {"table": table, "report": str(path)}, "notes": errors}
