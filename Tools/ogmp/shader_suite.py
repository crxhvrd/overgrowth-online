"""Shader checks (docs_gl46_plan.md stage 3.1).

  shader_collect  load a spread of levels (and the menus, and a battle) with config
                  shader_manifest: every program the game makes is recorded; the
                  union goes into Tools/ogmp/shader_manifest.txt (in git)
  shader_check    the game at its menu compiles and links every program of the
                  manifest (bridge shader_check, no level); any failure fails
  shader_glslang  the same, with the preprocessed sources written out (config
                  shader_debug), then glslangValidator (Vulkan SDK) on each: the
                  spec's verdict, not only NVIDIA's lenient one (other GPUs,
                  SPIR-V later). Reports; fails only with strict=True

    python -I Tools/ogmp.py run shader_check
"""

import concurrent.futures
import os
import threading
import time

from .instance import ROOT
from .scenarios import wait_loaded

MANIFEST = ROOT + "/Tools/ogmp/shader_manifest.txt"
OVERHAUL = ""  # (part of the game)
COLLECT_LEVELS = [
    "Data/Levels/og_story/01_Slaver_Camp_Landing.xml",
    "Data/Levels/og_story/02_Slaver_Camp.xml",
    "Data/Levels/og_story/04_Main_Slaver_Camp.xml",
    "Data/Levels/LugaruStory/Raider_camp.xml",
    "Data/Levels/LugaruStory/Village.xml",
    "Data/Levels/arenas/Magma_Arena.xml",
    "Data/Levels/arenas/Cave_Arena.xml",
    "Data/Levels/lugaru_snow.xml",
    "Data/Levels/sea_cliffs.xml",
    "Data/Levels/challenge/tree_canyon_winter.xml",
]


def read_manifest(path=MANIFEST):
    entries = set()
    if os.path.exists(path):
        for line in open(path, encoding="utf-8"):
            line = line.rstrip("\n")
            if "\t" in line:
                flags, name = line.split("\t", 1)
                entries.add((int(flags), name))
    return entries


def shader_collect(ctx, parallel=2):
    from . import render_suite
    lock = threading.Lock()
    jobs = [("menu", "")] + [(os.path.basename(l)[:-4], l) for l in COLLECT_LEVELS]

    def run(job):
        name, level = job
        keys = {"shader_manifest": "1", "no_dialogues": "1", "limit_fps_in_game": "false"}
        mods = []
        with lock:
            inst = ctx.instance("shaders_" + name, keys=keys, mods=mods, level=level)
        try:
            if level:
                wait_loaded(inst)
                time.sleep(8.0)  # (the level runs: effects, characters, weapons)
            else:
                time.sleep(10.0)
                for script in ("main_menu_settings.as", "multiplayer_menu.as", "mainmenu.as"):
                    inst.bridge.call("menu", script=script)
                    time.sleep(2.0)
        finally:
            inst.stop()
        return read_manifest(inst.writedir + "Data/shader_manifest.txt")

    before = read_manifest()
    seen = set()
    with concurrent.futures.ThreadPoolExecutor(max_workers=parallel) as pool:
        for got in pool.map(run, jobs):
            seen |= got
    union = before | seen
    with open(MANIFEST, "w", encoding="utf-8", newline="\n") as f:
        for flags, name in sorted(union, key=lambda e: (e[1], e[0])):
            f.write(f"{flags}\t{name}\n")
    m = {"seen": len(seen), "before": len(before), "now": len(union), "new": len(union - before)}
    return {"passed": len(seen) > 0, "metrics": m, "notes": [] if seen else ["nothing recorded"]}


def _glslang():
    sdk = os.environ.get("VULKAN_SDK", "")
    for exe in (os.path.join(sdk, "Bin", "glslangValidator.exe"), "R:/CoreFXProject/VulkanSDK/Bin/glslangValidator.exe"):
        if exe and os.path.exists(exe):
            return exe
    return None


STAGES = {".vert": "vert", ".frag": "frag", ".geom": "geom", ".tess_eval": "tese", ".tess_ctrl": "tesc"}


