#!/usr/bin/env python3
"""Prints every Shy Town street name onto one sheet for the street name signs (assets/props/street-names.png).

Uses the props project's own sign lettering (Redline-Environment-Props, street-props/scripts/signs: faces.py, laid
out as its print_street_name.py does; Barlow and Overpass fonts under the SIL Open Font Licence), so the names look like the
pictures that project made. The names come from game/src/services/Places.cpp, in its order: the 40 east-west
streets, then the 36 north-south ones, one cell each, 4 across and 19 down, left to right, top to bottom
(StreetKit.cpp's streetNameCell reads the sheet the same way).

    python3 tools/props/print_street_names.py <clone of Redline-Environment-Props>

Needs Pillow, numpy and opencv-python (faces.py imports them). Run it again when a street is renamed, and commit
the picture.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
COLS, ROWS, SHEET = 4, 19, 2048
SUFFIX = {"Street": "ST", "Avenue": "AVE", "Boulevard": "BLVD", "Road": "RD", "Parkway": "PKWY", "Drive": "DR",
          "Court": "CT", "Thrive": "DR"}


def names():
    src = open(os.path.join(REPO, "game", "src", "services", "Places.cpp"), encoding="utf-8").read()
    out = []
    for array in ("kEastWest", "kNorthSouth"):
        body = re.search(array + r"\s*=\s*\{(.*?)\};", src, re.S).group(1)
        out += re.findall(r'"((?:[^"\\]|\\.)*)"', body)
    return out


def split(name):
    """'Garfield Cat Boulevard' -> ('GARFIELD CAT', 'BLVD'): the name big, the kind of street small at the end."""
    words = name.split()
    if len(words) > 1 and words[-1] in SUFFIX and words[-1] != "Thrive":
        return " ".join(words[:-1]).upper(), SUFFIX[words[-1]]
    return name.upper(), ""


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    signs = os.path.join(os.path.abspath(sys.argv[1]), "street-props", "scripts", "signs")
    sys.path.insert(0, signs)
    import faces  # noqa: E402  (the props project's sign lettering)
    from PIL import Image  # noqa: E402

    def draw(name, suffix, w=.864, h=.181):
        # print_street_name.draw's layout (blade 0.864 x 0.181 m, white on sign green), with the name kept clear
        # of the small ST / AVE at the right end, however long it is.
        f = faces.Face(w / .0254, h / .0254, faces.GREEN, pad=0, box=(2048, int(2048 * h / w)), ss=2)
        W, H = f.w, f.h
        cap = H * .56
        y = (H - cap) / 2
        s = cap * .52
        right = W * .965
        if suffix:
            right -= f.text(suffix, W * .965, y + cap - s, s, faces.WHITE, "C", anchor="r") + W * .025
        left = W * .035
        f.text(name, (left + right) / 2, y, cap, faces.WHITE, "C", maxw=right - left)
        return f.out()

    all_names = names()
    if len(all_names) > COLS * ROWS:
        sys.exit(f"{len(all_names)} streets: more than the {COLS * ROWS} cells of one sheet")
    cw, ch = SHEET // COLS, SHEET // ROWS
    sheet = Image.new("RGB", (SHEET, SHEET), (0, 104, 71))  # sign green between the cells
    for i, name in enumerate(all_names):
        big, small = split(name)
        face = draw(big, small)
        sheet.paste(face.resize((cw, ch), Image.LANCZOS), ((i % COLS) * cw, (i // COLS) * ch))
    out = os.path.join(REPO, "assets", "props", "street-names.png")
    sheet.save(out, optimize=True)
    print(f"{len(all_names)} street names -> {os.path.relpath(out, REPO)}")


if __name__ == "__main__":
    main()
