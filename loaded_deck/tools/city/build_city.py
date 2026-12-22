"""Turns the OpenStreetMap extract of central Tokyo into the game's city file.

  python build_city.py osm.json ../../assets/city/tokyo.bin [--picture map.png]

osm.json is the Overpass answer to query.txt. Needs shapely 2.1+ and numpy.
Map data (c) OpenStreetMap contributors, ODbL 1.0; the file made from it is under
the ODbL too.

What is kept is the ground plan: streets, water, parks, railways. No building comes
from the map: the blocks are cut into lots here and given 1964 heights (nothing over
31 m, the legal limit until 1963).

File (little endian): "TKY1", then sections, each a 4-letter tag, uint32 count, data.
  GRND per chunk: int16 cx, cz; uint8 kind; uint32 floats n; n float32 (triangles, x z)
  EDGE float32 x0 z0 x1 z1 (land on the left); uint8 kind (0 kerb, 1 quay, 2 bridge side)
  LOTS uint8 district, kind; float32 height; uint8 points; per point float32 x z,
       float32 width of the road the edge from this point faces (0 none)
  ROAD uint8 class, flags (1 one way, 2 tram, 4 bridge); float32 width; uint8 name length,
       name (utf-8); uint16 points; float32 x z ...
  HIGH uint8 kind (0 expressway, 1 railway); float32 width; uint16 points; float32 x z ...
"""
import argparse, collections, json, math, random, struct
import numpy as np
import shapely
from shapely import STRtree
from shapely.geometry import LineString, MultiPolygon, Point, Polygon, box
from shapely.ops import polygonize, unary_union

LAT0, LON0 = 35.67155, 139.76503
KX, KZ = 111319.49 * math.cos(math.radians(LAT0)), 110950.0
CHUNK = 128.0
BOX = (-2300.0, -900.0, 1950.0, 2500.0)

ap = argparse.ArgumentParser()
ap.add_argument("osm")
ap.add_argument("out")
ap.add_argument("--picture")
a = ap.parse_args()
rng = random.Random(1964)
els = json.load(open(a.osm, encoding="utf-8"))["elements"]
world = box(*BOX)


def P(g):
    return ((g["lon"] - LON0) * KX, (LAT0 - g["lat"]) * KZ)


def line(e):
    return [P(g) for g in e["geometry"] if g]


def polys(g):
    if g.is_empty:
        return []
    if g.geom_type == "Polygon":
        return [g]
    return [p for q in getattr(g, "geoms", []) for p in polys(q)]


def rings(rel):
    out = []
    for role in ("outer", "inner"):
        ls = [LineString([P(g) for g in m["geometry"]]) for m in rel["members"] if m.get("role") == role and len(m.get("geometry", [])) > 1]
        out.append(unary_union(list(polygonize(unary_union(ls)))) if ls else Polygon())
    return out[0].difference(out[1])


def tag(e, k):
    return e.get("tags", {}).get(k, "")


# --- Water ---
water, parks, coast = [], [], []
for e in els:
    if e["type"] == "way" and len(e.get("geometry", [])) < 2:
        continue
    if tag(e, "natural") == "coastline":
        coast.append(line(e))
    elif tag(e, "natural") == "water":
        g = rings(e) if e["type"] == "relation" else Polygon(line(e)) if len(e["geometry"]) > 3 else Polygon()
        water.append(shapely.make_valid(g))
    elif tag(e, "leisure") in ("park", "garden"):
        g = rings(e) if e["type"] == "relation" else Polygon(line(e)) if len(e["geometry"]) > 3 else Polygon()
        parks.append(shapely.make_valid(g))
faces = list(polygonize(unary_union([LineString(c) for c in coast] + [world.exterior])))
sea = []
for f in faces:
    votes = 0
    pf = shapely.prepared.prep(f)
    for c in coast:
        for (x0, z0), (x1, z1) in zip(c, c[1:]):
            l = math.hypot(x1 - x0, z1 - z0)
            if l < 1:
                continue
            # The sea is on the right of a coastline; z runs south, so right of (dx, dz) is (-dz, dx).
            mx, mz, nx, nz = (x0 + x1) / 2, (z0 + z1) / 2, -(z1 - z0) / l, (x1 - x0) / l
            votes += pf.contains(Point(mx + nx * .5, mz + nz * .5)) - pf.contains(Point(mx - nx * .5, mz - nz * .5))
    if votes > 0:
        sea.append(f)