def glslang_dir(src_dir):
    """glslangValidator on every dumped source: {file: [error lines]} for the failing ones."""
    import subprocess
    exe = _glslang()
    if not exe:
        return None
    files = []
    for f in sorted(os.listdir(src_dir)):
        stage = next((st for ext, st in STAGES.items() if f.endswith(ext)), None)
        if stage:
            files.append((f, stage))

    def one(item):
        f, stage = item
        r = subprocess.run([exe, "-S", stage, os.path.join(src_dir, f)], capture_output=True, text=True, errors="replace")
        errs = [l.strip() for l in (r.stdout + r.stderr).splitlines() if l.startswith("ERROR")]
        return f, (errs if r.returncode != 0 else [])

    out = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
        for f, errs in pool.map(one, files):
            if errs:
                out[f] = errs
    return out, len(files)


def shader_glslang(ctx, strict=False):
    import re
    res = shader_check(ctx, keys={"shader_debug": "1"}, keep_dir=True)
    src_dir = ctx.out_dir + "/compiled_shaders"
    got = glslang_dir(src_dir) if os.path.isdir(src_dir) else None
    if got is None:
        res["notes"].append("no glslangValidator (Vulkan SDK) or no sources written")
        res["passed"] = False
        return res
    failing, total = got
    kinds = {}
    for f, errs in failing.items():
        for e in errs:
            key = re.sub(r"ERROR: .*?:\d+: ", "", e)  # (the message without file and line)
            key = re.sub(r"'[^']*'", "'_'", key)
            kinds.setdefault(key, set()).add(f)
    res["metrics"]["glslang_files"] = total
    res["metrics"]["glslang_failing"] = len(failing)
    res["metrics"]["glslang_kinds"] = sorted(((len(v), k, sorted(v)[0]) for k, v in kinds.items()), reverse=True)[:25]
    if strict and failing:
        res["passed"] = False
        res["notes"].append(f"glslang: {len(failing)} of {total} sources fail")
    return res


def shader_spirv(ctx, strict=True):
    """Every manifest program built for Vulkan (spirv_build.py): glslang -R,
    spirv-val, stage inputs and outputs, fragment outputs."""
    import json
    from . import spirv_build
    res = shader_check(ctx, keys={"shader_debug": "1"}, keep_dir=True)
    stages_path = ctx.out_dir + "/program_stages.json"
    if not os.path.exists(stages_path):
        res["passed"] = False
        res["notes"].append("no program stages recorded")
        return res
    rep = spirv_build.build_all(ctx.out_dir + "/compiled_shaders", json.load(open(stages_path, encoding="utf-8")), ctx.out_dir + "/spirv")
    # The latest build where config shader_vulkan_glsl can find it (stage 3.4)
    import shutil
    from .instance import TEST_DIR
    if rep["failing"] == 0:
        shutil.rmtree(TEST_DIR + "/spirv", ignore_errors=True)
        shutil.copytree(ctx.out_dir + "/spirv", TEST_DIR + "/spirv")
        res["metrics"]["spirv_dir"] = TEST_DIR + "/spirv"
    res["metrics"]["spirv_programs"] = rep["programs"]
    res["metrics"]["spirv_failing"] = rep["failing"]
    res["metrics"]["spirv_kinds"] = {k: v["count"] for k, v in rep["kinds"].items()}
    res["metrics"]["spirv_examples"] = {k: v["examples"][:2] for k, v in rep["kinds"].items()}
    if strict and rep["failing"]:
        res["passed"] = False
        res["notes"].append(f"Vulkan build: {rep['failing']} of {rep['programs']} programs fail ({', '.join(f'{k} {v}' for k, v in res['metrics']['spirv_kinds'].items())})")
    return res


def shader_check(ctx, chunk=40, keys=None, keep_dir=False, extra=None):
    entries = sorted(read_manifest() | set(extra or ()), key=lambda e: (e[1], e[0]))
    if not entries:
        return {"passed": False, "metrics": {}, "notes": ["empty manifest (run shader_collect)"]}
    all_keys = {"no_dialogues": "1"}
    all_keys.update(keys or {})
    inst = ctx.instance("shader_check", keys=all_keys)
    m, fails = {"programs": len(entries)}, []
    try:
        time.sleep(6.0)
        start = time.time()
        failures, stages = [], []
        for i in range(0, len(entries), chunk):
            part = entries[i:i + chunk]
            res = inst.bridge.call("shader_check", timeout=300.0, programs=[[flags, name] for flags, name in part])
            failures += res["failures"]
            stages += [{"flags": flags, "name": name, "stages": st} for (flags, name), st in zip(part, res.get("stages", []))]
        m["seconds"] = round(time.time() - start, 1)
        m["failures"] = failures[:20]
        if failures:
            fails.append(f"{len(failures)} compile/link failures (first: {failures[0][:300]})")
        if not inst.alive():
            fails.append("the game died compiling")
    finally:
        inst.stop()
    if keep_dir:
        import json
        import shutil
        src = inst.writedir + "Data/CompiledShaders"
        if os.path.isdir(src):
            shutil.copytree(src, ctx.out_dir + "/compiled_shaders", dirs_exist_ok=True)
        json.dump(stages, open(ctx.out_dir + "/program_stages.json", "w", encoding="utf-8"), indent=1)
    return {"passed": not fails, "metrics": m, "notes": fails}


