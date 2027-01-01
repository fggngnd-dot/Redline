#!/usr/bin/env python3
"""Checks a handed-over car's packs the way the game will use them (tools/cars/newset/convert.py makes them).

    python3 tools/cars/newset/check.py toyoyo-calmly dodgy-chargeback ...

1. Every mesh of both packs: no NaN, unit normals, only car materials, indices in range, few zero-area
   triangles, faces wound to agree with their normals.
2. The wheels (tools/cars/check_wheels.py's sweep): each tyre steered lock to lock, up to full bump and down to
   full droop, against the full body with every door, lid and window shut. Lock, springs and travel are the
   ones in assets/handling/handling.txt, sizes from the car's .parts file.
3. The doors, hood and trunk swung open in ten steps: how close each comes to the body (points of the
   moving piece within 2 mm of the fixed body, away from its own hinge line and shut line, are a touch).
Needs only numpy.
"""
import math
import os
import re
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def pack_folder(slug):
    """A vehicle's pack folder: REDLINE_VEHICLE_PACKS/<slug> (packs out of Redline-Vehicles: cmake/VehiclePacks.cmake),
    else assets/cars/<slug> where a pack is still being built."""
    there = os.path.join(os.environ.get("REDLINE_VEHICLE_PACKS", ""), slug)
    return there if os.environ.get("REDLINE_VEHICLE_PACKS") and os.path.isdir(there) else os.path.join(REPO, "assets", "cars", slug)
sys.path.insert(0, os.path.join(HERE, ".."))
import check_wheels  # noqa: E402

CAR_MATERIALS = {0, 6, 11, 12, 13, 14}
# A hanging wheel (only ever off the ground) may graze the very ends of a tight arch lip by this much: the
# realistic set's arches (first-24-cars) hug the tyre so closely that its lower ends sit inside the tyre's circle
# once it drops the 30 mm every wheel must (check_wheels.travel_of). Never seen, and only in the air.
DROOP_GRAZE_MM = 3.5
WITH_WHEEL = re.compile(r"^(glass_)?(wheel_|brake_|arm_|axle_|knuckle_)")


def read(path):
    d = open(path, "rb").read()
    assert d[:8] == b"RLCARPK3", path
    at, out = 12, {}
    for _ in range(struct.unpack_from("<I", d, 8)[0]):
        n, = struct.unpack_from("<I", d, at); nm = d[at + 4:at + 4 + n].decode(); at += 4 + n
        nv, ni = struct.unpack_from("<II", d, at)
        lo, ex = np.frombuffer(d, "<f4", 3, at + 8), np.frombuffer(d, "<f4", 3, at + 20)
        z, = struct.unpack_from("<I", d, at + 32)
        raw = np.frombuffer(zlib.decompress(d[at + 36:at + 36 + z]), np.uint8); at += 36 + z; p = 0

        def take(cnt, kind):
            nonlocal p
            s = np.dtype(kind).itemsize; a = raw[p:p + cnt * s].reshape(s, cnt).T.copy().view(kind).ravel(); p += cnt * s
            return np.cumsum(a, dtype=kind)
        P = np.stack([take(nv, "<u2") for _ in range(3)], 1) / 65535 * ex + lo
        u, v = [take(nv, "<u2") / 65535 * 2 - 1 for _ in range(2)]
        w = 1 - np.abs(u) - np.abs(v); t = np.maximum(-w, 0)
        N = np.c_[u - np.where(u >= 0, t, -t), v - np.where(v >= 0, t, -t), w]
        N /= np.maximum(np.linalg.norm(N, axis=1, keepdims=True), 1e-12)
        C = np.stack([take(nv, "u1") for _ in range(3)], 1) / 255; M = take(nv, "u1")
        U = np.stack([take(nv, "<u4").view("<f4") for _ in range(2)], 1); T = take(ni, "<u4").reshape(-1, 3)
        out[nm] = dict(P=P, N=N, C=C, M=M, U=U, T=T)
    return out