allwater = unary_union(water + sea).intersection(world).buffer(0)
allwater = unary_union([p for p in polys(allwater) if p.area > 60])
park = unary_union(parks).intersection(world).difference(allwater).buffer(0)

# --- Roads ---
CLASS = {"trunk": 0, "primary": 1, "secondary": 2, "tertiary": 3, "unclassified": 4, "residential": 5, "living_street": 5, "pedestrian": 6}
FULL = [18, 17, 14, 9.5, 6.5, 5.0, 5.0]  # metres between kerbs, two-way
HALF = [9.5, 9.0, 7.5, 6.5, 5.0, 4.0, 5.0]  # one way
NEWER = ("環状2号", "環二", "環状二号", "マッカーサー", "築地大橋", "黎明", "豊洲大橋", "レインボー")
TRAMS = ("中央通り", "晴海通り", "昭和通り", "外堀通り", "桜田通り", "日比谷通り")
roads = []
for e in els:
    h = tag(e, "highway")
    if e["type"] != "way" or h not in CLASS or tag(e, "tunnel") or tag(e, "area") == "yes" or tag(e, "indoor"):
        continue
    name = tag(e, "name")
    if any(n in name for n in NEWER) or (h == "pedestrian" and tag(e, "layer") not in ("", "0")):
        continue
    if tag(e, "layer") and tag(e, "layer").lstrip("-").isdigit() and int(tag(e, "layer")) < 0:
        continue
    c, one = CLASS[h], tag(e, "oneway") == "yes"
    w = (HALF if one else FULL)[c]
    lanes = tag(e, "lanes")
    if lanes.isdigit():
        w = max(4.0, min(24.0, int(lanes) * 3.2 + (1.0 if c < 4 else 0.0)))
    g = LineString(line(e)).intersection(world)
    for part in [g] if g.geom_type == "LineString" else getattr(g, "geoms", []):
        if part.geom_type == "LineString" and part.length > 3:
            roads.append(dict(c=c, one=one, w=w, name=name, tram=any(t in name for t in TRAMS) and c < 4,
                              bridge=tag(e, "bridge") not in ("", "no"), g=part))
asphalt = unary_union([r["g"].buffer(r["w"] / 2, join_style="round", quad_segs=4) for r in roads])
asphalt = asphalt.buffer(1.2, join_style="mitre").buffer(-1.2, join_style="mitre").intersection(world)  # closes slivers between lanes
wide = unary_union([r["g"].buffer(r["w"] / 2) for r in roads if r["w"] >= 9 or r["c"] < 4])

# --- Raised lines: the expressways of 1959-64 and the railway ---
high = []
for e in els:
    if e["type"] != "way":
        continue
    name = tag(e, "name")
    if tag(e, "highway") in ("motorway", "motorway_link"):
        old = "都心環状" in name or "1号羽田" in name or "東京高速" in name or "KK" in name
        lay = tag(e, "layer")
        if not old or (lay.lstrip("-").isdigit() and int(lay) < 0) or tag(e, "tunnel"):
            continue
        kind, w = 0, 7.5
    elif tag(e, "railway") == "rail" and not tag(e, "tunnel") and tag(e, "layer") in ("1", "2"):
        kind, w = 1, 4.2
    else:
        continue
    g = LineString(line(e)).intersection(world)
    for part in [g] if g.geom_type == "LineString" else getattr(g, "geoms", []):
        if part.geom_type == "LineString" and part.length > 4:
            high.append((kind, w, part))
raised = unary_union([g.buffer(w / 2 + 1.5) for _, w, g in high])