# Stage 5.8: the levels and settings the shipped pipeline list is recorded on (MSAA off
# with the test defaults, 8x with high detail: a record with MSAA on serves 2x-8x)
SEED_LEVELS = ["og_story/01_Slaver_Camp_Landing", "og_story/02_Slaver_Camp", "og_story/04_Main_Slaver_Camp", "og_story/06_Occupied_Farm",
               "og_story/07_Beach_Boat_Assault", "og_story/10_Storm_Troopers", "og_story/15_Bayou", "og_story/19_Magma_Barracks",
               "LugaruStory/Village", "LugaruStory/Raider_camp", "arenas/Magma_Arena", "arenas/stucco_courtyard_arena"]
# Generated maps (landscapes, an arena), made beforehand into test/gen_mod with the shader
# words MapGen writes now (#NATURAL #PBR ...): their programs are no other level's
SEED_GENERATED = ["_gen/l_200p", "_gen/l_203p", "_gen/l_208p", "_gen/g_1p"]
SEED_AT_ONCE = 3  # (each on its own port and write directory; nothing is timed)
SEED_SETTINGS = [{"multisample": "1"},
                 {"multisample": "8", "detail_objects": "1", "detail_object_decals": "1", "detail_object_lowres": "0",
                  "detail_object_disable_shadows": "0", "simple_shadows": "0", "simple_water": "0", "particle_field": "1",
                  "custom_level_shaders": "true", "depth_of_field": "1"}]


def vk_pipeline_seed(ctx):
    """Stage 5.8: the pipelines the game makes on SEED_LEVELS with SEED_SETTINGS (each
    level played a few seconds, the camera turned around the player), as the game records
    them; test/vk_pipeline_seed.txt, which make_package.py ships beside the exe so a first
    load already makes them ahead. Uses the shader cache (run vk_shader_cache first)."""
    import shutil
    from .instance import TEST_DIR, Instance
    cache = TEST_DIR + "/vk_shader_cache"
    if not os.path.isdir(cache):
        return {"passed": False, "metrics": {}, "notes": ["no shader cache (run vk_shader_cache)"]}
    from concurrent.futures import ThreadPoolExecutor
    seed, m, fails = set(), {}, []
    gen_mod = TEST_DIR + "/gen_mod"
    jobs = []
    for settings in SEED_SETTINGS:
        for level in SEED_LEVELS + SEED_GENERATED:
            mods = [gen_mod] if level in SEED_GENERATED else []
            if mods and "#PBR" not in (open(f"{gen_mod}/Data/Levels/{level}.xml", encoding="utf-8").read() if os.path.exists(f"{gen_mod}/Data/Levels/{level}.xml") else ""):
                fails.append(f"{level}: not in test/gen_mod, or without #PBR")
                continue
            keys = {"renderer": "vulkan", "limit_fps_in_game": "false", "vsync": "0"}
            keys.update(settings)
            inst = Instance(f"pipeline_seed_{len(jobs)}", index=len(ctx.instances), level=f"Data/Levels/{level}.xml", keys=keys, width=1280, height=720, mods=mods)
            ctx.instances.append(inst)
            jobs.append((level, settings, inst))

    def record(job):
        level, settings, inst = job
        inst.prepare()
        shutil.copytree(cache, inst.writedir + "Data/VulkanShaders")
        inst.prepare = lambda: None  # (keep the cache copied in)
        error = None
        try:
            inst.start()
            # (a big landscape loading beside two other games answers nothing for a minute)
            inst.bridge.wait(lambda: inst.bridge.call("status", timeout=240.0)["level_loaded"], 300, what=f"{level} load")
            time.sleep(4.0)
            me = inst.bridge.me()
            if me is not None:
                x, y, z = me["pos"]
                for dx, dz in ((6, 0), (0, 6), (-6, 0), (0, -6)):
                    inst.bridge.call("view", pos=[x, y + 2.5, z], target=[x + dx, y + 0.5, z + dz], fov=70.0)
                    time.sleep(1.2)
        except Exception as e:  # (a level that doesn't load: noted, the rest go on)
            error = f"{level} ({settings['multisample']}x): {e}"
        inst.stop()
        path = inst.writedir + "Data/VulkanShaders/pipelines.txt"
        lines = [l.strip() for l in open(path, encoding="utf-8")] if os.path.exists(path) else []
        shutil.rmtree(inst.writedir + "Data/VulkanShaders", ignore_errors=True)
        return error, f"{level} {settings['multisample']}x", [l for l in lines if l]

    with ThreadPoolExecutor(SEED_AT_ONCE) as pool:
        done = list(pool.map(record, jobs))
    for job, (error, name, lines) in zip(jobs, done):
        if error or not lines:  # (once more, with the computer to itself)
            level, settings, old = job
            inst = Instance(old.name + "_again", index=old.index, level=old.level, keys=old.keys, width=1280, height=720, mods=old.mods)
            ctx.instances.append(inst)
            m[f"{name} again"] = error or "nothing recorded"
            error, name, lines = record((level, settings, inst))
        if error or not lines:
            fails.append(error or f"{name}: nothing recorded")
        m[name] = len(lines)
        seed.update(lines)
    if fails:  # (the list before stays)
        m["pipelines"] = len(seed)
        return {"passed": False, "metrics": m, "notes": fails}
    with open(TEST_DIR + "/vk_pipeline_seed.txt", "w", encoding="utf-8", newline="\n") as f:
        for line in sorted(seed):
            f.write(line + "\n")
    m["pipelines"] = len(seed)
    return {"passed": not fails and len(seed) > 0, "metrics": m, "notes": fails}