def sane(name, m):
    P, N, M, T = m["P"], m["N"], m["M"], m["T"]
    bad = []
    if not np.isfinite(P).all():
        bad.append("points not finite")
    if len(T) and T.max() >= len(P):
        bad.append("index out of range")
    extra = set(np.unique(M).tolist()) - CAR_MATERIALS
    if extra:
        bad.append("materials %s" % sorted(extra))
    if len(T):
        a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
        f = np.cross(b - a, c - a); area = np.linalg.norm(f, axis=1)
        if (area < 1e-12).mean() > 0.02:
            bad.append("%.1f%% zero-area triangles" % (100 * (area < 1e-12).mean()))
        n = N[T].sum(1); agree = (f * n).sum(1)
        ok = area > 1e-10
        flipped = (agree[ok] < 0).mean() if ok.any() else 0.0
        if flipped > 0.05:
            bad.append("%.0f%% of faces wound against their normals" % (100 * flipped))
    return bad


def parts(slug):
    spec = {"pieces": {}}
    for line in open(os.path.join(pack_folder(slug), slug + ".parts")):
        w = line.split()
        if not w or w[0].startswith("#"):
            continue
        if w[0] == "piece":
            spec["pieces"][w[1]] = dict(parent=w[2], driver=w[3], pivot=np.array(list(map(float, w[4:7]))),
                                        axis=np.array(list(map(float, w[7:10]))), degrees=float(w[10]), slide=float(w[11]))
        elif w[0] == "path":
            v = np.array(list(map(float, w[2:])))
            # (rows of 4, a way point and its turn, when the count won't split in threes: NewSetCars.cpp reads both)
            spec.setdefault("path", {})[w[1]] = v.reshape(-1, 4)[:, :3] if len(v) % 3 and not len(v) % 4 else v.reshape(-1, 3)
        elif w[0] == "ease":
            spec.setdefault("ease", {})[w[1]] = float(w[2])
        elif w[0] in ("wheel", "seat", "point"):
            spec.setdefault(w[0], {})[w[1]] = np.array(list(map(float, w[2:5])))
        else:
            spec[w[0]] = [float(x) if re.match(r"^-?[\d.]", x) else x for x in w[1:]]
    return spec


def handling(name):
    text = open(os.path.join(REPO, "assets", "handling", "handling.txt")).read()
    m = re.search(r"^\[car %s\]\n((?:(?!\[).*\n?)*)" % re.escape(name), text, re.M)
    out = {}
    for line in (m.group(1) if m else "").splitlines():
        if "=" in line:
            k, v = [s.strip() for s in line.split("=", 1)]
            out[k] = v
    return out


def slide_at(path, axis, slide, s):
    """Where a sliding piece is, share s of the way: along its track by distance, else straight along its axis."""
    if path is None or len(path) < 2:
        return np.asarray(axis) / np.linalg.norm(axis) * slide * s
    seg = np.linalg.norm(np.diff(path, axis=0), axis=1)
    left = s * seg.sum()
    for i, L in enumerate(seg):
        if left <= L and L > 1e-6:
            return path[i] + (path[i + 1] - path[i]) * (left / L)
        left -= L
    return path[-1]


def rot(axis, deg):
    a = axis / np.linalg.norm(axis); t = math.radians(deg); c, s = math.cos(t), math.sin(t)
    x, y, z = a
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


def touches(moving, fixed, cell=0.004):
    """How many points of moving lie within about a cell of a fixed point (hashed grid cells, no scipy)."""
    code = lambda K: (K[:, 0] * 73856093) ^ (K[:, 1] * 19349663) ^ (K[:, 2] * 83492791)  # noqa: E731
    have = np.unique(code(np.floor(fixed / cell).astype(np.int64)))
    km = np.floor(moving / cell).astype(np.int64)
    hit = np.zeros(len(moving), bool)
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            for dz in (-1, 0, 1):
                hit |= np.isin(code(km + np.array([dx, dy, dz])), have)
    return int(hit.sum())


_travel_of = check_wheels.travel_of


def travel_of(d, front):
    """check_wheels.travel_of for the handed-over cars (VehicleSettings::axleLoadSprings): each axle rises by the
    same bump (the travel less the softer axle's sag) and hangs its own sag plus the extra droop."""
    if "axleBump" not in d:
        return _travel_of(d, front)
    hz = d["frontSpringHz" if front else "rearSpringHz"]
    # Vehicle.cpp keeps a droop strap at least 3 cm below rest.
    return d["axleBump"], max(9.81 / (2.0 * math.pi * hz) ** 2 + d.get("extraDroop", 0.0), 0.03)


