"""Reads time-car.carpack and time-car.json back, exactly as the game does, and poses, checks and renders them.

    python packview.py DIR sweep            does any moving part hit the body on its way?
    python packview.py DIR render OUT key…  pictures (see VIEWS)
"""
import json, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render import *
from hover import ease, about
from panel import sample


def read_pack(path):
    b = open(path, "rb").read(); assert b[:8] == b"RLCARPK2"; n, = struct.unpack_from("<I", b, 8); o = 12; out = {}
    for _ in range(n):
        k, = struct.unpack_from("<I", b, o); o += 4; name = b[o:o + k].decode(); o += k; nv, ni, nz = struct.unpack_from("<III", b, o); o += 12; r = zlib.decompress(b[o:o + nz]); o += nz; q = 0

        def take(dt, c, w):
            nonlocal q
            a = np.frombuffer(r, dt, c * w, q); q += a.nbytes; return a.reshape(c, w) if w > 1 else a
        P = take("<f4", nv, 3); N = take("<i2", nv, 3) / 32767; C = take("<u2", nv, 3) / 65535; M = take("<u2", nv, 1).astype(int); U = take("<f4", nv, 2); T = take("<u4", ni // 3, 3).astype(int); assert q == len(r) and T.max() < nv
        p = Part(name); p.ch = [(P.astype(float), N, C, M, U.astype(float), T)]; out[name] = p
    assert o == len(b); return out


def posed(M, F, hover=0., doors=0., hatch=0., unit="reactor_trash", steer=0., wheelspin=0., lever=0., lit=True):
    H = F["hover"]; t = hover; tm = H["timing"]; e = lambda k: ease(*tm[k], t); out = {}
    for k in ("body", "glass"): out[k] = M[k]
    for s in ("left", "right"):
        h = F["hinges"]["door_" + s]
        for k in ("door_", "door_glass_"): out[k + s] = about(M[k + s], h["pivot"], h["axis"], h["openDegrees"] * doors)
    h = F["hinges"]["fuel_hatch"]; out["fuel_hatch"] = about(M["fuel_hatch"], h["pivot"], h["axis"], h["openDegrees"] * hatch); h = F["hinges"]["steering"]; out["steering"] = about(M["steering"], h["pivot"], h["axis"], steer)
    if "lever_jump" in M:
        h = F["hinges"]["lever_jump"]; out["lever_jump"] = about(M["lever_jump"], h["pivot"], h["axis"], h["openDegrees"] * lever); out.update({k: v for k, v in M.items() if k.startswith("key_")})
        if lit: out["sample"] = sample(F)
    if unit: out[unit] = M[unit]
    for n, R, z, tr, cal in (("front", F["frontWheelRadius"], F["frontAxleZ"], F["frontTrack"], "caliper"), ("rear", F["rearWheelRadius"], F["rearAxleZ"], F["rearTrack"], "caliper_rear")):
        h = H[n]; sl = np.array([h["slideOut"] * e("slideOut"), 0, 0]); sw = lambda p: about(p, h["pivot"], h["axis"], h["degrees"] * e("swing")).moved(t=sl); c = (tr / 2, R, z)
        for k, p in (("wheel_" + n, sw(M["wheel_" + n].moved(rot((1, 0, 0), wheelspin)).moved(t=c))), ("caliper_" + n, sw(M[cal].moved(t=c))), ("hover_arm_" + n, sw(M["hover_arm_" + n])), ("hover_slide_" + n, M["hover_slide_" + n].moved(t=sl))):
            out[k + "_L"] = p; out[k + "_R"] = p.mirrored()
    h = H["plate"]; out["plate_panel"] = about(M["plate_panel"], h["pivot"], h["axis"], h["degrees"] * e("plate")); out["booster"] = M["booster"].moved(t=np.array(H["booster"]["stowed"]) * (1 - e("booster")))
    return out


def sweep(M, F):
    from mathutils.bvhtree import BVHTree
    tree = lambda p: BVHTree.FromPolygons(p.arrays()[0].tolist(), p.arrays()[5].tolist())

    def hits(a, b, tb):
        A = a.arrays(); pr = tree(a).overlap(tb)
        if not pr: return 0, None
        i = np.array([x[0] for x in pr]); c = A[0][A[5][i]].mean(1); return len(pr), (c.min(0).round(3).tolist(), c.max(0).round(3).tolist())
    base = posed(M, F); tb = tree(base["body"]); low = 0
    print("hover, against the body (count of crossing triangles, and where):")
    for t in np.linspace(0, 1, 21):
        q = posed(M, F, hover=t); line = []
        for k in ("wheel_front_L", "wheel_rear_L", "caliper_front_L", "caliper_rear_L", "hover_arm_front_L", "hover_arm_rear_L", "plate_panel", "booster"):
            n, w = hits(q[k], base["body"], tb)
            if n: line.append((k, n, w))
        n, w = hits(q["booster"], q["plate_panel"], tree(q["plate_panel"]))
        if n: line.append(("booster x plate", n, w))
        for n_ in ("front", "rear"):
            n, w = hits(q["wheel_%s_L" % n_], None, tree(q["hover_slide_%s_L" % n_]))
            if n: line.append(("wheel x slide " + n_, n, w))
        low = min(low, min(q[k].arrays()[0][:, 1].min() for k in q if k.startswith("wheel"))); print("  %.2f" % t, line or "clear")
    print("lowest point of the wheels %.3f m" % low)
    print("doors and hatch:")
    for t in np.linspace(0, 1, 11):
        q = posed(M, F, doors=t, hatch=t); line = []
        for k in ("door_left", "door_glass_left", "fuel_hatch"):
            n, w = hits(q[k], None, tb); line.append((k, n, w)) if n else None
        n, w = hits(q["door_left"], None, tree(q["door_right"])); line.append(("door x door", n, w)) if n else None
        for u in ("reactor_trash", "reactor_core"):
            n, w = hits(q["fuel_hatch"], None, tree(M[u])); line.append(("hatch x " + u, n, w)) if n else None
        print("  %.1f" % t, line or "clear")
    return low


VIEWS = {  # eye, target, lens, size, pose
    "hero": ((4.0, 1.25, 5.2), (0, .43, .25), 58, (1600, 900), {}), "side": ((9, .6, 0), (0, .5, 0), None, (1600, 520), {}), "front": ((0, 1.75, 6.4), (0, .42, .6), 62, (1400, 860), {}),
    "rear": ((3.0, 1.5, -5.0), (0, .45, -.4), 58, (1600, 900), dict(unit="reactor_core")), "reartop": ((0, 3.6, -4.6), (0, .5, -.5), 55, (1400, 1000), dict(unit="reactor_trash")),
    "open": ((3.2, 2.1, 5.2), (0, .85, .1), 50, (1600, 1000), dict(doors=1.)), "openside": ((5.4, 1.7, -.6), (0, .8, .0), 50, (1600, 1000), dict(doors=1., hatch=1.)),
    "trash": ((1.15, 1.9, -2.15), (0, .72, -.95), 50, (1600, 1000), dict(hatch=1., unit="reactor_trash")), "core": ((1.15, 1.9, -2.15), (0, .72, -.95), 50, (1600, 1000), dict(hatch=1., unit="reactor_core")),
    "drive": ((.365, .815, -.20), (.13, .60, .62), 19, (1600, 900), {}), "cabin": ((1.6, 1.35, .55), (0, .50, .0), 40, (1600, 1000), dict(doors=1.)), "device": ((.12, .82, .42), (0, .64, -.33), 34, (1400, 900), dict(doors=1.)),
    "panel": ((.10, .80, .10), (0, .56, .58), 40, (1600, 1100), {}), "lever": ((.22, .72, -.16), (-.02, .43, .32), 42, (1500, 1000), dict(lever=0.)),
    "hover": ((3.7, .75, 4.6), (0, .95, .1), 50, (1600, 950), dict(hover=1., lift=.62)), "hoverrear": ((2.6, .95, -4.6), (0, .98, -.6), 50, (1600, 950), dict(hover=1., lift=.62, unit="reactor_core")),
    "fold": ((3.0, 1.0, 3.2), (.7, .75, 1.1), 50, (1400, 900), dict(hover=.55, lift=.45)), "nose": ((1.9, .75, 3.7), (.55, .32, 1.8), 60, (1600, 950), {}), "wheel": ((2.5, .5, 1.9), (.95, .36, 1.45), 70, (1400, 950), {}),
    "tail": ((1.5, .85, -4.0), (.3, .42, -1.9), 60, (1600, 950), {}), "flank": ((3.2, .8, -.9), (.9, .40, -.1), 45, (1600, 950), {}), "under": ((2.0, .10, 3.2), (.3, .75, .3), 38, (1600, 950), dict(hover=1., lift=.75))}


def render(M, F, out, keys, samples=40, scale=1.0, dark=False):
    for k in keys:
        fresh(); e, g, l, r, po = VIEWS[k]; po = dict(po)
        if k == "panel": v = F["panel"]["view"]; e, g, l = v["eye"], v["target"], 18 * r[1] / r[0] / np.tan(np.radians(v["fov"] / 2))  # fov is the vertical one
        lift = po.pop("lift", 0.)
        for n, p in posed(M, F, **po).items():
            P_, N_, C_, M_, U_, T_ = p.arrays(); g_ = (M_ == EMIT) & (C_.max(1) < .25)
            if g_.any(): C_ = C_.copy(); C_[g_] = np.clip(C_[g_] * 2.6, 0, 1); p = Part(n); p.ch = [(P_, N_, C_, M_, U_, T_)]  # the cabin's faint lamps, as a dark-adapted eye sees them
            to_object(p.moved(t=(0, lift, 0)), n)
        if k in ("panel", "lever", "drive"):  # a soft lamp under the roof, so the pictures show what the eye would adapt to
            la = bpy.data.lights.new("dome", "AREA"); la.size = .25; la.energy = 1.6; la.color = (1, .95, .88); ob = bpy.data.objects.new("dome", la); ob.location = TO_BL @ np.array([.10, .93, .12]); bpy.context.scene.collection.objects.link(ob); ob.rotation_euler = (Vector(TO_BL @ np.array([0, .55, .55])) - ob.location).to_track_quat("-Z", "Y").to_euler()
        studio(dark=dark, power=.25 if dark else 1.0); shot(os.path.join(out, k + ".jpg"), e, g, l or 50, tuple(int(x * scale) for x in r), samples, None if l else 5.0)


if __name__ == "__main__":
    D = sys.argv[1]; M = read_pack(os.path.join(D, "time-car.carpack")); F = json.load(open(os.path.join(D, "time-car.json")))
    if sys.argv[2] == "sweep": sweep(M, F)
    else:
        os.makedirs(sys.argv[3], exist_ok=True); render(M, F, sys.argv[3], sys.argv[4:], int(os.environ.get("SPP", 40)), float(os.environ.get("SCALE", 1)), "DARK" in os.environ)
