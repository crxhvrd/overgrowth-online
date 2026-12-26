"""Sandboxed engine instances for automated tests.

Every instance: its own write dir under test/run/<name>/ (config, mods,
logs), a small window that never takes focus, a test-bridge port, and a PID.
Only processes named OvergrowthOnline.exe (or OverhaulOnline.exe, its old
name) whose command line contains this
repo's test folder are ever stopped. The user's own game (Overgrowth.exe from
Steam) is never touched.
"""

import glob
import os
import re
import shutil
import subprocess
import time

from .bridge import Bridge

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace("\\", "/")
EXE_NAME = "OvergrowthOnline.exe"
EXE_NAMES = ("OvergrowthOnline.exe", "OverhaulOnline.exe")  # (the old name too: an older install)
EXE_FILTER = " OR ".join(f"Name='{n}'" for n in EXE_NAMES)
EXE = ROOT + "/Build/Release/" + EXE_NAME


def exe_and_dir():
    """The exe and working dir to run: the GNS test build in the repo, or
    (OGMP_EXE / OGMP_WORKDIR) e.g. the Steam build in a release layout."""
    steam = ROOT + "/Build_steam/Release/" + EXE_NAME
    if "OGMP_EXE" not in os.environ and os.environ.get("OGMP_OLD_EXE") != "1" and os.path.exists(EXE) and os.path.exists(steam) \
            and os.path.getmtime(EXE) < os.path.getmtime(steam) - 60:
        # (12-21: two sets of results came from a day-old build nobody meant to test)
        raise SystemExit(f"{EXE} is older than the Steam build: set OGMP_EXE={steam} (or OGMP_OLD_EXE=1 to test the old one)")
    return os.environ.get("OGMP_EXE", EXE), os.environ.get("OGMP_WORKDIR", ROOT).rstrip("/")
TEST_DIR = ROOT + "/test"
RUN_DIR = TEST_DIR + "/run"
RESULTS = TEST_DIR + "/results"
TOOLS = ROOT + "/tools"
BASE_CONFIG = os.environ.get("OGMP_BASE_CONFIG", "D:/OvergrowthAI/test/writedir/Data/config.txt")  # known-good 1.4 settings
# The test bridges' ports (one per instance from here). A second checkout testing at the same
# time (a git worktree, e.g. another agent's) sets its own: OGMP_BASE_PORT=43710, and its game
# port with OGMP_KEYS="mp_port=26744"
BASE_PORT = int(os.environ.get("OGMP_BASE_PORT", "42710"))

STOCK_MODS = [("com-wolfire-arena", "0.0.1"), ("com-wolfire-drika", "1.0.0"), ("com-wolfire-lugaru-campaign", "1.0.0"),
              ("com-wolfire-machine-translations", "0.0.1"), ("com-wolfire-overgrowth-campaign", "1.0.0"),
              ("com-wolfire-overgrowth-core", "1.0.0"), ("com-wolfire-sandbox-levels", "0.0.1"),
              ("com-wolfire-timbles-therium", "rc"), ("com-wolfire-versus", "0.0.1")]

DEFAULT_KEYS = {
    "renderer_default": "1",  # (else a config with renderer: gl is moved to Vulkan once)
    "fullscreen": "0",
    "vsync": "0",
    "skip_loading_pause": "true",
    "aio_debug_log": "true",
    # One clear noon for every test (the config they start from may hold a storm: its lightning turns a
    # picture white). A weather test sets its own
    "ow_random": "false",
    "ow_kept": "0",
    "ow_changes": "0",
    "ow_kind": "6",
    "ow_time_on": "true",
    "ow_hour": "12",
    "ow_year_on": "false",
    "ow_year_runs": "false",
}


def _powershell(*args):
    return subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass"] + list(args),
                          stdin=subprocess.DEVNULL, capture_output=True, encoding="utf-8", errors="replace")


def our_processes():
    """(pid, command line) of every running test instance of ours."""
    out = _powershell("-Command", f"Get-CimInstance Win32_Process -Filter \"{EXE_FILTER}\" | "
                                  "ForEach-Object { \"$($_.ProcessId)|$($_.CommandLine)\" }").stdout
    found = []

    for line in out.splitlines():
        if "|" not in line:
            continue
        pid, cmd = line.split("|", 1)
        line = cmd.replace("\\", "/").lower()
        if TEST_DIR.lower() in line or "/temp/ogmp/test/run/" in line:  # (OGMP_LIKE_PLAYER's)
            found.append((int(pid), cmd))

    return found


def stop_all():
    stopped = []
    for pid, _ in our_processes():
        subprocess.run(["taskkill.exe", "/F", "/PID", str(pid)], stdin=subprocess.DEVNULL, capture_output=True)
        stopped.append(pid)
    return stopped