# --- Land, blocks, lots ---
land = world.difference(allwater).buffer(0)
blocks = [p for p in polys(land.difference(asphalt)) if p.area > 6]
TOWER = Point((139.74543 - LON0) * KX, (LAT0 - 35.65858) * KZ)
keep = unary_union([allwater.buffer(3.0), park, raised, TOWER.buffer(75), wide.buffer(3.4), asphalt.buffer(0.7)])


def ll(lat, lon):
    return ((lon - LON0) * KX, (LAT0 - lat) * KZ)


# Districts: 0 Ginza, 1 Yurakucho/Marunouchi offices, 2 Shimbashi, 3 Tsukiji, 4 Shiba, 5 docks, 6 the rest
AREAS = [
    (0, [ll(35.6752, 139.7640), ll(35.6757, 139.7690), ll(35.6737, 139.7715), ll(35.6668, 139.7650), ll(35.6672, 139.7605), ll(35.6733, 139.7628)]),
    (1, [ll(35.6810, 139.7580), ll(35.6810, 139.7680), ll(35.6757, 139.7690), ll(35.6752, 139.7640), ll(35.6733, 139.7628), ll(35.6690, 139.7590), ll(35.6700, 139.7500), ll(35.6810, 139.7500)]),
    (2, [ll(35.6700, 139.7500), ll(35.6690, 139.7590), ll(35.6672, 139.7605), ll(35.6640, 139.7600), ll(35.6630, 139.7500)]),
    (3, [ll(35.6737, 139.7715), ll(35.6757, 139.7780), ll(35.6680, 139.7790), ll(35.6605, 139.7720), ll(35.6668, 139.7650)]),
    (5, [ll(35.6605, 139.7720), ll(35.6680, 139.7790), ll(35.6680, 139.7900), ll(35.6480, 139.7900), ll(35.6480, 139.7570), ll(35.6600, 139.7590)]),
    (4, [ll(35.6630, 139.7500), ll(35.6640, 139.7600), ll(35.6600, 139.7590), ll(35.6480, 139.7570), ll(35.6480, 139.7300), ll(35.6630, 139.7300)]),
]
AREAS = [(d, shapely.prepared.prep(Polygon(p))) for d, p in AREAS]


def district(pt):
    for d, p in AREAS:
        if p.contains(pt):
            return d
    return 6


#            lot area   frontage
SIZE = {0: (170, 9), 1: (900, 24), 2: (110, 7), 3: (130, 8), 4: (190, 10), 5: (1500, 28), 6: (240, 11)}
roadtree = STRtree([r["g"] for r in roads])


def cut(poly, target, out, depth=0):
    if poly.area < target * rng.uniform(0.75, 1.9) or depth > 12:
        out.append(poly)
        return
    r = poly.minimum_rotated_rectangle
    if r.geom_type != "Polygon":
        return
    c = list(r.exterior.coords)[:4]
    e0, e1 = math.dist(c[0], c[1]), math.dist(c[1], c[2])
    if e0 < e1:
        c = c[1:] + c[:1]
    t = rng.uniform(0.40, 0.60)
    m0 = (c[0][0] + (c[1][0] - c[0][0]) * t, c[0][1] + (c[1][1] - c[0][1]) * t)
    m1 = (c[3][0] + (c[2][0] - c[3][0]) * t, c[3][1] + (c[2][1] - c[3][1]) * t)
    d = (m1[0] - m0[0], m1[1] - m0[1])
    l = LineString([(m0[0] - d[0], m0[1] - d[1]), (m1[0] + d[0], m1[1] + d[1])])
    for p in polys(shapely.ops.split(poly, l)):
        cut(p, target, out, depth + 1)


