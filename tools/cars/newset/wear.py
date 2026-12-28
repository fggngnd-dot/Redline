"""Light wear and dirt on vvslov's working machines (vvslov 12-28: "yes absolutely" to light wear and dirt), baked
into the packs machine.py made, in place:

    python3 tools/cars/newset/wear.py PACK_DIR [PACK_DIR ...]

PACK_DIR holds <slug>.carpack, <slug>.near.carpack and <slug>.parts; the slug picks the machine's WEAR row. Each
pack is read back, worked over and written again (RLCARPK3, the layout convert.py writes); a pack that already
carries the wear (a `wear 1` line in the .parts) is left alone.

What it does, all of it procedural, and light (used, not abandoned; vvslov's colours and markings stay):
  - dust and dried mud on the unpainted parts low down (tracks, rollers, frames, tyres, steps), fading out up the
    machine, broken up by noise, and a little settled on what faces up. The paint keeps its colour: its dirt is the
    game's own road grime (the car shaders), whose mask (uv.y of the paint) is written here, low down and on the
    tools, and the game gives each machine its dirt and age (CarDesign::workDirt, workAge).
  - bare steel where the work rubs the paint off: the cutting edges of buckets and blades, forks, ripper teeth, a
    snowcat's grousers (the lowest band of each named piece in its rest pose), and the track shoes' ground faces.
  - grease, dark and glossy, round the pins the working gear turns on (each moving piece's pivot in the .parts).
  - steps and walkways scuffed: what faces up low down at the machine's sides is worn paler.
The game's own road grime on black rubber and bare metal is kept to below the dirt line (uv.y -0.7 above it).
The ice resurfacer and the 1934 fire engine are kept up (a trace only); the moon rover gets grey dust, not mud.
"""
import os
import struct
import sys
import zlib

import numpy as np

PLAIN, EMIT, PAINT, METAL, GLASS, LAMP = 0, 6, 11, 12, 13, 14

MUD = (0.30, 0.25, 0.19)       # dried mud, a site's brown
DUST = (0.46, 0.41, 0.34)      # road and site dust
FIELD = (0.27, 0.22, 0.15)     # field soil, darker
GREY = (0.50, 0.49, 0.47)      # the moon's grey regolith
SALT = (0.62, 0.62, 0.60)      # road salt and slush dried white-grey
STEEL = (0.56, 0.56, 0.54)     # steel worn bright

# Per machine: dust and mud (0..1), how high it reaches (m), its colour; bare steel on these pieces' lowest band
# (m) and on a crawler's shoes; grease at the pins; scuffed steps; the game's road grime on the paint (workDirt,
# 0..1) and age (0 kept, 1 lightly faded and chipped) live in NewSetCars.cpp's table of the same machines.
BASE = dict(dust=0.5, top=1.2, rgb=MUD, top_dust=0.25, steel=(), band=0.09, shoes=False, grease=0.7, scuff=0.45,
            paint_top=1.1, tools=())
