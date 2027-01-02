"""Falke K12 rework: a taller greenhouse (roof and glass raised in one smooth warp, nose and tail kept), the steering
wheel up and forward off the driver's thighs with its column following, the roll cage's roof bars and the sun
visors up with the roof. Shipped with (round 2, 01-01: --roof .12 left the top of the driver's hair through the roof; from the batch 4 follow-up pack, vehicle-falke-k12-cd825d04.zip):
    k12_rework.py IN.near.carpack IN.parts OUT.near.carpack OUT.parts --col_in .36 --roof .20 --light IN.carpack OUT.carpack
(--light again for the far-body zip's light pack)."""
import sys, argparse; import os; H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(H, '..', 'oneoffs')); sys.path.insert(0, H)
import numpy as np, pack
from rebay import _as_part
ap = argparse.ArgumentParser(); ap.add_argument('src'); ap.add_argument('sparts'); ap.add_argument('dst'); ap.add_argument('dparts')
ap.add_argument('--roof', type=float, default=.06); ap.add_argument('--y0', type=float, default=.70); ap.add_argument('--y1', type=float, default=.86)
ap.add_argument('--zf', type=str, default='.35,1.00'); ap.add_argument('--zr', type=str, default='-.55,-1.70')
ap.add_argument('--visor', type=float, default=.07); ap.add_argument('--cage', type=float, default=.50); ap.add_argument('--translate', type=int, default=1); ap.add_argument('--col_in', type=float, default=.26); ap.add_argument('--col_r', type=float, default=.075); ap.add_argument('--wheel', type=str, default='.08,.05')  # up, forward
ap.add_argument('--light', nargs=2, action='append', default=[]); a = ap.parse_args()
zf0, zf1 = map(float, a.zf.split(',')); zr0, zr1 = map(float, a.zr.split(',')); wdy, wdz = map(float, a.wheel.split(','))
def ss(t): t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)
def dss(t): i = (t > 0) & (t < 1); return np.where(i, 6 * t * (1 - t), 0)
def warp(P, N=None):
    y, z = P[:, 1], P[:, 2]
    ty = (y - a.y0) / (a.y1 - a.y0); Sy, dSy = ss(ty), dss(ty) / (a.y1 - a.y0)
    tf = (zf1 - z) / (zf1 - zf0); tr = (z - zr1) / (zr0 - zr1)
    Zf, Zr = ss(tf), ss(tr); dZf, dZr = -dss(tf) / (zf1 - zf0), dss(tr) / (zr0 - zr1)
    Zz = np.where(z > 0, Zf, Zr); dZ = np.where(z > 0, dZf, dZr)
    Q = P.copy(); Q[:, 1] += a.roof * Sy * Zz
    if N is None: return Q
    # normals: inverse transpose of the Jacobian (y' = y + h S(y) Z(z))
    jyy = 1 + a.roof * dSy * Zz; jyz = a.roof * Sy * dZ
    n = N.copy(); n[:, 1] = N[:, 1] / jyy; n[:, 2] = N[:, 2] - jyz * n[:, 1]
    return Q, n / np.linalg.norm(n, axis=1, keepdims=True)
def cage_fix(P, N, C, M, T, Q, n):
        # the roll cage's roof bars ran over the drivers' heads (8 cm under the old lining, at the seats' own width):
        # raised the whole 12 cm with the roof and spread out to the side glass over the seats, legs down the
        # A-pillars and into the hoop behind the seats as they were
        c = P[T].mean(1); col = C[T[:, 0]]; axs = np.abs(c[:, 0])
        st = (M[T[:, 0]] == 12) & (axs > .05) & (axs < .56) & (c[:, 1] > .56) & (c[:, 2] > -.46) & (c[:, 2] < .66) & (col.mean(1) > .5)
        st &= ~((c[:, 2] > .15) & (axs < .2))  # (the mirror's stalk)
        cv = np.unique(T[st]); p0 = P[cv]
        zt = np.array([-.35, -.3, -.25, -.2, -.15, -.1, -.05, 0, .05, .1, .15, .2, .3, .35, .4, .45, .5, .55, .6])
        cl = np.array([.41, .382, .365, .358, .363, .35, .347, .347, .348, .354, .361, .37, .394, .406, .426, .429, .454, .474, .49])
        wz = ss((p0[:, 2] + .33) / .15) * (1 - ss((p0[:, 2] - .30) / .32))
        off = wz * np.maximum(0, a.cage - np.interp(p0[:, 2], zt, cl))
        q = p0.copy(); q[:, 0] += np.sign(p0[:, 0]) * off
        ty = (p0[:, 1] - .58) / .12; zz = p0[:, 2]
        Zz = np.where(zz > 0, ss((zf1 - zz) / (zf1 - zf0)), ss((zz - zr1) / (zr0 - zr1)))
        q[:, 1] += a.roof * ss(ty) * Zz
        Q[cv] = q; n[cv] = N[cv]; print('cage points', len(cv))
