"""Cabin dressing for a handed-over car (detail raise, round 2), from its .parts seat points and its body alone:
the layer a model usually stops short of. Each piece is fitted to the surface it sits on (found by probing the body)
and kept clear of the body and the doors; a piece that can't be fitted cleanly is left out.

  floor:    carpet mats with bound edges, a rubber heel pad and press studs, a dead pedal by the driver's left foot
            (aluminium with rubber studs), seat runners and their bolts, a fire extinguisher on a quick-release bracket.
  sills:    brushed tread plates with the maker's name and screws on top of each sill.
  bulkhead: speaker grilles and a stitched leather trim panel on the wall behind the seats.
  mirror:   the rear-view mirror's glass gets a real mirror finish.
"""
import os
import numpy as np
from parts import *
from dress import _strip, LABEL, INK
DBG = os.environ.get("DRESSDBG")


def dress(body_P, obst, seats, make, TRI=None):
    from scipy.spatial import cKDTree
    kd = cKDTree(obst); out = Part("cabin")
    P = body_P
    TA, TB, TC = (TRI[:, i] for i in range(3)) if TRI is not None else (None, None, None)
    def floor(x, z, below):
        """The highest surface under (x, z) lower than below: a ray down through the body's triangles."""
        if TRI is None:
            Q = P[(np.abs(P[:, 0] - x) < .03) & (np.abs(P[:, 2] - z) < .03) & (P[:, 1] < below)]
            return None if len(Q) == 0 else float(Q[:, 1].max())
        lo = np.minimum(np.minimum(TA, TB), TC); hi = np.maximum(np.maximum(TA, TB), TC)
        s_ = (lo[:, 0] <= x) & (hi[:, 0] >= x) & (lo[:, 2] <= z) & (hi[:, 2] >= z) & (lo[:, 1] < below)
        a, b, c = TA[s_], TB[s_], TC[s_]; best = None
        v0, v1 = b - a, c - a; d = v0[:, 0] * v1[:, 2] - v0[:, 2] * v1[:, 0]; ok = np.abs(d) > 1e-12
        px, pz = x - a[:, 0], z - a[:, 2]; u = np.where(ok, (px * v1[:, 2] - pz * v1[:, 0]) / np.where(ok, d, 1), -1); v = np.where(ok, (v0[:, 0] * pz - v0[:, 2] * px) / np.where(ok, d, 1), -1)
        hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1); y = a[:, 1] + u * v0[:, 1] + v * v1[:, 1]; y = y[hit & (y < below)]
        return None if len(y) == 0 else float(y.max())
    def put(t, tag, g=.003, lift=0.0):
        if not t.ch: return False
        Q = np.concatenate([ch[0] for ch in t.ch]); d = kd.query(Q + (0, lift, 0))[0]
        if d.min() < g:
            if DBG: print("CAB no", tag, "%.4f at" % d.min(), Q[np.argmin(d)].round(3))
            return False
        out.ch += t.ch; return True
    CARPET = tone((.040, .039, .038)); BIND = tone((.20, .19, .18)); STUD = metal((.55, .56, .58), .3)
    for si, (sx, sy, sz) in enumerate(seats):
        s = 1 if sx > 0 else -1; drv = si == 0
        # --- the footwell mat: follow the floor in strips from the seat front to the toe board ---
        zs = np.arange(sz + .34, sz + 1.10, .04); fl = [floor(sx, z, sy - .05) for z in zs]
        pts = [(z, f) for z, f in zip(zs, fl) if f is not None]
        if len(pts) > 4:
            # keep the flat run (the mat stops where the toe board rises)
            z0, f0 = pts[0]; run = [(z, f) for z, f in pts if abs(f - f0) < .025]
            za, zb = run[0][0], run[-1][0]; y = max(f for _, f in run) + .004; hw = .17
            for dy in (0, .003, .006):
                t = Part("t"); c = np.array([sx, y + dy, (za + zb) / 2]); box(t, c, (hw, .003, (zb - za) / 2), CARPET, None, .002)
                for e in ((hw, 0), (-hw, 0)): box(t, c + (e[0], .001, 0), (.006, .0035, (zb - za) / 2), BIND, None, .002)
                for e in (za, zb): box(t, (sx, c[1] + .001, e), (hw + .004, .0035, .006), BIND, None, .002)
                if drv:   # the heel pad: ribbed rubber under the pedals
                    hp = np.array([sx - s * .03, c[1] + .004, zb - .10])
                    box(t, hp, (.09, .0012, .07), tone((.02, .02, .02)), None, .001)
                    for k in range(7): box(t, hp + (0, .0018, -.06 + .02 * k), (.085, .0008, .003), tone((.045, .045, .047)), None, 0)
                for q in ((sx - s * hw * .8, zb - .02), (sx + s * hw * .8, zb - .02)): cyl(t, (q[0], c[1] + .003, q[1]), (q[0], c[1] + .006, q[1]), .006, STUD, 10)
                if put(t, "mat%d" % si, .0015): break
        # --- seat runners: two rails under the cushion, their bolts ---
        f_seat = floor(sx, sz + .05, sy - .03)
        if f_seat is not None:
            for dy in (0, .004, .008):
                t = Part("t")
                for dx in (-.16, .16):
                    a = np.array([sx + dx, f_seat + .010 + dy, sz - .14]); b = np.array([sx + dx, f_seat + .010 + dy, sz + .22])
                    box(t, (a + b) / 2, (.012, .009, .18), metal((.30, .30, .32), .35), None, .002); box(t, (a + b) / 2 + (0, .010, 0), (.006, .002, .17), BRUSH, None, .001)
                    for z in (a[2] + .01, b[2] - .01): bolt(t, (a[0], a[1] + .009, z), Yu, .006, STEEL)
                if put(t, "runners%d" % si, .002): break
        # --- the dead pedal by the driver's left foot ---
        if drv:
            for dz in (0, -.04, -.08):
                zf = sz + 1.02 + dz; xf = sx + s * .13; f = floor(xf, zf, sy - .05)
                if f is None: continue
                t = Part("t"); B = frame(np.array([0, .7, -.7])); c = np.array([xf, f + .07, zf]); box(t, c, (.045, .075, .004), BRUSH, B, .003)
                for i in range(3):
                    for j in range(5): cyl(t, c + B[:, 0] * (-.03 + .03 * i) + B[:, 1] * (-.06 + .03 * j) + B[:, 2] * .004, c + B[:, 0] * (-.03 + .03 * i) + B[:, 1] * (-.06 + .03 * j) + B[:, 2] * .008, .006, tone((.03, .03, .03)), 10)
                [bolt(t, c + B[:, 1] * yy + B[:, 2] * .004, B[:, 2], .004, STEEL) for yy in (-.068, .068)]
                if put(t, "deadpedal", .002): break
        # --- a fire extinguisher across the front of the passenger seat, on a bolted quick-release bracket ---
        if not drv:
            for dz in (.40, .43, .46, .50):
                z = sz + dz; f = floor(sx, z, sy - .12)
                if f is None: continue
                t = Part("t"); yc = f + .062; a = np.array([sx - .14, yc, z]); b = np.array([sx + .14, yc, z])
                cyl(t, a, b, .045, look(PLAIN, (.72, .05, .04), .45), 24, bevel=.012); cyl(t, b, b + Xl * .025, .016, CHR, 14); box(t, b + Xl * .045, (.02, .02, .012), BLK, None, .004)
                lathe(t, [(.0, 0), (.020, 0), (.022, .006), (.0, .01)], b + Xl * .028 + Yu * .021, Yu, tone((.9, .9, .88)), 14)   # the gauge
                box(t, (sx, yc, z + .046), (.06, .03, .0006), LABEL, None, 0)
                # the bracket: a floor plate bolted down, two cradles rising to the clamp bands, lever buckles
                box(t, (sx, f + .004, z), (.17, .003, .045), metal((.20, .20, .21), .45), None, .002)
                for xx in (-.15, .15):
                    for zz in (-.032, .032): bolt(t, (sx + xx, f + .007, z + zz), Yu, .005, STEEL)
                for xx in (-.08, .08):
                    box(t, (sx + xx, f + .012, z), (.010, .008, .040), metal((.20, .20, .21), .45), None, .002)
                    torus(t, (sx + xx, yc, z), Xl, .0475, .0035, metal((.20, .20, .21), .45), 28, 6)
                    torus(t, (sx + xx, yc, z), Xl, .0478, .0016, tone((.03, .03, .03)), 28, 4)       # the rubber liner
                    q = np.array([sx + xx, yc + .040, z + .026]); box(t, q, (.008, .003, .012), BRUSH, frame(np.array([0, .8, .6])), .002)
                    cyl(t, q + (-.006, 0, 0), q + (.006, 0, 0), .0025, STEEL, 10)
                if put(t, "extinguisher", .003): break
        # --- the sill tread plate ---
        for x0 in np.arange(abs(sx) + .12, abs(sx) + .30, .02):
            Q = P[(np.abs(P[:, 0] - s * x0) < .015) & (np.abs(P[:, 2] - sz) < .25) & (P[:, 1] > sy - .15) & (P[:, 1] < sy + .40)]
            if len(Q) < 6: continue
            y = Q[:, 1].max(); flat = Q[Q[:, 1] > y - .006]
            if np.ptp(flat[:, 2]) < .35: continue
            t = Part("t"); c = np.array([s * x0, y + .0025, flat[:, 2].mean()]); L = min(.30, np.ptp(flat[:, 2]) / 2 - .02)
            box(t, c, (.022, .0018, L), BRUSH, None, .0015)
            text(t, make.upper(), .020, c + (0, .0019, 0), -Zf * s, Xl * s, tone((.10, .10, .11)), .0004)
            for z in (c[2] - L + .012, c[2] + L - .012): bolt(t, c + (0, .0018, z - c[2]), Yu, .0035, STEEL)
            if put(t, "sill%d" % si, .0012, .001): break
    # --- the bulkhead behind the seats: speaker grilles in a stitched trim panel ---
    zb = None
    for z in np.arange(min(s_[2] for s_ in seats) - .15, min(s_[2] for s_ in seats) - .70, -.02):
        Q = P[(np.abs(P[:, 0]) < .25) & (np.abs(P[:, 2] - z) < .012) & (P[:, 1] > seats[0][1] + .15) & (P[:, 1] < seats[0][1] + .45)]
        if len(Q) > 20: zb = Q[:, 2].max(); break
    if zb is not None:
        y = seats[0][1] + .30
        for dz in (.004, .008, .014):
            t = Part("t"); c = np.array([0, y, zb + dz]); LEA = tone((.05, .05, .055))
            box(t, c, (.24, .10, .003), LEA, None, .01)
            for xx in (-.235, .235): box(t, c + (xx, 0, .0032), (.0008, .095, .0004), tone((.10, .48, .42)), None, 0)
            for yy in (-.095, .095): box(t, c + (0, yy, .0032), (.23, .0008, .0004), tone((.10, .48, .42)), None, 0)
            for xx in (-.13, .13):
                torus(t, c + (xx, 0, .004), Zf, .062, .004, BRUSH, 28, 6); cyl(t, c + (xx, 0, .002), c + (xx, 0, .005), .060, tone((.03, .03, .03)), 28)
                for i in range(-5, 6):
                    for j in range(-5, 6):
                        if i * i + j * j <= 25 and (i + j) % 2 == 0: box(t, c + (xx + i * .010, j * .010, .0055), (.0025, .0025, .0004), tone((.08, .08, .085)), None, 0)
            if put(t, "bulkhead", .002): break
    if DBG: print("CAB tris", out.tris())
    return out