WEAR = {
    # Building machines: site mud and dust, worn cutting edges.
    "grizzard-gx33": dict(steel=("bucket",), band=0.11, shoes=True, tools=("bucket",), top=1.3),
    "grizzard-ox": dict(steel=("blade", "ripper", "ripper_shank", "ripper_tooth"), band=0.10, shoes=True,
                        tools=("blade", "ripper"), top=1.3),
    "grizzard-l90": dict(steel=("bucket",), band=0.10, tools=("bucket",), top=1.4),
    "grizzard-colossus": dict(top=1.8, dust=0.6, rgb=DUST, tools=("bed",)),
    "grizzard-r12": dict(steel=("tyre_drum",), band=2.0, top=1.0, rgb=DUST),
    "grizzard-f50": dict(steel=("forks", "fork_L", "fork_R", "carriage"), band=0.06, top=0.8, dust=0.35, rgb=DUST),
    "grizzard-g14": dict(steel=("blade", "moldboard", "scarifier"), band=0.08, tools=("blade", "moldboard"), rgb=DUST),
    "grizzard-at60": dict(dust=0.35, top=1.0, rgb=DUST),
    "grizzard-b3": dict(steel=("bucket", "loader_bucket", "front_bucket"), band=0.09, tools=("bucket", "loader_bucket")),
    "grizzard-highlegs": dict(dust=0.3, top=1.0, rgb=DUST, grease=0.8),
    # The farm and the forest: field soil on the tyres and low down.
    "hartland-40": dict(dust=0.5, top=1.0, rgb=FIELD),
    "hartland-900": dict(dust=0.5, top=1.1, rgb=FIELD, steel=("drawbar", "lower_links", "front_arms"), band=0.05),
    "hartland-harvester": dict(dust=0.55, top=1.3, rgb=FIELD, steel=("header", "reel", "cutter"), band=0.06,
                               top_dust=0.45),
    "hartland-traction-8": dict(dust=0.35, top=0.9, rgb=FIELD, grease=0.9),
    "grizzard-timberjaw-8": dict(dust=0.55, top=1.3, rgb=FIELD, steel=("head", "saw", "feed_rollers"), band=0.08),
    # Kept up: a trace of road dust, grease where it belongs.
    "watchfire-firebreak-6x6": dict(dust=0.2, top=0.8, rgb=DUST, grease=0.4, scuff=0.25),
    "watchfire-imperial-1000": dict(dust=0.06, top=0.5, rgb=DUST, grease=0.25, scuff=0.15, top_dust=0.0),
    "boreas-glaze": dict(dust=0.06, top=0.4, rgb=SALT, grease=0.3, scuff=0.2, top_dust=0.0),
    "grizzard-skidder-t40": dict(dust=0.3, top=0.8, rgb=DUST, scuff=0.4),
    # Snow and the moon.
    "boreas-longnight": dict(dust=0.35, top=1.2, rgb=SALT, shoes=True, top_dust=0.1),
    "boreas-600": dict(dust=0.3, top=1.0, rgb=SALT, shoes=True, steel=("blade", "tiller"), band=0.08, top_dust=0.1),
    "boreas-coach": dict(dust=0.25, top=0.8, rgb=SALT, steel=("ski_L", "ski_R", "ski"), band=0.04),
    "boreas-ermine-850": dict(dust=0.2, top=0.5, rgb=SALT, steel=("ski_L", "ski_R"), band=0.03),
    "corvane-m-half": dict(dust=0.55, top=1.3, rgb=MUD, shoes=True),
    "corvane-duckling": dict(dust=0.45, top=0.9, rgb=MUD, top_dust=0.15),
    "selene-rover": dict(dust=0.65, top=1.3, rgb=GREY, top_dust=0.5, grease=0.15, scuff=0.2, paint_dust=0.35),
}


# --- the packs (RLCARPK3: tools/cars/newset/convert.py write_pack) ---

def _planes(a, kind):
    a = np.asarray(a).astype(kind)
    d = np.diff(a, prepend=np.zeros(1, a.dtype)).astype(kind)
    return d.view(np.uint8).reshape(-1, d.dtype.itemsize).T.tobytes()


