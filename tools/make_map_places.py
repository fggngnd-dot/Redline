#!/usr/bin/env python3
"""Turns the Shy Town map draft (the "Kaskaw and Shy Town map" artifact, kept in
the project files as redline/mile-city/index.html) into game/src/map/MapPlaceData.cpp:
every place on the draft with its category, type, name, note, rob tier, car
slots, district and position in map units.

Places the draft gives no position are spread over their district exactly the
way the draft's own page does it (same random numbers), so the game's map
matches the artifact.

    python3 tools/make_map_places.py path/to/index.html game/src/map/MapPlaceData.cpp
"""
import json
import math
import re
import sys


def parse_d(src):
    i = src.index('const D=[') + len('const D=')
    # Walk the array literal: objects of key:value pairs.
    j = i + 1
    out = []
    n = len(src)

    def skip_ws(k):
        while k < n and src[k] in ' \n\r\t,':
            k += 1
        return k

    def read_value(k):
        c = src[k]
        if c in '\'"':
            q = c
            k += 1
            buf = []
            while src[k] != q:
                if src[k] == '\\':
                    buf.append(src[k + 1])
                    k += 2
                    continue
                buf.append(src[k])
                k += 1
            return ''.join(buf), k + 1
        if c == '`':
            e = src.index('`', k + 1)
            return src[k + 1:e], e + 1
        if c == '[':
            depth = 0
            e = k
            while True:
                if src[e] == '[':
                    depth += 1
                elif src[e] == ']':
                    depth -= 1
                    if depth == 0:
                        break
                e += 1
            return json.loads(src[k:e + 1]), e + 1
        m = re.match(r'[-\w.]+', src[k:])
        tok = m.group(0)
        val = {'true': True, 'false': False}.get(tok)
        if val is None:
            val = float(tok)
        return val, k + len(tok)

    while True:
        j = skip_ws(j)
        if src[j] == ']':
            break
        assert src[j] == '{', src[j:j + 40]
        j += 1
        obj = {}
        while True:
            j = skip_ws(j)
            if src[j] == '}':
                j += 1
                break
            m = re.match(r'(\w+):', src[j:])
            key = m.group(1)
            j += len(m.group(0))
            obj[key], j = read_value(j)
        out.append(obj)
    return out


M32 = 0xFFFFFFFF


def to_i32(x):
    x &= M32
    return x - (1 << 32) if x & 0x80000000 else x


def imul(a, b):
    return to_i32((a & M32) * (b & M32))


def rng(seed):
    s = [to_i32(seed)]

    def nxt():
        s[0] = to_i32(s[0] + 0x6D2B79F5)
        v = s[0]
        t = imul(v ^ ((v & M32) >> 15), 1 | v)
        t = to_i32(to_i32(t + imul(t ^ ((t & M32) >> 7), 61 | t)) ^ t)
        return ((t ^ ((t & M32) >> 14)) & M32) / 4294967296.0
    return nxt


SH = [[720, 0], [735, 120], [760, 260], [790, 400], [808, 500], [805, 560], [810, 700], [830, 820], [860, 950],
      [890, 1080], [930, 1180], [1000, 1240]]


def shore_x(y):
    if y >= 1240:
        return 2000
    for k in range(1, len(SH)):
        a, b = SH[k - 1], SH[k]
        if y <= b[1]:
            return a[0] + (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1])
    return 2000


RIV = [[[805, 560], [562, 560], [548, 500], [540, 450], [500, 360], [450, 250], [420, 120], [400, -50]],
       [[562, 560], [562, 740], [540, 800], [500, 850], [420, 880], [300, 950], [180, 1000], [-50, 1045]],
       [[975, 1228], [850, 1290], [720, 1330], [600, 1420]]]


