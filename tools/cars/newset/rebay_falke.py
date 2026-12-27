"""Re-bays the Falke One and gives it a cabin modelled new from the supercar kit (oneoffs/supercab.py).
rebay_falke.py PACK_IN PACK_OUT [--noao]"""
import sys; sys.path.insert(0, '/home/user/redline/tools/cars/oneoffs'); sys.path.insert(0, '/tmp/bar')
import numpy as np, pack
from kit import Part
from parts import engine
from looks import *
from comps import comps
src, dst = sys.argv[1], sys.argv[2]
m = pack.read(src)
import handcab
m, nmv = handcab.mirror_glass(m); print('mirror verts', nmv)
P, N, C, M, U, T = m['body']
lab, k = comps(P, T)
b0, b1 = np.array([-.65, .10, -2.1]), np.array([.65, .95, -.5])
drop = np.zeros(len(T), bool); n = 0
order = np.argsort(lab); bounds = np.searchsorted(lab[order], np.arange(k + 1))
for i in range(k):
    idx = order[bounds[i]:bounds[i + 1]]; Q = P[T[idx].ravel()]; a, b = Q.min(0), Q.max(0); ext = b - a
    sheet = np.sort(ext)[1] > .3 and ext.min() < .02; glow = C[T[idx[0], 0]][1] > .9 and C[T[idx[0], 0]][0] < .3
    floor = (ext[0] > 1.0 and ext[2] > 1.0) or (C[T[idx[0], 0]].max() < .15 and ext[2] > .4 and a[2] < -1.55)   # the tray and the diffuser's fins stay
    tail = np.all(a >= (-.65, .10, -2.20)) and np.all(b <= (.65, .70, -.5)) and C[T[idx[0], 0]].max() > .4   # the stand-in's grey tail pipes
    if (tail or (np.all(a >= b0) and np.all(b <= b1))) and not sheet and not glow and not floor:
        drop[idx] = True; n += 1
print('removed', n, 'pieces', drop.sum(), 'tris')
# The cabin is modelled new (supercab.py): the model's own seats, dash, console and their fittings go, every piece that
# lies wholly inside the cabin. Its tub, floor, bulkheads, pillars and headliner stay (they reach out past it).
c0, c1 = np.array([-.70, .05, -.75]), np.array([.70, 1.10, 1.36]); nc = 0
for i in range(k):
    idx = order[bounds[i]:bounds[i + 1]]; Q = P[T[idx].ravel()]; a, b = Q.min(0), Q.max(0)
    if np.all(a >= c0) and np.all(b <= c1) and M[T[idx[0], 0]] != 13 and not drop[idx[0]]: drop[idx] = True; nc += 1
print('cabin: removed', nc, 'pieces')
keep = ~drop
cz, cy = -1.05, .40
E = engine("v6", (0, cy, cz), True, cov=CARB, block=metal((.20, .20, .21), .45), yr=2023, gb=metal((.30, .30, .32), .45))
gi = [i for i, ch in enumerate(E.ch[:E.ncore]) if ch[0][:, 2].min() < cz - .5 and ch[0][:, 0].max() > .15]
print('gearbox chunks', gi); E.ch = [ch for i, ch in enumerate(E.ch) if i not in gi]
EP = np.concatenate([ch[0] for ch in E.ch])
rest = P[np.unique(T[keep].ravel())]; sel = (rest[:, 2] < -.45) & (rest[:, 2] > -2.4) & (np.abs(rest[:, 0]) < .85); obst = rest[sel]
from scipy.spatial import cKDTree
d, j = cKDTree(obst).query(EP); print('engine clear by', d.min().round(4), 'at', EP[np.argmin(d)].round(3))
zs = np.arange(-.60, -2.20, -.05); fy = []
for z in zs:
    q = obst[(np.abs(obst[:, 2] - z) < .03) & (np.abs(obst[:, 0]) < .45)][:, 1]
    q = q[q < q.min() + .08] if len(q) else np.array([.10]); fy.append(q.max())
