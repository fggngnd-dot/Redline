"""Builds the one-offs: game packs, measurements, .blend files and pictures.

    python build.py [ids...] --out DIR --look front,rear        pictures
    python build.py [ids...] --out DIR --pack                   the game packs (AO at 32 samples), measurements and .blend
"""
import argparse, glob, importlib, json, os, struct, sys, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render import *
import render
from car import *
import check

def game_slug(maker, name):
    """The game's own rule (buildings/Collection.cpp slugOf)."""
    import re
    return re.sub(r"[ -]+", "-", re.sub(r"[^a-z0-9 -]", "", (maker + " " + name).lower())).strip("-")


def load():
    C = {}
    for m in sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "specs_*.py"))): C.update(importlib.import_module(os.path.basename(m)[:-3]).CARS)
    import edges, interiors
    def one(i, f):
        def g(): S = f(); S["id"] = i; S["game"] = game_slug(S["maker"], S["name"]); return interiors.apply(edges.apply(S))
        return g
    return {i: one(i, f) for i, f in C.items()}


def set_wheels(S, W):
    o = {}
    for n, z, t in (("front", S["zf"], S["trf"]), ("rear", S["zr"], S["trr"])):
        R = S["R"] if n == "front" else S.get("Rr", S["R"])
        for k in ("wheel_", "brake_"):
            o[k + n + "_left"] = W[k + n].moved(t=(t / 2, R, z)); o[k + n + "_right"] = W[k + n].moved(rot((0, 1, 0), 180) if k == "wheel_" else np.diag([-1., 1, 1]), (-t / 2, R, z))
    return o


VIEWS = {"under": ((2.2, -1.2, 3.0), (0, .25, .2), 58), "bay": ((1.9, 2.4, 3.4), (0, .75, 1.5), 42), "cowl": ((1.6, 2.2, 2.6), (.2, 1.25, .9), 45), "front": ((3.6, 1.45, 5.6), (0, .52, .1), 52), "rear": ((-3.6, 1.7, -5.6), (0, .52, 0), 52), "side": ((9, .95, 0), (0, .62, 0), 62), "nose": ((.9, .8, 4.6), (0, .55, 1.2), 50), "rq": ((-2.6, 1.9, -2.6), (-.3, .95, -.6), 60), "top": ((.01, 9, 0), (0, 0, 0), 62), "in": ((.05, 1.12, -.75), (.12, .80, .5), 20), "cab": ((1.9, 1.62, -.4), (-.1, .72, .4), 28), "qtr": ((2.7, 1.25, -2.4), (.8, .85, -1.2), 32), "fnd": ((2.6, .8, 3.0), (.8, .5, 1.9), 32), "roof": ((2.6, 2.3, .4), (.7, 1.3, .1), 30)}

def look_at(S, M, W, path, views=("front", "rear", "side"), res=(900, 520), samples=16):
    fresh(); studio(); s = int(S["paint"][0]) if False else None
    render.PAINT_COL = tuple(S["paint"]); bpy.data.materials.get("Paint")
    M = dict(M)
    if "bay" in views and "hood" in M and "hood" in S.get("_hinge", {}):   # the bay view shows the engine: the hood goes up
        from kit import Part, rot; h = S["_hinge"]["hood"]; R = rot(np.array(h["axis"], float), h["openDegrees"]); pv = np.array(h["pivot"], float); q = Part("hood")
        q.ch = [((ch[0] - pv) @ R.T + pv, ch[1] @ R.T, *ch[2:]) for ch in M["hood"].ch]; M["hood"] = q
    for k, p in {**M, **set_wheels(S, W)}.items(): to_object(p, k)
    k = max(1, S["L"] / 4.7)
    for v in views:
        fl = bpy.data.objects.get("floor"); (setattr(fl, "hide_render", v == "under") if fl else None)
        e, t, l = VIEWS[v]; shot("%s_%s.jpg" % (path, v), np.array(e) * (k if v != "cab" else 1), t, l, res, samples)


