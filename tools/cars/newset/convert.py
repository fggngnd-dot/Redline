"""Turns one of vvslov's handed-over cars (redline-cars-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json)
into the game's packs, the way the Collection's one-offs are stored (tools/cars/oneoffs/pack.py, RLCARPK3):

  assets/cars/<slug>/<slug>.carpack       light: the LOD1 body and glass (drawn past ~15 m, bent in crashes),
                                          LOD2 as the mid body, LOD3 as the far body, light wheels and brakes.
  assets/cars/<slug>/<slug>.near.carpack  the full car, piece by piece: every door, lid, window, wiper,
                                          needle, pedal, lever and suspension arm on its own.
  assets/cars/<slug>/<slug>.parts.json    how each piece moves: its pivot, axis, travel, parent and what
                                          drives it (a door, the steering, a wheel's travel, the wipers...).

    python3 tools/cars/newset/convert.py /path/to/serene [--out assets/cars] [--slug toyoyo-calmly]

The files stand nose +Z, up +Y, the car's left +X, ground y = 0: the game's car frame, so nothing is turned.
No Blender needed. Material names follow research/game-guide.md (section 3).
"""
import argparse
import json
import math
import os
import re
import struct
import sys
import zlib

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Glb  # noqa: E402

PLAIN, EMIT, PAINT, METAL, GLASS, LAMP = 0, 6, 11, 12, 13, 14

LAMPS = {"lamp_head": 0, "lamp_work": 0, "lamp_tail": 1, "led_red": 1, "lamp_reverse": 2,
         "lamp_signal": 3, "lamp_marker": 8}
# (lamp_marker: kind 8, see material_of.)
# The LED strips round the headlamps: daytime running lights (Lamp kind 5), lit in their own colour whenever the
# ignition's on.
RUNNING = ("led_white", "led_amber", "led_blue")
# Clear and coloured lamp covers: left out, so the lamps behind show as they are (the game's car glass is dark
# and mirror-like, which made every headlamp read as dark glass).
LENSES = ("lens", "lens_red", "lens_blue", "lens_amber")
LIT_LENSES = {"lens_red": 1.0, "lens_amber": 3.0}
# The handed-over cars built after 2000 (the supercars' README): LED tail lamps, far brighter than a bulb behind a
# lens. At the shared tail brightness the Umbra's and Lama's lit tails read as dull red paint at night.
LED_TAILS = {"sovrano", "lancetr", "seraph", "umbra", "stormgtx", "h8", "vargr", "vargrlt", "lama", "aperta", "etwo",
             "falkeone", "terra", "turbine", "storm05"}
SEE_THROUGH = ("glass", "glass_dark", "hg_lens", "hg_win", "hg_frost", "glass_ws")  # (glass_ws: the "any kind" set's canopies)
DISPLAY = re.compile(r"^(needle|ui_.*|screen|hg_screen)$")


def srgb(c):
    c = np.clip(np.asarray(c, float), 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1 / 2.4) - 0.055)


def look(mat):
    """(engine material, sRGB colour, uv.x) for one of the files' materials."""
    name = mat["name"]
    col = srgb(mat["color"][:3])
    emit = max(mat["emit"] or [0, 0, 0]) > 0.01
    metal_ = mat["metal"] if mat["metal"] is not None else 0.0
    flake = float(np.clip(metal_ / 0.75, 0.0, 1.0))  # the files' metallic paints are 0.5-0.75: full flake
    if name == "paint":
        return PAINT, (1.0, 1.0, 1.0), flake
    if name.startswith("paint_fixed_"):
        # A second colour under the clear coat that the car's paint doesn't change (uv.x -1 - flake: not tinted).
        return PAINT, tuple(col), -1.0 - flake
    if name in RUNNING:
        return LAMP, tuple(np.maximum(col, 0.05)), 5.0
    if name == "lamp_marker":
        # Clearance and identification lamps (a truck's cab-roof row, its side and tail markers): lit in their own
        # colour, amber or red, whenever the lights are on (Lamp kind 8; 7 is the supercars' LED tails). They were signals, so they only blinked.
        return LAMP, tuple(np.maximum(col, 0.05)), 8.0
    if name in LAMPS:
        return LAMP, (1.0, 1.0, 1.0), float(LAMPS[name])
    if name in SEE_THROUGH:
        return GLASS, tuple(col), 3.0  # uv.x 3: the deeper tint (the shaders' MAT_CARGLASS)
    if DISPLAY.match(name) or (emit and not name.startswith("lamp_beacon")):
        # Lit with the ignition (Lamp kind 4+: the dashboard's displays), in its own colour.
        return LAMP, tuple(srgb(mat["emit"] if emit else mat["color"][:3])), 4.0
    if name == "mirror":
        # The game's own mirror glass (CarModels.cpp: the door mirrors' backs), so it reads the same as every car's.
        return METAL, (0.8, 0.82, 0.85), 0.0
    if name.startswith("lamp_beacon"):
        # The beacons' own colour, as they read switched off (the game flashes its lights over them: ServiceView).
        return PLAIN, tuple(col * 0.7), 0.0
    metal = mat["metal"] if mat["metal"] is not None else 1.0
    if metal >= 0.5 and not name.startswith(("paint", "rim")) or name in ("rim", "rim_lip", "chrome", "disc"):
        return METAL, tuple(col), float(mat["rough"] if mat["rough"] is not None else 0.4)
    return PLAIN, tuple(col), 0.0


class Mesh:
    def __init__(self):
        self.P, self.N, self.C, self.M, self.U, self.T = [], [], [], [], [], []
        self.n = 0

    def add(self, P, N, T, mat, col, u):
        if mat == PAINT and ARCHES and len(T):
            # The inside of a wheel arch: painted in the files (the body shell's own inner face), it shows through
            # the gap over the tyre as a bright band of body colour. Real cars have a black liner there.
            inside = arch_faces(P, T)
            if inside.any():
                self.add(P, N, T[inside], PLAIN, LINER, 0.0)
                T = T[~inside]
        # Faces wound against their own normals (a few in the files: thin flaps modelled both sides) would shade
        # black or vanish in the game: turn them round to agree.
        if len(T):
            f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
            # Faces with no area (a few in the suspension arms) draw nothing: drop them.
            keep = (f * f).sum(1) > 1e-16
            T, f = T[keep], f[keep]
            back = (f * N[T].sum(1)).sum(1) < 0
            if back.any():
                T = T.copy(); T[back] = T[back][:, ::-1]
        self.P.append(P); self.N.append(N); self.T.append(T + self.n)
        self.C.append(np.tile(col, (len(P), 1))); self.M.append(np.full(len(P), mat, np.uint8))
        U = np.tile([u, 0.0], (len(P), 1))
        if mat == PAINT:
            # uv.y = where road grime and rust gather (the shaders' mask): the sills and low panels, none above
            # the belt (the game's own cars: CarModels.cpp grimeMask).
            U[:, 1] = np.clip((0.8 - P[:, 1]) / 0.55, 0.0, 1.0)
        self.U.append(U)
        self.n += len(P)

    def arrays(self):
        if not self.P:
            return None
        return (np.concatenate(self.P), np.concatenate(self.N), np.concatenate(self.C), np.concatenate(self.M),
                np.concatenate(self.U), np.concatenate(self.T))

    def shifted(self, by):
        o = Mesh()
        for k in range(len(self.P)):
            o.P.append(self.P[k] - by); o.N.append(self.N[k]); o.C.append(self.C[k]); o.M.append(self.M[k]); o.U.append(self.U[k])
            o.T.append(self.T[k])
            o.n += len(self.P[k])
        return o

    def triangles(self):
        return sum(len(t) for t in self.T)


# Wheel arches of the car being converted: (centre x, y, z, tyre radius, tyre half width), set by convert().
ARCHES = []
LINER = (0.035, 0.035, 0.038)  # an arch liner's black plastic (sRGB)


def arch_faces(P, T):
    """Faces of a painted shell that line a wheel arch: over the tyre, within its width, facing in at the wheel."""
    c = P[T].mean(1)
    n = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    out = np.zeros(len(T), bool)
    for cx, cy, cz, R, hw in ARCHES:
        d = np.c_[np.zeros(len(c)), c[:, 1] - cy, c[:, 2] - cz]
        r = np.linalg.norm(d, axis=1)
        toward = -(n * d).sum(1) / np.maximum(r, 1e-6)
        out |= (np.abs(c[:, 0] - cx) < hw + 0.06) & (r > R * 0.85) & (r < R + 0.2) & (c[:, 1] > cy - 0.1) & (toward > 0.35)
    return out


def liners(bump, lock_deg, steps=28):
    """Black plastic wheel-arch liners: a shell over each tyre (its radius plus the bump and a centimetre) and a
    wall on its inboard side, so the gap over the wheel shows a dark liner, not the engine bay or the far side of
    the car. The front wall stands clear of the tyre at full lock."""
    m = Mesh()
    for k, (cx, cy, cz, R, hw) in enumerate(ARCHES):
        side = 1.0 if cx > 0 else -1.0
        front = k < 2
        # (the travel the game fits may be more than the file's bump; a steered tyre's corners reach ~1 cm past R)
        rl = R + max(bump, 0.09) + 0.022
        inner = cx - side * (hw + 0.03 + (R * math.sin(math.radians(lock_deg)) if front else 0.0))
        outer = cx + side * (hw - 0.01)
        # From 10 degrees below level in front, over the top, to behind (lower ends further round met a wheel
        # hanging at full droop).
        a = np.radians(np.linspace(-100.0, 100.0, steps))
        ring = np.c_[np.zeros(steps), cy + rl * np.cos(a), cz + rl * np.sin(a)]
        # The shell: two rings across the tyre's width, faces turned in at the wheel.
        P = np.r_[ring + [inner, 0, 0], ring + [outer, 0, 0]]
        N = -np.r_[ring, ring] + [0, cy, cz]
        N[:, 0] = 0.0
        N /= np.linalg.norm(N, axis=1, keepdims=True)
        T = np.array([[i, i + 1, steps + i] for i in range(steps - 1)] + [[i + 1, steps + i + 1, steps + i] for i in range(steps - 1)])
        m.add(P, N, T, PLAIN, LINER, 0.0)
        # The inboard wall: a fan from the axle line out to the shell, facing out at the wheel.
        Q = np.r_[[[inner, cy, cz]], ring + [inner, 0, 0]]
        NQ = np.tile([side, 0.0, 0.0], (len(Q), 1))
        TQ = np.array([[0, i + 1, i + 2] for i in range(steps - 1)])
        m.add(Q, NQ, TQ, PLAIN, LINER, 0.0)
    return m


