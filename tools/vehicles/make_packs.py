#!/usr/bin/env python3
"""Zips handed-over vehicles for Redline-Vehicles, one zip a vehicle, and writes their lines in the pack lists
(assets/vehicles.txt and assets/vehicle-lists/<set>.txt, all read by cmake/VehiclePacks.cmake).

    python3 tools/vehicles/make_packs.py PACKS_DIR --out ZIP_DIR --release packs-YYMMDD [--slugs a b ...] [--write-list --set NAME]

PACKS_DIR holds one folder a vehicle, <slug>/, with the files the game reads from assets/cars/<slug>/
(<slug>.carpack, <slug>.near.carpack, <slug>.parts: tools/cars/newset/convert.py or heavy.py). Each zip
holds vehicles/<slug>/... and is named vehicle-<slug>-<first 8 of its sha256>.zip. The zips are the same
bytes every time for the same files (fixed dates and order), so an unchanged vehicle keeps its name and a
rebuilt one gets a new name: upload the new zip next to the old one, never over it.

With --write-list, the lists get the lines: a vehicle already listed takes its new line in place, in whichever
list has it; a new one goes in assets/vehicle-lists/<--set>.txt, one small file a set, so two pull requests that
bring in different sets never touch the same lines (assets/vehicles.txt holds the sets from before 12-25 and
takes no new vehicles).

Where the zips go: from 2027-01-02 new zips are assets of a dated release of Redline-Vehicles, packs-YYMMDD
(--release packs-YYMMDD adds `release:packs-YYMMDD` to their lines), not files in its packs/ folder, which keeps
the zips from before then; the repository was near its size quota. Publish the release (or add the zips to it)
before pushing the list, and never replace a zip that is already there. Cloud sessions can't create or change
releases: a PC does it, `gh release create packs-YYMMDD --repo fggngnd-dot/Redline-Vehicles ZIPS...` (or
`gh release upload packs-YYMMDD ZIPS...` to add), then downloads them back and checks their sha256.
"""
import argparse
import hashlib
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ASSETS = os.path.join(HERE, "..", "..", "assets")
LIST = os.path.join(ASSETS, "vehicles.txt")  # the sets from before 12-25
LISTS = os.path.join(ASSETS, "vehicle-lists")  # one file a set from then on
HEADER = """# The handed-over vehicles in private storage (fggngnd-dot/Redline-Vehicles, folder packs/):
# <file> <sha256> <bytes> [release:<tag>], one vehicle a line. Fetched by cmake/VehiclePacks.cmake into
# bin/assets/vehicles/<slug>/; written by tools/vehicles/make_packs.py. Only this list is public.
"""


def list_files():
    """Every pack list: assets/vehicles.txt, then assets/vehicle-lists/*.txt in name order."""
    files = [LIST] if os.path.exists(LIST) else []
    if os.path.isdir(LISTS):
        files += [os.path.join(LISTS, n) for n in sorted(os.listdir(LISTS)) if n.endswith(".txt")]
    return files


def slug_of(line):
    return line.split()[0][len("vehicle-"):].rsplit("-", 1)[0]


def write_lists(lines, set_name):
    """Puts each slug's new line in the list that already has it, else in the set's own list."""
    left = dict(lines)
    for path in list_files():
        text = open(path).read().splitlines()
        changed = False
        for i, line in enumerate(text):
            if line.strip() and not line.startswith("#") and slug_of(line) in left:
                text[i] = left.pop(slug_of(line))
                changed = True
        if changed:
            open(path, "w").write("\n".join(text) + "\n")
    if left:
        if not set_name:
            sys.exit("new vehicles (%s) need --set NAME: their list is assets/vehicle-lists/NAME.txt" % " ".join(sorted(left)))
        os.makedirs(LISTS, exist_ok=True)
        path = os.path.join(LISTS, set_name + ".txt")
        old = [l for l in open(path).read().splitlines() if l.strip() and not l.startswith("#")] if os.path.exists(path) else []
        with open(path, "w") as f:
            f.write(HEADER.replace("one vehicle a line.", "one vehicle a line; this file: the set %s." % set_name))
            for line in old + [left[s] for s in sorted(left)]:
                f.write(line + "\n")
    count = sum(1 for p in list_files() for l in open(p) if l.strip() and not l.startswith("#"))
    print(f"{count} vehicles in {len(list_files())} lists", file=sys.stderr)


def make_zip(src, slug, out_dir):
    tmp = os.path.join(out_dir, f".{slug}.zip")
    with zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name in sorted(os.listdir(src)):
            path = os.path.join(src, name)
            if not os.path.isfile(path):
                continue
            info = zipfile.ZipInfo(f"vehicles/{slug}/{name}", date_time=(2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            with open(path, "rb") as f:
                z.writestr(info, f.read())
    sha = hashlib.sha256(open(tmp, "rb").read()).hexdigest()
    name = f"vehicle-{slug}-{sha[:8]}.zip"
    os.replace(tmp, os.path.join(out_dir, name))
    return name, sha, os.path.getsize(os.path.join(out_dir, name))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("packs")
    ap.add_argument("--out", required=True)
    ap.add_argument("--slugs", nargs="*")
    ap.add_argument("--write-list", action="store_true")
    ap.add_argument("--release", help="the dated release of Redline-Vehicles the zips go in (packs-YYMMDD); "
                    "leave it out only to relist a zip already in packs/")
    ap.add_argument("--set", help="the set's own list for vehicles not listed yet (assets/vehicle-lists/SET.txt)")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    slugs = a.slugs or sorted(d for d in os.listdir(a.packs) if os.path.isdir(os.path.join(a.packs, d)))
    lines = {}
    for slug in slugs:
        name, sha, size = make_zip(os.path.join(a.packs, slug), slug, a.out)
        lines[slug] = f"{name} {sha} {size}" + (f" release:{a.release}" if a.release else "")
        print(lines[slug])
    if a.write_list:
        write_lists(lines, a.set)

if __name__ == "__main__":
    main()