def vk_shader_cache(ctx):
    """Stage 5.8: every manifest program made on Vulkan with no SPIR-V build, so each is
    compiled at run time (VkCompile) as a player's game does it; the programs compiled
    (the instance's Data/VulkanShaders, without its pipeline records and cache) go to
    test/vk_shader_cache, which make_package.py ships beside the exe. Run it after any
    shader change, before packaging. The programs the shipped pipeline list draws with
    (test/vk_pipeline_seed.txt: levels' own post shaders, settings' variants) are made
    too, so run vk_pipeline_seed first."""
    import shutil
    from .instance import TEST_DIR, RUN_DIR
    extra = set()
    seed = TEST_DIR + "/vk_pipeline_seed.txt"
    if os.path.exists(seed):
        for line in open(seed, encoding="utf-8"):
            f = line.strip().split("|")
            if len(f) == 16 and f[0] == "2":
                extra.add((int(f[2]), f[3]))
    r = shader_check(ctx, keys={"renderer": "vulkan", "shader_vulkan_glsl": ""}, extra=extra)
    r["metrics"]["programs_from_pipeline_list"] = len(extra)
    log = ctx.instances[-1].log()
    if "Vulkan renderer on " not in log:
        r["passed"] = False
        r["notes"].append("the game didn't start on Vulkan")
    failed = [l.strip()[:300] for l in log.splitlines() if "doesn't compile" in l]
    if failed:
        r["passed"] = False
        r["notes"].append(f"{len(failed)} programs don't compile (first: {failed[0]})")
    src = RUN_DIR + "/shader_check/writedir/Data/VulkanShaders"
    out = TEST_DIR + "/vk_shader_cache"
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)
    programs, size = 0, 0
    for d in sorted(os.listdir(src)) if os.path.isdir(src) else []:
        if os.path.exists(f"{src}/{d}/program.txt"):
            shutil.copytree(f"{src}/{d}", f"{out}/{d}")
            programs += 1
            size += sum(os.path.getsize(f"{out}/{d}/{f}") for f in os.listdir(f"{out}/{d}"))
    r["metrics"]["cached_programs"] = programs
    r["metrics"]["cache_mb"] = round(size / 1e6, 1)
    if programs == 0:
        r["passed"] = False
        r["notes"].append("nothing compiled")
    return r


