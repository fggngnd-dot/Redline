#!/usr/bin/env python3
"""Adds a furniture hand-over to the wiki's furniture catalogue.

The wiki's Furniture pages are built from tools/wiki/furniture.json and the
small pictures in docs/screenshots/furniture/. The models themselves live in
the private Redline-Furniture repository; only facts and pictures come here.

  python3 tools/wiki/import_furniture.py seating  FOLDER   # .../furniture/seating (README.md table)
  python3 tools/wiki/import_furniture.py bedroom  FOLDER   # .../bedroom_furniture (README.txt + bedroom/<piece>/)

Running it again replaces the pieces of that room (or adds new ones) and
writes the PROVENANCE.txt lines for the pictures. Needs Pillow.
Only our own Blender/bpy renders may be imported (docs/screenshots/PROVENANCE.txt).
"""
import datetime
import hashlib
import json
import os
import re
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
ROSTER = os.path.join(HERE, 'furniture.json')
PICS = os.path.join(REPO, 'docs', 'screenshots', 'furniture')
PROVENANCE = os.path.join(REPO, 'docs', 'screenshots', 'PROVENANCE.txt')
THUMB = 360

SEAT_GROUPS = [('Sofas', r'sofa|couch|loveseat|sectional|settee|daybed|chaise|futon|pit\b'), ('Benches', r'bench|pew'),
               ('Stools', r'stool'), ('Ottomans, poufs and bean bags', r'ottoman|pouf|bean bag|footstool'),
               ('Armchairs and loungers', r'armchair|recliner|lounge|wingback|club|rocker|rocking|egg|papasan|hanging|swing|adirondack'),
               ('Chairs', r'')]
BED_GROUPS = [('Beds', ('bed', 'headboard')), ('Wardrobes and clothes rails', ('wardrobe', 'armoire', 'rail')),
              ('Dressers and chests of drawers', ('dresser',)), ('Nightstands', ('nightstand',)),
              ('Vanities and desks', ('vanity', 'desk')), ('Mirrors', ('mirror',)),
              ('Chests and trunks', ('chest', 'toychest')), ('Seats', ('bench', 'stool', 'chair')),
              ('Travel', ('rack', 'suitcase'))]


def parts(path):
    """Moving parts (hinged and sliding pieces, not wheels) and colour count from a .parts.txt."""
    moving, variants, seats, price = [], 0, 0, None
    if os.path.exists(path):
        for line in open(path, encoding='utf-8'):
            w = line.split()
            if not w:
                continue
            if w[0] in ('hinge', 'slide') and len(w) > 1 and not w[1].startswith(('wheel', 'caster', 'castor')):
                moving.append(w[1])
            elif w[0] == 'variant':
                variants += 1
            elif w[0] == 'seat':
                seats += 1
            elif w[0] == 'price' and len(w) > 1:
                price = int(float(w[1]))
    return moving, variants, seats, price


def nice_part(name):
    name = re.sub(r'_(\d+|[lrm]|LOD\d)$', '', name, flags=re.I)
    name = re.sub(r'_(\d+|[lr])$', '', name, flags=re.I)
    return name.replace('_', ' ')


def describe_moving(names):
    count = {}
    for n in names:
        k = nice_part(n)
        count[k] = count.get(k, 0) + 1
    return ', '.join(f'{v} {k}s' if v > 1 and not k.endswith('s') else (f'{v} {k}' if v > 1 else k)
                     for k, v in sorted(count.items()))


def thumb(src, key):
    os.makedirs(PICS, exist_ok=True)
    im = Image.open(src).convert('RGB')
    im.thumbnail((THUMB, THUMB))
    dst = os.path.join(PICS, key + '.jpg')
    im.save(dst, 'JPEG', quality=82)  # a fresh file: no metadata carried over
    return dst


