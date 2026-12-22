"""Builds every badge into assets/cars/badges (committed, so a fresh clone needs none of this).

  python3 tools/badges/build.py [--out assets/cars/badges] [--only slug,slug] [--groups car,work]

Writes one pack per make, <make>.badges (format in mesh.py), holding:
  badge-<era>              nose and tail badge for each era the make was on sale
  cap-<era>                round wheel centre cap / steering-wheel horn button
  word-<year>-<model>      model lettering (tools/badges/models.py)

Needs: pip install shapely fonttools mapbox_earcut, and the fonts (tools/badges/get_fonts.py).
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import badge as B  # noqa: E402
import makes as M  # noqa: E402
import mesh  # noqa: E402
from models import MODELS  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))


def slugify(t):
    return re.sub(r'[^a-z0-9]+', '-', t.lower()).strip('-')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=os.path.join(REPO, 'assets', 'cars', 'badges'))
    ap.add_argument('--only', default='')
    ap.add_argument('--groups', default='car,work')
    a = ap.parse_args()
    only = [s for s in a.only.split(',') if s]
    groups = a.groups.split(',')
    os.makedirs(a.out, exist_ok=True)
    total = 0
    for m in M.MAKES.values():
        if m.group not in groups or (only and m.slug not in only):
            continue
        meshes = []
        for y in m.eras():
            era = B.era_of(max(y, m.founded))
            bd = m.badge(y)
            meshes.append(('badge-' + era, mesh.build(bd)[0]))
            meshes.append(('cap-' + era, mesh.build(B.cap(bd, max(y, m.founded), m.metal))[0]))
        for year, text in MODELS.get(m.slug, []):
            w = B.word(m.wordmark(text, year), year)
            meshes.append(('word-%d-%s' % (year, text), mesh.build(w, tolerance=0.0015, steps=1)[0]))
        f = os.path.join(a.out, m.slug + '.badges')
        mesh.write_pack(f, meshes)
        total += os.path.getsize(f)
        print('%-16s %3d meshes %6.0f KB' % (m.slug, len(meshes), os.path.getsize(f) / 1e3))
    print('%.1f MB' % (total / 1e6))


if __name__ == '__main__':
    main()