def inside_lift(c, S, M, ao, floor=.70):
    """The bake shuts every door and the hood, so inside the cabin and the bay nearly every ray is stopped (AO about
    0.1) and the parts come out at 40% of their colour; the game then shades them again with its own sun, shadows and
    sky. Inside those two spaces only the near, contact part of the occlusion is kept: AO is lifted to floor + the rest."""
    import numpy as np
    C = S["cab"]; H = S.get("hood"); rad = S.get("radiator")
    for k, a in ao.items():
        if k not in M: continue
        P, N, Cc, Mm, U, T = M[k].arrays(); x, y, z = P.T; zc_ = np.clip(z, -c.L2, c.L2); Wz = np.asarray(c.W(zc_), float) * np.ones(len(z))
        roof = np.asarray(c.yc(zc_), float) * np.ones(len(z)) if c.gh else np.full(len(z), 9.)
        cab = (U[:, 1] < -.5) | ((z > C["back"] - .10) & (z < C["dash"] + .30) & (y > C["floor"] - .03) & (y < roof - .015) & (np.abs(x) < Wz - .05))
        bay = np.zeros(len(P), bool)
        if k == "engine": bay[:] = True
        elif H and S.get("engine") and not S["engine"].get("rear") and k in ("body", "exhaust"):
            z0 = float(c.z(H["d"][1])) - .05; z1 = float(c.z(rad[3])) + .05 if rad else float(c.z(H["d"][0]))
            bay = (z < max(z0, z1)) & (z > min(z0, z1)) & (y > S["clr"] + .02) & (np.abs(x) < Wz - .06)
        if k.startswith("door_"): cab |= np.abs(x) < Wz - .03                 # a door's inner card and pockets (its skin is paint)
        m = cab | bay; a[m] = floor + (1 - floor) * a[m]
        # Mark the plain parts in there as inside (uv.y -1): the game keeps road mud off them and gives them the
        # light that reaches a car's inside from every side (the lit shaders' car-inside lift).
        mark = m & (Mm == 0) & (np.abs(U[:, 1]) < .5); off = 0
        for j, ch in enumerate(M[k].ch):
            n = len(ch[0]); sel = mark[off:off + n]; off += n
            if sel.any(): u = np.array(ch[4], float); u[sel, 1] = -1.; M[k].ch[j] = ch[:4] + (u,) + ch[5:]