lots = []
for b in blocks:
    for core in polys(b.difference(keep).buffer(-1.0, join_style="mitre").buffer(1.0, join_style="mitre")):
        if core.area < 25:
            continue
        d = district(core.representative_point())
        parts = []
        cut(core.simplify(0.4), SIZE[d][0], parts)
        for p in parts:
            p = shapely.geometry.polygon.orient(p.simplify(0.5).buffer(-rng.choice([0.02, 0.02, 0.35]), join_style="mitre"), -1.0) if p.area > 20 else None
            if p is None or p.geom_type != "Polygon" or p.is_empty or len(p.exterior.coords) > 25:
                continue
            if p.area < 18 or p.area / max(p.length, 1) < 1.1:
                continue
            pts = list(p.exterior.coords)[:-1]
            faces = []
            best = 0.0
            for (x0, z0), (x1, z1) in zip(pts, pts[1:] + pts[:1]):
                l = math.hypot(x1 - x0, z1 - z0)
                w = 0.0
                if l > 1.5:
                    m = Point((x0 + x1) / 2, (z0 + z1) / 2)
                    for i in roadtree.query(m.buffer(20)):
                        r = roads[int(i)]
                        if r["g"].distance(m) < r["w"] / 2 + 5.0:
                            q = r["g"].interpolate(r["g"].project(m))
                            # The road must be on this edge's outer side: lots run clockwise in (x, z), so left of the edge.
                            if (q.x - m.x) * -(z1 - z0) / l + (q.y - m.y) * (x1 - x0) / l > 0.5:
                                w = max(w, r["w"] if not r["one"] else r["w"] * 1.7)
                faces.append(w)
                best = max(best, w)
            u = rng.random()
            narrow = p.area < 45
            if d == 0:
                h = rng.uniform(20, 31) if best > 12 else rng.uniform(10, 24) if best > 6 else rng.uniform(6, 14)
            elif d == 1:
                h = 31.0 if u < .55 else rng.uniform(22, 31)
            elif d == 2:
                h = rng.uniform(14, 28) if best > 12 else rng.uniform(6, 16)
            elif d == 3:
                h = rng.uniform(9, 18) if best > 12 else rng.uniform(5.5, 9)
            elif d == 5:
                h = rng.uniform(7, 14)
            elif d == 4:
                h = rng.uniform(8, 18) if best > 12 else rng.uniform(5.5, 8)
            else:
                h = rng.uniform(12, 25) if best > 12 else rng.uniform(5.5, 11)
            if narrow:
                h = min(h, 13)
            # 0 concrete / tile, 1 timber house or shop, 2 warehouse
            kind = 2 if d == 5 and p.area > 500 else 1 if h < 8.6 else 0
            lots.append((d, kind, min(h, 31.0), pts, faces))

# --- Write ---
chunks = collections.defaultdict(list)


def ground(geom, kind):
    for p in polys(geom):
        x0, z0, x1, z1 = p.bounds
        for cx in range(math.floor(x0 / CHUNK), math.floor(x1 / CHUNK) + 1):
            for cz in range(math.floor(z0 / CHUNK), math.floor(z1 / CHUNK) + 1):
                q = p.intersection(box(cx * CHUNK, cz * CHUNK, (cx + 1) * CHUNK, (cz + 1) * CHUNK))
                for r in polys(q):
                    if r.area < 0.05:
                        continue
                    for t in shapely.constrained_delaunay_triangles(r).geoms:
                        c = shapely.geometry.polygon.orient(t, 1.0).exterior.coords
                        chunks[(cx, cz, kind)] += [v for xy in c[:3] for v in xy]


blockland = unary_union(blocks)
ground(asphalt, 0)
ground(blockland.difference(park), 1)
ground(park.intersection(blockland), 2)
edges = []


def edge_rings(geom, kindof):
    for p in polys(geom):
        p = shapely.geometry.polygon.orient(p.simplify(0.05), 1.0)
        for ring in [p.exterior, *p.interiors]:
            c = list(ring.coords)
            for (x0, z0), (x1, z1) in zip(c, c[1:]):
                if math.hypot(x1 - x0, z1 - z0) < 0.05:
                    continue
                k = kindof((x0 + x1) / 2, (z0 + z1) / 2)
                if k is not None:
                    edges.append((x0, z0, x1, z1, k))