check_wheels.travel_of = travel_of


SHOULDER = 0.02  # m, the round of a tyre's shoulder between tread and sidewall


def wheel_check(d, P):
    """check_wheels.check, except at droop: there only the arch counts, wheels straight (the fixed strut, spring
    and brake lines stand where they do at rest, while on the real car their lower ends drop with the wheel; and a
    wheel hangs at full droop only off the ground, where its lock shows nothing)."""
    ok, clip, proud, notes = check_wheels.check(d, P)
    bump, droop = check_wheels.travel_of(d, True)
    # Bump and rest against everything; droop against the points outboard of the tyre's middle only.
    worst = 0.0
    keep = []
    for front in (True, False):
        track = d["frontTrack"] if front else d["rearTrack"]
        R = d["wheelRadius"] if front else d.get("rearWheelRadius", d["wheelRadius"])
        w = d["tyreWidth"] if front else d.get("rearTyreWidth", d["tyreWidth"])
        az = d["frontAxleZ"] if front else d["rearAxleZ"]
        b, dr = check_wheels.travel_of(d, front)
        lock = math.radians(d["maxSteerDegrees"])
        for side in (1.0, -1.0):
            cx = side * track * 0.5
            near = P[(np.abs(P[:, 0] - cx) < w + R) & (np.abs(P[:, 2] - az) < 2.0 * R) & (P[:, 1] < 2.0 * R + b + 0.05)]
            near = near[~check_wheels.carried(near, np.array([cx, R, az]), R, w * 0.5)]
            outboard = near[side * near[:, 0] > side * cx]
            for lift, pts in ((-dr, outboard), (0.0, near), (b * 0.5, near), (b, near)):
                for a in (np.linspace(-lock, lock, 9) if front and lift >= 0 else [0.0]):
                    q = pts - np.array([cx, R + lift, az]); c, s_ = math.cos(a), math.sin(a)
                    ax = q[:, 0] * c - q[:, 2] * s_; az_ = q[:, 0] * s_ + q[:, 2] * c; rad = np.hypot(q[:, 1], az_)
                    # The tyre's shoulders are rounded (~2 cm on a road tyre): a point in the square corner the
                    # tread and sidewall would make, but outside that round, touches nothing.
                    side_in, tread_in = w * 0.5 - np.abs(ax), R - rad
                    corner = (side_in < SHOULDER) & (tread_in < SHOULDER)
                    rounded = np.hypot(SHOULDER - side_in, SHOULDER - tread_in) < SHOULDER
                    inside = (side_in > 0) & (tread_in > 0) & (~corner | rounded)
                    if np.any(inside):
                        depth = np.minimum(R - rad[inside], w * 0.5 - np.abs(ax[inside])).max() * 1000
                        if depth > worst:
                            worst = depth
                            keep.append("%s %s clips %.0f mm (steer %.0f, lift %.0f mm)" % ("front" if front else "rear", "left" if side > 0 else "right", depth, math.degrees(a), lift * 1000))
    return worst <= check_wheels.CLIP_MM and proud <= check_wheels.PROUD_MM, worst, proud, keep