KEEP_DAYS = 3
_swept = False


def _remove_tree(path):
    """A folder of ours, and of the links in it only the links (a linked mod's own files stay)."""
    for d, dirs, _ in os.walk(path):
        for n in [n for n in dirs if os.path.isjunction(f"{d}/{n}") or os.path.islink(f"{d}/{n}")]:
            os.rmdir(f"{d}/{n}")
            dirs.remove(n)
    shutil.rmtree(path)


def sweep(days=KEEP_DAYS, seconds=20.0):
    """Clears what old tests left: their write dirs, and the shader checks' compiled shaders (not reports or screenshots).
    (12-24: 511 write dirs, 69 GB, as each test used a name of its own.) Never fails a test; what is left over waits for the next one."""
    end, before, gone = time.time() + seconds, time.time() - days * 86400, []
    old = [(p, (p, p + "/writedir", p + "/writedir/logfile.txt", p + "/session.json")) for p in glob.glob(RUN_DIR + "/*")]
    old += [(p, (p,)) for p in glob.glob(RESULTS + "/*/shader_spirv")]
    try:
        commands = " ".join(str(c) for _, c in our_processes()).replace("\\", "/")
        for path, signs in old:
            path = path.replace("\\", "/")
            if time.time() > end:
                break
            if not os.path.isdir(path) or os.path.isjunction(path) or path + "/" in commands:
                continue
            if max(os.path.getmtime(s) for s in signs if os.path.exists(s)) < before:
                _remove_tree(path)
                gone.append(path)
    except OSError as e:
        print("sweep:", e)
    return gone


def user_game_running():
    """The user's own game is running: the stock exe (Overgrowth.exe, or
    Overgrowth_stock.exe once Overgrowth Online is installed), or their Overgrowth
    Online (an OvergrowthOnline.exe or, older, OverhaulOnline.exe that isn't one
    of our test instances). A dead
    process that a leftover handle keeps alive (a few KB) does not count."""
    out = _powershell("-Command", "@(Get-Process Overgrowth,Overgrowth_stock -ErrorAction SilentlyContinue | "
                                  "Where-Object { $_.WorkingSet64 -gt 50MB }).Count").stdout.strip()
    if out not in ("", "0"):
        return True
    out = _powershell("-Command", f"Get-CimInstance Win32_Process -Filter \"{EXE_FILTER}\" | "
                                  "ForEach-Object { $_.CommandLine }").stdout
    # (a test instance of any checkout runs from its .../test/run/<name>/ write dir: not the user's)
    return any(line.strip() and "/test/run/" not in line.replace("\\", "/").lower() for line in out.splitlines())