# --- RLCARPK3 (the layout in tools/cars/oneoffs/pack.py and game/src/OneOffCars.cpp) ---

def _planes(a, kind):
    a = np.asarray(a).astype(kind)
    d = np.diff(a, prepend=np.zeros(1, a.dtype)).astype(kind)
    return d.view(np.uint8).reshape(-1, d.dtype.itemsize).T.tobytes()


def _oct(N):
    n = N / np.maximum(np.abs(N).sum(1, keepdims=True), 1e-9)
    x, y = n[:, 0].copy(), n[:, 1].copy()
    s = lambda v: np.where(v >= 0, 1.0, -1.0)  # noqa: E731
    b = n[:, 2] < 0
    u = np.where(b, (1 - np.abs(y)) * s(x), x)
    v = np.where(b, (1 - np.abs(x)) * s(y), y)
    return [np.round((np.clip(q, -1, 1) * 0.5 + 0.5) * 65535).astype(np.uint16) for q in (u, v)]


def write_pack(path, meshes):
    with open(path, "wb") as f:
        f.write(b"RLCARPK3" + struct.pack("<I", len(meshes)))
        for name, (P, N, C, M, U, T) in meshes:
            lo = P.min(0).astype("<f4")
            ex = np.maximum(P.max(0) - lo, 1e-6).astype("<f4")
            Q = np.clip(np.round((P - lo) / ex * 65535), 0, 65535)
            # Slivers that collapse to nothing once the points are stored (a few in the suspension arms): drop them.
            Pq = Q * (ex / 65535) + lo
            fq = np.cross(Pq[T[:, 1]] - Pq[T[:, 0]], Pq[T[:, 2]] - Pq[T[:, 0]])
            T = T[np.linalg.norm(fq, axis=1) >= 2e-12]
            raw = b"".join([_planes(Q[:, k], "<u2") for k in range(3)] + [_planes(o, "<u2") for o in _oct(N)]
                           + [_planes(np.round(np.clip(C[:, k], 0, 1) * 255), "u1") for k in range(3)] + [_planes(M, "u1")]
                           + [_planes(U[:, k].astype("<f4").view("<u4"), "<u4") for k in range(2)] + [_planes(T.ravel(), "<u4")])
            z = zlib.compress(raw, 9)
            b = name.encode()
            f.write(struct.pack("<I", len(b)) + b + struct.pack("<II", len(P), T.size) + lo.tobytes() + ex.tobytes() + struct.pack("<I", len(z)) + z)


# --- the pieces ---

CORNERS = ("FL", "FR", "RL", "RR")
# Names the game gives instead of the files' (a clash with a car already in the game: the Collection's Voltaic
# Arc 2024).
# Names given with their make where the files leave it off (the game names a car "Make Model").
RENAMED = {"Voltaic Arc": "Voltaic Lumen", "Umbra V12": "Valdoro Umbra V12", "Stormhawk GTX": "Redfield Stormhawk GTX",
           "Stormhawk 05": "Redfield Stormhawk 05", "Kestrel Terra": "Valdoro Kestrel Terra"}
# Hinge lines moved (metres, left side; the right is mirrored), where the handed-over hinge swings a panel into the
# body: the Ridgeback's front doors brushed the fender flares' rear edge on the way open until their hinge line sat
# 15 mm further in and back (check.py's swing check, then a sweep of the shift: clear past the shut line).
# The H8 Spyder's doors swung their front edge into the A-pillar a third of the way open (295 points within 4 mm);
# 15 mm out and 10 mm back clears it (a sweep of the shift). The Kestrel Terra's doors brushed their front edge
# along the wing on the way open (229 points); 20 mm out and 20 mm back brings that to 141, the same as its kin.
# The Hayate N6's doors (271 points) take 10 mm out and 25 mm back to 83; the C86's (222) 15 mm out and 10 mm
# back to 92; the S1's (268) 10 mm in and 20 mm back to 92.
HINGE_MOVES = {"ridgeback": {"door_front": (-0.015, 0.0, -0.015)}, "h8": {"door_front": (0.015, 0.0, -0.01)},
               "terra": {"door_front": (0.02, 0.0, -0.02)}, "hayate": {"door_front": (0.01, 0.0, -0.025)},
               "c86": {"door_front": (0.015, 0.0, -0.01)}, "lancet77": {"door_front": (-0.01, 0.0, -0.02)},
               # The luxury pack's tailgates wrap over into the roof, but their hinge lines sit 28-38 cm below that
               # top edge, so the top swung forward through the roof: the hinge goes up under the top edge.
               "lxsalon": {"trunk": (0.0, 0.307, 0.0)}, "lxmoorland2": {"trunk": (0.0, 0.273, 0.0)},
               "lxparamount": {"trunk": (0.0, 0.373, 0.0)}}
# Up-swinging doors given an ease-out the files leave at 0 (metres, out from the body): the handoff's own door check
# finds the Seraph's lower door edge grazing its sill at about 15 percent open; easing the door out
# first (30 mm) leaves only its hidden hinge arms passing into their slots.
EASE_OUT = {"seraph": {"door_front": 0.03}}
# Names by the slug a car is converted under, where two handed-over cars share one name: vvslov kept both
# Ronin GTR-6s (12-24) and the first-24 one became the Kensei (its trunk lettering redrawn by reletter.py).
RENAMED_SLUG = {"kazehara-ronin-gtr-6": "Kazehara Kensei"}
# Sliding doors stepped further out than the file's track (metres, sideways): the Access Cab's rear doors are about
# 25 cm thick with their trim, and the quarter panel behind them stands 3 cm prouder than the door skin, so on the
# file's 12.5 cm step their trim ran through the quarter all the way back (check.py: 404 points); 20 cm clears it (29).
# The airport set's minivans (12-26): on the files' 11.5 and 12.5 cm steps their sliding doors ran back along the
# quarter panels 1-4 mm off them; 18 and 20 cm clear them.
SLIDE_OUT = {"accesscab": {"door_rear": 0.2}, "homeward": {"door_rear": 0.18}, "fernway": {"door_rear": 0.2}}
# Handed-over sizes that are off from the model (m): the Fleetway's sheet gave 1.6 wide, its body is 1.87 over the
# fenders; the Coyle 32's gave 3.48 long, its body is 3.63 nose to tail (and 1.87 over its rear tyres).
SIZE_FIX = {"fleetway": (None, 1.868), "coyle32": (3.635, 1.87)}
# The first 24 cars' sheets name them without their make ("Vesper GT8"): the game names a car "Make Model", the make
# being its slug's first word.
MAKE_FROM_SLUG = {"vesper", "kestrel", "mustero68", "hexen", "volpe", "baron", "dustwolf", "kodiak", "tauron", "reina",
                  "coyle32", "kitsune", "pixel", "zephyr", "cuneo", "boreal", "nomad", "apex", "stormhawk"}


# vvslov's true-to-life cars (handover.py puts them in as t1<key>: some of their keys are taken by earlier cars).
TRUE_TO_LIFE = ("t1", "t2", "t3")


# The 1950s cars of the "redline-49" handover: their size sheets measured to the tip of a fender aerial. (Other sheets
# measure to a light bar, a boom or a roof box, which the size should keep.)
ROOF_FROM_BODY = {"crestway", "crestcoupe", "crestestate", "fleetway", "hauler", "halden", "regent"}