m = pack.read(a.src); out = {}
lines = open(a.sparts).read().splitlines()
piv = {l.split()[1]: l.split() for l in lines if l.startswith('piece ')}
sw = [float(v) for v in piv['steering_wheel'][4:10]]; hub = np.array(sw[:3]); ax = np.array(sw[3:6]); ax /= np.linalg.norm(ax)
move = np.array([0, wdy, wdz])
ap2 = hub + ax * .72  # the column's deep end, under the dash by the pedals
new = hub + move; t0 = np.arctan2(*(hub - ap2)[[1, 2]] * [1, -1]); t1 = np.arctan2(*(new - ap2)[[1, 2]] * [1, -1])
th = t1 - t0; c_, s2 = np.cos(th), np.sin(th)
R = np.array([[1, 0, 0], [0, c_, s2], [0, -s2, c_]])
def rot(p): return (p - ap2) @ R.T + ap2
if a.translate: R = np.eye(3); rot = lambda p: p + move
print('column turned %.1f deg' % np.degrees(th), 'hub', rot(hub[None])[0].round(3))
FIXED = ('steering_wheel', 'needle', 'pedal', 'gear_lever', 'wheel_', 'brake_')
for k, (P, N, C, M, U, T) in m.items():
    if k == 'steering_wheel': P = rot(P); N = N @ R.T
    elif not k.startswith(FIXED):
        Q, n = warp(P, N)
        if k == 'body' and a.cage: cage_fix(P, N, C, M, T, Q, n)
        if k == 'body':
            # what hangs from the roof over the seats (sun visors, the mirror, the courtesy light) goes up with it whole
            hang = (P[:, 1] > .70) & (np.abs(P[:, 0]) < .56) & (P[:, 2] > -.25) & (P[:, 2] < .32) & (Q[:, 1] - P[:, 1] < a.roof - .002)
            c_ = P[T].mean(1); ht = np.zeros(len(P), bool); ht[np.unique(T[(c_[:, 1] > .70) & (np.abs(c_[:, 0]) < .56) & (c_[:, 2] > -.25) & (c_[:, 2] < .32)])] = True
            hang &= ht; zz = P[hang, 2]; Zz = np.where(zz > 0, ss((zf1 - zz) / (zf1 - zf0)), ss((zz - zr1) / (zr0 - zr1)))
            cage_v = np.zeros(len(P), bool)
            Q[hang, 1] = np.maximum(Q[hang, 1], P[hang, 1] + a.roof * Zz); print('hanging points', int(hang.sum()))
            # the sun visors folded up against the new lining (they hung 8 cm under the old one: at a driver's eyes now)
            vt = (c_[:, 1] > .72) & (c_[:, 1] < .85) & (np.abs(c_[:, 0]) > .13) & ((np.abs(c_[:, 0]) < .47) | ((np.abs(c_[:, 0]) < .535) & (C[T[:, 0]].max(1) < .25) & (c_[:, 1] < .815))) & (c_[:, 2] > .04) & (c_[:, 2] < .27)
            vv = np.unique(T[vt]); Q[vv, 1] += a.visor; print('visor points', len(vv))
        if True:  # the door mirror (the car's widest point, on the door's top) keeps its shape
            mir = (np.abs(P[:, 0]) > .80) & (P[:, 1] > .69) & (P[:, 2] > .40) & (P[:, 2] < .62); Q[mir] = P[mir]; n[mir] = N[mir]
        P, N = Q, n
    if k == 'body':
        # the column and its shroud: whole triangles along the wheel's axis from the hub forward into the dash, turned
        # as one about the column's deep end so that its top meets the wheel's new hub (the wheel turns with it)
        cd = np.array([0, -.405, .914]); cd /= np.linalg.norm(cd)
        c0 = np.array([hub[0], .55, .607]); d = P[T] - c0; s_ = d @ cd; r = np.linalg.norm(d - s_[..., None] * cd, axis=2)
        # (the shroud is one mesh with the dash: a soft field, whole inside 6.5 cm of the column's line and along its
        # visible length, gone by 8.5 cm out and 14 cm into the dash, where nobody sees it stretch)
        dv = P - c0; sv = dv @ cd; rv = np.linalg.norm(dv - np.outer(sv, cd), axis=1)
        w = (1 - ss((rv - .045) / .015)) * (1 - ss((sv - a.col_in) / .14)) * (sv > -.26) * (np.abs(P[:, 0] - hub[0]) < .12)
        box = (P[:, 2] > .43) & (P[:, 2] < .625) & (P[:, 1] > .47) & (P[:, 1] < .61) & (np.abs(P[:, 0] - hub[0]) < .12)
        w = np.maximum(w, box)
        print('column points', int((w > .01).sum()))
        P = P + np.outer(w, move)
    out[k] = (P, N, C, M, U, T)
pack.write(a.dst, {k: _as_part(k, v) for k, v in out.items()})
o = []
for l in lines:
    f = l.split()
    if f and f[0] == 'piece':
        p = np.array([float(v) for v in f[4:7]])
        p = rot(p[None])[0] if f[1] == 'steering_wheel' else (p if f[3].startswith(('needle', 'pedal', 'gear')) else warp(p[None])[0])
        f[4:7] = ['%.4f' % v for v in p]
        if f[1] == 'steering_wheel': f[7:10] = ['%.4f' % v for v in R @ ax]
        l = ' '.join(f)
    elif f and f[0] == 'size':
        allp = np.vstack([v[0] for v in out.values()]); f[3] = '%.3g' % (allp[:, 1].max()); l = ' '.join(f)
    o.append(l)
open(a.dparts, 'w').write('\n'.join(o) + '\n')
print('height', o[[i for i, l in enumerate(o) if l.startswith('size')][0]])

# light packs (the game's middle and far bodies): the same roof, nothing else moves
for src, dst in a.light:
    L = pack.read(src); o2 = {}
    for k, (P, N, C, M, U, T) in L.items():
        if not k.startswith(FIXED):
            Q, n = warp(P, N)
            if k in ('body', 'mid') and a.cage: cage_fix(P, N, C, M, T, Q, n)
            mir = (np.abs(P[:, 0]) > .80) & (P[:, 1] > .69) & (P[:, 2] > .40) & (P[:, 2] < .62); Q[mir] = P[mir]; n[mir] = N[mir]; P, N = Q, n
        o2[k] = (P, N, C, M, U, T)
    pack.write(dst, {k: _as_part(k, v) for k, v in o2.items()}); print('light', dst, list(o2))