def read_pack(path):
    """[(name, dict(Q, lo, ex, oct, C, M, U, T))]: points kept as their stored steps, normals as stored, so what
    isn't changed is written back exactly."""
    d = open(path, "rb").read()
    assert d[:8] == b"RLCARPK3", path
    at, out = 12, []
    for _ in range(struct.unpack_from("<I", d, 8)[0]):
        n, = struct.unpack_from("<I", d, at)
        name = d[at + 4:at + 4 + n].decode()
        at += 4 + n
        nv, ni = struct.unpack_from("<II", d, at)
        lo, ex = np.frombuffer(d, "<f4", 3, at + 8).copy(), np.frombuffer(d, "<f4", 3, at + 20).copy()
        z, = struct.unpack_from("<I", d, at + 32)
        raw = np.frombuffer(zlib.decompress(d[at + 36:at + 36 + z]), np.uint8)
        at += 36 + z
        p = 0

        def take(cnt, kind):
            nonlocal p
            s = np.dtype(kind).itemsize
            a = raw[p:p + cnt * s].reshape(s, cnt).T.copy().view(kind).ravel()
            p += cnt * s
            return np.cumsum(a, dtype=kind)

        Q = np.stack([take(nv, "<u2") for _ in range(3)], 1)
        oc = np.stack([take(nv, "<u2") for _ in range(2)], 1)
        C = np.stack([take(nv, "u1") for _ in range(3)], 1).astype(np.float64) / 255
        M = take(nv, "u1")
        U = np.stack([take(nv, "<u4").view("<f4") for _ in range(2)], 1).astype(np.float64)
        T = take(ni, "<u4").reshape(-1, 3)
        assert p == len(raw), path
        out.append((name, dict(Q=Q, lo=lo, ex=ex, oct=oc, C=C, M=M, U=U, T=T)))
    return out


def write_pack(path, meshes):
    with open(path + ".tmp", "wb") as f:
        f.write(b"RLCARPK3" + struct.pack("<I", len(meshes)))
        for name, m in meshes:
            Q, T = m["Q"], m["T"]
            raw = b"".join([_planes(Q[:, k], "<u2") for k in range(3)] + [_planes(m["oct"][:, k], "<u2") for k in range(2)]
                           + [_planes(np.round(np.clip(m["C"][:, k], 0, 1) * 255), "u1") for k in range(3)]
                           + [_planes(m["M"], "u1")]
                           + [_planes(m["U"][:, k].astype("<f4").view("<u4"), "<u4") for k in range(2)]
                           + [_planes(T.ravel(), "<u4")])
            z = zlib.compress(raw, 9)
            b = name.encode()
            f.write(struct.pack("<I", len(b)) + b + struct.pack("<II", len(Q), T.size) + m["lo"].astype("<f4").tobytes()
                    + m["ex"].astype("<f4").tobytes() + struct.pack("<I", len(z)) + z)
    os.replace(path + ".tmp", path)


def normals(oc):
    u, v = oc[:, 0] / 65535 * 2 - 1, oc[:, 1] / 65535 * 2 - 1
    w = 1 - np.abs(u) - np.abs(v)
    t = np.maximum(-w, 0)
    n = np.c_[u - np.where(u >= 0, t, -t), v - np.where(v >= 0, t, -t), w]
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)


# --- noise ---

def _hash(i):
    h = (i[..., 0] * 73856093) ^ (i[..., 1] * 19349663) ^ (i[..., 2] * 83492791)
    h = (h ^ (h >> 13)) * 1274126177
    return ((h ^ (h >> 16)) & 0xffff).astype(np.float64) / 65535.0


def value_noise(P, scale):
    x = P * scale
    i = np.floor(x).astype(np.int64)
    f = x - i
    f = f * f * (3 - 2 * f)
    out = 0.0
    for dx in (0, 1):
        for dy in (0, 1):
            for dz in (0, 1):
                w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                out = out + w * _hash(i + np.array([dx, dy, dz]))
    return out


def blotch(P):
    return value_noise(P, 2.3) * 0.55 + value_noise(P, 9.0) * 0.3 + value_noise(P, 31.0) * 0.15


# --- the parts ---