def vk_shader_folder(ctx):
    """The compiled shaders' folder moves out of the write directory (config vk_shader_dir for
    the test): the pipeline records and cache go along, the old place's programs are deleted,
    and nothing that isn't one. In the new place an outdated program (its name in use under
    another key, days old) goes; a recent one, and one nobody uses now, stay."""
    import shutil
    from .instance import TEST_DIR, Instance
    inst = Instance("shader_folder", index=0, width=800, height=450)
    ctx.instances.append(inst)
    new = inst.dir + "/local/VulkanShaders"
    inst.keys.update({"renderer": "vulkan", "multisample": "8", "vk_shader_dir": new})
    inst.prepare()
    inst.prepare = lambda: None
    old = inst.writedir + "Data/VulkanShaders"

    def program(folder, key, name, days):
        os.makedirs(f"{folder}/{key}")
        for f in ("vert.spv", "frag.spv", "program.txt"):
            open(f"{folder}/{key}/{f}", "w").write(name + "\n")
            at = time.time() - days * 86400
            os.utime(f"{folder}/{key}/{f}", (at, at))

    for i in range(1500):
        program(old, f"{i:016x}", "leftover", 1)
    open(f"{old}/{5:016x}/note.txt", "w").write("the player's")
    os.makedirs(old + "/my folder")
    open(old + "/my folder/vert.spv", "w").write("the player's")
    shutil.copy(TEST_DIR + "/vk_pipeline_seed.txt", old + "/pipelines.txt")
    name = next(l.split("|")[3] for l in open(old + "/pipelines.txt", encoding="utf-8") if l.startswith("2|M"))
    program(new, "a" * 16, name, 10)
    program(new, "b" * 16, name, 1)
    program(new, "c" * 16, "a program nobody uses now", 10)
    inst.start()
    end = time.time() + 60
    left = lambda: len(os.listdir(old)) if os.path.isdir(old) else 0
    while time.time() < end and (left() > 2 or os.path.exists(f"{new}/{'a' * 16}")):
        time.sleep(0.5)
    ctx.shot(inst, "menu")
    inst.stop()
    fails = []
    if sorted(os.listdir(old)) != [f"{5:016x}", "my folder"] or os.listdir(f"{old}/{5:016x}") != ["note.txt"] or \
            os.listdir(old + "/my folder") != ["vert.spv"]:
        fails.append(f"the old folder has {sorted(os.listdir(old))[:6]}")
    kept = {k: os.path.exists(f"{new}/{k * 16}/program.txt") for k in "abc"}
    if kept != {"a": False, "b": True, "c": True}:
        fails.append(f"the new folder kept {kept}")
    for f in ("pipelines.txt", "pipelines.cache"):
        if not os.path.exists(f"{new}/{f}"):
            fails.append(f"no {f} in the new folder")
    bad = [l.strip()[:200] for l in inst.log().splitlines() if "crashed" in l or "doesn't compile" in l]
    return {"passed": not fails and not bad, "metrics": {"new_folder": len(os.listdir(new))}, "notes": fails + bad[:2]}