def seating(folder):
    table = open(os.path.join(folder, 'README.md'), encoding='utf-8').read()
    out = []
    for row in table.splitlines():
        cells = [c.strip() for c in row.strip().strip('|').split('|')]
        if len(cells) < 9 or not cells[1].startswith('`'):
            continue
        name, key = cells[0], cells[1].strip('`')
        w, d, h = (float(x) for x in re.findall(r'[\d.]+', cells[3])[:3])
        moving, n_var, _, _ = parts(os.path.join(folder, key, key + '.parts.txt'))
        meta = json.load(open(os.path.join(folder, key, key + '.json'), encoding='utf-8'))
        group = next(g for g, rx in SEAT_GROUPS if re.search(rx, name.lower()))
        out.append({'key': key, 'name': name, 'room': 'Seating', 'group': group,
                    'price': int(cells[2].strip('$').replace(',', '')), 'size_m': [w, d, h],
                    'seats': int(cells[5]), 'moving': describe_moving(moving),
                    'colours': int(cells[7]) + 1, 'mass_kg': meta.get('mass_kg'),
                    'design': meta.get('modelled_from', ''),
                    'picture': os.path.join(folder, key, key + '_picture.jpg')})
    return out


def bedroom(folder):
    names = {}
    for line in open(os.path.join(folder, 'README.txt'), encoding='utf-8'):
        m = re.match(r'^([a-z0-9_]+)\s{2,}(.+?)(?:\s{2,}\(more colors: (.*)\))?\s*$', line)
        if m:
            names[m.group(1)] = m.group(2).strip()
    out = []
    for key in sorted(os.listdir(os.path.join(folder, 'bedroom'))):
        base = os.path.join(folder, 'bedroom', key)
        meta_path = os.path.join(base, key + '.json')
        if not os.path.exists(meta_path):
            continue
        meta = json.load(open(meta_path, encoding='utf-8'))
        moving, n_var, seats, price = parts(os.path.join(base, key + '.parts.txt'))
        s = meta['size_m']
        prefix = key.split('_')[0]
        group = next((g for g, pre in BED_GROUPS if prefix in pre), 'Other')
        out.append({'key': key, 'name': names.get(key, key.replace('_', ' ').capitalize()), 'room': 'Bedroom',
                    'group': group, 'price': price, 'size_m': [s['width'], s['depth'], s['height']],
                    'seats': seats, 'moving': describe_moving(moving), 'colours': n_var + 1,
                    'style': meta.get('style', ''),
                    'design': re.sub(r'^own design;?\s*', '', meta.get('modelled_from', '')),
                    'picture': os.path.join(base, 'pictures', 'hero.jpg')})
    return out


def main(argv):
    if len(argv) != 3 or argv[1] not in ('seating', 'bedroom'):
        print(__doc__)
        return 2
    pieces = (seating if argv[1] == 'seating' else bedroom)(argv[2])
    roster = json.load(open(ROSTER, encoding='utf-8')) if os.path.exists(ROSTER) else {'pieces': []}
    keys = {p['key'] for p in pieces}
    roster['pieces'] = [p for p in roster['pieces'] if p['key'] not in keys]
    prov = open(PROVENANCE, encoding='utf-8').read().splitlines()
    today = datetime.date.today().isoformat()
    for p in pieces:
        dst = thumb(p.pop('picture'), p['key'])
        rel = 'furniture/' + os.path.basename(dst)
        digest = hashlib.sha256(open(dst, 'rb').read()).hexdigest()
        prov = [l for l in prov if not l.startswith(rel + ' |')]
        prov.append(f'{rel} | {digest} | Render of our own Blender/bpy furniture model ({p["room"].lower()}), '
                    f'downscaled for the wiki ({today})')
        roster['pieces'].append(p)
    roster['pieces'].sort(key=lambda p: (p['room'], p['group'], p['name']))
    with open(ROSTER, 'w', encoding='utf-8') as f:
        json.dump(roster, f, indent=1)
        f.write('\n')
    with open(PROVENANCE, 'w', encoding='utf-8') as f:
        f.write('\n'.join(prov) + '\n')
    print(f'{len(pieces)} {argv[1]} pieces in {os.path.relpath(ROSTER, REPO)}')
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