def read_parts(path):
    pivots, tips, width, seat_y, lines = [], {}, 3.0, 1.5, open(path).read().splitlines()
    for line in lines:
        w = line.split()
        if not w:
            continue
        if w[0] == "size":
            width = float(w[2])
        elif w[0] == "seat" and len(w) >= 5:
            seat_y = float(w[3])
        elif w[0] == "piece" and len(w) >= 7:
            kind = w[3]
            if kind.startswith(("work:", "aim:", "steer", "crank")) or (kind == "fixed" and "axle" in w[1]):
                pivots.append((w[1], np.array([float(w[4]), float(w[5]), float(w[6])])))
        elif w[0] == "tip" and len(w) >= 5:
            tips.setdefault(w[1], []).append(np.array([float(w[2]), float(w[3]), float(w[4])]))
    return dict(pivots=pivots, tips=tips, width=width, seat_y=seat_y, worn="wear 1" in lines)


# --- the wear ---

def wear_mesh(name, m, row, parts):
    P = m["Q"] * (m["ex"] / 65535) + m["lo"]
    N = normals(m["oct"])
    C, M, U, T = m["C"], m["M"], m["U"], m["T"]
    piece = name.split(":", 1)[-1]
    if piece.startswith("wheel_") or "glass" in piece:   # the hidden physics wheels (their own frame), the glass
        return m
    h = P[:, 1]
    n = blotch(P)
    fine = value_noise(P, 55.0)
    up = np.clip(N[:, 1], 0, 1) ** 2
    bare = (M == PLAIN) | (M == METAL)
    painted = M == PAINT

    # Dust and mud low down on what isn't painted, a little settled on what faces up.
    low = np.clip((row["top"] - h) / row["top"], 0, 1) ** 1.4
    soft = value_noise(P, 2.3) * 0.65 + value_noise(P, 9.0) * 0.35   # (no fine speckle on the dark tracks)
    a = row["dust"] * (low * (0.7 + 0.3 * soft) + row["top_dust"] * up * n * (h < parts["seat_y"] - 0.2))
    a = np.clip(a * 0.8, 0, 0.6) * bare
    rgb = np.array(row["rgb"]) * (0.92 + 0.16 * fine[:, None])
    C[:] = C * (1 - a[:, None]) + rgb * a[:, None]
    # The game cakes a dirty car's black rubber and plastic, and dusts its metal, wherever they are (on a car: the
    # tyres and the trim along the bottom). A machine's tyres reach past a car's roof and its cab is framed in black:
    # above the dirt line its bare parts are kept out of that (uv.y -0.7: the car shaders weather only uv.y > -0.5,
    # and treat only -1 and -2 as the cabin), along a ragged edge.
    above = bare & (U[:, 1] == 0.0) & (low < 0.1 + 0.2 * soft)
    U[above, 1] = -0.7
    # A film of the same dirt on the paint, low down and over the tools that dig (the vertex colour, which the
    # machine's paint colour tints: it reads as that paint, dulled): the rover's is grey dust all over.
    pl = np.clip((row["paint_top"] - h) / row["paint_top"], 0, 1) ** 1.2
    if piece in row["tools"]:
        pl = np.maximum(pl, 0.85)
    pa = row.get("paint_dust", 0.0) * (pl * 0.8 + 0.2 * up * (row["top_dust"] > 0)) * (0.35 + 0.65 * n) * painted
    pa = np.clip(pa, 0, 0.55)
    film = np.array(row["rgb"]) * 1.35 + 0.08
    C[:] = C * (1 - pa[:, None]) + film * pa[:, None]

    # The game's road grime on the paint: low down, and all over the tools that dig.
    mask = np.clip((row["paint_top"] + 0.3 - h) / 0.7, 0, 1)
    if piece in row["tools"]:
        mask = np.maximum(mask, 0.85)
    sel = painted & (U[:, 1] > -0.5) & (U[:, 1] < 0.999)
    U[sel, 1] = np.maximum(U[sel, 1], mask[sel])

    # Grease round the pins the gear turns on.
    if row["grease"] > 0:
        g = np.zeros(len(P))
        for _, at in parts["pivots"]:
            d = np.linalg.norm(P - at, axis=1)
            g = np.maximum(g, np.clip(1 - d / 0.14, 0, 1))
        g = row["grease"] * g * (0.55 + 0.45 * n) * (M != LAMP) * (M != EMIT)
        C[:] = C * (1 - 0.8 * g[:, None]) + np.array([0.05, 0.045, 0.035]) * 0.8 * g[:, None]
        met = (M == METAL) & (g > 0.2)
        U[met, 0] = np.minimum(U[met, 0], 0.18)

    # Steps and walkways at the sides, low down: worn paler.
    side = np.abs(P[:, 0]) > parts["width"] / 2 - 0.45
    s = row["scuff"] * (N[:, 1] > 0.8) * side * (h > 0.2) * (h < parts["seat_y"] - 0.1) * (0.4 + 0.6 * fine)
    lum = C @ np.array([0.299, 0.587, 0.114])
    pale = np.clip(lum[:, None] * 0.75 + 0.22, 0, 1) * np.array([1.0, 0.99, 0.96])
    C[:] = C * (1 - 0.45 * s[:, None]) + pale * 0.45 * s[:, None]

    # Bare steel: the lowest band of the pieces that dig, and a crawler's shoes where they meet the ground. Whole
    # triangles, given their own corners, so the edge of the worn band follows the mesh and not a smear.
    steel_tri = np.zeros(len(T), bool)
    if piece in row["steel"] and len(P):
        lowest = P[:, 1].min()
        near = P[:, 1] < lowest + row["band"]
        # and along its cutting edge: the lines between its low tool tips (the .parts' `tip` lines, left and right)
        tp = parts["tips"].get(piece, [])
        half = len(tp) // 2
        for i in range(half):
            a0, b0 = tp[i], tp[i + half]
            if max(a0[1], b0[1]) > lowest + 0.25:
                continue
            ab = b0 - a0
            t = np.clip(((P - a0) @ ab) / max(ab @ ab, 1e-9), 0, 1)
            near |= np.linalg.norm(P - (a0 + t[:, None] * ab), axis=1) < 0.12
        steel_tri |= near[T].all(1) & np.isin(M[T], (PAINT, PLAIN, METAL)).all(1)
    if row["shoes"] and piece == "body":
        steel_tri |= (P[T, 1].max(1) < 0.07) & (N[T, 1].mean(1) < -0.4) & (M[T] == METAL).all(1)
    if steel_tri.any():
        idx = T[steel_tri].ravel()
        base = len(P)
        new = lambda a: np.concatenate([a, a[idx]])   # noqa: E731
        m["Q"], m["oct"] = new(m["Q"]), new(m["oct"])
        Cn, Mn, Un = new(C), new(M), new(U)
        k = np.arange(base, base + len(idx))
        nk = blotch(P[idx])
        Cn[k] = np.array(STEEL) * (0.82 + 0.3 * nk[:, None])
        Mn[k] = METAL
        Un[k, 0], Un[k, 1] = 0.28 + 0.15 * nk, 0.0
        T = T.copy()
        T[steel_tri] = k.reshape(-1, 3)
        m["C"], m["M"], m["U"], m["T"] = Cn, Mn, Un, T
    return m


def wear_dir(d):
    slug = os.path.basename(os.path.normpath(d))
    if slug not in WEAR:
        print("%s: no wear row" % slug)
        return False
    parts_path = os.path.join(d, slug + ".parts")
    parts = read_parts(parts_path)
    if parts["worn"]:
        print("%s: already worn" % slug)
        return True
    row = dict(BASE, **WEAR[slug])
    for f in (slug + ".carpack", slug + ".near.carpack"):
        path = os.path.join(d, f)
        meshes = read_pack(path)
        write_pack(path, [(name, wear_mesh(name, m, row, parts)) for name, m in meshes])
    with open(parts_path, "a") as f:
        f.write("wear 1\n")
    print("%s: worn" % slug)
    return True


if __name__ == "__main__":
    ok = all([wear_dir(d) for d in sys.argv[1:]])
    sys.exit(0 if ok else 1)