def vk_relaunch(ctx, records=None):
    """The menus' warm-up, launch after launch on one write directory. The first makes the
    programs of the pipeline list (OGMP_PIPELINES: another one, such as a player's
    pipelines.txt); the second has them all: nothing compiled, no notice, the pipeline cache
    not written again. The third changes the active mods while they are being prepared, with
    the validation layer on; the fourth loads a level at once, over the warm-up."""
    import re, shutil
    from .instance import TEST_DIR, Instance
    from .scenarios import wait_loaded
    records = os.environ.get("OGMP_PIPELINES") or TEST_DIR + "/vk_pipeline_seed.txt"
    keys = {"renderer": "vulkan", "multisample": os.environ.get("OGMP_MSAA", "8"), "vsync": "0"}
    m, fails = {}, []
    inst = Instance("relaunch", index=0, keys=keys, width=1280, height=720)
    ctx.instances.append(inst)
    inst.prepare()
    inst.prepare = lambda: None  # (the next launches keep the directory)
    folder = inst.writedir + "Data/VulkanShaders"
    os.makedirs(folder)
    shutil.copy(records, folder + "/pipelines.txt")
    config = inst.writedir + "Data/config.txt"

    def launch(tag, during=None, ready="pipeline warm-up done", extra=""):
        text = re.sub(r"(?m)^vk_validation:.*\n", "", open(config, encoding="utf-8").read())
        open(config, "w", encoding="utf-8", newline="\n").write(text + extra)
        inst.start()
        if during:
            during()
        end = time.time() + 180
        while time.time() < end and inst.alive() and ready not in inst.log():
            # (a warning writes out the info lines waiting before it)
            target = "menu" if inst.bridge.status().get("menu") else "level"
            inst.bridge.call("exec", target=target, code='Log(warning, "[relaunch] waiting");')
            time.sleep(0.5)
        ctx.shot(inst, tag)
        inst.stop()
        log = inst.log()
        open(f"{ctx.out_dir}/{tag}_log.txt", "w", encoding="utf-8").write(log)
        found = re.search(r"Vulkan: (\d+) programs ready (\d+) ms", log)
        m[tag] = {"programs": int(found[1]) if found else None, "programs_ms": int(found[2]) if found else None,
                  "compiled": log.count("Vulkan: compiled "), "cache_saved": len(re.findall(r"KB saved", log)),
                  "pipelines": (re.findall(r"warm-up done \((\d+)", log) or [None])[-1]}
        bad = [l.strip()[:260] for l in log.splitlines() if "[f]" in l and 'Failed assert "false"' not in l
               or "doesn't compile" in l or "Vulkan error" in l or "crashed" in l or "no SPIR-V" in l]
        if ready not in log:
            fails.append(f"{tag}: never ready")
        if bad:
            fails.append(f"{tag}: {len(bad)} errors, first: {bad[0]}")
        return m[tag]

    first = launch("first")
    second = launch("second")
    if second["compiled"] or second["cache_saved"]:
        fails.append("the second launch made something again")
    # (the first launch records the menu's own programs: the list can grow by them)
    if second["programs"] < first["programs"] or second["pipelines"] != first["pipelines"]:
        fails.append("the second launch has other programs or pipelines")
    if second["programs_ms"] > 4000:
        fails.append("the second launch took long enough to show the notice")
    toggles = ('array<ModID>@ mods = GetModSids(); for(uint i = 0; i < mods.length(); ++i) '
               'if(!ModIsCore(mods[i]) && ModIsActive(mods[i]) == ON) { ModActivation(mods[i], ON == false); break; }')

    def change_mods():
        for on in ("true", "false", "true", "false"):
            inst.bridge.call("exec", target="menu", code=toggles.replace("== ON", f"== {on}").replace("ON == false", "false" if on == "true" else "true"))

        inst.bridge.call("exec", target="menu", code='Log(warning, "[relaunch] mods changed");')
        if "programs ready" in inst.log():
            fails.append("the mods changed too late: the programs were ready already")

    def forget_programs():  # (all compiled again: long enough to do something in the middle)
        for d in os.listdir(folder):
            if os.path.isdir(f"{folder}/{d}"):
                shutil.rmtree(f"{folder}/{d}")

    forget_programs()
    third = launch("mods_changed", change_mods, extra="vk_validation: 2\n")
    if third["pipelines"] != first["pipelines"]:
        fails.append("after the mods changed, other pipelines")

    def load():
        inst.bridge.call("exec", target="menu", code='Log(warning, "[relaunch] loading");')
        if "programs ready" in inst.log():
            fails.append("the level came too late: the programs were ready already")
        inst.bridge.call("load_level", path="Data/Levels/LugaruStory/Village.xml")
        wait_loaded(inst, timeout=90)
        time.sleep(3.0)
        inst.bridge.call("exec", target="level", code='Log(warning, "[relaunch] level up");')

    forget_programs()
    launch("level", load, ready="[relaunch] level up")
    return {"passed": not fails, "metrics": m, "notes": fails}


def vk_shader_check(ctx):
    """Stage 5.4: every manifest program made on the Vulkan renderer from the latest
    SPIR-V build (shader_spirv writes test/spirv): modules, reflection (default block,
    texture units, attributes) and the push-descriptor layout, with the validation
    layer on. A program that fails or a validation message fails it."""
    from .instance import TEST_DIR
    if not os.path.exists(TEST_DIR + "/spirv/index.json"):
        return {"passed": False, "metrics": {}, "notes": ["no Vulkan build (run shader_spirv)"]}
    r = shader_check(ctx, keys={"renderer": "vulkan", "vk_validation": "2", "shader_vulkan_glsl": TEST_DIR + "/spirv"})
    log = ctx.instances[-1].log()
    if "Vulkan renderer on " not in log:
        r["passed"] = False
        r["notes"].append("the game didn't start on Vulkan")
    messages = [l.strip() for l in log.splitlines() if "Vulkan error" in l or "Vulkan warning" in l or "Vulkan: " in l]
    r["metrics"]["vulkan_messages"] = len(messages)
    if messages:
        r["metrics"]["first_messages"] = [x[:300] for x in messages[:5]]
        r["passed"] = False
        r["notes"].append(f"{len(messages)} Vulkan messages")
    return r