def mirror_glass(m, near=(0, 1.07, .33)):
    """Gives the rear-view mirror's face a mirror finish: the small light panel under the roof by the windscreen."""
    import sys; sys.path.insert(0, '/tmp/bar')
    from comps import comps
    P, N, C, M, U, T = m["body"]; lab, k = comps(P, T); cen = P[T].mean(1)
    near = np.asarray(near, float); best = None
    for l in np.unique(lab[np.linalg.norm(cen - near, axis=1) < .12]):
        s = lab == l; Q = P[T[s].ravel()]; e = np.ptp(Q, 0)
        if e.max() < .32 and np.sort(e)[0] < .02 and C[T[s][0, 0]].mean() > .6: best = s
    if best is None: return m, 0
    v = np.unique(T[best].ravel()); C = C.copy(); M = M.copy(); U = U.copy()
    C[v] = (.90, .91, .92); M[v] = METAL; U[v, 0] = .02
    m["body"] = (P, N, C, M, U, T); return m, len(v)


def stitch(body, seats, col=(.22, .78, .68), pitch=.055, dash=.006):
    """Quilted stitching over the seats' leather: rows of short dashes where planes across each seat meet its surface
    (level rows up the backrest, rows across the cushion), each lifted 0.8 mm off the leather along its normal."""
    import sys; sys.path.insert(0, '/tmp/bar')
    from comps import comps
    P, N, C, M, U, T = body; lab, k = comps(P, T); out = Part("stitch"); TH = tone(col)
    for sx, sy, sz in seats:
        cen = P[T].mean(1)
        near = (np.abs(cen[:, 0] - sx) < .30) & (cen[:, 1] > sy - .12) & (cen[:, 1] < sy + .80) & (np.abs(cen[:, 2] - sz) < .50)
        for l in np.unique(lab[near]):
            s = lab == l
            if s.sum() < 150: continue
            Q = P[T[s].ravel()]; e = np.ptp(Q, 0)
            if e.max() > .9 or e.max() < .25: continue
            tri = T[s]; A, B_, Cc = P[tri[:, 0]], P[tri[:, 1]], P[tri[:, 2]]; n = unit(np.cross(B_ - A, Cc - A))
            col_ = C[tri[:, 0]]
            if col_.mean() > .25: continue   # leather only (dark), not the coloured inserts or metal
            for axis, lo_, hi_, face in ((1, sy + .18, sy + .70, Zf), (2, sz - .20, sz + .20, Yu)):
                for v in np.arange(lo_, hi_, pitch):
                    # triangles that cross the plane and face the sitter
                    da, db, dc = A[:, axis] - v, B_[:, axis] - v, Cc[:, axis] - v
                    cross = (np.sign(da) != np.sign(db)) | (np.sign(db) != np.sign(dc))
                    ok = cross & (n @ face > .5)
                    for i in np.where(ok)[0]:
                        pts = []
                        for p0, p1, d0, d1 in ((A[i], B_[i], da[i], db[i]), (B_[i], Cc[i], db[i], dc[i]), (Cc[i], A[i], dc[i], da[i])):
                            if np.sign(d0) != np.sign(d1): pts.append(p0 + (p1 - p0) * (d0 / (d0 - d1)))
                        if len(pts) < 2: continue
                        a, b = pts[0] + n[i] * .0008, pts[1] + n[i] * .0008; L = np.linalg.norm(b - a)
                        for t0 in np.arange(0, L - dash * .5, dash * 2):
                            q0 = a + (b - a) * (t0 / L); q1 = a + (b - a) * (min(t0 + dash, L) / L); u = unit(q1 - q0)
                            if np.linalg.norm(q1 - q0) < 1e-4: continue
                            box(out, (q0 + q1) / 2, (.0011, .0005, np.linalg.norm(q1 - q0) / 2), TH, np.stack([unit(np.cross(n[i], u)), n[i], u], 1), 0)
    return out
