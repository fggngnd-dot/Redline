"""Cuts the Japanese typefaces down to the characters the tn_*.py modules use.

    python subset_fonts.py <folder with the full .ttf files>      (needs fonttools)

Full files, all SIL Open Font License: Zen Kaku Gothic New Bold, Dela Gothic One, Yuji Boku
(github.com/google/fonts). Run it after adding a new Japanese character, or it prints blank.
"""
import glob
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
text = set("H0123456789-. ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz,/&'!")
for f in glob.glob(os.path.join(here, "tn_*.py")):
    text |= {c for c in open(f, encoding="utf-8").read() if ord(c) > 0x2E80}
for name in ("ZenKakuGothicNew-Bold", "DelaGothicOne-Regular", "YujiBoku-Regular"):
    subprocess.run([sys.executable, "-m", "fontTools.subset", os.path.join(sys.argv[1], name + ".ttf"), "--text=" + "".join(sorted(text)),
                    "--output-file=" + os.path.join(here, "fonts", (name + "-fathom" if name.startswith("Zen") else name) + "-subset.ttf")], check=True)  # the streets and vehicles have their own Zen Kaku subset
