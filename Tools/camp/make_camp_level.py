"""Make the Overgrowth Online camp level (Data/Levels/OvergrowthOnline/camp_ruins.xml) from
Scrubby Hills (night) and the camp the lobby lays there (camp/camp_level.as, its site preset).

The game runs the camp in export mode (config oo_camp_export): every prop and marker it lays
is logged ("CAMPOBJ ..."); this writes them into a copy of the stock level, cleaned for a
camp: no items, no decorative egg in the sky, no challenge rules, the starry night sky.
After that the level is the camp's: edit it in the editor (docs: docs_lobby_plan.md).

    python -I Tools/camp/make_camp_level.py
"""
import os
import re
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "Tools"))
from ogmp.scenarios import Context, wait_loaded  # noqa: E402

GAME = "R:/SteamLibrary/steamapps/common/Overgrowth/"
SOURCE = GAME + "Data/Levels/challenge/scrubby_hills.xml"
DEST = os.path.join(ROOT, "Data", "Levels", "OvergrowthOnline", "camp_ruins.xml")
CARD = {"mode": "arena", "campaign": "com-wolfire-arena", "level": "Data/Levels/arenas/waterfall_arena.xml", "level_id": "",
        "title": "Arena: Waterfall Cave", "thumb": "UI/mainmenu/images/waterfall_arena.png", "bots": 0, "random": False}


def run_export():
    ctx = Context(os.path.join(ROOT, "test", "camp_export"))
    try:
        host = ctx.instance("host", width=1280, height=720, keys={"oo_camp_export": "true"})
        host.bridge.call("lobby", op="open", camp="Data/Levels/challenge/scrubby_hills.xml", card=CARD)
        wait_loaded(host)
        host.bridge.wait(lambda: host.bridge.call("start_session")["started"], 60, what="session")
        time.sleep(8.0)
        return [m.group(1) for m in re.finditer(r"CAMPOBJ (.*)", host.log())]
    finally:
        ctx.close()


def xml_element(line, obj_id):
    tag, path, t, s, q, camp = line.strip().split("|")
    t, s, q = t.split(), s.split(), q.split()
    attrs = (f't0="{t[0]}" t1="{t[1]}" t2="{t[2]}" s0="{s[0]}" s1="{s[1]}" s2="{s[2]}" '
             f'q0="{q[0]}" q1="{q[1]}" q2="{q[2]}" q3="{q[3]}" id="{obj_id}" type_file="{path}"')
    if tag == "PlaceholderObject":
        attrs += ' special_type="0"'
    params = "<parameters />" if not camp else (
        f'<parameters>\n            <parameter name="Camp" type="string" val="{camp}" />\n        </parameters>')
    return f"    <{tag} {attrs}>\n        {params}\n    </{tag}>\n"


def main():
    lines = run_export()
    if not lines:
        sys.exit("no camp objects logged: did the camp script run (oo_camp_export)?")
    text = open(SOURCE, encoding="utf-8", errors="replace").read()
    text = re.sub(r'<ItemObject [^>]*>.*?</ItemObject>', "", text, flags=re.S)
    text = re.sub(r'<EnvObject [^>]*egg_a\.xml[^>]*>.*?</EnvObject>', "", text, flags=re.S)
    text = re.sub(r'<Script>[^<]*</Script>', "<Script></Script>", text)
    text = re.sub(r'\s*<parameter name="(Achievements|Objectives)"[^>]*/>', "", text)
    text = re.sub(r'<LevelInfo label="[^"]*"', '<LevelInfo label="Overgrowth Online Camp"', text)
    text = re.sub(r'<DomeTexture>[^<]*</DomeTexture>', "<DomeTexture>Data/Textures/skies/esostars2.tga</DomeTexture>", text)
    text = re.sub(r'<RayToSun [^/]*/>', '<RayToSun r0="0.68" r1="0.22" r2="-0.72" />', text)
    next_id = max(int(i) for i in re.findall(r'\bid="(\d+)"', text)) + 1
    added = "".join(xml_element(line, next_id + k) for k, line in enumerate(lines))
    at = text.rindex("</ActorObjects>")
    text = text[:at] + added + text[at:]
    os.makedirs(os.path.dirname(DEST), exist_ok=True)
    open(DEST, "w", encoding="utf-8").write(text)
    print(f"{DEST}: {len(lines)} camp objects ({sum('PlaceholderObject' in l for l in lines)} markers)")


if __name__ == "__main__":
    main()