def roof_of(P, given):
    """The roof's height: the highest point with the body's breadth under it, not a fender aerial's tip (a 1950s car's
    size sheet measured to that: 17 cm over the roof). `given` when nothing thin stands above the roof."""
    y = np.sort(P[:, 1])[::-1]
    for top in y[:: max(1, len(y) // 4000)]:
        up = P[P[:, 1] >= top]
        if np.ptp(up[:, 0]) > 0.4:
            return round(float(top), 3) if given - top > 0.02 else given
    return given

# Second colours modelled as their own skin laid over the paint, under a material name that isn't paint (the
# Sovrano's cream front is "blue_plastic"): they get the clear coat as a fixed second paint, and stand 1.5 mm
# proud along their normals, as the files' own render has them (flush, the paint under their edge broke through
# in a ragged line at grazing angles).
LIVERY = {"sovrano": ("blue_plastic",)}
# Colours changed from the files' (linear, as the files give them), where a colour picked for the handover's paint
# clashes with every other: the La Reina 64's seat inserts are hot magenta to go with its magenta paint, and on a
# blue or green car in the showroom they read as pink seats (vvslov, 12-25). An oxblood that goes with any paint.
RECOLOUR = {"reina": {"leather2": (0.16, 0.012, 0.014)}}
# Thin plates made thicker (metres across, from their middle plane), where at a few metres they come out under a
# pixel and what they hold looks like it floats: the Pixel 660's wing stands on two 8 mm plates (vvslov, 12-25: the
# wing floats above the boot); 24 mm, about the handover pictures' look. (piece, axis, centre, half-width found,
# box (lo, hi) the plates sit in, new half-width)
THICKEN = {"pixel": [("trunk", 0, c, 0.0045, ((c - 0.01, 0.83, -1.48), (c + 0.01, 0.985, -1.32)), 0.012) for c in (-0.3, 0.3)]}

# A cover laid over a cushion that pokes through it in spots (the Pop-Top 10's bunks: the white mattress top shows
# through the orange blanket in patches, coordinator 12-27): (node, the material under, the one over it). Over the
# cushion's top (inside its edges' roll) the cover is lifted to lie just on it.
SINK = {"rvpop": [("bed_front", "mattress", "cover"), ("bed_rear", "mattress", "cover")]}


def sink(nodes, pairs, g):
    """nodes with a cover lifted clear of the cushion under it: see SINK."""
    out = []
    for n, w, prims in nodes:
        base = n.split("_LOD")[0]
        for node, under, over in pairs:
            if base != node:
                continue
            cushion = [P for P, N, T, m in prims if m >= 0 and g.material(m)["name"] == under]
            if not cushion:
                continue
            C = np.concatenate(cushion)
            top = float(C[:, 1].max())
            lo, hi = C.min(0) + 0.04, C.max(0) - 0.04
            new = []
            for P, N, T, m in prims:
                if m >= 0 and g.material(m)["name"] == over:
                    P = P.copy()
                    on = (P[:, 0] > lo[0]) & (P[:, 0] < hi[0]) & (P[:, 2] > lo[2]) & (P[:, 2] < hi[2])
                    P[on, 1] = np.maximum(P[on, 1], top + 0.006)
                new.append((P, N, T, m))
            prims = new
        out.append((n, w, prims))
    return out


def groups_of(spec):
    """The names that move on their own: the json's moving pieces, the wheels, knuckles and wiper parts."""
    g = set(spec["moving"])
    for c in CORNERS:
        g |= {"wheel_" + c, "knuckle_" + c}
    for w in spec.get("wipers", {}):
        g |= {w, w + "_arm", w + "_blade"}
    return g


def owner(g, i, groups, strip=""):
    """The nearest moving piece at or above node i ("" = the body)."""
    k = i
    while k is not None:
        nm = g.j["nodes"][k].get("name", "")
        if strip and nm.endswith(strip):
            nm = nm[: -len(strip)]
        if nm in groups:
            return nm
        k = g.parents.get(k)
    return ""


# A 5 x 7 dot font for the plates' characters (rows top to bottom, 5 bits each, left bit first).
FONT = {
    "0": (14, 17, 19, 21, 25, 17, 14), "1": (4, 12, 4, 4, 4, 4, 14), "2": (14, 17, 1, 2, 4, 8, 31), "3": (30, 1, 1, 14, 1, 1, 30),
    "4": (2, 6, 10, 18, 31, 2, 2), "5": (31, 16, 30, 1, 1, 17, 14), "6": (6, 8, 16, 30, 17, 17, 14), "7": (31, 1, 2, 4, 8, 8, 8),
    "8": (14, 17, 17, 14, 17, 17, 14), "9": (14, 17, 17, 15, 1, 2, 12), "A": (14, 17, 17, 31, 17, 17, 17), "B": (30, 17, 17, 30, 17, 17, 30),
    "C": (14, 17, 16, 16, 16, 17, 14), "D": (30, 17, 17, 17, 17, 17, 30), "E": (31, 16, 16, 30, 16, 16, 31), "F": (31, 16, 16, 30, 16, 16, 16),
    "H": (17, 17, 17, 31, 17, 17, 17), "J": (7, 2, 2, 2, 2, 18, 12), "K": (17, 18, 20, 24, 20, 18, 17), "L": (16, 16, 16, 16, 16, 16, 31),
    "M": (17, 27, 21, 21, 17, 17, 17), "N": (17, 25, 21, 19, 17, 17, 17), "P": (30, 17, 17, 30, 16, 16, 16), "R": (30, 17, 17, 30, 20, 18, 17),
    "S": (15, 16, 16, 14, 1, 1, 30), "T": (31, 4, 4, 4, 4, 4, 4), "U": (17, 17, 17, 17, 17, 17, 14), "V": (17, 17, 17, 17, 17, 10, 4),
    "W": (17, 17, 17, 21, 21, 21, 10), "X": (17, 17, 10, 4, 10, 17, 17), "Y": (17, 17, 10, 4, 4, 4, 4), "Z": (31, 1, 2, 4, 8, 16, 31),
}
PLATE_INK = (0.05, 0.07, 0.22)       # CarModels.cpp addPlate's characters
PLATE_BAND = (0.10, 0.20, 0.45)      # kPlateBand


def plate_text(path):
    """Seven characters, the same for a car every time it is converted (from its file name): "4KD 219"."""
    import zlib as _z
    h = _z.crc32(os.path.basename(path).replace("_lods", "").encode())
    letters = "ABCDEFHJKLMNPRSTUVWXYZ"
    return "%d%s%s %d%d%d" % (1 + h % 9, letters[(h >> 4) % 22], letters[(h >> 9) % 22], (h >> 14) % 10, (h >> 18) % 10, (h >> 22) % 10)


def plate_face(mesh, P, N, text):
    """The characters and the top band on a licence plate, a hair in front of its face (the files' plates are blank)."""
    if len(P) < 4 or abs(P[:, 2].mean()) < 0.8:
        return
    s = 1.0 if P[:, 2].mean() > 0 else -1.0  # the front plate faces +z, the rear one -z
    front = P[N[:, 2] * s > 0.9]
    if len(front) < 4:
        return
    z = front[:, 2].max() if s > 0 else front[:, 2].min()
    x0, x1 = front[:, 0].min(), front[:, 0].max()
    y0, y1 = front[:, 1].min(), front[:, 1].max()
    w, h = x1 - x0, y1 - y0
    if w < 0.15 or h < 0.06:
        return
    zf = z + s * 0.0008
    # Seen from outside, text runs toward +x on the front plate (looking at the nose, the car's left, +x, is on
    # your right) and toward -x on the back one.
    ux = s
    quads = []
    def rect(a0, a1, b0, b1, col):
        # a: 0..1 along the reading direction, b: 0..1 up the plate
        xa = (x0 + x1) * 0.5 + ux * (a0 - 0.5) * w
        xb = (x0 + x1) * 0.5 + ux * (a1 - 0.5) * w
        ya, yb = y0 + b0 * h, y0 + b1 * h
        quads.append(((xa, ya), (xb, ya), (xb, yb), (xa, yb), col))
    rect(0.04, 0.96, 0.8, 0.92, PLATE_BAND)
    n_ch = len(text)
    for i, ch in enumerate(text):
        rows = FONT.get(ch)
        if not rows:
            continue
        a = 0.1 + 0.8 * i / n_ch
        cw = 0.8 / n_ch
        for r, bits in enumerate(rows):
            for c in range(5):
                if bits >> (4 - c) & 1:
                    rect(a + cw * (0.12 + 0.76 * c / 5), a + cw * (0.12 + 0.76 * (c + 1) / 5),
                         0.7 - 0.48 * (r + 1) / 7, 0.7 - 0.48 * r / 7, PLATE_INK)
    for (p0, p1, p2, p3, col) in quads:
        Q = np.array([[p0[0], p0[1], zf], [p1[0], p1[1], zf], [p2[0], p2[1], zf], [p3[0], p3[1], zf]])
        Nq = np.tile([0.0, 0.0, s], (4, 1))
        T = np.array([[0, 1, 2], [0, 2, 3]])
        mesh.add(Q, Nq, T, PLAIN, col, 0.0)  # (add() turns any face that points the wrong way round)


# Front splitters modelled as a square-fronted blade under a rounded nose (the Seraph's stood up to 20 cm past
# the nose's corners, a loose dark sheet): its material, the top of the blade (m), and how far it may stand
# proud of the nose above it (m).
NOSE_SPLITTER = {"seraph": ("carbon", 0.30, 0.03)}

# Door inner panels the files paint gloss black: on the real car bare carbon fibre, satin with a soft sheen. As
# gloss black, facing the dark cabin and road, the Seraph's open door read as patchy black holes.
DOOR_INNER = {"seraph": ("gloss_black", "carbon", "black_plastic")}
DOOR_INNER_LOOK = (METAL, (0.17, 0.175, 0.185), 0.3)  # (engine material, colour, roughness)


def follow_nose(g, prims, material, top, proud):
    """Pulls the splitter blade's front edge back to follow the nose's own plan outline, plus a lip."""
    names = [g.material(m)["name"] if m >= 0 else "" for _, _, _, m in prims]
    shell = [P for (P, _, _, m), n in zip(prims, names) if n not in (material, "") and n not in LENSES]
    if not shell:
        return prims
    S = np.concatenate(shell)
    S = S[(S[:, 1] > top - 0.1) & (S[:, 1] < top + 0.2) & (S[:, 2] > 0.5)]
    xs = np.linspace(S[:, 0].min(), S[:, 0].max(), 41)
    front = np.array([S[np.abs(S[:, 0] - x) < 0.03][:, 2].max(initial=-9.0) for x in xs])
    ok = front > -9.0
    xs, front = xs[ok], front[ok]
    out = []
    for (P, N, T, m), n in zip(prims, names):
        if n == material:
            P = P.copy()
            low = (P[:, 1] < top) & (P[:, 2] > 0.5)
            edge = np.interp(P[low, 0], xs, front) + proud
            P[low, 2] = np.minimum(P[low, 2], edge)
        out.append((P, N, T, m))
    return out


_FACED = {}


KEEP_SMALL = ("lamp", "led", "lens", "neon", "ui_", "badge", "glass", "mirror", "ink", "white_ink", "needle", "screen",
              "plate", "reflector", "chrome")


def shards_out(nodes, names, most=2, size=0.025):
    """nodes without the lone shards a thinned file leaves: thin.py collapses the small fittings (clips, bolts,
    trim) inside the cabin and under the car, and some come out as one or two triangles standing on their own,
    a centimetre across, scattered over the seats and panels they were fixed to. A seat strewn with a few thousand
    black flecks reads as black noise over it (the Branchia's tan seats in the showroom, 12-25: 2,400 lone 'clip'
    triangles and 1,400 of black plastic). A shell of at most `most` triangles under `size` across goes, unless
    it is one of the small things made that way on purpose: a lamp, a lens, a dash light, a badge, glass."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    out, gone = [], 0
    for n, w, prims in nodes:
        new = []
        for P, N, T, m in prims:
            if len(T) and not (m >= 0 and names[m].startswith(KEEP_SMALL)):
                _, inv = np.unique(np.round(P, 5), axis=0, return_inverse=True)
                t = inv.reshape(-1)[T]; k = int(t.max()) + 1
                e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]]])
                nc, lab = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(k, k)), directed=False)
                tl = lab[t[:, 0]]
                q = P[T]
                lo = np.full((nc, 3), np.inf); hi = np.full((nc, 3), -np.inf)
                np.minimum.at(lo, tl, q.min(1)); np.maximum.at(hi, tl, q.max(1))
                count = np.bincount(tl, minlength=nc)
                shard = (count <= most) & ((hi - lo).max(1) < size)
                drop = shard[tl]
                if drop.any():
                    T = T[~drop]; gone += int(drop.sum())
            new.append((P, N, T, m))
        out.append((n, w, new))
    if gone:
        print("  left out %d lone shards (thinned fittings)" % gone, flush=True)
    return out


def faced(g, only):
    """g.nodes() with every inside-out shell turned to face whoever sees it (facing.py: sight lines from all round
    the car and from its seats), and every sheet seen from both sides doubled there. The game draws a triangle's
    front only, so a headliner seen from behind is a hole over the driver's head. (The swinging panels are doubled
    all over after this, in collect.) REDLINE_NO_FACING=1 skips it."""
    nodes = [(n, w, prims) for n, w, prims in g.nodes() if not only or n.endswith(only)]
    if (g.path, only) not in _FACED:
        nodes = shards_out(nodes, [g.material(i)["name"] for i in range(len(g.j["materials"]))])
    if os.environ.get("REDLINE_NO_FACING") == "1":
        return nodes
    if (g.path, only) not in _FACED:
        import facing
        sheet = os.path.join(os.path.dirname(g.path), os.path.basename(g.path).split(".")[0].replace("_lods", "") + ".json")
        seats = list(json.load(open(sheet)).get("redline", {}).get("seats", {}).values()) if os.path.exists(sheet) else []
        keys = [n if [m for m, _, _ in nodes].count(n) == 1 else "%s#%d" % (n, k) for k, (n, _, _) in enumerate(nodes)]
        pieces = {keys[k]: (w[:3, 3], [(P, N, T, {"name": g.material(m)["name"] if m >= 0 else "", "m": m}) for P, N, T, m in prims])
                  for k, (n, w, prims) in enumerate(nodes)}
        did = facing.face_out(pieces, seats=[s["pos"] if isinstance(s, dict) else s for s in seats], whole=TWO_SIDED)
        if did:
            print("  faced %s%s:" % (os.path.basename(g.path), " " + only if only else ""), did, flush=True)
        _FACED[(g.path, only)] = [(n, w, [(P, N, T, mt["m"]) for P, N, T, mt in pieces[keys[k]][1]]) for k, (n, w, _) in enumerate(nodes)]
    return _FACED[(g.path, only)]


# Pieces left out of the packs altogether, with everything under them (service.py: a news truck's other stations'
# liveries, the mast on the satellite truck, the dish on the live trucks).
DROP = set()


def dropped(g, i, strip=""):
    k = i
    while k is not None:
        nm = g.j["nodes"][k].get("name", "")
        if strip and nm.endswith(strip):
            nm = nm[: -len(strip)]
        if nm in DROP:
            return True
        k = g.parents.get(k)
    return False


def thicken(nodes, plates, groups, g, index, strip):
    """nodes with thin plates made thicker: see THICKEN."""
    out = []
    for n, w, prims in nodes:
        new = []
        for P, N, T, m in prims:
            for piece, axis, c, half, (lo, hi), want in plates:
                if owner(g, index[n], groups, strip) != piece:
                    continue
                inside = np.all((P >= np.array(lo)) & (P <= np.array(hi)), axis=1) & (np.abs(P[:, axis] - c) <= half + 1e-4)
                if inside.any():
                    P = P.copy(); P[inside, axis] = c + (P[inside, axis] - c) * (want / half)
            new.append((P, N, T, m))
        out.append((n, w, new))
    return out


def collect(g, groups, strip="", only=None):
    """{piece: (solid Mesh, glass Mesh)} for every mesh node of g."""
    looks = [look(g.material(i)) for i in range(len(g.j["materials"]))]
    # A modern car (one with LED running lights) lights its headlamps' rings with them: kind 5 for both.
    names = [g.material(i)["name"] for i in range(len(g.j["materials"]))]
    if any(n in RUNNING for n in names):
        looks = [(LAMP, (1.0, 0.97, 0.92), 5.0) if n == "lamp_head" else lk for n, lk in zip(names, looks)]
    key = os.path.basename(g.path).split(".")[0].replace("_lods", "")
    for i, n in enumerate(names):
        if n in LIVERY.get(key, ()):
            mt = g.material(i)
            looks[i] = (PAINT, tuple(srgb(mt["color"][:3])), -1.0 - float(np.clip((mt["metal"] or 0.0) / 0.75, 0, 1)))
    for i, n in enumerate(names):
        if n in RECOLOUR.get(key, {}):
            looks[i] = (looks[i][0], tuple(srgb(RECOLOUR[key][n])), looks[i][2])
    out = {}
    index = {n.get("name", ""): k for k, n in enumerate(g.j["nodes"])}
    nodes = faced(g, only)
    if key in THICKEN:
        nodes = thicken(nodes, THICKEN[key], groups, g, index, strip)
    if key in SINK:
        nodes = sink(nodes, SINK[key], g)
    for name, w, prims in nodes:
        if DROP and dropped(g, index[name], strip):
            continue
        piece = owner(g, index[name], groups, strip)
        solid, glass = out.setdefault(piece, (Mesh(), Mesh()))
        if key in NOSE_SPLITTER and name.split("_LOD")[0] == "body":
            prims = follow_nose(g, prims, *NOSE_SPLITTER[key])
        for P, N, T, m in prims:
            if m >= 0 and g.material(m)["name"] in LENSES:
                if g.material(m)["name"] in LIT_LENSES:
                    # A coloured cover over a thin LED strip (the supercars' tail bars: the lens is twice the
                    # lamp's area): the cover itself is the lamp, so the whole bar reads red by day and lights.
                    kind = LIT_LENSES[g.material(m)["name"]]
                    if kind == 1.0 and len(T) and (key in LED_TAILS or np.ptp(P[T.ravel()][:, 1]) < 0.035):
                        kind = 7.0  # an LED tail (a modern supercar's, or any red strip under 3.5 cm tall): the shaders' brighter tail
                    solid.add(P, N, T, LAMP, (1.0, 1.0, 1.0), kind)
                continue
            if m >= 0 and g.material(m)["name"] == "mirror" and "light_bar" in name:
                # The light bar's reflectors: red on the left half, blue on the right, so the bar reads as a
                # police bar while it's off (its coloured lenses are left out with the rest).
                left = P[T].mean(1)[:, 0] > 0
                for keep, tint in ((left, (0.75, 0.06, 0.05)), (~left, (0.07, 0.16, 0.8))):
                    if keep.any():
                        solid.add(P, N, T[keep], METAL, tint, 0.15)
                continue
            mat, col, u = looks[m] if m >= 0 else (PLAIN, (0.5, 0.5, 0.5), 0.0)
            if m >= 0 and names[m] == "led_white" and key.startswith(TRUE_TO_LIFE) and len(T):
                # The true-to-life set's bulbs carry no job (one white LED stuff for head, reverse and dash lamps):
                # in front of the front axle a headlamp, behind the rear one a reversing lamp, the rest as they are.
                z = P[T].mean(1)[:, 2]
                front, rear = max(a[2] for a in ARCHES), min(a[2] for a in ARCHES)
                for keep, kind in ((z > front - 0.2, 0.0), (z < rear + 0.2, 2.0)):
                    if keep.any():
                        solid.add(P, N, T[keep], LAMP, (1.0, 0.97, 0.92), kind)
                T = T[(z <= front - 0.2) & (z >= rear + 0.2)]
                if not len(T):
                    continue
            if mat == LAMP and u == 1.0 and key in LED_TAILS and "lens_red" not in names:
                u = 7.0  # an LED tail with no red cover over it (the E-Two's light rings): the lamp itself is the LED
            if m >= 0 and piece.startswith("door_") and names[m] in DOOR_INNER.get(key, ()):
                mat, col, u = DOOR_INNER_LOOK
            if m >= 0 and names[m] in LIVERY.get(key, ()):
                P = P + N * 0.0015
            (glass if mat == GLASS else solid).add(P, N, T, mat, col, u)
            if m >= 0 and g.material(m)["name"] == "plate":
                plate_face(solid, P, N, plate_text(g.path))
    return out


FAR_LIMIT = 11500  # triangles in a far body (DrivingChecks: under 12k)


def thinned_far(a, limit=FAR_LIMIT):
    """A far body brought under limit triangles by merging nearby corners (vertex clustering, a coarser grid each
    try). Seen from 150 m and more, so the shape holds; corners merge only within one material and one facing
    (a sheet's two sides stay apart)."""
    P, N, C, M, U, T = a
    if len(T) <= limit:
        return a
    side = np.argmax(np.abs(N), axis=1) * 2 + (N[np.arange(len(N)), np.argmax(np.abs(N), axis=1)] > 0)
    lo = P.min(0)
    cell = 0.01
    while True:
        K = np.floor((P - lo) / cell).astype(np.int64)
        key = ((K[:, 0] * 4096 + K[:, 1]) * 4096 + K[:, 2]) * 4096 + M.astype(np.int64) * 8 + side
        _, first, inv = np.unique(key, return_index=True, return_inverse=True)
        T2 = inv[T]
        T2 = T2[(T2[:, 0] != T2[:, 1]) & (T2[:, 1] != T2[:, 2]) & (T2[:, 0] != T2[:, 2])]
        _, keep = np.unique(np.sort(T2, axis=1), axis=0, return_index=True)
        T2 = T2[np.sort(keep)]
        if len(T2) <= limit:
            break
        cell *= 1.25
    n = len(first)
    P2 = np.zeros((n, 3)); np.add.at(P2, inv, P); P2 /= np.bincount(inv, minlength=n)[:, None]
    N2 = np.zeros((n, 3)); np.add.at(N2, inv, N); N2 /= np.maximum(np.linalg.norm(N2, axis=1), 1e-9)[:, None]
    # A merged triangle can come out wound against its corners' normals (the game would cull its front): turn it.
    fn = np.cross(P2[T2[:, 1]] - P2[T2[:, 0]], P2[T2[:, 2]] - P2[T2[:, 0]])
    back = np.einsum("ij,ij->i", fn, N2[T2[:, 0]] + N2[T2[:, 1]] + N2[T2[:, 2]]) < 0
    T2[back] = T2[back][:, ::-1]
    print("  far body %d -> %d triangles (corners merged within %.0f mm)" % (len(T), len(T2), cell * 1000))
    return (P2, N2, C[first], M[first], U[first], T2)


def opaque(mesh, glass="tint"):
    """A distance body's glass. glass="drop": left out (the middle body is drawn with the clear glass of the near
    one, so a solid copy on top of it fought it into black and blue speckles). glass="tint": kept as car glass in a
    dark tint (far bodies have no cabin to see into, and it casts the car's shadow); it was flat black paint."""
    o = Mesh()
    for k in range(len(mesh.P)):
        M = mesh.M[k].copy()
        C = mesh.C[k].copy()
        T = mesh.T[k] - sum(len(p) for p in mesh.P[:k])
        if glass == "drop":
            T = T[~np.all(M[T] == GLASS, axis=1)]
        else:
            C[M == GLASS] = (0.02, 0.022, 0.025)
        o.P.append(mesh.P[k]); o.N.append(mesh.N[k]); o.C.append(C); o.M.append(M); o.U.append(mesh.U[k])
        o.T.append(T + o.n)
        o.n += len(mesh.P[k])
    return o


def join(*meshes):
    o = Mesh()
    for m in meshes:
        for k in range(len(m.P)):
            o.P.append(m.P[k]); o.N.append(m.N[k]); o.C.append(m.C[k]); o.M.append(m.M[k]); o.U.append(m.U[k])
            o.T.append(m.T[k] - sum(len(p) for p in m.P[:k]) + o.n)
            o.n += len(m.P[k])
    return o


def driver_of(name, spec):
    """What moves a piece in the game (OneOffDetail: PieceDriver)."""
    doors = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3"}
    if name in doors:
        return doors[name]
    # A second piece on the same door (the RVs: a sliding door's carriage, the bus-style pair of side doors) or boot
    # (a van's two back doors).
    m = re.match(r"^(door_(?:front|rear)_[LR])_(?:carriage|\d)$", name)
    if m:
        return doors[m.group(1)]
    if re.match(r"^trunk_\d$", name):
        return "trunk"
    if name in ("window_L", "window_R"):
        return "window" + ("0" if name.endswith("L") else "1")
    if name == "hood":
        return "hood" if "engine_lid" not in spec["moving"] or spec["redline"].get("drive") != "rear" else "hood"
    if name in ("trunk", "liftgate", "engine_lid"):
        return "trunk"
    if name == "steering_wheel":
        return "steer"
    if name.startswith("needle_"):
        return name.replace("needle_", "needle:")
    if name.startswith("pedal_"):
        return name.replace("pedal_", "pedal:")
    if name.startswith("arm_") or name.startswith("axle_"):
        return "wheel:" + name
    if re.match(r"^(spring|coil|shock|damper|strut)_(FL|FR|RL|RR)(_\d)?$", name):
        return "wheel:" + name  # top on the body, bottom with its wheel (the game squeezes it along its line)
    if name in ("spoiler", "wing", "rear_wing"):
        return "spoiler"
    if re.match(r"^wiper\d$", name):
        return "wiper"  # the supercars' wipers: one stiff arm and blade, turned whole
    if name in ("popup_L", "popup_R"):
        return "popup"  # pop-up headlamps: up with the headlights
    return {"gear_lever": "gear", "fuel_flap": "flap", "charge_flap": "flap", "glovebox": "glovebox"}.get(name, "fixed")


def parts_json(spec, g, groups, key=""):
    r = spec
    moves = HINGE_MOVES.get(key, {})
    moving = r["moving"]
    index = {n.get("name", ""): k for k, n in enumerate(g.j["nodes"])}
    pieces = []
    for name, m in moving.items():
        k = index.get(name)
        parent = owner(g, g.parents.get(k), groups) if k is not None else ""
        pivot = list(m["pivot"])
        for stem, d in moves.items():
            if name.startswith(stem):
                side = -1.0 if name.endswith("_R") else 1.0
                pivot = [pivot[0] + side * d[0], pivot[1] + d[1], pivot[2] + d[2]]
        p = {"name": name, "parent": m.get("parent", parent), "pivot": pivot, "axis": m["axis"], "driver": driver_of(name, {"moving": moving, "redline": r})}
        if "slide" in m:
            p["slide"] = m["slide"]
            if m.get("path"):
                p["path"] = [list(map(float, q)) for q in m["path"]]  # a sliding door's track: out first, then back
                for stem, out in SLIDE_OUT.get(key, {}).items():
                    if name.startswith(stem):
                        side = -1.0 if name.endswith("_R") else 1.0
                        p["path"] = [[side * out if abs(q[0]) > 1e-6 else q[0], q[1], q[2]] for q in p["path"]]
        else:
            p["degrees"] = m.get("open", 0.0)
        ease = float(m.get("ease_out") or 0.0)
        for stem, e in EASE_OUT.get(key, {}).items():
            if name.startswith(stem) and abs(ease) < e:
                ease = -e if name.endswith("_R") else e
        if ease:
            # Doors that swing up first move this far sideways off the body (+x = the car's left), over the first
            # 18% of their travel.
            p["ease"] = ease
        if p["driver"].startswith("wheel:"):
            # How far out the arm reaches to its wheel: a wheel rising d metres turns it atan(d / reach).
            corner = name.split("_")[1] if name.startswith("arm_") else None
            spring = re.match(r"^(spring|coil|shock|damper|strut)_(FL|FR|RL|RR)", name)
            if spring:
                # A spring, damper or strut: pivot = its top mount (on the body), `bottom` = its bottom mount (on the
                # arm or axle); without one, the far end of the piece along its axis from the pivot.
                top = np.asarray(m["pivot"], float)
                bottom = np.asarray(m["bottom"], float) if "bottom" in m else top + np.asarray(m["axis"], float) * float(m.get("length", 0.35))
                line = bottom - top
                length = max(float(np.linalg.norm(line)), 1e-3)
                p["axis"] = list(map(float, line / length))
                p["corner"] = CORNERS.index(spring.group(2))
                p["reach"] = length
                p.pop("degrees", None)
                if "motion" in m:
                    p["slide"] = float(m["motion"])  # (the game reads a spring's slide as its motion ratio)
            elif corner in CORNERS:
                wn = g.world[index["wheel_" + corner]][:3, 3]
                reach = max(float(np.hypot(wn[0] - m["pivot"][0], wn[1] - m["pivot"][1])), 0.05)
                # Signed so that a positive turn about the axis lifts the wheel's end.
                up = np.cross(np.asarray(m["axis"], float), wn - np.asarray(m["pivot"], float))[1]
                p["corner"] = CORNERS.index(corner)
                p["reach"] = reach if up >= 0 else -reach
            else:
                p["corner"] = 2 if name.endswith("rear") else 0  # a beam axle: the pair's mean and their difference
        pieces.append(p)
    for w, s in r.get("wipers", {}).items():
        pieces.append({"name": w, "parent": "", "pivot": s["pivot"], "axis": s["axis"], "degrees": s["limits"][1], "driver": "wiper"})
        tab = [[t[0], t[1]] for t in s["table"]]
        pieces.append({"name": w + "_arm", "parent": w, "pivot": s["hinge"], "axis": s["hinge_axis"], "driver": "wiper:hinge", "table": tab})
        tab = [[t[0], t[2]] for t in s["table"]]
        pieces.append({"name": w + "_blade", "parent": w + "_arm", "pivot": s["clip_pin"], "axis": s["clip_axis"], "driver": "wiper:clip", "table": tab})
    return pieces


def add_plate(body, out, path, max_spread=0.06, lowest=0.30):  # noqa: C901
    """A rear licence plate for a car whose files have none (none of the supercars do): 305 x 152 mm, on the
    flattest patch of the tail near the middle, away from the lamps, on a black holder that fills any gap."""
    if not body.P:
        return
    P = np.concatenate(body.P); M = np.concatenate(body.M)
    zmin = P[:, 2].min()
    tail = P[(P[:, 2] < zmin + 0.5) & (np.abs(P[:, 0]) < 0.3)]
    lamps = P[(M == LAMP) & (P[:, 2] < zmin + 0.5)]
    w, h = 0.305, 0.152
    best = None
    for yc in np.arange(lowest, 0.86, 0.01):
        if len(lamps) and (np.abs(lamps[:, 1] - yc) < h / 2 + 0.03).any() and \
                (np.abs(lamps[(np.abs(lamps[:, 1] - yc) < h / 2 + 0.03), 0]) < w / 2 + 0.03).any():
            continue
        cells = []
        for bx in np.linspace(-w / 2, w / 2, 6):
            for by in np.linspace(yc - h / 2, yc + h / 2, 3):
                q = tail[(np.abs(tail[:, 0] - bx) < 0.03) & (np.abs(tail[:, 1] - by) < 0.03)]
                if not len(q):
                    break
                cells.append(q[:, 2].min())
            else:
                continue
            break
        if len(cells) < 18:
            continue
        spread = max(cells) - min(cells)
        score = spread + 0.1 * abs(yc - 0.55)
        if spread < max_spread and (best is None or score < best[0]):
            best = (score, yc, min(cells), max(cells))
    if best is None and max_spread < 0.18:
        # A steeply raked tail (the Lama's, a full-width lamp band above): a deeper black bracket under the plate,
        # as on the real cars, standing it upright off the bumper.
        return add_plate(body, out, path, max_spread=0.18)
    if best is None and lowest > 0.2:
        # A rounded pre-war tail (the Type A's boat tail, its lamps on the spine): the plate hangs low on a deep
        # bracket under the lamps, as such cars carried it.
        return add_plate(body, out, path, max_spread=0.30, lowest=0.18)
    if best is None:
        print("  no room for a rear plate")
        return
    _, yc, zout, zin = best
    # The cells only sample the patch: a curved tail can stand further out between them (the Seraph's bumper
    # did, by 4 mm, and swallowed its plate). Stand clear of every point behind the plate.
    under = tail[(np.abs(tail[:, 0]) < w / 2 + 0.012) & (np.abs(tail[:, 1] - yc) < h / 2 + 0.012)]
    zout = min(zout, under[:, 2].min()) if len(under) else zout
    zp = zout - 0.004
    def box(x0, x1, y0, y1, z0, z1, col):
        Q = np.array([[x, y, z] for z in (z0, z1) for y in (y0, y1) for x in (x0, x1)], float)
        faces = [((0, 2, 3, 1), (0, 0, -1)), ((4, 5, 7, 6), (0, 0, 1)), ((0, 1, 5, 4), (0, -1, 0)),
                 ((2, 6, 7, 3), (0, 1, 0)), ((0, 4, 6, 2), (-1, 0, 0)), ((1, 3, 7, 5), (1, 0, 0))]
        for f, n in faces:
            V = Q[list(f)]; Nq = np.tile(n, (4, 1)).astype(float)
            out.add(V, Nq, np.array([[0, 1, 2], [0, 2, 3]]), PLAIN, col, 0.0)
        return Q
    box(-w / 2 - 0.008, w / 2 + 0.008, yc - h / 2 - 0.008, yc + h / 2 + 0.008, zp + 0.002, zin + 0.01, (0.03, 0.03, 0.03))
    Q = box(-w / 2, w / 2, yc - h / 2, yc + h / 2, zp, zp + 0.003, (0.86, 0.87, 0.85))
    face = Q[:4]
    plate_face(out, face, np.tile([0.0, 0.0, -1.0], (4, 1)), plate_text(path))
    print("  rear plate at height %.2f m (patch %.0f mm deep)" % (yc, (zin - zout) * 1000))


# Pieces that swing open and show their inside: the files' panels are single sheets marked double-sided in
# Blender, but the game culls back faces, so an open door seen from the cabin side showed only its trim pieces
# (the Seraph's far door as loose black slabs). These get a back face of their own.
TWO_SIDED = ("door_", "hood", "trunk", "rear_wing", "spoiler", "engine_cover", "bonnet", "boot")


# Body corners a hanging wheel's tyre would brush (car key: how far the wheel hangs below rest, m; the margin, m).
# The Serene's rear arch lip had a corner 3 mm inside the tyre's outer edge with the wheel hanging; it moves out.
# The Shirane's low side skirts reach 4 cm in over the tyre's outer edge below its hubs: a third figure, how far in
# from the tyre's outer face points move out (1.5 cm when not given).
# The Halyard Aft's front arch wraps in low ahead of the tyre, 3 cm in from its outer face.
HANG_CLEAR = {"serene": (0.06, 0.006), "lxshirane": (0.035, 0.006, 0.045), "t3halaft": (0.06, 0.006, 0.04)}
# Cars whose belly pan has a slot for each front tyre drawn tight round it at rest (car key: drop m, margin): the
# slot's ends are moved fore and aft until the tyre hanging that far clears them. The Salt Spear's enclosed front
# wheels drop through slots in its floor.
SLOT_CLEAR = {"aksaltspear": (0.04, 0.006)}


def clear_slots(body, drop, margin):
    """Moves the body points across a tyre's width that it would meet hanging up to drop below rest forward or back
    along the car, out to the tyre's circle plus margin (the ends of a slot in the floor)."""
    moved = 0
    for x, y, z, R, hw in ARCHES:
        for P in body.P:
            for d in np.linspace(0.0, drop, 9):
                q = P - np.array([x, y - d, z])
                r = R + margin
                hit = (np.abs(q[:, 0]) < hw + margin) & (np.abs(q[:, 1]) < r) & (np.hypot(q[:, 1], q[:, 2]) < r)
                if hit.any():
                    out = np.sqrt(np.maximum(r * r - q[hit, 1] ** 2, 0.0))
                    P[hit, 2] = z + np.where(q[hit, 2] >= 0.0, out, -out)
                    moved += int(hit.sum())
    if moved:
        print("  moved %d floor points clear of the hanging tyres" % moved)


def clear_hanging(body, drop, margin, band=0.015):
    """Moves the body points that a tyre hanging up to drop below rest would touch outboard of it (they lie
    by the tyre's outer face: the arch lip), clear by margin."""
    moved = 0
    for x, y, z, R, hw in ARCHES:
        side = 1.0 if x > 0 else -1.0
        for P in body.P:
            for d in np.linspace(0.0, drop, 13):
                q = P - np.array([x, y - d, z])
                hit = (side * q[:, 0] > hw - band) & (side * q[:, 0] < hw + margin) & (np.hypot(q[:, 1], q[:, 2]) < R + margin)
                if hit.any():
                    P[hit, 0] = x + side * (hw + margin)
                    moved += int(hit.sum())
    if moved:
        print("  moved %d body points clear of the hanging tyres" % moved)


# Body points a tyre would brush, steered and going up through its bump (car key: margin, bump m or None for the
# file's own). The true-to-life files draw some arches tight round the tyre (the Tanuki 22's rear lip sat 5-7 mm
# inside it at 20 degrees of lock); the low ones (F2, Falcata, Hexen, La Reina) also get room for 6 cm of bump,
# which a 9 cm parking-lot bump needs.
STEER_CLEAR = {k: (0.006, None) for k in ("t1tanuki", "t1lindau", "t1hayate", "t1wren", "t1baron3s", "t1ramp", "t1hal",
                                          "t1bra", "t1ves")}
STEER_CLEAR.update({k: (0.006, 0.06) for k in ("t1f2", "t1fal", "t1hexen", "t1reina")})
# The luxury pack's older and softer cars: their liners sit 5 cm over the tyres, and a parking-lot bump needs 7.
STEER_CLEAR.update({k: (0.006, 0.07) for k in ("lxsovereign1", "lxgrandeight", "lxmerrow", "lximperatrice", "lxsovereign5",
                                                "lxmerrivale", "lxshirane")})
# vvslov's true-to-life group 2 (12-25): every car whose tyre brushed its arch by 2-6 mm somewhere in its travel, and
# the Baron 2.0 Turbo (a 1973 car with tight arches: 3 cm of bump left it on its stops over a parking-lot bump).
STEER_CLEAR.update({k: (0.006, None) for k in ("t2bast77", "t2stick", "t2b46", "t2barons5", "t2kanzler", "t2roninf", "t2tengu",
                                                "t2g1sport", "t2zephmk1", "t2zephr1", "t2zephvtr", "t2pulce", "t2leggera",
                                                "t2muster")})
STEER_CLEAR["t2baron2t"] = (0.006, 0.06)
STEER_CLEAR["t3regatta"] = (0.006, 0.07)  # a soft 2-tonne 1971 coupe: 5 cm of bump left it on its stops over a lot bump
# The airport set's minivans and old hatch (12-26): tyres 6-9 mm into the arch liner at full lock (the Fernway's handoff
# notes it: "within millimetres of the plastic under the hood").
STEER_CLEAR.update({k: (0.006, None) for k in ("homeward", "fernway", "thimble")})
# Group 3 (12-26): the cars whose tyre brushed its arch somewhere in its travel (the Rampart 400 at 22 degrees of lock).
STEER_CLEAR.update({k: (0.006, None) for k in ("t3croft90", "t3tableland", "t3lareinass", "t3ramp67", "t3kurier", "t3hopper",
                                                "t3coyle34", "t3halaft")})
# The "any kind" set's bubble car (12-27): its 10 inch tyres sit 1-2 cm under the arch lips; 5 cm of bump wanted.
STEER_CLEAR["akbubble"] = (0.006, 0.05)
# The Salt Spear's front spats hug the tyre: steered its 6 degrees at rest, it met their inner faces.
STEER_CLEAR["aksaltspear"] = (0.006, 0.04)
# vvslov's RVs (12-27): built with their whole steering, the tie rods are part of the body and stand still while the
# knuckles steer: at full lock the tyre's inner edge runs 2-6 cm into the rod's end (and the Wander's beam). Their
# points move clear, as the arch liners' do.
STEER_CLEAR.update({k: (0.006, None) for k in ("rvnomad", "rvfern", "rvwander", "rvwandere", "rvhako", "rvband", "rvbw74",
                                                "rvcre31", "rvhouse")})
# Cars whose wings are part of an opening piece (the Falcata's front and rear clamshells): those pieces too.
STEER_PIECES = {"t1fal": ("hood", "trunk")}


def clear_steered(body, bump, lock, margin):
    """Moves the body points that a tyre (a front one steered lock to lock), from rest up to full bump, would pass
    through to the nearer of its tread (out along the wheel's own radius) or its sidewall, clear by margin. Only
    points within 4 cm of getting out move: the arch lip and the wheelhouse walls, never the suspension inside."""
    moved = 0
    front = max(a[2] for a in ARCHES) - 0.01
    for x, y, z, R, hw in ARCHES:
        steers = np.radians(np.linspace(-lock, lock, 17)) if z > front else [0.0]  # (the rear wheels don't steer)
        for P in body.P:
            for _ in range(4):  # a point pushed clear at one angle can land in the tyre's way at another: sweep again
                before = moved
                for a in steers:
                    c, s = np.cos(a), np.sin(a)
                    for lift in np.linspace(0.0, bump, 7):
                        q = P - np.array([x, y + lift, z])
                        across = q[:, 0] * c - q[:, 2] * s
                        along = q[:, 0] * s + q[:, 2] * c
                        r = np.hypot(q[:, 1], along)
                        out_r = R + margin - r                  # how far to the tread
                        out_s = hw + margin - np.abs(across)    # how far to the sidewall
                        hit = (out_r > 0) & (out_s > 0) & (np.minimum(out_r, out_s) < 0.04) & (r > 0.5 * R)
                        if not hit.any():
                            continue
                        al, up, ac = along[hit], q[hit, 1], across[hit]
                        radial = out_r[hit] <= out_s[hit]
                        k = np.where(radial, (R + margin) / r[hit], 1.0)
                        al, up = al * k, up * k
                        ac = np.where(radial, ac, np.sign(ac + 1e-9) * (hw + margin))
                        P[hit, 0] = x + ac * c + al * s
                        P[hit, 1] = y + lift + up
                        P[hit, 2] = z - ac * s + al * c
                        moved += int(hit.sum())
                if moved == before:
                    break
    if moved:
        print("  moved %d body points clear of the tyres" % moved)


# Hoods and trunks whose swing brushes hidden inner metal near the hinge (car keys). The true-to-life files model
# the inner panels under a lid to within a few millimetres of its skin ("closed bonnet touches hidden inner metal
# along its edges"), so the first 15 degrees of opening scraped them.
LID_CLEAR = ("t1baron3s", "t1kitsune86", "t1ronin", "t1ramp")


def clear_lids(near, moving, margin=0.006, drop=0.008):
    """Lowers the body points that a hood or trunk passes on its way open (within margin of its swept skin, the
    hinge line left out as check.py does), when they lie under the closed lid where nobody sees them."""
    body = near[""][0]
    cell = margin
    code = lambda K: (K[:, 0] * 73856093) ^ (K[:, 1] * 19349663) ^ (K[:, 2] * 83492791)  # noqa: E731
    moved = 0
    for name, m in moving.items():
        if not name.startswith(("hood", "trunk")) or name not in near or not near[name][0].P:
            continue
        L = np.unique(np.concatenate(near[name][0].P), axis=0)
        piv = np.asarray(m["pivot"], float); ax = np.asarray(m["axis"], float); ax /= np.linalg.norm(ax)
        rel = L - piv
        L = L[np.linalg.norm(rel - np.outer(rel @ ax, ax), axis=1) > 0.08]
        lo, hi = L.min(0), L.max(0)
        swept = []
        for k in range(1, 11):
            t = np.radians(float(m.get("open", 0.0)) * k / 10.0)
            K = np.array([[0, -ax[2], ax[1]], [ax[2], 0, -ax[0]], [-ax[1], ax[0], 0]])
            R = np.eye(3) + np.sin(t) * K + (1 - np.cos(t)) * K @ K
            swept.append((L - piv) @ R.T + piv)
        have = np.unique(code(np.floor(np.concatenate(swept) / cell).astype(np.int64)))
        for P in body.P:
            under = (P[:, 0] > lo[0] + 0.01) & (P[:, 0] < hi[0] - 0.01) & (P[:, 2] > lo[2] + 0.01) & (P[:, 2] < hi[2] - 0.01) & (P[:, 1] < hi[1])
            for _ in range(4):
                km = np.floor(P / cell).astype(np.int64)
                hit = np.zeros(len(P), bool)
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        for dz in (-1, 0, 1):
                            hit |= np.isin(code(km + np.array([dx, dy, dz])), have)
                hit &= under
                if not hit.any():
                    break
                P[hit, 1] -= drop
                moved += int(hit.sum())
    if moved:
        print("  lowered %d hidden points under the lids clear of their swing" % moved)


def two_sided(a):
    P, N, C, M, U, T = a
    # The inner face of a painted skin is the door's shut face and inner panel: painted body colour on the real
    # car, but without the metallic flake and its mirror-like clear coat, which, facing the dark cabin and road,
    # read as patchy black beside the blue (the Seraph's open doors).
    Ub = U.copy()
    Ub[M == PAINT, 1] = -1.0  # uv.y -1: the shaders' satin inner coat
    return (np.concatenate([P, P]), np.concatenate([N, -N]), np.concatenate([C, C]), np.concatenate([M, M]),
            np.concatenate([U, Ub]), np.concatenate([T, T[:, ::-1] + len(P)]))



def mark_inside(meshes, sill=0.30, margin=0.05, ref=None):
    """uv.y -1 on the surfaces inside the car (cabin, bay, door cards, lid undersides): the shaders cake road
    mud on dark plain plastic unless it is marked so, which put brown blotches over handed-over
    cars' seats, dash, door cards and bay walls. Inside = above the sill line, inside the body's
    outline (its width at that length, less a margin) and away from the wheel arches, which keep
    their mud with the tyres and lower trim."""
    body = [a for nm, a in meshes if nm == "body"]
    if ref is None and not body:
        return meshes
    B = ref if ref is not None else body[0][0]
    z0, z1 = float(B[:, 2].min()), float(B[:, 2].max())
    bins = np.linspace(z0, z1, 41)
    ext = np.array([np.abs(B[(B[:, 2] >= bins[i]) & (B[:, 2] <= bins[i + 1]), 0]).max(initial=0.0) for i in range(40)])
    out = []
    for nm, a in meshes:
        if nm.startswith(("wheel_", "brake_", "glass_")):
            out.append((nm, a)); continue
        P, N, C, M, U, T = a
        k = np.clip(np.searchsorted(bins, P[:, 2]) - 1, 0, 39)
        inside = (P[:, 1] > sill) & (np.abs(P[:, 0]) < ext[k] - margin) & (P[:, 2] > z0 + 0.15) & (P[:, 2] < z1 - 0.15)
        for (ax, ay, az, rad, _w) in ARCHES:
            near = ((P[:, 1] - ay) ** 2 + (P[:, 2] - az) ** 2 < (rad + 0.12) ** 2) & (np.abs(P[:, 0]) > abs(ax) - 0.3)
            inside &= ~near
        # plain and metal inside; paint where it faces in (a lid's underside, a door's inner skin): the satin
        # inner coat, which the shaders' grime and rust masks leave alone too
        side = np.sign(P[:, 0]) * N[:, 0]
        within = (np.abs(P[:, 0]) < ext[k] + .02) & (P[:, 2] > z0 - .02) & (P[:, 2] < z1 + .02)
        inner = within & ((M == PAINT) | (M == PLAIN) | (M == METAL)) & (((N[:, 1] < -.4) & (P[:, 1] > .6)) | ((side < -.5) & (P[:, 1] > sill)))
        sel = ((inside & ((M == PLAIN) | (M == METAL))) | inner) & (U[:, 1] > -1.5)   # (-2: a cabin clear coat, kept)
        if sel.any():
            U = U.copy(); U[sel, 1] = -1.0
        out.append((nm, (P, N, C, M, U, T)))
    return out

def convert(src, out_root, slug=None):
    key = os.path.basename(os.path.normpath(src))
    spec = json.load(open(os.path.join(src, key + ".json")))
    r = spec["redline"]
    slug = slug or key
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    groups = groups_of(r)

    full = Glb(os.path.join(src, key + ".glb"))
    lods = Glb(os.path.join(src, key + "_lods.glb"))
    index = {n.get("name", ""): k for k, n in enumerate(full.j["nodes"])}
    centre = {c: full.world[index["wheel_" + c]][:3, 3].copy() for c in CORNERS}
    tf = r.get("tyre_front") or r.get("tyre")
    tr = r.get("tyre_rear") or tf
    size = lambda t: (t["radius"], t["width"]) if isinstance(t, dict) else (t[0], t[1])  # noqa: E731
    ARCHES[:] = [(centre[c][0], centre[c][1], centre[c][2]) + tuple(np.multiply(size(tf if c[0] == "F" else tr), (1.0, 0.5)))
                 for c in CORNERS]

    # The full car, piece by piece.
    near = collect(full, groups)
    bump = float(r.get("suspension_bump") or 0.05)
    lock = float(r.get("steer_lock") or 34.0)
    if key in HANG_CLEAR:
        clear_hanging(near[""][0], *HANG_CLEAR[key])
    if key in SLOT_CLEAR:
        clear_slots(near[""][0], *SLOT_CLEAR[key])
    if key in LID_CLEAR:
        clear_lids(near, r["moving"])
    if key in STEER_CLEAR:
        margin, room = STEER_CLEAR[key]
        for piece in ("",) + STEER_PIECES.get(key, ()):
            clear_steered(near[piece][0], room or bump, lock, margin)
    arch = liners(bump, lock)
    plate = Mesh()
    if not any(full.material(i)["name"] == "plate" for i in range(len(full.j["materials"]))):
        add_plate(near[""][0], plate, full.path)
    arch = join(arch, plate)
    near[""] = (join(near[""][0], arch), near[""][1])
    meshes = []
    for piece, (solid, glass) in sorted(near.items()):
        if piece.startswith("wheel_") or piece.startswith("knuckle_"):
            continue
        nm = piece or "body"
        if solid.P:
            a = solid.arrays()
            if nm.startswith(TWO_SIDED):
                a = two_sided(a)
            meshes.append((nm, a))
        if glass.P:
            meshes.append(("glass_" + nm, glass.arrays()))
    meshes.append(("wheel_front", near["wheel_FL"][0].shifted(centre["FL"]).arrays()))
    meshes.append(("wheel_rear", near["wheel_RL"][0].shifted(centre["RL"]).arrays()))
    for name, c in (("brake_front", "FL"), ("brake_rear", "RL")):
        if "knuckle_" + c in near:  # (a car whose back hubs are part of its axle or body has no back knuckle)
            meshes.append((name, near["knuckle_" + c][0].shifted(centre[c]).arrays()))
    meshes = mark_inside(meshes)
    write_pack(os.path.join(out, slug + ".near.carpack"), meshes)
    near_tris = sum(a[5].shape[0] for _, a in meshes)

    # The light pack: LOD1 body and glass, LOD2 mid, LOD3 far, light wheels.
    light = []
    lod = {}
    for level in (1, 2, 3):
        parts = collect(lods, groups, strip="_LOD%d" % level, only="_LOD%d" % level)
        lod[level] = parts
    body1 = join(arch, *[s for p, (s, gl) in lod[1].items() if not p.startswith(("wheel_", "knuckle_"))])
    glass1 = join(*[gl for p, (s, gl) in lod[1].items() if not p.startswith(("wheel_", "knuckle_"))])
    mid = opaque(join(*[m for p, (s, gl) in lod[2].items() if not p.startswith(("wheel_", "knuckle_")) for m in (s, gl)]), "drop")
    far = opaque(join(*[m for p, (s, gl) in lod[3].items() if not p.startswith(("wheel_", "knuckle_")) for m in (s, gl)]))
    light.append(("body", body1.arrays()))
    if glass1.P:
        light.append(("glass", glass1.arrays()))
    light.append(("mid", mid.arrays()))
    far_arrays = thinned_far(far.arrays())
    light.append(("far", far_arrays))

    def wheel(level, c):
        if "wheel_" + c in lod[level]:
            return lod[level]["wheel_" + c][0].shifted(centre[c])
        return None

    light.append(("wheel_front", wheel(1, "FL").arrays()))
    light.append(("wheel_rear", wheel(1, "RL").arrays()))
    light.append(("wheel_front_far", (wheel(2, "FL") or wheel(1, "FL")).arrays()))
    light.append(("wheel_rear_far", (wheel(2, "RL") or wheel(1, "RL")).arrays()))
    for name, c in (("brake_front", "FL"), ("brake_rear", "RL")):
        k = lod[1].get("knuckle_" + c)
        if k and k[0].P:
            light.append((name, k[0].shifted(centre[c]).arrays()))
    light = mark_inside(light)
    write_pack(os.path.join(out, slug + ".carpack"), light)

    # The supercars' files (second batch) name a few things differently: tyre_front, suspension_bump (the bump
    # alone), no mass.
    tyre_f = r.get("tyre") or r["tyre_front"]
    bump = r["suspension_travel"] if "suspension_travel" in r else r["suspension_bump"]
    def named(name, key, slug):
        name = RENAMED.get(name, name)
        make = slug.split("-")[0].title()
        bare = key in MAKE_FROM_SLUG or key.startswith(TRUE_TO_LIFE)
        return make + " " + name if bare and not name.lower().startswith(make.lower()) else name

    def sized(size, key, body):
        P = body.arrays()[0]
        fix = SIZE_FIX.get(key, (None, None))
        return [fix[0] or size[0], fix[1] or size[1], roof_of(P, size[2]) if key in ROOF_FROM_BODY else size[2]]

    info = {
        "source": key, "name": RENAMED_SLUG.get(slug) or named(spec.get("name"), key, slug), "game_id": r.get("game_id", -1), "size": sized(r["size"], key, body1),
        "wheelbase": r["wheelbase"], "front_axle_z": r["front_axle_z"], "rear_axle_z": r["rear_axle_z"],
        "track_front": r["track_front"], "track_rear": r["track_rear"], "tyre": tyre_f, "tyre_rear": r.get("tyre_rear"),
        "wheel_centres": {c: [round(float(v), 4) for v in centre[c]] for c in CORNERS},
        "steer_lock": r["steer_lock"], "suspension_travel": bump, "mass_kg": r.get("mass_kg", 0), "drive": r["drive"],
        "paint": paint_colour(full), "beacons": beacons_of(full), "seats": r["seats"], "points": r["points"], "pieces": parts_json(r, full, groups, key),
        "triangles": {"near": int(near_tris), "light": int(body1.triangles() + glass1.triangles()), "mid": int(mid.triangles()), "far": int(len(far_arrays[5]))},
    }
    write_parts(os.path.join(out, slug + ".parts"), info)
    return info


def beacons_of(g):
    """[(red?, lo, hi)]: the box round each piece's red and blue beacons (lamp_beacon_*), where the game flashes."""
    out = {}
    for name, w, prims in g.nodes():
        for P, N, T, m in prims:
            nm = g.material(m)["name"] if m >= 0 else ""
            if nm in ("lamp_beacon_red", "lamp_beacon_blue"):
                # One box per piece, side and end (a police car's grille lamps and rear-deck lamps share a mesh).
                c = P[T].mean(1)
                for sx in (True, False):
                    for sz in (True, False):
                        sel = T[((c[:, 0] > 0) == sx) & ((c[:, 2] > 0) == sz)]
                        if not len(sel):
                            continue
                        Q = P[sel.ravel()]
                        k = (name, nm.endswith("red"), sx, sz)
                        lo, hi = out.get(k, (Q.min(0), Q.max(0)))
                        out[k] = (np.minimum(lo, Q.min(0)), np.maximum(hi, Q.max(0)))
    return [(k[1], [round(float(v), 4) for v in lo], [round(float(v), 4) for v in hi]) for k, (lo, hi) in sorted(out.items())]


def paint_colour(g):
    """The handed-over colour of the car's paint (sRGB), or None."""
    for k in range(len(g.j["materials"])):
        m = g.material(k)
        if m["name"] == "paint":
            return [round(float(v), 4) for v in srgb(m["color"][:3])]
    return None


def write_parts(path, i):
    """The game's reader (game/src/NewSetCars.cpp) takes one thing per line: a word, then numbers."""
    f = lambda v: " ".join("%.5g" % float(x) for x in v)  # noqa: E731
    tr = i["tyre_rear"] or i["tyre"]
    L = ["# %s (%s), from tools/cars/newset/convert.py: how its pieces move" % (i["name"], i["source"]),
         "size " + f(i["size"]), "wheelbase %.5g" % i["wheelbase"], "axles " + f([i["front_axle_z"], i["rear_axle_z"]]),
         "track " + f([i["track_front"], i["track_rear"]]), "tyre " + f([i["tyre"]["radius"], i["tyre"]["width"], i["tyre"]["rim_radius"]]),
         "tyre_rear " + f([tr["radius"], tr["width"], tr["rim_radius"]]), "lock %.5g" % i["steer_lock"], "travel %.5g" % i["suspension_travel"],
         "mass %.5g" % i["mass_kg"], "drive " + i["drive"]]
    for red, lo, hi in i.get("beacons", []):
        L.append("beacon %s %s %s" % ("red" if red else "blue", f(lo), f(hi)))
    if i.get("paint") is not None:
        L.append("paint " + f(i["paint"]))  # the colour it was handed over in (sRGB)
    for c, v in i["wheel_centres"].items():
        L.append("wheel %s %s" % (c, f(v)))
    for k, v in i["seats"].items():
        L.append("seat %s %s" % (k, f(v)))
    for k, v in i["points"].items():
        L.append("point %s %s" % (k, f(v)))
    for p in i["pieces"]:
        if p.get("ease"):
            L.append("ease %s %.5g" % (p["name"], p["ease"]))
    for p in i["pieces"]:
        if p.get("path"):
            L.append("path %s %s" % (p["name"], " ".join(f(q) for q in p["path"])))
    for p in i["pieces"]:
        tab = " ".join(f(t) for t in p.get("table", []))
        L.append("piece %s %s %s %s %s %.5g %.5g %d %.5g%s" % (p["name"], p["parent"] or "-", p["driver"], f(p["pivot"]), f(p["axis"]),
                 p.get("degrees", 0.0), p.get("slide", 0.0), p.get("corner", -1), p.get("reach", 0.0), (" " + tab) if tab else ""))
    open(path, "w").write("\n".join(L) + "\n")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    i = convert(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug or i["source"], i["triangles"], "pieces", len(i["pieces"]))
