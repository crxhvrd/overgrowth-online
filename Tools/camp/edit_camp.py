"""Open the camp level in the editor of the dev build (Build/Release), in a normal window,
for the user to edit. Its write folder is D:/OvergrowthAI/camp_editor (outside test/: no test
run stops it or clears it). Saves land there; take_camp_edit.py copies the camp back.

    python -I Tools/camp/edit_camp.py [width height]
"""
import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "Tools"))
from ogmp.instance import Instance, exe_and_dir  # noqa: E402
from ogmp.bridge import Bridge  # noqa: E402

WRITE = "D:/OvergrowthAI/camp_editor"
PORT = 42790
LEVEL = "OvergrowthOnline/camp_ruins.xml"


def main():
    w, h = (int(sys.argv[1]), int(sys.argv[2])) if len(sys.argv) > 2 else (1920, 1080)
    inst = Instance("camp_editor", width=w, height=h)
    inst.dir = WRITE
    inst.writedir = WRITE + "/writedir/"
    first = not os.path.isdir(inst.writedir)
    if first:
        inst.prepare()  # (config and mods once; later runs keep the user's editor settings)
    exe, work = exe_and_dir()
    args = [exe, "--write-dir", inst.writedir, "--working-dir", work + "/", "--test-bridge", str(PORT), "-l", LEVEL]
    args += os.environ.get("OGMP_EXTRA", "").split()
    flags = 0x00000008 | 0x00000200  # DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP: it outlives this script
    proc = subprocess.Popen(args, cwd=work, creationflags=flags, close_fds=True)
    print("started pid", proc.pid, "write folder", inst.writedir)
    bridge = Bridge(PORT).connect(timeout=150.0, alive=lambda: proc.poll() is None)
    end = time.time() + 180
    while time.time() < end and not bridge.status().get("level_loaded"):
        time.sleep(0.5)
    time.sleep(2.0)
    bridge.call("key", key="F1")  # (the editor)
    print("level", bridge.status().get("level"), "- the editor is open (F1 toggles it)")


if __name__ == "__main__":
    main()