pa, pl, inner = shapely.prepared.prep(asphalt.buffer(0.08)), shapely.prepared.prep(land.buffer(0.3)), shapely.prepared.prep(world.buffer(-0.5))
edge_rings(blockland, lambda x, z: 0 if pa.contains(Point(x, z)) and inner.contains(Point(x, z)) else None)
dry = land.union(asphalt)
edge_rings(dry, lambda x, z: None if not inner.contains(Point(x, z)) else 1 if pl.contains(Point(x, z)) else 2)

out = bytearray(b"TKY1")


def section(name, n):
    out.extend(name)
    out.extend(struct.pack("<I", n))


section(b"GRND", len(chunks))
for (cx, cz, k), f in sorted(chunks.items()):
    out += struct.pack("<hhBI", cx, cz, k, len(f)) + np.asarray(f, "<f4").tobytes()
section(b"EDGE", len(edges))
for e in edges:
    out += struct.pack("<ffffB", *e)
section(b"LOTS", len(lots))
for d, k, h, pts, faces in lots:
    out += struct.pack("<BBfB", d, k, h, len(pts))
    for (x, z), w in zip(pts, faces):
        out += struct.pack("<fff", x, z, w)
section(b"ROAD", len(roads))
for r in roads:
    n = r["name"].encode()[:250]
    c = list(r["g"].simplify(0.15).coords)
    out += struct.pack("<BBfB", r["c"], r["one"] + 2 * r["tram"] + 4 * r["bridge"], r["w"], len(n)) + n + struct.pack("<H", len(c))
    for x, z in c:
        out += struct.pack("<ff", x, z)
section(b"HIGH", len(high))
for k, w, g in high:
    c = list(g.coords)
    out += struct.pack("<BfH", k, w, len(c))
    for x, z in c:
        out += struct.pack("<ff", x, z)
open(a.out, "wb").write(out)
tri = sum(len(f) // 6 for f in chunks.values())
print(f"{len(roads)} roads, {len(blocks)} blocks, {len(lots)} lots, {len(high)} raised pieces, {tri} ground triangles, {len(edges)} edges, {len(out)/1e6:.1f} MB")
print("lots by district", collections.Counter(l[0] for l in lots), "facing a road", sum(any(l[4]) for l in lots))
print(f"land {land.area/1e6:.2f} km2, water {allwater.area/1e6:.2f} km2")

if a.picture:
    from PIL import Image, ImageDraw

    S = 0.5
    im = Image.new("RGB", (int((BOX[2] - BOX[0]) * S), int((BOX[3] - BOX[1]) * S)), (30, 60, 90))
    dr = ImageDraw.Draw(im)
    to = lambda c: [((x - BOX[0]) * S, (z - BOX[1]) * S) for x, z in c]
    for g, col in ((blockland, (150, 145, 135)), (park, (60, 110, 60)), (asphalt, (50, 50, 55))):
        for p in polys(g):
            dr.polygon(to(p.exterior.coords), fill=col)
            for i in p.interiors:
                if g is asphalt:
                    q = Polygon(i).representative_point()
                    dr.polygon(to(i.coords), fill=(60, 110, 60) if park.contains(q) else (150, 145, 135) if land.contains(q) else (30, 60, 90))
    PAL = [(230, 90, 130), (120, 130, 200), (230, 170, 70), (90, 200, 190), (180, 200, 120), (170, 130, 100), (190, 190, 190)]
    for d, k, h, pts, faces in lots:
        dr.polygon(to(pts), fill=tuple(int(c * (.5 + h / 62)) for c in PAL[d]))
    for k, w, g in high:
        dr.line(to(g.coords), fill=(255, 230, 0) if k == 0 else (0, 0, 0), width=3)
    dr.ellipse([(TOWER.x - BOX[0]) * S - 8, (TOWER.y - BOX[1]) * S - 8, (TOWER.x - BOX[0]) * S + 8, (TOWER.y - BOX[1]) * S + 8], fill=(255, 60, 0))
    dr.ellipse([-BOX[0] * S - 5, -BOX[1] * S - 5, -BOX[0] * S + 5, -BOX[1] * S + 5], fill=(255, 255, 255))
    im.save(a.picture)