def fit(slug):
    """The most bump (m) the wheels can take with the handling file's lock and springs, clipping no more than check_wheels allows."""
    folder = pack_folder(slug)
    near = read(os.path.join(folder, slug + ".near.carpack"))
    spec = parts(slug)
    name = open(os.path.join(folder, slug + ".parts")).readline().split("# ")[1].split(" (")[0]
    hd = handling(name)
    tyre, rear = spec["tyre"], spec.get("tyre_rear", spec["tyre"])
    body = np.concatenate([m["P"] for nm, m in near.items() if not WITH_WHEEL.match(nm)])
    hz = max(float(hd.get("front_spring_hz", 1.5)), float(hd.get("rear_spring_hz", 1.5)))  # the stiffer axle rises most
    sag = 9.81 / (2 * math.pi * hz) ** 2
    best = None
    for mm in range(int(spec["travel"][0] * 1000), 20, -5):
        d = dict(frontTrack=spec["track"][0], rearTrack=spec["track"][1], wheelRadius=tyre[0], tyreWidth=tyre[1],
                 rearWheelRadius=rear[0], rearTyreWidth=rear[1], frontAxleZ=spec["axles"][0], rearAxleZ=spec["axles"][1],
                 suspensionTravel=mm / 1000 + sag, frontSpringHz=float(hd.get("front_spring_hz", 1.5)),
                 rearSpringHz=float(hd.get("rear_spring_hz", 1.5)), maxSteerDegrees=float(hd.get("max_steer_degrees", 34)),
                 axleBump=mm / 1000, extraDroop=float(hd.get("extra_droop", 0.0)))  # each axle rises the same bump (axleLoadSprings); its own droop
        ok, clip, proud, notes = wheel_check(d, body)
        if clip <= check_wheels.CLIP_MM:
            return mm / 1000, notes
        best = notes
    return None, best


def fit_droop(slug):
    """The most extra droop (m, up to 5 cm; VehicleSettings::extraDroop) a wheel can hang without touching the arch."""
    folder = pack_folder(slug)
    near = read(os.path.join(folder, slug + ".near.carpack"))
    spec = parts(slug)
    name = open(os.path.join(folder, slug + ".parts")).readline().split("# ")[1].split(" (")[0]
    hd = handling(name)
    tyre, rear = spec["tyre"], spec.get("tyre_rear", spec["tyre"])
    body = np.concatenate([m["P"] for nm, m in near.items() if not WITH_WHEEL.match(nm)])
    d = dict(frontTrack=spec["track"][0], rearTrack=spec["track"][1], wheelRadius=tyre[0], tyreWidth=tyre[1],
             rearWheelRadius=rear[0], rearTyreWidth=rear[1], frontAxleZ=spec["axles"][0], rearAxleZ=spec["axles"][1],
             suspensionTravel=float(hd.get("suspension_travel", 0.24)), frontSpringHz=float(hd.get("front_spring_hz", 1.5)),
             rearSpringHz=float(hd.get("rear_spring_hz", 1.5)), maxSteerDegrees=float(hd.get("max_steer_degrees", 34)))
    soft = min(d["frontSpringHz"], d["rearSpringHz"])
    d["axleBump"] = 0.0  # droop alone: any note is then a hanging wheel's (or a touch at rest)
    # From 5 cm past the spring's free length down to a droop strap 12 cm short of it, until the hanging wheel
    # touches nothing (vvslov: no clipping anywhere; check_wheels' 6 mm allowance isn't used here).
    for mm in range(50, -121, -5):
        d["extraDroop"] = mm / 1000
        ok, clip, proud, notes = wheel_check(d, body)
        if not [n for n in notes if "lift -" in n and float(n.split(" clips ")[1].split(" mm")[0]) > DROOP_GRAZE_MM]:
            return mm / 1000
    return None


