"""Pictures of the volumetric clouds without the game: python preview.py <out.png> [width] [steps] [preset]
Compiles Data/GLSL/clouds.glsl as C++ (preview.cpp says how) and draws on the processor, at idle priority."""
import os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
GLSL = os.path.join(HERE, "..", "..", "Data", "GLSL")
VCVARS = r"R:\vs\VC\Auxiliary\Build\vcvars64.bat"


def cpp(text):
    text = re.sub(r"(?<![\w.])(\d+\.\d*(?:e-?\d+)?|\d+e-?\d+)(?![\w.])", r"\1f", text)
    text = text.replace("p.yzx", "vec3(p.y, p.z, p.x)").replace("out vec3 through", "vec3& through")
    return text


def main():
    out, width, steps = sys.argv[1], (sys.argv[2:3] or ["480"])[0], (sys.argv[3:4] or ["64"])[0]
    os.makedirs(os.path.join(HERE, "bin"), exist_ok=True)
    air = open(os.path.join(GLSL, "natural_sky.glsl"), encoding="utf-8").read().split("const float kCloudLow")[0]
    air = re.sub(r'#include "([^"]+)"', lambda m: open(os.path.join(GLSL, m.group(1)), encoding="utf-8").read(), air)
    clouds = "".join(open(os.path.join(GLSL, f), encoding="utf-8").read() for f in ("weather_front.glsl", "clouds.glsl"))
    open(os.path.join(HERE, "bin", "sky.inl"), "w", encoding="utf-8").write(cpp(air) + cpp(clouds))
    bat = os.path.join(HERE, "bin", "make.bat")
    open(bat, "w").write(f'@call "{VCVARS}" >nul\n@cd /d "{HERE}"\n@cl /nologo /std:c++17 /O2 /fp:fast /arch:AVX2 /EHsc /W2 /wd4244 /wd4305 '
                         r'/I ..\..\Libraries\glm-0.9.4.2 preview.cpp /Fobin\ /Febin\preview.exe' + "\n")
    done = subprocess.run(["cmd", "/c", bat], capture_output=True, text=True, errors="replace", creationflags=subprocess.IDLE_PRIORITY_CLASS)
    if done.returncode:
        print("\n".join(l for l in done.stdout.splitlines() if "error" in l)[:3000])
        return 1
    ppm = os.path.join(HERE, "bin", "out.ppm")
    print(subprocess.run([os.path.join(HERE, "bin", "preview.exe"), ppm, width, steps] + sys.argv[4:5], capture_output=True, text=True, errors="replace").stdout)
    from PIL import Image
    Image.open(ppm).save(out)


sys.exit(main())