class Instance:
    def __init__(self, name, index=0, level="", keys=None, width=800, height=450, mods=None, extra_args=""):
        self.name = name
        self.index = index
        self.level = level
        self.port = BASE_PORT + index
        # OGMP_LIKE_PLAYER=1: a write dir as Windows gives it to players (Cyrillic, backslashes)
        self.like_player = os.environ.get("OGMP_LIKE_PLAYER") == "1"
        # (on C: as theirs; "/test/run/" in it marks a test instance)
        root = os.environ["LOCALAPPDATA"].replace("\\", "/") + "/Temp/ogmp/test/run" if self.like_player else RUN_DIR
        self.dir = f"{root}/{name}"
        self.writedir = self.dir + ("/Документы/writedir/" if self.like_player else "/writedir/")
        self.keys = dict(DEFAULT_KEYS)
        self.keys.update({"screenwidth": str(width), "screenheight": str(height)})
        self.keys.update(keys or {})
        # OGMP_KEYS: config keys for every instance ("key=value;key=value"), e.g. a feature
        # switched on for any scenario
        for kv in os.environ.get("OGMP_KEYS", "").split(";"):
            if "=" in kv:
                k, v = kv.split("=", 1)
                self.keys[k.strip()] = v.strip()
        self.mods = [m for m in mods or [] if m]
        self.extra_args = extra_args
        self.link_mods = False  # mods as links to their folders, not copies (a map pack: a minute less)
        self.pid = None
        self.bridge = None

    # Set-up ---------------------------------------------------------------------------

    def prepare(self):
        global _swept
        if not _swept:
            _swept = True
            sweep()
        if os.path.isdir(self.dir):
            mods = self.writedir + "Data/Mods"
            for m in os.listdir(mods) if os.path.isdir(mods) else []:
                if os.path.isjunction(f"{mods}/{m}"):
                    os.rmdir(f"{mods}/{m}")  # (the link only)
            shutil.rmtree(self.dir)
        os.makedirs(self.writedir + "Data", exist_ok=True)
        lines = open(BASE_CONFIG, encoding="utf-8").read().splitlines() if os.path.exists(BASE_CONFIG) else []
        seen = set()
        out = []

        for line in lines:
            key = line.split(":", 1)[0].strip()
            if key in self.keys:
                out.append(f"{key}: {self.keys[key]}")
                seen.add(key)
            elif not key.startswith(("aio_test", "aiob_", "otr_", "ocam_", "ofin_", "ohud_")):
                out.append(line)

        out += [f"{k}: {v}" for k, v in self.keys.items() if k not in seen]
        open(self.writedir + "Data/config.txt", "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
        ids = list(STOCK_MODS)

        for mod in self.mods:
            dest = self.writedir + "Data/Mods/" + os.path.basename(mod.rstrip("/"))
            if self.link_mods or os.path.basename(mod.rstrip("/")) == "gen_mod":  # (the generated maps: 1.5 GB a copy)
                import _winapi
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                _winapi.CreateJunction(os.path.abspath(mod), os.path.abspath(dest))
            else:
                shutil.copytree(mod, dest)
            m = re.search(r"<Id>([^<]+)</Id>", open(mod + "/mod.xml", encoding="utf-8").read())
            ids.append((m.group(1), "0.1.0"))

        rows = "".join(f'    <ModInstance id="{i}" activated="true" modsource="local" version="{v}" />\n' for i, v in ids)
        open(self.writedir + "modconfig.xml", "w", encoding="utf-8", newline="\n").write(
            '<?xml version="2.0" ?>\n<ActiveMods>\n' + rows + "</ActiveMods>\n")

    # Life cycle -----------------------------------------------------------------------

    def start(self, bridge_timeout=150.0):
        self.prepare()
        exe, work = exe_and_dir()
        # (quoted: a repo path with a space split into two arguments)
        write = self.writedir.rstrip("/").replace("/", "\\") if self.like_player else self.writedir
        args = (f"--write-dir \"{write}\" --working-dir \"{work}/\" --clear-log --no-dialogues "
                f"--test-bridge {self.port} {self.extra_args} {os.environ.get('OGMP_EXTRA', '')}")
        if self.level:
            args += f" -l {self.level}"
        # The launcher stays alive ~30 s after the start (it hands focus back
        # and keeps the window in its corner): read the PID, don't wait for it
        self.launcher = subprocess.Popen(
            ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", TOOLS + "/start_noactivate.ps1",
             "-Exe", exe, "-Dir", work, "-CmdArgs", args, "-Slot", str(self.index)],
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        seen = ""
        m = None

        for line in self.launcher.stdout:
            seen += line
            m = re.search(r"started pid=(\d+)", line)
            if m:
                break

        if m is None:
            raise RuntimeError(f"{self.name}: launch failed: {seen}")

        self.pid = int(m.group(1))
        self.bridge = Bridge(self.port).connect(timeout=bridge_timeout, alive=self.alive)
        return self

    def kill(self):
        """Hard kill (no quit): a crashed or unplugged player."""
        if self.bridge is not None:
            self.bridge.close()
            self.bridge = None
        if self.pid is not None:
            subprocess.run(["taskkill.exe", "/F", "/PID", str(self.pid)], stdin=subprocess.DEVNULL, capture_output=True)
        self.pid = None

    def alive(self):
        return self.pid is not None and any(pid == self.pid for pid, _ in our_processes())

    def stop(self, graceful=True):
        if self.bridge is not None and graceful:
            try:
                self.bridge.call("quit", timeout=5)
            except Exception:
                pass
            self.bridge.close()
            self.bridge = None
            end = time.time() + 8
            while time.time() < end and self.alive():
                time.sleep(0.5)

        if self.pid is not None and self.alive():
            subprocess.run(["taskkill.exe", "/F", "/PID", str(self.pid)], stdin=subprocess.DEVNULL, capture_output=True)

        self.pid = None

    # Output ---------------------------------------------------------------------------

    def log(self):
        path = self.writedir + "logfile.txt"
        return open(path, encoding="utf-8", errors="replace").read() if os.path.exists(path) else ""

    def capture(self, out):
        """Window screenshot without taking focus (works even if the bridge is busy)."""
        res = _powershell("-File", TOOLS + "/capture_pid.ps1", "-ProcessId", str(self.pid), "-Out", out.replace("/", "\\"))
        return res.returncode == 0


def log_errors(log):
    counts = {}
    for line in log.splitlines():
        if re.search(r"\[e\]|\[f\]|ERR:|WARN:", line):
            key = re.sub(r"^[0-9/: ]+", "", line)[:220]
            counts[key] = counts.get(key, 0) + 1
    return sorted(counts.items(), key=lambda kv: -kv[1])
