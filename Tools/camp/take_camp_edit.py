"""After editing the camp (edit_camp.py): bring the saved camp level into the project.
The editor saves either in place (the project's Data/Levels/OvergrowthOnline/camp_ruins.xml:
nothing to copy) or into its write folder (D:/OvergrowthAI/camp_editor/writedir/...): the
newer one wins. Prints the camp's markers so a missing or broken one shows.

    python -I Tools/camp/take_camp_edit.py
"""
import os
import re
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROJECT = os.path.join(ROOT, "Data", "Levels", "OvergrowthOnline", "camp_ruins.xml")
SAVED = "D:/OvergrowthAI/camp_editor/writedir/Data/Levels/OvergrowthOnline/camp_ruins.xml"


def main():
    # (also a Save As into Documents: the user's editor saved Documents/Camp.xml on 12-16)
    import glob
    candidates = [p for p in [SAVED] + glob.glob("C:/Users/*/OneDrive/*/Camp.xml") + glob.glob("C:/Users/*/Documents/Camp.xml")
                  if os.path.exists(p)]
    newest = max(candidates, key=os.path.getmtime, default=None)
    if newest and os.path.getmtime(newest) > os.path.getmtime(PROJECT):
        shutil.copy2(newest, PROJECT)
        print("taken from:", newest.encode("unicode_escape").decode())
    else:
        print("the project's file is the newest (saved in place)")
    text = open(PROJECT, encoding="utf-8", errors="replace").read()
    markers = re.findall(r'name="Camp" type="string" val="([^"]*)"', text)
    print(len(markers), "markers:", ", ".join(sorted(markers)))
    seats = sorted(int(m.split()[1]) for m in markers if m.startswith("seat "))
    if "fire" not in " ".join(markers):
        print("WARNING: no fire marker: the camp falls back to the script's layout")
    if seats != list(range(8)):
        print("note: seats present:", seats, "(missing ones use the script's arc)")


if __name__ == "__main__":
    main()