fy = np.maximum.accumulate(np.array(fy)) if False else np.array(fy); print('floor', np.round(fy, 3))
body = Part('body'); body.ch = [(P, N, C, M, U, T[keep])]
import midbay
hl = .108 * 3 / 2 + .02
Mb = midbay.midbay((0, cy, cz), hl, 2023, obst, np.array([-.62, .09, -2.18]), np.array([.62, .95, -.60]), -1.3147,
                   (.7855, .3545, .3545, .335), [(0, .42, -2.3447), (.115, .42, -2.3447), (-.115, .42, -2.3447)], (list(zs), list(fy)), EP, hybrid=True)
print('midbay tris', Mb.tris()); E.ch += Mb.ch
Lp = midbay.bay_liners(P, T[keep], np.array([-.62, .09, -2.18]), np.array([.62, .95, -.60]), np.concatenate([EP] + [ch[0] for ch in Mb.ch]), (list(zs), list(fy)))
print('liner tris', Lp.tris()); E.ch += Lp.ch
import supercab
Cb = Part('cabin'); supercab.build(Cb, supercab.FALKE); print('cabin tris', Cb.tris())
import handtrim
# The model's own surfaces that stay get their trim: carpet on the floor, suede pillars, carbon kick panels, the
# door cards, the pedal faces and pedal box (its seats, dash and console are gone: nothing to skin there).
SH = dict(handtrim.FALKE)
keep_body = lambda q: q[2] == ("cabin",) or q[0][0][1] >= .80 or (q[2] == ("tri",) and q[3] == ("carbon",))   # floor, pillars, kick panels  # noqa: E731
SH["panels"] = [q for q in handtrim.FALKE["panels"] if q[1] != "body" or keep_body(q)]
# the dash's ends: the walls the doors shut against, above the kick panels, in suede where they face the cabin
SH["panels"] += [(((sx * .46 if sx > 0 else -.80, .47, .85), (.80 if sx > 0 else -.46, .84, 1.10)), "body", ("tri",), ("suede", (.115, .112, .110)), False) for sx in (1, -1)]
SH["seams"] = []; SH["vents"] = []; SH["switches"] = None; SH["dash"] = None
m2 = dict(m); m2['body'] = (P, N, C, M, U, T[keep]); TRM = handtrim.trim(m2, SH)
Cb.ch += TRM.pop('body').ch   # the trim is cabin: it takes the cabin's light shading below, not the bay's full AO (which mottled the big carbon panels)
if '--noao' not in sys.argv:
    import bpy
    [bpy.data.objects.remove(o) for o in list(bpy.data.objects)]
    ao = pack.bake({'e': E, 'c': Cb}, 32, .30, others=[body]); E = pack.shade(E, ao['e'])
    # inside the shut car nearly every ray is stopped: the cabin keeps only the near, contact part of its shading
    # (as build.inside_lift does for our own cars), the game lights it again
    Cb = pack.shade(Cb, .70 + .30 * ao['c'])
body.ch += E.ch + Cb.ch
# Road mud stays outside: the cabin's and bay's plain surfaces carry uv.y -1 (convert.mark_inside).
sys.path.insert(0, '/home/user/redline/tools/cars/newset')
import convert as cv
cv.ARCHES[:] = [(s * x, y, z, r, .14) for s in (1, -1) for (x, y, z, r) in ((.8005, .341, 1.4053, .341), (.7855, .3545, -1.3147, .3545))]
def _mark(part):
    part.ch = [cv.mark_inside([('x', tuple(np.asarray(a) for a in ch))], ref=P)[0][1] for ch in part.ch]
_mark(body)
# mark_inside goes by the sill line and the arches, which leave the footwells' sides (the tub's walls under the dash,
# beside the pedal box: the arches sit just outside them) unmarked: the shaders caked road mud over them in
# camouflage patches. Everything plain in the cabin's box is inside.
for j, (P_, N_, C_, M_, U_, T_) in enumerate(body.ch):
    inb = (np.abs(P_[:, 0]) < .74) & (P_[:, 1] > .10) & (P_[:, 1] < .95) & (P_[:, 2] > -.70) & (P_[:, 2] < 1.30) & (M_ == 0) & (U_[:, 1] > -.5)
    if inb.any(): U_ = U_.copy(); U_[inb, 1] = -1.; body.ch[j] = (P_, N_, C_, M_, U_, T_); print('cabin box: marked inside', int(inb.sum()))
