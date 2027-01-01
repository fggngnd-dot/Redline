"""Falke K12 nose lift: the front wings and nose rise in one smooth stretch (vvslov 01-01: the taller greenhouse made the
front look squashed). Everything under the front arch's top stays, so the arch still hugs the tyre; ahead of the wheel the
stretch starts lower, so the nose's face grows taller instead of only its top moving. Applied after k12_rework.py:
    k12_nose.py IN.near.carpack IN.parts OUT.near.carpack OUT.parts --lift .07 [--light IN.carpack OUT.carpack]..."""
import sys, argparse; import os; H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(H, '..', 'oneoffs')); sys.path.insert(0, H)
import numpy as np, pack
from rebay import _as_part
ap = argparse.ArgumentParser(); ap.add_argument('src'); ap.add_argument('sparts'); ap.add_argument('dst'); ap.add_argument('dparts')
ap.add_argument('--lift', type=float, default=.07); ap.add_argument('--z0', type=float, default=.70); ap.add_argument('--z1', type=float, default=1.10)
ap.add_argument('--arch_top', type=float, default=.60); ap.add_argument('--nose_low', type=float, default=.22); ap.add_argument('--ramp', type=float, default=.24)
ap.add_argument('--light', nargs=2, action='append', default=[]); a = ap.parse_args()
def ss(t): t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)
def dy(P):
    y, z = P[:, 1], P[:, 2]
    ahead = ss((z - 1.45) / .30)  # past the front arch (axle 1.127, tyre radius .33)
    y0 = a.arch_top - (a.arch_top - a.nose_low) * ahead
    return a.lift * ss((z - a.z0) / (a.z1 - a.z0)) * ss((y - y0) / a.ramp)
def warp(P, N=None):
    Q = P.copy(); Q[:, 1] += dy(P)
    if N is None: return Q
    e = 1e-4; J = np.zeros((len(P), 3, 3)); J[:, 0, 0] = J[:, 1, 1] = J[:, 2, 2] = 1
    for j in (1, 2):
        d = np.zeros(3); d[j] = e; J[:, 1, j] += (dy(P + d) - dy(P - d)) / (2 * e)
    n = np.linalg.solve(np.transpose(J, (0, 2, 1)), N[..., None])[..., 0]
    return Q, n / np.linalg.norm(n, axis=1, keepdims=True)
FIXED = ('steering_wheel', 'needle', 'pedal', 'gear_lever', 'wheel_', 'brake_')
def do(src, dst):
    m = pack.read(src); out = {}
    for k, (P, N, C, M, U, T) in m.items():
        if not k.startswith(FIXED): P, N = warp(P, N)
        out[k] = (P, N, C, M, U, T)
    pack.write(dst, {k: _as_part(k, v) for k, v in out.items()}); return out
out = do(a.src, a.dst); o = []
for l in open(a.sparts).read().splitlines():
    f = l.split()
    if f and f[0] == 'piece' and not f[1].startswith(FIXED):
        f[4:7] = ['%.4f' % v for v in warp(np.array([[float(v) for v in f[4:7]]]))[0]]; l = ' '.join(f)
    elif f and f[0] == 'point' and f[1].startswith('light_'):
        f[2:5] = ['%.4f' % v for v in warp(np.array([[float(v) for v in f[2:5]]]))[0]]; l = ' '.join(f)
    o.append(l)
open(a.dparts, 'w').write('\n'.join(o) + '\n')
for s, d in a.light: do(s, d); print('light', d)
