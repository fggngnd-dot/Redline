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
            paint_top=1.1, tools=(), faces={})
# faces: the face of a tool that pushes the earth, scraped over its lower third like the bucket's underside: either
# (the way its face looks, the way the earth slides over it, where its paint starts) in the rest pose (a dozer's
# blade: forwards, up the blade, above the bolted-on edge), or "inside" (a bucket's inside: faces turned towards its middle; the earth slides in from the lip).
WEAR = {
    # Building machines: site mud and dust, worn cutting edges.
    "grizzard-gx33": dict(steel=("bucket",), band=0.11, shoes=True, tools=("bucket",), top=1.3),
    "grizzard-ox": dict(steel=("blade", "ripper_beam"), band=0.10, shoes=True, tools=("blade",), top=1.3,
                        faces={"blade": ((0, 0, 1), (0, 1, 0), 0.32)}),
    "grizzard-l90": dict(steel=("bucket",), band=0.10, tools=("bucket",), top=1.4, faces={"bucket": "inside"}),
    "grizzard-colossus": dict(top=1.8, dust=0.6, rgb=DUST),
    "grizzard-r12": dict(top=1.0, rgb=DUST),
    "grizzard-f50": dict(steel=("fork_L", "fork_R"), band=0.05, top=0.8, dust=0.35, rgb=DUST),
    "grizzard-g14": dict(steel=("blade", "ripper"), band=0.08, tools=("blade",), rgb=DUST),
    "grizzard-at60": dict(dust=0.35, top=1.0, rgb=DUST),
    "grizzard-b3": dict(steel=("dig_bucket", "loader_bucket"), band=0.09, tools=("dig_bucket", "loader_bucket"),
                        faces={"dig_bucket": "inside", "loader_bucket": "inside"}),
    "grizzard-highlegs": dict(dust=0.3, top=1.0, rgb=DUST, grease=0.8),
    # The farm and the forest: field soil on the tyres and low down.
    "hartland-40": dict(dust=0.5, top=1.0, rgb=FIELD),
    "hartland-900": dict(dust=0.5, top=1.1, rgb=FIELD, steel=("drawbar",), band=0.04),
    "hartland-harvester": dict(dust=0.55, top=1.3, rgb=FIELD, steel=("header",), band=0.06, top_dust=0.45),
    "hartland-traction-8": dict(dust=0.35, top=0.9, rgb=FIELD, grease=0.9),
    "grizzard-timberjaw-8": dict(dust=0.55, top=1.3, rgb=FIELD, steel=("saw_bar", "head"), band=0.08),
    # Kept up: a trace of road dust, grease where it belongs.
    "watchfire-firebreak-6x6": dict(dust=0.2, top=0.8, rgb=DUST, grease=0.4, scuff=0.25),
    "watchfire-imperial-1000": dict(dust=0.06, top=0.5, rgb=DUST, grease=0.25, scuff=0.15, top_dust=0.0),
    "boreas-glaze": dict(dust=0.06, top=0.4, rgb=SALT, grease=0.3, scuff=0.2, top_dust=0.0),
    "grizzard-skidder-t40": dict(dust=0.3, top=0.8, rgb=DUST, scuff=0.4),
    # Snow and the moon.
    "boreas-longnight": dict(dust=0.35, top=1.2, rgb=SALT, shoes=True, top_dust=0.1),
    "boreas-600": dict(dust=0.3, top=1.0, rgb=SALT, shoes=True, steel=("blade", "tiller"), band=0.08, tools=("blade",),
                       top_dust=0.1),
    "boreas-coach": dict(dust=0.25, top=0.8, rgb=SALT, steel=("ski_L", "ski_R"), band=0.04),
    "boreas-ermine-850": dict(dust=0.2, top=0.5, rgb=SALT, steel=("ski_L", "ski_R"), band=0.03),
    "corvane-m-half": dict(dust=0.55, top=1.3, rgb=MUD, shoes=True),
    "corvane-duckling": dict(dust=0.45, top=0.9, rgb=MUD, top_dust=0.15),
    "selene-rover": dict(dust=0.65, top=1.3, rgb=GREY, top_dust=0.5, grease=0.15, scuff=0.2, paint_dust=0.35,
                         steel=("gripper_a", "gripper_b"), band=0.03),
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


def subdivide(m, longest, rounds=5, below=None, also=None):
    """Splits every edge longer than `longest` at its middle (the same split seen from both its triangles, so no
    cracks), until none is: a big smooth panel of a tool (a bucket's shell is a few hundred triangles) has too few
    corners to carry worn streaks in its colours."""
    for _ in range(rounds):
        P = m["Q"].astype(np.float64)
        scale = m["ex"] / 65535
        T = m["T"]
        a, b, c = T[:, 0], T[:, 1], T[:, 2]
        L = lambda i, j: np.linalg.norm((P[i] - P[j]) * scale, axis=1)   # noqa: E731
        cut = np.stack([L(a, b), L(b, c), L(c, a)], 1) > longest
        if below is not None:   # (only where the wear goes: the lower part of a tool)
            y = P[:, 1] * scale[1] + m["lo"][1]
            low_ = np.stack([(y[a] + y[b]) / 2, (y[b] + y[c]) / 2, (y[c] + y[a]) / 2], 1) < below
            if also is not None:   # (and wherever else the wear goes: near a bucket's lip, inside it)
                W = P * scale + m["lo"]
                low_ |= np.stack([also((W[a] + W[b]) / 2), also((W[b] + W[c]) / 2), also((W[c] + W[a]) / 2)], 1)
            cut &= low_
        if not cut.any():
            break
        e0 = np.stack([a, b, c], 1)
        e1 = np.stack([b, c, a], 1)
        lo_, hi_ = np.minimum(e0, e1)[cut], np.maximum(e0, e1)[cut]
        keys, inv = np.unique(lo_.astype(np.int64) * (1 << 32) + hi_, return_inverse=True)
        ia, ib = (keys >> 32).astype(np.int64), (keys & 0xffffffff).astype(np.int64)
        base = len(P)
        mid = np.full(cut.shape, -1, np.int64)
        mid[cut] = base + inv
        Nn = normals(m["oct"])
        nm = Nn[ia] + Nn[ib]
        nm /= np.maximum(np.linalg.norm(nm, axis=1, keepdims=True), 1e-9)
        m["Q"] = np.concatenate([m["Q"], np.round((P[ia] + P[ib]) / 2).astype(m["Q"].dtype)])
        m["oct"] = np.concatenate([m["oct"], np.stack(_oct16(nm), 1)])
        m["C"] = np.concatenate([m["C"], (m["C"][ia] + m["C"][ib]) / 2])
        m["M"] = np.concatenate([m["M"], m["M"][ia]])
        m["U"] = np.concatenate([m["U"], m["U"][ia]])
        A, B, Cc = a.astype(np.int64), b.astype(np.int64), c.astype(np.int64)
        ab, bc, ca = mid[:, 0], mid[:, 1], mid[:, 2]
        k = cut.sum(1)
        tris = [np.stack([A, B, Cc], 1)[k == 0]]
        # one cut: rotate so the cut edge is first
        for e, (p0, p1, p2, mm) in enumerate(((A, B, Cc, ab), (B, Cc, A, bc), (Cc, A, B, ca))):
            s1 = (k == 1) & cut[:, e]
            tris += [np.stack([p0, mm, p2], 1)[s1], np.stack([mm, p1, p2], 1)[s1]]
        # two cuts: the uncut edge decides the rotation (uncut edge p2-p0 below)
        for e, (p0, p1, p2, m01, m12) in enumerate(((A, B, Cc, ab, bc), (B, Cc, A, bc, ca), (Cc, A, B, ca, ab))):
            s2 = (k == 2) & cut[:, e] & cut[:, (e + 1) % 3]
            tris += [np.stack([m01, p1, m12], 1)[s2], np.stack([p0, m01, m12], 1)[s2], np.stack([p0, m12, p2], 1)[s2]]
        s3 = k == 3
        tris += [np.stack([A, ab, ca], 1)[s3], np.stack([ab, B, bc], 1)[s3], np.stack([ca, bc, Cc], 1)[s3],
                 np.stack([ab, bc, ca], 1)[s3]]
        m["T"] = np.concatenate(tris).astype(m["T"].dtype)
    return m


def _oct16(N):
    n = N / np.maximum(np.abs(N).sum(1, keepdims=True), 1e-9)
    x, y = n[:, 0].copy(), n[:, 1].copy()
    sg = lambda v: np.where(v >= 0, 1.0, -1.0)  # noqa: E731
    b = n[:, 2] < 0
    u = np.where(b, (1 - np.abs(y)) * sg(x), x)
    v = np.where(b, (1 - np.abs(x)) * sg(y), y)
    return [np.round((np.clip(q, -1, 1) * 0.5 + 0.5) * 65535).astype(np.uint16) for q in (u, v)]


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
    out = dict(pivots=[], tips={}, wheels=[], doors=[], width=3.0, seat_y=1.5, paint=None)
    lines = open(path).read().splitlines()
    for line in lines:
        w = line.split()
        if not w:
            continue
        if w[0] == "size":
            out["width"] = float(w[2])
        elif w[0] == "seat" and len(w) >= 5:
            out["seat_y"] = float(w[3])
        elif w[0] == "paint" and len(w) >= 4:
            out["paint"] = np.array([float(w[1]), float(w[2]), float(w[3])])
        elif w[0] == "piece" and len(w) >= 10:
            kind, at, axis = w[3], np.array([float(v) for v in w[4:7]]), np.array([float(v) for v in w[7:10]])
            if kind.startswith(("work:", "aim:", "steer", "crank")) or (kind == "fixed" and "axle" in w[1]):
                out["pivots"].append((w[1], at))
            if kind == "spin:wheel" or (kind.startswith("spin:") and w[1].startswith(("tyre", "wheel_", "drum"))):
                out["wheels"].append((w[1], at, axis / max(np.linalg.norm(axis), 1e-9)))
            if kind.startswith("door"):
                out["doors"].append(at)
        elif w[0] == "tip" and len(w) >= 5:
            out["tips"].setdefault(w[1], []).append(np.array([float(w[2]), float(w[3]), float(w[4])]))
    out["worn"] = "wear 1" in lines
    return out


# --- where dirt gathers ---

class Cavity:
    """How enclosed each point of the machine is: its triangles are sampled into a grid of small cells, and a point
    counts the filled cells in the box round it. An open panel fills about one plane of that box; a corner, a groove
    between tread lugs, a gap in the track links two or three (dirt gathers there); a thin edge less (paint wears
    off there)."""

    def __init__(self, meshes, cell=0.03, reach=3):
        pts = []
        for name, m in meshes:
            if "glass" in name or name.split(":", 1)[-1].startswith("wheel_"):
                continue
            P = m["Q"] * (m["ex"] / 65535) + m["lo"]
            T = m["T"]
            if not len(T):
                continue
            a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
            area = 0.5 * np.linalg.norm(np.cross(b - a, c - a), axis=1)
            k = np.clip(np.ceil(area / (cell * cell * 0.4)), 1, 3000).astype(np.int64)
            idx = np.repeat(np.arange(len(T)), k)
            r = np.random.default_rng(7).random((len(idx), 2))
            flip = r.sum(1) > 1
            r[flip] = 1 - r[flip]
            pts.append(a[idx] + (b[idx] - a[idx]) * r[:, :1] + (c[idx] - a[idx]) * r[:, 1:])
            pts.append(P)
        pts = np.concatenate(pts)
        self.cell, self.reach = cell, reach
        self.lo = pts.min(0) - cell * (reach + 1)
        dims = np.ceil((pts.max(0) + cell * (reach + 1) - self.lo) / cell).astype(int) + 1
        if np.prod(dims) > 60e6:   # (a big machine: coarser cells)
            self.__init__(meshes, cell * 1.4, reach)
            return
        g = np.zeros(dims, np.int32)
        i = ((pts - self.lo) / cell).astype(int)
        g[i[:, 0], i[:, 1], i[:, 2]] = 1
        s = np.pad(g, ((1, 0), (1, 0), (1, 0))).cumsum(0).cumsum(1).cumsum(2)
        self.sum, self.dims = s, dims
        self.flat = (2 * reach + 1) ** 2

    def box(self, P, r):
        i = np.clip(((P - self.lo) / self.cell).astype(int), r, self.dims - r - 1)
        lo, hi = i - r, i + r + 1
        s = self.sum
        n = (s[hi[:, 0], hi[:, 1], hi[:, 2]] - s[lo[:, 0], hi[:, 1], hi[:, 2]] - s[hi[:, 0], lo[:, 1], hi[:, 2]]
             - s[hi[:, 0], hi[:, 1], lo[:, 2]] + s[lo[:, 0], lo[:, 1], hi[:, 2]] + s[lo[:, 0], hi[:, 1], lo[:, 2]]
             + s[hi[:, 0], lo[:, 1], lo[:, 2]] - s[lo[:, 0], lo[:, 1], lo[:, 2]])
        return n / float((2 * r + 1) ** 3)

    def at(self, P, N):
        """(cavity, edge) 0..1: how much stands in the space in front of the surface (a short look out along its
        normal: open air on a panel, other faces in a corner, a groove or a gap in the links), and how little
        surface there is round the point itself (a thin edge, a rail)."""
        c = self.cell
        near = self.box(P + N * (2.5 * c), 1)
        far = self.box(P + N * (5.0 * c), 2)
        cav = np.clip((0.5 * near + 0.5 * far - 0.15) / 0.4, 0, 1)
        own = self.box(P, 2)
        return cav, np.clip((0.28 - own) / 0.08, 0, 1)


def tyre_frames(near, parts):
    """Each tyre (a spin:wheel piece): its centre, axle, outer radius and half width, from its own mesh at rest."""
    meshes = dict(near)
    out = []
    for name, at, axis in parts["wheels"]:
        m = meshes.get(name)
        if m is None:
            continue
        P = m["Q"] * (m["ex"] / 65535) + m["lo"]
        d = P - at
        ax = d @ axis
        rad = np.linalg.norm(d - ax[:, None] * axis, axis=1)
        mid = np.median(ax)
        out.append((at + mid * axis, axis, rad.max(), max(np.abs(ax - mid).max(), 0.05)))
    return out


# --- the wear ---

def work_face(spec, P, tips):
    """A tool's working face: which of its points are on it, how far each is from the cutting edge (the lines between
    its low tool tips, else the height), how far its lower third reaches, and the way the earth slides over it."""
    lip = None
    if len(tips) >= 2:
        tl = np.array(tips)
        low = tl[:, 1] < tl[:, 1].min() + 0.25
        half = len(tips) // 2
        segs = [(tips[i], tips[i + half]) for i in range(half) if low[i] and low[i + half]]
        lip = segs or None
    if spec == "inside" and lip is not None:
        mid = P.mean(0)
        on = lambda Q, N: ((mid - Q) * N).sum(1) > 0.0   # noqa: E731
        lipc = np.mean([(a + b) / 2 for a, b in lip], 0)
        fl = mid - lipc
        fl /= max(np.linalg.norm(fl), 1e-9)
        flow = lambda Q: np.broadcast_to(fl, Q.shape)   # noqa: E731
    else:
        d_, f_ = (np.array(v, float) for v in (spec[:2] if spec != "inside" else ((0, 1, 0), (0, 1, 0))))
        on = lambda Q, N: N @ d_ > 0.3   # noqa: E731
        flow = lambda Q: np.broadcast_to(f_ / np.linalg.norm(f_), Q.shape)   # noqa: E731
        lip = None

    def dist(Q):
        if lip is None:
            return Q[:, 1].copy()
        out = np.full(len(Q), 99.0)
        for a, b in lip:
            ab = b - a
            t = np.clip(((Q - a) @ ab) / max(ab @ ab, 1e-9), 0, 1)
            out = np.minimum(out, np.linalg.norm(Q - (a + t[:, None] * ab), axis=1))
        return out
    reach = None
    if lip is not None:
        reach = dist(P).max() / 3
    start = spec[2] if spec != "inside" and len(spec) > 2 else None
    return dict(on=on, dist=dist, flow=flow, lip=lip, reach=reach, start=start)


EARTH = {MUD: (0.40, 0.30, 0.20), DUST: (0.44, 0.35, 0.25), FIELD: (0.34, 0.25, 0.16), GREY: (0.48, 0.47, 0.45),
         SALT: (0.55, 0.53, 0.50)}
PALE = {MUD: (0.64, 0.57, 0.46), DUST: (0.68, 0.62, 0.52), FIELD: (0.60, 0.52, 0.40), GREY: (0.62, 0.61, 0.59),
        SALT: (0.80, 0.80, 0.78)}


def wear_mesh(name, m, row, ctx):
    piece = name.split(":", 1)[-1]
    if piece.startswith("wheel_") or "glass" in piece:   # the hidden physics wheels (their own frame), the glass
        return m
    parts = ctx["parts"]
    face = row["faces"].get(piece)
    if face is not None:
        P0 = m["Q"] * (m["ex"] / 65535) + m["lo"]
        face = work_face(face, P0, parts["tips"].get(piece, []))
    if piece in row["tools"]:
        y = m["Q"][:, 1] * (m["ex"][1] / 65535) + m["lo"][1]
        third = y.min() + (y.max() - y.min()) / 3 + 0.05
        also = None
        if face is not None and face["lip"] is not None:
            also = lambda W: face["dist"](W) < face["reach"] + 0.05   # noqa: E731
        elif face is not None:   # (a blade: its paint starts above the steel edge, so its third reaches higher)
            third = y.min() + (y.max() - y.min()) / 2 + 0.05
        m = subdivide(m, 0.05 if ":" not in name else 0.15, below=third, also=also)
    P = m["Q"] * (m["ex"] / 65535) + m["lo"]
    N = normals(m["oct"])
    C, M, U, T = m["C"], m["M"], m["U"], m["T"]
    h = P[:, 1]
    n = value_noise(P, 2.3) * 0.6 + value_noise(P, 9.0) * 0.4
    fine = value_noise(P, 40.0)
    up = np.clip(N[:, 1], 0, 1) ** 2
    cav, edge = ctx["cavity"].at(P, N)
    bare = (M == PLAIN) | (M == METAL)
    painted = M == PAINT
    dust = row["dust"]
    earth_rgb, pale_rgb = np.array(EARTH[row["rgb"]]), np.array(PALE[row["rgb"]])

    # Low down, fading softly up the machine; the dirt itself gathers in what's enclosed.
    low = np.clip((row["top"] - h) / row["top"], 0, 1) ** 1.2
    earth = dust * (cav * (0.35 + 0.65 * low) + 0.5 * low ** 2) * (0.85 + 0.15 * n)
    pale = dust * (0.4 * low + row["top_dust"] * up * (h < parts["seat_y"] - 0.2) + 0.12) * (0.8 + 0.2 * n)
    # Tyres, all the way round (they turn): mud packed between the lugs, a film on their faces, up the sidewall
    # from the tread and thinning towards the rim.
    for at, axis, R, half in ctx["tyres"]:
        d = P - at
        ax = d @ axis
        rad = np.linalg.norm(d - ax[:, None] * axis, axis=1)
        inside = (rad < R + 0.02) & (np.abs(ax) < half + 0.03)
        if not inside.any():
            continue
        depth = R - rad
        tread = np.clip(1 - (np.abs(ax) - (half - 0.06)) / 0.08, 0, 1)
        groove = np.clip((depth - 0.012) / 0.03, 0, 1) * np.clip(1 - (depth - 0.09) / 0.05, 0, 1) * tread
        side = np.clip(1 - depth / (0.45 * R), 0, 1) * (1 - tread)
        te = dust * (0.85 * groove + 0.6 * side ** 1.5 + 0.5 * cav) * (0.8 + 0.2 * n)
        tp = dust * (0.35 + 0.2 * side) * (0.85 + 0.15 * fine)
        earth = np.where(inside, te, earth)
        pale = np.where(inside, tp, pale)
    pa = np.clip(pale, 0, 0.42) * bare
    ea = np.clip(earth, 0, 0.8) * bare
    C[:] = C * (1 - pa[:, None]) + pale_rgb * pa[:, None]
    C[:] = C * (1 - ea[:, None]) + earth_rgb * (0.9 + 0.2 * fine[:, None]) * ea[:, None]
    # The game's own grime on rubber and bare metal is grey and goes everywhere: the machine's is baked, so keep its
    # bare parts out of it (uv.y -0.7: the car shaders weather only uv.y > -0.5, and treat only -1 and -2 as cabin).
    U[bare & (U[:, 1] == 0.0), 1] = -0.7

    # The paint: the game's road grime (pale brown, broken up like dried splashes) where the mask says, which here
    # follows the dirt (low down, in the corners, settled on top); the sun fades the tops (the machine's age).
    mask = np.clip(0.62 + 0.45 * cav + 0.5 * low ** 1.5 + 0.3 * up, 0, 1)
    tool = piece in row["tools"]
    if tool:
        mask = np.minimum(mask, 0.6)   # (its dirt is baked, below: the splashes would sit on top of it)
    sel = painted & (U[:, 1] > -0.5) & (U[:, 1] < 0.999)
    U[sel, 1] = np.maximum(U[sel, 1], mask[sel])
    if row.get("paint_dust"):   # (the rover: grey dust in the paint's own colour, not the game's brown road grime)
        a = row["paint_dust"] * (low * 0.7 + 0.3 * up + 0.3 * cav) * (0.5 + 0.5 * n) * painted
        C[:] = C * (1 - a[:, None]) + np.array(GREY) * 1.6 * a[:, None]

    # A digging tool's paint, worn: the piece's paint is drawn in its own colour (a fixed coat, not tinted by the
    # machine's paint colour, so steel and earth can show through it), its lower face scraped to the metal in streaks
    # along the way it digs, earth in its corners.
    chip_tri = np.zeros(len(T), bool)
    if tool and painted.any() and parts["paint"] is not None:
        lowest, top = h.min(), h.max()
        third = np.clip(1 - (h - lowest) / ((top - lowest) / 3), 0, 1)
        # Chipped and scratched to the metal, with a hard broken edge and full paint right beside it: thicker towards
        # the lip, picked out along the digging direction, on the edges. Whole triangles (the lower third is split
        # fine for it), so the edge is sharp.
        streak = value_noise(P * np.array([1.0, 0.1, 0.1]), 22.0) * 0.6 + value_noise(P, 14.0) * 0.4
        chips = streak * 0.75 + third * 0.55 + edge * 0.35
        vt = (chips > 0.82) & (third > 0) & painted
        if face is not None:
            # The face that pushes the earth: chipped and scratched over its lower third the same way, the streaks
            # running the way the earth slides over it, measured from where its paint starts (above the steel edge).
            on = face["on"](P, N) & painted
            if on.any():
                d = face["dist"](P)
                # (where its paint takes over from the steel edge: the first 5 cm band of the face that's mostly paint)
                onall = face["on"](P, N)
                bands = np.floor((d - d[onall].min()) / 0.05).astype(int)
                nb = bands[onall].max() + 1
                tot = np.bincount(bands[onall], minlength=nb)
                pai = np.bincount(bands[on], minlength=nb)
                first = np.flatnonzero((pai > 0.5 * tot) & (tot > 0))
                d0 = d[onall].min() + 0.05 * (first[0] if len(first) else 0)
                if face["start"] is not None:   # (given: the top of the bolted-on edge, with the blade's plate behind it)
                    d0 = face["start"]
                reach = face["reach"] if face["lip"] is not None else (d[on].max() - d0) / 3
                ft = np.clip(1 - (d - d0) / max(reach, 0.05), 0, 1)
                if os.environ.get("WEAR_DEBUG"):
                    print(name, "face d0 %.2f reach %.2f on %d" % (d0, reach, on.sum()), np.histogram(d[on], 10))
                f = face["flow"](P)
                Ps = P - 0.92 * (P * f).sum(1, keepdims=True) * f   # (long along the flow)
                fs = value_noise(Ps, 22.0) * 0.6 + value_noise(Ps, 14.0) * 0.4
                fs = np.argsort(np.argsort(fs)) / max(len(fs) - 1, 1)   # (evened out: as much bare as painted)
                fc = fs * 0.7 + ft ** 0.7 * 0.7 + edge * 0.3
                vt |= on & (fc > 0.82) & (ft > 0)
                third = np.where(on, np.maximum(third, ft), third)
        chip_tri = vt[T].sum(1) >= 2
        # The rest of its paint: earth in its corners and along the bottom (a fixed coat in the machine's colour,
        # so the earth can tint it, which the machine's paint colour would otherwise do).
        e = np.clip(dust * (0.6 * cav + 0.35 * third) * (0.6 + 0.4 * n), 0, 0.5)
        col = parts["paint"] * (1 - e[:, None]) + earth_rgb * e[:, None]
        C[painted] = col[painted]
        U[painted, 0] = -1.0

    # Grease round the pins the gear turns on: dark and glossy.
    if row["grease"] > 0 and parts["pivots"]:
        g = np.zeros(len(P))
        for _, at in parts["pivots"]:
            g = np.maximum(g, np.clip(1 - np.linalg.norm(P - at, axis=1) / 0.2, 0, 1))
        g = np.clip(row["grease"] * g ** 0.7 * (0.7 + 0.3 * n), 0, 0.9) * (M != LAMP) * (M != EMIT)
        C[:] = C * (1 - g[:, None]) + np.array([0.045, 0.04, 0.03]) * g[:, None]
        met = (M == METAL) & (g > 0.25)
        U[met, 0] = np.minimum(np.where(U[met, 0] > 0, U[met, 0], 0.25), 0.16)

    # Worn where boots and hands go: steps and walkways at the sides, the grab rails and step by the cab door.
    side = np.abs(P[:, 0]) > parts["width"] / 2 - 0.45
    s = (N[:, 1] > 0.8) * side * (h > 0.2) * (h < parts["seat_y"] - 0.1)
    for at in parts["doors"]:
        near = np.linalg.norm((P - at)[:, [0, 2]], axis=1) < 1.0
        s = np.maximum(s, near * (h > 0.25) * (h < at[1] + 0.8) * np.maximum(edge, (N[:, 1] > 0.8)))
    s = row["scuff"] * s * (0.5 + 0.5 * fine) * bare
    lum = C @ np.array([0.299, 0.587, 0.114])
    worn_rgb = np.clip(lum[:, None] * 0.6 + 0.3, 0, 1) * np.array([1.0, 0.98, 0.94])
    C[:] = C * (1 - 0.6 * s[:, None]) + worn_rgb * 0.6 * s[:, None]
    met = (M == METAL) & (s > 0.2)
    U[met, 0] = np.minimum(np.where(U[met, 0] > 0, U[met, 0], 0.3), 0.22)

    # Bare steel: the lowest band of each piece that digs and its cutting edge (the lines between its low tool tips),
    # bright and scratched; a crawler's shoes where they meet the ground. Whole triangles, given their own corners,
    # so the edge of the worn band follows the mesh and not a smear.
    steel_tri = np.zeros(len(T), bool)
    lip = np.full(len(P), 9.0)
    if piece in row["steel"] and len(P):
        lowest = h.min()
        lip = h - lowest
        near = h < lowest + row["band"]
        tp = parts["tips"].get(piece, [])
        half = len(tp) // 2
        for i in range(half):
            a0, b0 = tp[i], tp[i + half]
            if max(a0[1], b0[1]) > lowest + 0.25:
                continue
            ab = b0 - a0
            t = np.clip(((P - a0) @ ab) / max(ab @ ab, 1e-9), 0, 1)
            dl = np.linalg.norm(P - (a0 + t[:, None] * ab), axis=1)
            near |= dl < 0.13
            lip = np.minimum(lip, dl)
        steel_tri |= near[T].all(1) & np.isin(M[T], (PAINT, PLAIN, METAL)).all(1)
    if row["shoes"] and piece == "body":
        steel_tri |= (P[T, 1].max(1) < 0.07) & (N[T, 1].mean(1) < -0.4) & (M[T] == METAL).all(1)
    bare_tri = steel_tri | chip_tri
    if bare_tri.any():
        idx = T[bare_tri].ravel()
        base = len(P)
        new = lambda a: np.concatenate([a, a[idx]])   # noqa: E731
        m["Q"], m["oct"] = new(m["Q"]), new(m["oct"])
        Cn, Mn, Un = new(C), new(M), new(U)
        k = np.arange(base, base + len(idx))
        Pk = P[idx]
        # Fine scratches along the way it digs (across the lip line: the noise runs long that way).
        scratch = value_noise(Pk * np.array([1.0, 0.05, 0.05]), 160.0) * 0.5 + value_noise(Pk * np.array([1.0, 0.1, 0.1]), 60.0) * 0.5
        grey = np.array([0.46, 0.455, 0.44]) * (0.82 + 0.3 * scratch[:, None])
        bright = np.clip(1 - lip[idx] / 0.05, 0, 1)[:, None]          # the lip and the teeth's tips, polished by the work
        col = grey * (1 - bright) + np.array([0.70, 0.69, 0.66]) * (0.9 + 0.15 * scratch[:, None]) * bright
        rust = np.clip(cav[idx] * 0.7 + (1 - scratch) * 0.15, 0, 0.6)[:, None] * (1 - bright)
        col = col * (1 - rust) + np.array([0.34, 0.24, 0.16]) * rust      # rust and earth in the hollows
        # (a plain coat: polished metal under a bucket mirrors the dark road and reads black)
        Cn[k] = col
        Mn[k] = PLAIN
        Un[k, 0], Un[k, 1] = 0.0, -0.7
        T = T.copy()
        T[bare_tri] = k.reshape(-1, 3)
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
    near_path, light_path = os.path.join(d, slug + ".near.carpack"), os.path.join(d, slug + ".carpack")
    near, light = read_pack(near_path), read_pack(light_path)
    ctx = dict(parts=parts, cavity=Cavity(near), tyres=tyre_frames(near, parts))
    for path, meshes in ((near_path, near), (light_path, light)):
        write_pack(path, [(name, wear_mesh(name, m, row, ctx)) for name, m in meshes])
    with open(parts_path, "a") as f:
        f.write("wear 1\n")
    print("%s: worn (%d tyres)" % (slug, len(ctx["tyres"])))
    return True


if __name__ == "__main__":
    ok = all([wear_dir(d) for d in sys.argv[1:]])
    sys.exit(0 if ok else 1)