def main(argv):
    if argv and argv[0] == "--fit-droop":
        for slug in argv[1:]:
            print(slug, "extra_droop", fit_droop(slug))
        return 0
    if argv and argv[0] == "--fit":
        for slug in argv[1:]:
            b, notes = fit(slug)
            print(slug, "bump", b, (notes or [])[-2:])
        return 0
    bad = 0
    for slug in argv:
        folder = pack_folder(slug)
        near, light = read(os.path.join(folder, slug + ".near.carpack")), read(os.path.join(folder, slug + ".carpack"))
        problems = []
        for which, pack in (("near", near), ("light", light)):
            for nm, m in pack.items():
                problems += ["%s %s: %s" % (which, nm, b) for b in sane(nm, m)]
        spec = parts(slug)
        name = open(os.path.join(folder, slug + ".parts")).readline().split("# ")[1].split(" (")[0]
        hd = handling(name if not name.startswith("Garland Ridgeback") else "Garland G-1500 Ridgeback")
        tyre, rear = spec["tyre"], spec.get("tyre_rear", spec["tyre"])
        d = dict(frontTrack=spec["track"][0], rearTrack=spec["track"][1], wheelRadius=tyre[0], tyreWidth=tyre[1],
                 rearWheelRadius=rear[0], rearTyreWidth=rear[1], frontAxleZ=spec["axles"][0], rearAxleZ=spec["axles"][1],
                 suspensionTravel=float(hd.get("suspension_travel", 0.24)), frontSpringHz=float(hd.get("front_spring_hz", 1.5)),
                 rearSpringHz=float(hd.get("rear_spring_hz", 1.5)), maxSteerDegrees=float(hd.get("max_steer_degrees", 34)))
        soft = min(d["frontSpringHz"], d["rearSpringHz"])
        d["axleBump"] = d["suspensionTravel"] - 9.81 / (2.0 * math.pi * soft) ** 2
        d["extraDroop"] = float(hd.get("extra_droop", 0.0))
        body = np.concatenate([m["P"] for nm, m in near.items() if not WITH_WHEEL.match(nm)])
        ok, clip, proud, notes = wheel_check(d, body)
        problems += notes[-4:] if not ok else []
        if not ok and os.environ.get("CHECK_NOTES"):
            print("   ", slug, notes[-3:])
        # Doors, hood and trunk: swung open, against the body.
        fixed = near["body"]["P"]
        swing = []
        for nm, pc in spec["pieces"].items():
            if not re.match(r"^(door\d|hood|trunk)$", pc["driver"]) or nm not in near:
                continue
            P = np.unique(near[nm]["P"], axis=0)  # (the opening panels carry a back face: the same points twice)
            P = P[:: max(1, len(P) // 40000)]
            # Leave out the hinge line and the shut line (they touch by design).
            slider = pc.get("slide", 0.0) > 0.0
            if not slider:
                rel = P - pc["pivot"]; ax = pc["axis"] / np.linalg.norm(pc["axis"])
                off = np.linalg.norm(rel - np.outer(rel @ ax, ax), axis=1)
                P = P[off > 0.08]
            near_body = fixed[(fixed[:, 0] > P[:, 0].min() - 0.6) & (fixed[:, 0] < P[:, 0].max() + 0.6) &
                              (fixed[:, 2] > P[:, 2].min() - 0.6) & (fixed[:, 2] < P[:, 2].max() + 0.6)]
            worst = 0
            for k in range(2, 11):
                if slider:  # along its track by distance, or straight along the axis (OneOffCars.cpp pathAt)
                    Q = P + slide_at(spec.get("path", {}).get(nm), pc["axis"], pc["slide"], k / 10.0)
                else:
                    R = rot(pc["axis"], pc["degrees"] * k / 10.0)
                    Q = (P - pc["pivot"]) @ R.T + pc["pivot"]
                # A door that swings up first eases out sideways, over the first 18% of its travel (OneOffCars.cpp).
                Q[:, 0] += spec.get("ease", {}).get(nm, 0.0) * min(1.0, k / 10.0 / 0.18)
                worst = max(worst, touches(Q, near_body))
            swing.append("%s %d" % (nm, worst))
            if worst > 200:
                problems.append("%s touches the body on its way open (%d points within 4 mm)" % (nm, worst))
        # From every seat and from outside, the way the game draws it (backs culled): nothing see-through (inside.py).
        try:
            if HERE not in sys.path:
                sys.path.insert(0, HERE)
            import inside
            looks = inside.look(slug, folder)
            for seat, (every, up, _, _) in looks.items():
                if seat == "outside":
                    if every > inside.MAX_OUT:
                        problems.append("%.1f%% see-through from outside: run reface.py" % (100 * every))
                elif every > inside.MAX_BACK or up > inside.MAX_UP:
                    problems.append("%s: %.1f%% see-through from inside (%.1f%% looking up): run reface.py" % (seat, 100 * every, 100 * up))
        except ImportError as e:
            print("    (no %s here: the see-through check from the seats is left out)" % e.name)
        tris = sum(len(m["T"]) for m in near.values())
        ok = not problems
        print("%-26s %s  %d triangles near; wheels: deepest clip %.0f mm, tyre past fender %.0f mm; swing touches: %s" % (
            slug, "ok  " if ok else "FAIL", tris, clip, proud, ", ".join(swing)))
        for p in problems[:8]:
            print("    " + p)
        bad += 0 if ok else 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