def make(i, make_spec, paint, out, samples=32, blend=True):
    """One car, all the way: detailed pieces with baked shadows, distance models, packs, measurements, .blend."""
    import pack
    t0 = time.time(); fresh(); S = make_spec(); S["paint"] = paint; c = Car(S); M = c.assemble(); W = c.wheels(); C = S["cab"]; hip = (C.get("hx", .36), C["hip"][1], C["hip"][0]); seats = [hip, (-hip[0], *hip[1:])] + ([(x, hip[1], C["rear"]) for x in (hip[0], -hip[0])] if C.get("rear") is not None else [])
    looks = []
    if "engine" in M:   # eyes over the open bay, as someone stands at the fenders and the nose with the hood up
        E = M["engine"].arrays()[0]; e0, e1 = E.min(0), E.max(0); ez = (e0[2] + e1[2]) / 2; yt = e1[1] + .55
        looks = [(sx * .55, yt, ez + dz) for sx in (-1, 1) for dz in (-.25, .25)] + [(0, yt, e1[2] + .55 * np.sign(ez))]
    turned = pack.face_out(M, seats, looks=looks); solid = {k: v for k, v in M.items() if "glass" not in k}
    ao = pack.bake(solid, samples, .30); inside_lift(c, S, M, ao); M = {k: pack.clean(pack.shade(v, ao[k]) if k in ao else v) for k, v in M.items()}
    for k in list(W): W[k] = pack.clean(pack.shade(W[k], pack.bake({k: W[k]}, samples, .10)[k]))
    print("  %s built and shaded %.0f s (%d triangles given a back where seen from behind)" % (i, time.time() - t0, sum(turned.values())), flush=True)
    S1 = make_spec(); S1["paint"] = paint; c1 = Car(S1, 1); m1 = c1.assemble(); b1 = pack.merge("body", [v for k, v in m1.items() if "glass" not in k]); g1 = pack.merge("glass", [v for k, v in m1.items() if "glass" in k])
    b1 = pack.decimate(b1, 58000, .012) if b1.tris() > 60000 else b1; pack.face_out({"body": b1}, seats, double_reach=0);   # (backs after the decimator: two sheets 1 mm apart make it collapse points across the gap)
    b1 = pack.shade(b1, pack.bake({"b": b1}, samples, .30)["b"]); w1 = c1.wheels(False)
    S2 = make_spec(); S2["paint"] = paint; c2 = Car(S2, 2); m2 = c2.assemble(); far = pack.decimate(pack.merge("far", m2.values()), 3800, .10); far = pack.shade(far, pack.bake({"b": far}, samples, .30)["b"])
    lod = {"body": b1, "glass": g1, "far": far}; [lod.update({k: pack.decimate(w1[k], 7000, .008) if w1[k].tris() > 7400 else w1[k], k + "_far": pack.decimate(w1[k], 700, .06)}) for k in ("wheel_front", "wheel_rear")]; [lod.update({k: pack.decimate(w1[k], 1500, .01)}) for k in ("brake_front", "brake_rear")]
    lod = {k: pack.clean(v) for k, v in lod.items()}; slug = S["game"]; os.makedirs(os.path.join(out, slug), exist_ok=True); b = os.path.join(out, slug, slug)
    near = {**M, **W}; pack.write(b + ".carpack", lod); pack.write(b + ".near.carpack", near)
    box = lambda parts: [np.concatenate([p.arrays()[0] for p in parts]).min(0), np.concatenate([p.arrays()[0] for p in parts]).max(0)]; bb = box([b1]); C = S["cab"]; r = lambda v: [round(float(x), 4) for x in v]
    F = dict(id=i, name=S["name"], maker=S["maker"], year=S["year"], slug=slug, length=round(float(S["L"]), 4), width=S["W"], height=S["H"], wheelbase=S["wb"], frontOverhang=S["foh"], frontTrack=S["trf"], rearTrack=S["trr"], wheelRadius=S["R"], rearWheelRadius=S.get("Rr", S["R"]), rimRadius=S["rim"], tyreWidth=S["tw"], rearTyreWidth=S.get("twr", S["tw"]), clearance=S["clr"],
             box=[r(bb[0]), r(bb[1])], driverHips=r((C.get("hx", .36), C["hip"][1], C["hip"][0])), steeringWheel=r(C["wheel"]), hinges=c.hinge, pivots=c.pivots, points=getattr(c, "points", []), triangles=dict(near={k: v.tris() for k, v in near.items()}, light={k: v.tris() for k, v in lod.items()}))
    F["trianglesUpClose"] = sum(v.tris() for v in M.values()) + 2 * sum(v.tris() for v in W.values()); F["movingParts"] = len([k for k in M if k not in ("body", "glass")]) + 8; json.dump(F, open(b + ".json", "w"), indent=1, default=float)
    if blend:
        sets = {}
        for n, z, tr in (("front", S["zf"], S["trf"]), ("rear", S["zr"], S["trr"])):
            R = S["R"] if n == "front" else S.get("Rr", S["R"])
            for sd, x in (("left", tr / 2), ("right", -tr / 2)):
                p = np.array([x, R, z])
                for k in ("wheel_", "brake_"): sets[k + n + "_" + sd] = (W[k + n].moved(t=p) if x > 0 else W[k + n].moved(rot((0, 1, 0), 180) if k == "wheel_" else np.diag([-1., 1, 1]), p), p)
        render.PAINT_COL = tuple(paint); pack.save_blend(os.path.join(out, slug + ".blend"), M, W, lod, c.hinge, S, sets)
    back = pack.read(b + ".near.carpack"); err = max(float(np.abs(back[k][0] - near[k].arrays()[0]).max()) for k in near); assert err < 1e-4 and all(len(back[k][5]) <= len(near[k].arrays()[5]) for k in near) and sum(len(back[k][5]) for k in near) >= .95 * sum(len(near[k].arrays()[5]) for k in near), err   # only stored-point slivers dropped
    print("%s: %d triangles up close, %d moving parts, light %s, packs %.2f + %.2f MB, %.0f s" % (i, F["trianglesUpClose"], F["movingParts"], F["triangles"]["light"], os.path.getsize(b + ".near.carpack") / 1e6, os.path.getsize(b + ".carpack") / 1e6, time.time() - t0), flush=True); return F


if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("ids", nargs="*"); ap.add_argument("--out", required=True); ap.add_argument("--look", default=""); ap.add_argument("--pack", action="store_true"); ap.add_argument("--no-blend", action="store_true"); ap.add_argument("--samples", type=int, default=16); a = ap.parse_args(); C = load(); os.makedirs(a.out, exist_ok=True)
    PAL = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "paints.json")))
    for i in a.ids or list(C):
        if a.pack: make(i, C[i], PAL[i], a.out, max(a.samples, 32), not a.no_blend); continue
        t = time.time(); fresh(); S = C[i](); S["paint"] = PAL[i]; c = Car(S); M = c.assemble(); W = c.wheels(); n = {k: v.tris() for k, v in M.items()}
        print(i, "%.0fs" % (time.time() - t), "total", sum(n.values()) + 2 * sum(v.tris() for v in W.values()), n, flush=True); check.fit(c, M, W); look_at(S, M, W, os.path.join(a.out, i), (a.look or "front,rear,side").split(","), samples=a.samples)