def pip(x, y, p):
    c = False
    j = len(p) - 1
    for i in range(len(p)):
        xi, yi = p[i]
        xj, yj = p[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            c = not c
        j = i
    return c


def dseg(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0, min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def near_river(x, y):
    return any(dseg(x, y, r[k - 1], r[k]) < 8 for r in RIV for k in range(1, len(r)))


def place_all(D):
    L = []
    for di, d in enumerate(D):
        xs = [p[0] for p in d['p']]
        ys = [p[1] for p in d['p']]
        bb = [min(xs), min(ys), max(xs), max(ys)]
        if not d.get('water') and not d.get('rural'):
            bb[2] = min(bb[2], max(0, shore_x((bb[1] + bb[3]) / 2)))
        r = rng(di * 977 + 13)
        mine = []

        def ok(x, y):
            inside = pip(x, y, d['p'])
            side = x > shore_x(y) + 12 if d.get('water') else x < shore_x(y) - 12
            return inside and side and x > bb[0] + 5 and y > bb[1] + 5

        for line in d['t'].strip().split('\n'):
            parts = line.split('|')
            parts += [''] * (7 - len(parts))
            c, typ, name, note, rob, at, cp = parts[:7]
            if at:
                x, y = [float(v) for v in at.split(',')]
            else:
                best, bd = None, -1
                for _ in range(60):
                    px = bb[0] + r() * (bb[2] - bb[0])
                    py = bb[1] + r() * (bb[3] - bb[1])
                    if not ok(px, py) or near_river(px, py):
                        continue
                    md = min([99] + [math.hypot(m[0] - px, m[1] - py) for m in mine])
                    if md > bd:
                        bd, best = md, [px, py]
                    if md > 16:
                        break
                x, y = best or [(bb[0] + bb[2]) / 2, (bb[1] + bb[3]) / 2]
            mine.append([x, y])
            L.append(dict(c=c, type=typ, name=name, note=note, rob=int(float(rob or 0)), x=x, y=y,
                          cap=int(float(cp)) if cp else 0, district=di))
    return L


def ascii(s):
    # The HUD font has only ASCII letters: Biały Orzeł -> Bialy Orzel.
    import unicodedata
    s = s.replace('ł', 'l').replace('Ł', 'L').replace('’', "'").replace('–', '-').replace('—', '-')
    s = s.replace('é', 'e').replace('·', '-').replace('…', '...').replace('“', '"').replace('”', '"')
    s = unicodedata.normalize('NFKD', s).encode('ascii', 'ignore').decode('ascii')
    return s


def cstr(s):
    s = ascii(s)
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def main():
    src = open(sys.argv[1], encoding='utf-8').read()
    D = parse_d(src)
    L = place_all(D)
    cats = ['rob', 'shop', 'food', 'gas', 'garage', 'home', 'activity', 'landmark', 'store', 'impound', 'park', 'dive', 'aqua']
    out = ['// Generated by tools/make_map_places.py from the Shy Town map draft. Do not edit by hand:',
           '// change the draft and run the tool again.',
           '#include "map/MapPlaces.h"', '', 'namespace sandbox::map {', '',
           'const std::vector<DraftDistrict>& draftDistricts()', '{',
           '    static const std::vector<DraftDistrict> d = {']
    for d in D:
        out.append('        {%s, %s, %s, %s},' % (cstr(d['id']), cstr(d['n']),
                   'true' if d.get('rural') else 'false', 'true' if d.get('water') else 'false'))
    out += ['    };', '    return d;', '}', '',
            'const std::vector<DraftPlace>& draftPlaces()', '{',
            '    static const std::vector<DraftPlace> p = {']
    for l in L:
        out.append('        {PlaceCategory(%d), %s, %s, %s, %d, {%.1ff, %.1ff}, %d, %d},' % (
            cats.index(l['c']), cstr(l['type']), cstr(l['name']), cstr(l['note']), l['rob'], l['x'], l['y'],
            l['cap'], l['district']))
    out += ['    };', '    return p;', '}', '', '} // namespace sandbox::map', '']
    open(sys.argv[2], 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
    print(len(D), 'districts,', len(L), 'places')


if __name__ == '__main__':
    main()