parts = {}
for kk, v in m.items():
    if kk == 'body': parts[kk] = body
    else:
        q = Part(kk); q.ch = [v] + (TRM[kk].ch if kk in TRM else []); (_mark(q) if not kk.startswith(('wheel_', 'brake_', 'glass')) else None); parts[kk] = q
# the doors' inner skins (plain, facing into the cabin) are inside too: mark_inside missed their lower, forward part,
# which stays down by the footwell when the scissor door is up, and the shaders caked road mud over it
for kk in ('door_front_L', 'door_front_R'):
    q = parts[kk]
    for j, (P_, N_, C_, M_, U_, T_) in enumerate(q.ch):
        inn = (M_ == 0) & (U_[:, 1] > -.5) & (np.sign(P_[:, 0]) * N_[:, 0] < .3) & (np.abs(P_[:, 0]) < .86) & (P_[:, 1] > .12)
        if inn.any(): U_ = U_.copy(); U_[inn, 1] = -1.; q.ch[j] = (P_, N_, C_, M_, U_, T_); print(kk, 'inner skin marked inside', int(inn.sum()))
# round 2: the door cards as sewn panels (carbon lower, suede insert, leather shoulder, welts and seams)
import falke_door
for kk, sd in (('door_front_L', 1), ('door_front_R', -1)): print(kk, 'door card dressed', falke_door.dress(parts[kk], sd, supercab.FALKE))
# the A-pillars run up over the driver's head with the windscreen: their bare black faces get the pillars' suede,
# and so do the sun visors
for j, (P_, N_, C_, M_, U_, T_) in enumerate(parts['body'].ch):
    ap = (np.abs(P_[:, 0]) > .40) & (np.abs(P_[:, 0]) < .70) & (P_[:, 1] > .80) & (P_[:, 1] < 1.25) & (P_[:, 2] > .15) & (P_[:, 2] < 1.15) & \
         (np.sign(P_[:, 0]) * N_[:, 0] < -.2) & (M_ == 0) & (np.abs(U_[:, 0]) < .01) & (C_.max(1) < .08) & \
         (np.abs(P_[:, 0]) < .588 - (P_[:, 1] - .85) * .52 + .04)   # (behind the glass only: the fin outside it stays black)
    if ap.any():
        C_ = C_.copy(); U_ = U_.copy(); C_[ap] = (.115, .112, .110); U_[ap] = (3., -1.); parts['body'].ch[j] = (P_, N_, C_, M_, U_, T_); print('A-pillars in suede', int(ap.sum()))
# The sun visor: its piece swings on the game's pivot out through the windscreen (a beige wedge outside the
# A-pillar). A canopy car this low has none worth keeping: it goes.
# the fins outside the windscreen (beside the A-pillars) are outside: no cabin light lift on them (their inner faces
# lit grey through the glass like a visor poking out)
for j, (P_, N_, C_, M_, U_, T_) in enumerate(parts['body'].ch):
    fin = (np.abs(P_[:, 0]) > .588 - (P_[:, 1] - .85) * .52 + .04) & (P_[:, 1] > .80) & (P_[:, 2] > .10) & (P_[:, 2] < 1.30) & \
          (np.abs(P_[:, 0]) < .95) & (U_[:, 1] < -.5) & (M_ == 0)
    if fin.any(): U_ = U_.copy(); U_[fin, 1] = 0.; U_[fin, 0] = 0.; parts['body'].ch[j] = (P_, N_, C_, M_, U_, T_); print('fins outside', int(fin.sum()))
for kk in [k for k in parts if k.startswith('visor')]:
    del parts[kk]; print('dropped', kk)
for kk in [k for k in parts if k.startswith('visor')]:
    q = parts[kk]
    for j, (P_, N_, C_, M_, U_, T_) in enumerate(q.ch):
        if (M_ == 0).any():
            C_ = C_.copy(); U_ = U_.copy(); sel = M_ == 0; C_[sel] = (.115, .112, .110); U_[sel] = (3., -1.); q.ch[j] = (P_, N_, C_, M_, U_, T_)
parts['body'].ch += falke_door.frit(m['glass_body']).ch   # the windscreen's black band: its frame from the seat
turned = pack.face_out(parts, [(.356, .332, .1653), (-.356, .332, .1653)]); print('faced', turned)
pack.write(dst, parts); print('wrote', dst)
