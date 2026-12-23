#!/usr/bin/env python3
"""Zips handed-over vehicles for Redline-Vehicles, one zip a vehicle, and writes their lines in
assets/vehicles.txt (read by cmake/VehiclePacks.cmake).

    python3 tools/vehicles/make_packs.py PACKS_DIR --out ZIP_DIR [--slugs a b ...] [--write-list]

PACKS_DIR holds one folder a vehicle, <slug>/, with the files the game reads from assets/cars/<slug>/
(<slug>.carpack, <slug>.near.carpack, <slug>.parts: tools/cars/newset/convert.py or heavy.py). Each zip
holds vehicles/<slug>/... and is named vehicle-<slug>-<first 8 of its sha256>.zip. The zips are the same
bytes every time for the same files (fixed dates and order), so an unchanged vehicle keeps its name and a
rebuilt one gets a new name: upload the new zip next to the old one, never over it.

With --write-list, assets/vehicles.txt gets the lines: a vehicle already listed takes its new line in
place, a new one is added. Commit the new zips to packs/ in Redline-Vehicles (and its GAME-PACKS.md) and push
them before pushing the list; never replace a zip that is already there.
"""
import argparse
import hashlib
import os
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, "..", "..", "assets", "vehicles.txt")
HEADER = """# The handed-over vehicles in private storage (fggngnd-dot/Redline-Vehicles, folder packs/):
# <file> <sha256> <bytes>, one vehicle a line. Fetched by cmake/VehiclePacks.cmake into
# bin/assets/vehicles/<slug>/; written by tools/vehicles/make_packs.py. Only this list is public.
"""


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
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    slugs = a.slugs or sorted(d for d in os.listdir(a.packs) if os.path.isdir(os.path.join(a.packs, d)))
    lines = {}
    for slug in slugs:
        name, sha, size = make_zip(os.path.join(a.packs, slug), slug, a.out)
        lines[slug] = f"{name} {sha} {size}"
        print(lines[slug])
    if a.write_list:
        old = {}
        if os.path.exists(LIST):
            for line in open(LIST):
                if line.strip() and not line.startswith("#"):
                    slug = line.split()[0][len("vehicle-"):].rsplit("-", 1)[0]
                    old[slug] = line.strip()
        old.update(lines)
        with open(LIST, "w") as f:
            f.write(HEADER)
            for slug in sorted(old):
                f.write(old[slug] + "\n")
        print(f"{len(old)} vehicles in {os.path.relpath(LIST)}", file=sys.stderr)


if __name__ == "__main__":
    main()
