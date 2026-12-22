"""Turns KanjiVG (https://kanjivg.tagaini.net, (c) Ulrich Apel, CC BY-SA 3.0) into the
single-stroke lettering the neon signs are bent from.

    python -I build_strokes.py <kanjivg-YYYYMMDD.xml.gz> <signs.txt> <out: kanjivg_strokes.txt>

Get the .xml.gz from https://github.com/KanjiVG/kanjivg/releases.
Kept: all kana, the 2,965 kanji of JIS X 0208 level 1, and any other character signs.txt uses.
Each curve becomes a polyline that stays within 0.35 of KanjiVG's 109-unit box.
The output is an adaptation of KanjiVG, so it stays under CC BY-SA 3.0.
"""
import gzip
import re
import sys

TOLERANCE = 0.35


def flatten(p0, p1, p2, p3, out, depth=0):
    """Adds the cubic's points after p0."""
    dx, dy = p3[0] - p0[0], p3[1] - p0[1]
    length = (dx * dx + dy * dy) ** 0.5
    if length > 1e-6:
        far = max(abs((p[0] - p0[0]) * dy - (p[1] - p0[1]) * dx) / length for p in (p1, p2))
        along = [((p[0] - p0[0]) * dx + (p[1] - p0[1]) * dy) / length for p in (p1, p2)]
        flat = far < TOLERANCE and min(along) > -TOLERANCE and max(along) < length + TOLERANCE
    else:
        flat = max(abs(p[0] - p0[0]) + abs(p[1] - p0[1]) for p in (p1, p2)) < TOLERANCE
    if flat or depth > 8:
        out.append(p3)
        return
    mid = lambda a, b: ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
    a, b, c = mid(p0, p1), mid(p1, p2), mid(p2, p3)
    d, e = mid(a, b), mid(b, c)
    f = mid(d, e)
    flatten(p0, a, d, f, out, depth + 1)
    flatten(f, e, c, p3, out, depth + 1)


def polyline(d):
    tokens = re.findall(r"[A-Za-z]|[-+]?(?:\d+\.\d*|\.\d+|\d+)(?:e[-+]?\d+)?", d)
    i, cmd, cur, ctrl, out = 0, "", (0.0, 0.0), None, []

    def pair(rel):
        nonlocal i
        x, y = float(tokens[i]), float(tokens[i + 1])
        i += 2
        return (cur[0] + x, cur[1] + y) if rel else (x, y)

    while i < len(tokens):
        if tokens[i].isalpha():
            cmd = tokens[i]
            i += 1
        rel, op = cmd.islower(), cmd.upper()
        if op == "M":
            cur = pair(rel)
            out, ctrl = [cur], None
            cmd = "l" if rel else "L"
        elif op == "L":
            cur, ctrl = pair(rel), None
            out.append(cur)
        elif op in "CS":
            a = pair(rel) if op == "C" else ((2 * cur[0] - ctrl[0], 2 * cur[1] - ctrl[1]) if ctrl else cur)
            b = pair(rel)
            end = pair(rel)
            flatten(cur, a, b, end, out)
            cur, ctrl = end, b
        else:
            raise ValueError(f"path command {cmd} in {d}")
    return out


def thin(points):
    """Rounds to tenths and drops points that add nothing."""
    pts = []
    for p in points:
        q = (round(p[0] * 10), round(p[1] * 10))
        if not pts or q != pts[-1]:
            pts.append(q)
    k = 1
    while k < len(pts) - 1:
        (ax, ay), (bx, by), (cx, cy) = pts[k - 1 : k + 2]
        dx, dy = cx - ax, cy - ay
        length = max((dx * dx + dy * dy) ** 0.5, 1e-6)
        if abs((bx - ax) * dy - (by - ay) * dx) / length < 1.0 and (bx - ax) * dx + (by - ay) * dy > 0 and (cx - bx) * dx + (cy - by) * dy > 0:
            del pts[k]
        else:
            k += 1
    return pts


def main(source, signs, target):
    want = {chr(c) for c in range(0x3041, 0x3097)} | {chr(c) for c in range(0x30A1, 0x30FD)} | set("、。々〆ヶ")
    for row in range(16, 48):
        for cell in range(1, 95):
            try:
                want.add(bytes((row + 0xA0, cell + 0xA0)).decode("euc_jp"))
            except UnicodeDecodeError:
                pass
    used = {c for c in open(signs, encoding="utf8").read() if ord(c) >= 0x3041 and ord(c) < 0xFF00}
    want |= used
    text = gzip.open(source, "rt", encoding="utf8").read()
    version = re.search(r"generated on (\S+)", text).group(1)
    found = {}
    for code, body in re.findall(r'<kanji id="kvg:kanji_([0-9a-f]{5})">(.*?)</kanji>', text, re.S):
        ch = chr(int(code, 16))
        if ch in want:
            found[ch] = [thin(polyline(d)) for d in re.findall(r'<path [^>]*\bd="([^"]+)"', body)]
    missing = sorted(used - set(found))
    if missing:
        sys.exit("no strokes for: " + "".join(missing))
    with open(target, "w", encoding="utf8", newline="\n") as out:
        out.write(
            "# Single-stroke Japanese lettering for the neon signs.\n"
            f"# Adapted from KanjiVG (https://kanjivg.tagaini.net), data of {version}: curves turned into polylines.\n"
            "# KanjiVG is Copyright (C) 2009-2013 Ulrich Apel, released under Creative Commons Attribution-ShareAlike 3.0.\n"
            "# This file is an adaptation of it and is under the same licence:\n"
            "# https://creativecommons.org/licenses/by-sa/3.0/\n"
            "# Made by loaded_deck/tools/signs/build_strokes.py. A line is: character, then strokes split by |,\n"
            "# each x y x y ... in tenths of a unit; the character's box is 1090 wide and high, y down.\n"
        )
        for ch in sorted(found):
            out.write(ch + " " + "|".join(" ".join(f"{x} {y}" for x, y in s) for s in found[ch] if len(s) > 1) + "\n")
    print(len(found), "characters,", len(want - set(found)), "wanted but not in KanjiVG:", "".join(sorted(want - set(found)))[:60])


if __name__ == "__main__":
    main(*sys.argv[1:4])
