"""More shoes for the street's people, on the same last as Teo's trainers so that any of them fits under any trousers:
canvas shoes, runners, leather lace-ups, loafers, ankle boots with elastic sides and work boots. The upper is painted
pale and dyed for each person when they are packed; soles and laces keep their own colour.

    blender -b --factory-startup --python-use-system-env -P footwear.py -- kitfolder kind [size] [grid mm]
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils.bvhtree import BVHTree
from scipy.ndimage import gaussian_filter
from scipy.spatial import cKDTree

import shoes as S
import wardrobe as D
from bake import Chart, mix, noise, unit
from field import as_distance, grid, normals, relax, surface
from gamemesh import arrays, make, reduce, unwrap
from groom import smooth
from pack import BONES
from wardrobe import cells, groove

# sole: top of the sole (mm), how far it stands out, heel block (mm it is raised under the arch), its colour; laces: rows from, to, how many, thickness, colour
KINDS = dict(
    canvas=dict(sole=24, wall=3.6, heel=0, rubber=(0.66, 0.64, 0.59), laces=(112, 34, 7, 2.3, (0.80, 0.79, 0.75))),
    runner=dict(sole=24, wall=4.6, heel=0, rubber=(0.68, 0.67, 0.64), laces=(108, 38, 6, 2.2, (0.10, 0.10, 0.11))),
    derby=dict(sole=17, wall=3.4, heel=11, rubber=(0.030, 0.022, 0.017), laces=(84, 42, 4, 1.5, (0.022, 0.018, 0.015))),
    loafer=dict(sole=16, wall=2.8, heel=10, rubber=(0.030, 0.022, 0.017), laces=None),
    chelsea=dict(sole=18, wall=3.2, heel=11, rubber=(0.024, 0.021, 0.019), laces=None),
    work=dict(sole=27, wall=6.4, heel=9, rubber=(0.070, 0.050, 0.034), laces=(112, 34, 6, 2.7, (0.17, 0.105, 0.050))))
SLEEK = ("derby", "loafer", "chelsea")
BOOTS = ("chelsea", "work")


def bump(v, at, w):
    return np.exp(-((v - at) / w) ** 2)


def lift(z, kind):
    return (4 if kind in SLEEK else 6) * smooth(z, 150, 212) ** 1.5


def panels(kind, x, y, z):
    """Raised or sunk parts of the upper, 0..1. x: outward from the middle of the foot (mm)."""
    a, r = np.abs(x), {}
    if kind == "canvas":
        r["cap"] = smooth(z - 0.004 * x * x + 0.25 * np.maximum(y - 40, 0), 158, 160.5)                    # the rubber toe
        r["stay"] = smooth(a - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2) * (1 - smooth(a - 27, 0, 2)) * smooth(z, 22, 25) * (1 - smooth(z, 117, 120)) * smooth(y, 58, 63)
        r["strip"] = (1 - smooth(np.abs(z + 82), 9, 11)) * smooth(-z, 60, 64)
    if kind == "runner":
        r["cap"] = smooth(z - 0.006 * x * x - 0.5 * np.maximum(40 - y, 0), 158, 161)
        r["stay"] = smooth(a - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2) * (1 - smooth(a - 25, 0, 2)) * smooth(z, 26, 29) * (1 - smooth(z, 113, 116)) * smooth(y, 58, 63)
        r["wave"] = np.maximum((1 - smooth(np.abs(y - 46 - 0.34 * (z - 10) - 0.0035 * (z - 10) ** 2), 3.4, 4.8)), (1 - smooth(np.abs(y - 58 + 0.42 * (z - 10) - 0.002 * (z - 10) ** 2), 2.2, 3.4))) * (a > 18) * smooth(z, -34, -30) * (1 - smooth(z, 84, 88))
        r["heel"] = smooth(-z - 0.30 * np.abs(y - 58), 40, 43) * (1 - smooth(y, 80, 83))
    if kind == "derby":
        r["cap"] = smooth(z + 0.0025 * x * x, 137, 138.2)
        r["quarter"] = smooth(a - 10 - 0.10 * np.maximum(z - 40, 0) - 0.012 * np.maximum(z - 60, 0) ** 2, 0, 1.4) * (1 - smooth(z - 0.30 * (60 - y), 84, 85.4))
        r["heel"] = smooth(-z - 0.15 * (y - 40), 47, 48.4)
    if kind == "loafer":
        r["apron"] = bump(np.hypot(x / 27.0, (z - 92) / 62.0), 1.0, 0.045) * (z > 88) + bump(a, 27, 1.7) * (z <= 88) * (z > 48)
        r["strap"] = (1 - smooth(np.abs(z - 78 + 0.0025 * x * x), 11, 12.4)) * smooth(y, 28, 31)
        r["slot"] = (1 - smooth(np.abs(z - 79), 2.2, 3.2)) * (1 - smooth(a, 10, 12)) * smooth(y, 50, 55)
    if kind == "chelsea":
        r["gore"] = (1 - smooth(np.abs(z + 22) - 0.16 * (y - 60), 15, 16.4)) * smooth(y, 60, 62) * (a > 14)
    if kind == "work":
        r["moc"] = bump(np.hypot(x / 30.0, (z - 110) / 58.0), 1.0, 0.04) * (z > 108)
        r["stay"] = smooth(a - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2.4) * (1 - smooth(a - 32, 0, 2.4)) * smooth(z, 22, 25) * (1 - smooth(z, 117, 120)) * smooth(y, 58, 63)
        r["heel"] = smooth(-z - 0.35 * (y - 40), 26, 29)
    if kind in ("canvas", "runner", "work", "derby"):
        r["tongue"] = (1 - smooth(a - 13 - 0.05 * np.maximum(z - 40, 0), 0, 2)) * smooth(z, 8, 12) * (1 - smooth(z, 112 if kind != "derby" else 80, 116 if kind != "derby" else 84)) * smooth(y, 58, 64)
    r["collar"] = smooth(y - np.interp(z, [-90, -60, 0, 30], [68, 82, 88, 92]), 0, 9) * (1 - smooth(z, 26, 40))
    return r


def sole_top(kind, z):
    k = KINDS[kind]; return k["sole"] + lift(z, kind) + (9 * smooth(-z, -70, 60) if kind == "runner" else 0)


def largest(d):
    """The shoe without crumbs beside it."""
    from scipy.ndimage import label
    on, n = label(d < 0); big = np.argmax(np.bincount(on.reshape(-1))[1:]) + 1; d[(d < 0) & (on != big)] = 0.5; return d


def build(kind, h):
    k = KINDS[kind]; boot = kind in BOOTS; _, ax = grid((48, -4, -106), (176, 172 if boot else 150, 226), h); X, Y, Z = np.meshgrid(*ax, indexing="ij"); x = X - S.middle(Z)
    flat = S.outline(X, Z)
    if kind in SLEEK: flat = flat + 3.0 * smooth(Z, 60, 150) + 0.0016 * np.maximum(Z - 120, 0) ** 1.6 * np.abs(x) * 0.35                     # a slimmer, longer toe
    top = S.TOP(np.clip(Z, -90, 206)).astype(np.float32)
    if kind in SLEEK: top = top - 6 * smooth(Z, 90, 150)
    if kind == "work": top = top + 5 * smooth(Z, 120, 170)
    u = np.clip((Y - 14) / (top - 14), 0, 1.4); lean = 30 * u ** 3.4 + 5 * u + (7 if kind in SLEEK else 5) * smooth(Z, 120, 200) * u * u
    up = as_distance(np.maximum(flat + lean, -60), h); up = -S.join(-up, -(Y - top), 26); up = np.maximum(up, 8 - Y)
    if boot:                                                                                                                         # the shaft round the ankle
        wide = 1 + 0.0010 * np.maximum(Y - 100, 0); sh = (np.sqrt(((X - 105) / (38 * wide)) ** 2 + ((Z + 27) / (51 * wide)) ** 2) - 1) * 40; sh = np.maximum(sh, np.maximum(Y - (150 if kind == "chelsea" else 146), 40 - Y)); up = S.join(up, sh, 24)
    r = panels(kind, x, Y, Z); g = lambda n: r.get(n, 0.0)                                                                      # noqa: E731
    layer = dict(canvas=1.7 * g("cap") + 0.8 * g("stay") + 0.9 * g("strip") - 1.2 * g("tongue"),
                 runner=1.2 * g("cap") + 1.3 * g("stay") + 1.1 * g("wave") + 1.6 * g("heel") - 1.2 * g("tongue") + 6.0 * g("collar"),
                 derby=0.9 * g("cap") + 1.5 * g("quarter") + 0.8 * g("heel") - 0.6 * g("tongue"),
                 loafer=2.0 * g("apron") + 1.9 * g("strap") - 1.5 * g("slot") * g("strap"),
                 chelsea=-1.1 * g("gore"),
                 work=2.2 * g("moc") + 1.7 * g("stay") + 1.6 * g("heel") - 1.2 * g("tongue") + (5.0 * g("collar") if boot else 0) * bump(Y, 112, 22))[kind]
    up = up - gaussian_filter(np.broadcast_to(np.asarray(layer, np.float32), up.shape).astype(np.float32), 0.55 / h)
    if boot: hole = (np.sqrt(((X - 105) / 35.0) ** 2 + ((Z + 27) / 48.0) ** 2) - 1) * 40; hole = np.maximum(hole, 108 - Y)
    else:
        lo = 6 if kind == "loafer" else 0; ank = np.sqrt(((X - 107) / 33) ** 2 + ((Z + 26 - lo) / (47 + lo)) ** 2 + (np.maximum(118 - Y, 0) / (46 + lo)) ** 2); hole = as_distance((ank - 1).astype(np.float32) * 30, h)
    up = np.maximum(up, -hole)
    # the sole: a wall with a rolled lip, under the smart ones a welt and a separate heel
    q = Y - lift(Z, kind); T_ = sole_top(kind, Z) - lift(Z, kind); wall = k["wall"] + (1.6 * smooth(12 - Y, 0, 12) if not k["heel"] or kind == "work" else -1.6 * smooth(T_ - 7 - q, 0, 5))
    if kind == "canvas": wall = wall + 0.7 * bump(q, 18.5, 1.6) - 0.4 * bump(q, 8, 1.0)
    if kind == "runner": wall = wall + 1.8 * np.sin(np.clip(q / T_, 0, 1) * np.pi) + 3.5 * smooth(-Z, 40, 90) * bump(q, 12, 9) - 1.5 * bump(q - 0.10 * Z, 13, 1.5) * (np.abs(Z - 20) < 90)
    if kind == "work": wall = wall - 1.2 * bump(q, 19, 1.0) + 1.2 * (np.abs((Z % 13) - 6.5) > 2.6) * (q < 12)
    side = flat - wall; cap = np.maximum(q - T_, 1.2 - q); kk = 1.6 if kind in SLEEK else 3.2
    sole = np.maximum(side, cap); sole = np.where((side > -kk) & (cap > -kk), np.hypot(np.maximum(side + kk, 0), np.maximum(cap + kk, 0)) - kk, sole)
    if k["heel"]: arch = k["heel"] * smooth(Z, -36, -34) * (1 - smooth(Z, 40, 105)) ; sole = np.maximum(sole, arch - Y)
    tread = (3.0 if kind == "work" else 1.6) * smooth(np.abs(((Z + 0.35 * np.abs(X - 110)) % 13) - 6.5), 1.4, 2.4)
    if kind not in SLEEK: sole = np.maximum(sole, np.where(flat < 2, 4.0 - tread - q, -9))
    d = gaussian_filter(np.minimum(up, sole).astype(np.float32), 0.4); d = largest(d); V, F = surface(d, (48, -4, -106), h); return relax(V, F, 3), F


def paint(kind, k, sole):
    """The upper pale, everything else in its own colour. -> colour, height (mm), roughness."""
    K, P = KINDS[kind], k.P; Q = P * 0.01; x = P[:, 0] - S.middle(P[:, 2]); y, z = P[:, 1], P[:, 2]; r = panels(kind, x, y, z); g = lambda n: r.get(n, np.zeros(len(P)))      # noqa: E731
    big, fuzz, fine = noise(Q, 4.0, 4, 20), noise(Q, 60, 2, 21), noise(Q, 160, 2, 23); y0 = y - lift(z, kind); T_ = sole_top(kind, z) - lift(z, kind); up = 1 - sole; pale = 0.56
    _, pore = cells(Q, 95.0 if kind != "work" else 60.0, 22); grain = 0.05 * smooth(pore, 0, 0.14); flex = np.sin(z * 0.55 + 5 * noise(Q, 9, 2, 25)) * bump(z, 112, 16) * smooth(y, 38, 55) * up      # where it bends at the toes
    if kind in ("canvas", "runner"):
        w = np.sin(P[:, 0] * 5.2 + z * 1.2) * np.sin((y + z) * 5.2); c = pale * (0.93 + 0.08 * w + 0.10 * (big - 0.5)); h = 0.11 * w; ro = np.full(len(P), 0.88)
        if kind == "runner": over = np.maximum.reduce([g("cap"), g("stay"), g("wave"), g("heel")]); c = c * (1 - over) + over * pale * (0.72 + 0.05 * fuzz); hx, hz = (x + 200) % 5 - 2.5, (z + 2.5 * (np.floor((x + 200) / 5) % 2)) % 5 - 2.5; hole = (1 - smooth(np.hypot(hx, hz), 0.8, 1.3)) * (1 - over) * smooth(y, 34, 38) * (1 - g("collar")); c = c * (1 - 0.45 * hole); h = h * (1 - over) - 0.35 * hole; ro = ro - 0.38 * over
    else:
        shine = 0.30 if kind in SLEEK else 0.62; c = pale * (0.90 + 0.22 * (big - 0.5) + (0.10 * (fuzz - 0.5) if kind == "work" else 0)) * (1 - 0.10 * np.clip(flex, 0, 1)); h = grain - 0.10 * np.clip(flex, 0, 1) + (0.05 * fine if kind == "work" else 0); ro = shine + 0.16 * big + 0.05 * fine
    edge = np.zeros(len(P))                                                                                                        # stitching beside each panel's edge
    for n in ("cap", "stay", "quarter", "heel", "strap", "gore", "strip"):
        if n in r and not (kind == "canvas" and n == "cap") and kind != "runner": e = bump(r[n], 0.5, 0.33); edge = np.maximum(edge, e)
    c = c * (1 - 0.38 * edge * up); h = h - 0.12 * edge
    c = c * (1 - 0.40 * g("slot") * g("strap")) * (1 - 0.35 * bump(y0 - T_, 1.0, 2.2) * up)
    c = np.repeat(c[:, None], 3, 1)
    if kind == "chelsea": rib = np.sin(z * 3.0); c = mix(c, (0.17, 0.17, 0.17), 0.97 * g("gore")); h = h + 0.22 * rib * g("gore"); ro = np.where(g("gore") > 0.5, 0.92, ro)
    if kind == "canvas": rub = g("cap") * up; c = mix(c, (0.66, 0.64, 0.59), rub); ro = ro * (1 - rub) + 0.5 * rub; h = h * (1 - rub)
    s = np.array(K["rubber"])[None] * (0.92 + 0.16 * big)[:, None]
    if kind == "canvas": s = mix(s, (0.040, 0.050, 0.090), smooth(1.5 - np.abs(y0 - 18.5), 0, 0.5))
    if kind == "runner": speck = smooth(noise(Q, 30, 1, 27), 0.70, 0.74); s = mix(s, (0.16, 0.17, 0.19), 0.35 * speck * (y0 > 9)); s = mix(s, (0.045, 0.045, 0.050), 1 - smooth(y0, 5.5, 6.5))
    if kind == "work": st = smooth(1.0 - np.abs(np.hypot((z % 7) - 3.5, 0) - 0), -1.2, 0.2) * smooth(1.0 - np.abs(y0 - T_ + 2.6), 0, 0.5); s = mix(s, (0.55, 0.47, 0.32), 0.85 * st)
    if kind in SLEEK: h = h + 0.10 * np.sin(z * 2.6) * sole * bump(y0, T_ - 2, 2.2)
    c = c * up[:, None] + s * sole[:, None]; ro = ro * up + ((0.45 if kind in SLEEK else 0.62) + 0.08 * big) * sole
    dirt = np.clip((0.55 if kind not in SLEEK else 0.18) * sole * smooth(22 - y0, 0, 20) + (0.30 if kind not in SLEEK else 0.12) * groove(y0 - T_ - 1.5, 3) + (0.08 if kind == "work" else 0.02), 0, 1) * smooth(big, 0.30, 0.80); c = mix(c, (0.150, 0.125, 0.095), 0.75 * dirt); c = mix(c, (0.10, 0.085, 0.07), 0.8 * smooth(3.0 - y0, 0, 2))
    return c, h, np.clip(ro + 0.2 * dirt, 0.05, 1)


def main():
    a = sys.argv[sys.argv.index("--") + 1:]; folder, kind = a[0], a[1]; size = int(a[2]) if len(a) > 2 else 1024; h = float(a[3]) if len(a) > 3 else 1.0; K, t0 = KINDS[kind], time.time(); b = BONES.index
    for o in list(bpy.data.objects): bpy.data.objects.remove(o)
    sv, sf = build(kind, h); o = make("shoe", sv, sf); reduce(o, 15000, 0.35 + 0.4 * smooth(sv[:, 1], 28, 40)); V, T = arrays(o); T = T[np.sort(np.unique(np.sort(T, 1), axis=0, return_index=True)[1])]; bpy.data.objects.remove(o); print("sculpted %.0f s, %d points" % (time.time() - t0, len(sv)), flush=True)
    N = normals(V, T); c = V[T].mean(1); down = unit(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]))[:, 1] < -0.6; outer = c[:, 0] > 108; low = c[:, 1] < sole_top(kind, c[:, 2]) + 0.4
    lab, _, _ = D.clean(np.where(low, np.where(down, 1, 2 + outer), np.where(c[:, 2] > 118, 6, 4 + outer)), T); UV = unwrap(V, T, lab)
    k = Chart(V, T, UV, N, size); hn = normals(sv, sf); d, i = cKDTree(sv).query(k.P, k=4, workers=-1); hn = unit((hn[i] / (d[..., None] + 0.1)).sum(1)); tree = BVHTree.FromPolygons(V.tolist(), T.tolist())
    col, height, rough = paint(kind, k, np.isin(lab, (1, 2, 3))[k.t].astype(float)); k.write(folder, kind, col, k.tangent(height, hn), k.of(D.occluded(V, N, tree)), rough)
    lv = S.laces(sv, sf, np.linspace(*K["laces"][:3]), K["laces"][3], bow=kind not in ("derby", "work")) if K["laces"] else None; out = dict(names=[], textures=[kind])
    # which points are dyed: the upper's, but not a rubber toe
    r = panels(kind, V[:, 0] - S.middle(V[:, 2]), V[:, 1], V[:, 2]); keep = (r["cap"] if kind == "canvas" else 0) * np.ones(len(V)); mark = np.column_stack([1 - keep, np.zeros(len(V)), np.zeros(len(V))])
    for s, nm in ((1, "L"), (-1, "R")):
        for part, v, t, uv, cl in (("shoes", V, T, UV, mark),) + ((("laces", lv[0], lv[1], None, K["laces"][4]),) if lv else ()):
            P = v * [s, 1, 1]; t = t[:, ::s]; w = np.zeros((len(P), len(BONES))); toe = smooth(P[:, 2], 100, 142); shin = smooth(P[:, 1], 96, 136) * 0.8; w[:, b("Toe" + nm)] = toe; w[:, b("Shin" + nm)] = shin * (1 - toe); w[:, b("Foot" + nm)] = (1 - toe) * (1 - shin)
            uv = np.zeros((len(t), 3, 2)) if uv is None else uv[:, ::s]; q = D.put(P, normals(P, t), uv, w, t, cl, np.zeros(len(P)), kind if part == "shoes" else "")
            if part == "shoes": up = np.zeros(len(q["v"]), bool); up[q["t"][np.isin(lab, (4, 5, 6))].reshape(-1)] = True; q["dyed"] = q["col"][:, 0] * up; q["col"] = np.ones((len(up), 3))
            out[part + "." + nm] = q; out["names"].append(part + "." + nm)
    np.savez(os.path.join(folder, kind + ".npz"), **out); print("%s done, %d triangles each, %.0f s" % (kind, len(T), time.time() - t0))


if __name__ == "__main__": main()
