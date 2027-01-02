"""Suspension and drivetrain, Z up. Each builds between real mounting points so the game can stretch or turn it:
coil_spring() a helical coil (ground ends) between two seats; damper() body, rod, dust boot and eyes/bushes;
coilover() both with the top mount and lower seat; leaf_spring() a pack of leaves with the eye bushes, centre
bolt, U-bolts and the shackle; control_arm() a pressed A-arm with its bushes and ball joint; anti_roll_bar();
propshaft() tube, U-joints with their yokes and bearing caps, the slip yoke; cv_shaft() shaft with boots at both
ends; diff() the banjo housing with its cover bolts, pinion flange and axle tubes."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
def frame(a, b):
    a, b = Vector(a), Vector(b); d = (b - a).normalized(); u = d.orthogonal().normalized(); return a, b, d, u, d.cross(u)
def helix(bm, a, b, R, r, turns, seg=18):
    a, b, d, u, v = frame(a, b); L = (b - a).length; n = int(turns * seg)
    pts = []
    for i in range(n + 1):
        t = i / n; ang = 2 * math.pi * turns * t
        # ground (closed) end coils: the pitch falls to the wire's own thickness at each end
        e = min(t, 1 - t) * turns; z = (t * L) if e > .8 else (t * L)
        pts.append(a + d * z + (u * math.cos(ang) + v * math.sin(ang)) * R)
    ring = [(math.cos(2 * math.pi * k / 8) * r, math.sin(2 * math.pi * k / 8) * r) for k in range(8)]
    rings = []
    for i, p in enumerate(pts):
        q = pts[min(i + 1, n)] - pts[max(i - 1, 0)]; t = q.normalized(); s = t.cross(d).normalized(); o = t.cross(s)
        rings.append([bm.verts.new(p + s * x + o * y) for x, y in ring])
    for i in range(n):
        for k in range(8): bm.faces.new((rings[i][k], rings[i][(k + 1) % 8], rings[i + 1][(k + 1) % 8], rings[i + 1][k]))
def coil_spring(a, b, R=.055, wire=.006, turns=6.5, rgb=(.70, .12, .10), name='spring'):
    part(name, lambda bm: helix(bm, a, b, R, wire, turns), mat(name + '_paint', rgb, .3, .45))
def damper(top, bottom, body_r=.023, rgb=(.08, .08, .09), name='damper'):
    top, bottom, d, u, v = frame(top, bottom); L = (bottom - top).length
    blk = mat(name + '_body', rgb, .5, .45); chrome = mat('rod_chrome', (.85, .86, .88), 1, .12); rub = mat('rubber', (.035, .035, .035), 0, .85)
    def body(bm):
        cyl(bm, top + d * L * .45, bottom - d * .03, body_r, 24)
        cyl(bm, bottom - d * .03, bottom + d * .0, .012, 12)
        cyl(bm, bottom - u * .02, bottom + u * .02, .014, 16)             # lower eye
    def rod(bm): cyl(bm, top + d * .03, top + d * L * .45, .008, 16)
    def boot(bm):
        for k in range(8): cyl(bm, top + d * (.05 + k * .018), top + d * (.058 + k * .018), .017 if k % 2 else .014, 16)
    def bushes(bm):
        cyl(bm, top - u * .022, top + u * .022, .016, 16); cyl(bm, bottom - u * .023, bottom + u * .023, .011, 12)
    part(name + '_body', body, blk); part(name + '_rod', rod, chrome); part(name + '_boot', boot, rub); part(name + '_bush', bushes, rub)
def coilover(top, bottom, spring_rgb=(.70, .12, .10), name='coilover'):
    top, bottom, d, u, v = frame(top, bottom); L = (bottom - top).length
    damper(top, bottom, name=name + '_damper')
    alu = mat('seat_alu', (.60, .60, .62), .9, .35)
    def seats(bm):
        cyl(bm, top + d * .025, top + d * .035, .07, 32); cyl(bm, bottom - d * (L * .30), bottom - d * (L * .30 - .012), .068, 32)
        cyl(bm, top - d * .012, top + d * .02, .045, 24)                          # top mount
    part(name + '_seats', seats, alu)
    coil_spring(top + d * .035, bottom - d * (L * .30), R=.058, wire=.0065, turns=6, rgb=spring_rgb, name=name + '_spring')
def leaf_spring(front_eye, rear_eye, leaves=5, width=.063, thick=.008, arch=.08, name='leaf'):
    a, b, d, u, v = frame(front_eye, rear_eye); L = (b - a).length
    up = Vector((0, 0, 1)); side = d.cross(up).normalized()
    steel = mat('leaf_steel', (.10, .10, .11), .6, .55); rub = mat('rubber', (.035, .035, .035), 0, .85); bolt = mat('ubolt', (.40, .40, .42), .8, .4)
    def pack(bm):
        for k in range(leaves):
            l = L * (1 - k * .16); pts = []
            for i in range(25):
                t = i / 24; x = (t - .5) * l; z = -arch * (1 - (2 * x / L) ** 2) - k * (thick + .001)
                pts.append(a + d * (L / 2 + x) + up * z)
            sweep(bm, pts, [(-width / 2, 0), (width / 2, 0), (width / 2, -thick), (-width / 2, -thick)], side)
    def eyes(bm):
        for p in (a, b): cyl(bm, p - side * width * .55, p + side * width * .55, .022, 16)
    def ubolts(bm):
        c = a + d * L / 2 + up * (-arch - leaves * (thick + .001) / 2)
        for s in (-1, 1):
            for w in (-1, 1): cyl(bm, c + d * s * .035 + side * w * (width / 2 + .006) + up * .04, c + d * s * .035 + side * w * (width / 2 + .006) - up * .07, .0055, 8)
        rbox(bm, c - up * .075, (.11, width + .03, .012), .003, 1)
    def shackle(bm):
        for w in (-1, 1): rbox(bm, b + side * w * (width / 2 + .008) + up * .045, (.02, .006, .11), .004, 2)
    part(name + '_pack', pack, steel); part(name + '_eyes', eyes, rub); part(name + '_ubolts', ubolts, bolt); part(name + '_shackle', shackle, steel)
def control_arm(inner_f, inner_r, ball, name='arm', rgb=(.12, .12, .13)):
    f, r, bj = Vector(inner_f), Vector(inner_r), Vector(ball)
    m = mat(name + '_steel', rgb, .6, .5); rub = mat('rubber', (.035, .035, .035), 0, .85); ballm = mat('balljoint', (.30, .30, .32), .8, .4)
    def arm(bm):
        for p in (f, r):
            a, b, d, u, v = frame(p, bj)
            sweep(bm, [p.lerp(bj, t) for t in (0, .5, 1)], [(-.018, -.012), (.018, -.012), (.022, .008), (-.022, .008)], Vector((0, 0, 1)).cross(d).normalized() if abs(d.z) < .9 else u)
    def bushes(bm):
        ax = (r - f).normalized()
        for p in (f, r): cyl(bm, p - ax * .025, p + ax * .025, .022, 16)
    def joint(bm): cyl(bm, bj - Vector((0, 0, .015)), bj + Vector((0, 0, .03)), .018, 16); sphere(bm, bj + Vector((0, 0, .034)), .012)
    part(name + '_arm', arm, m); part(name + '_bush', bushes, rub); part(name + '_ball', joint, ballm)
def anti_roll_bar(left_end, right_end, drop=.12, fwd=.18, r=.012, name='arb'):
    L, R = Vector(left_end), Vector(right_end); m = mat('arb_steel', (.10, .10, .11), .6, .5)
    def bar(bm):
        pts = [L, L + Vector((0, -fwd, 0)), L + Vector((0, -fwd - .05, -drop * .3)), R + Vector((0, -fwd - .05, -drop * .3)), R + Vector((0, -fwd, 0)), R]
        for a, b in zip(pts, pts[1:]): cyl(bm, a, b, r, 12)
        for q in pts[1:-1]: sphere(bm, q, r)
    part(name, bar, m)
def propshaft(front, rear, r=.038, name='propshaft'):
    a, b, d, u, v = frame(front, rear); L = (b - a).length
    tube = mat('prop_tube', (.12, .12, .13), .6, .5); yoke = mat('prop_yoke', (.35, .35, .36), .8, .45)
    def tube_(bm):
        cyl(bm, a + d * .12, b - d * .09, r, 24)
        for s in (.14, L - .11): cyl(bm, a + d * s, a + d * (s + .01), r + .003, 24)   # welded ends
    def joints(bm):
        for p, s in ((a + d * .06, 1), (b - d * .045, -1)):
            cyl(bm, p - d * .03, p + d * .03, .026, 16)                                 # yokes' bodies
            for w in (u, v): cyl(bm, p - w * .032, p + w * .032, .009, 10)            # the cross's bearing caps
        cyl(bm, a - d * .05, a + d * .03, .03, 20)                                       # slip yoke
        box(bm, b + d * .005, (.09, .09, .012)) if False else cyl(bm, b - d * .01, b + d * .008, .048, 24)   # companion flange
    part(name + '_tube', tube_, tube); part(name + '_joints', joints, yoke)
def cv_shaft(inner, outer, r=.014, name='cvshaft'):
    a, b, d, u, v = frame(inner, outer); L = (b - a).length
    steel = mat('cv_steel', (.25, .25, .27), .8, .5); rub = mat('cv_boot', (.03, .03, .032), 0, .8); cast = mat('cv_cast', (.45, .45, .46), .8, .5)
    def shaft(bm): cyl(bm, a + d * .09, b - d * .09, r, 16)
    def boots(bm):
        for p, s in ((a, 1), (b, -1)):
            for k in range(6): cyl(bm, p + d * s * (.035 + k * .011), p + d * s * (.043 + k * .011), .034 - k * .0035 if k % 2 == 0 else .030 - k * .0035, 20)
    def joints(bm):
        cyl(bm, a - d * .01, a + d * .04, .042, 24); cyl(bm, b - d * .04, b + d * .01, .040, 24)
    part(name + '_shaft', shaft, steel); part(name + '_boots', boots, rub); part(name + '_joints', joints, cast)
def diff(centre, track=1.45, tube_r=.036, name='diff'):
    c = Vector(centre); cast = mat('diff_cast', (.22, .22, .23), .6, .55); bolt = mat('diff_bolt', (.55, .55, .56), .9, .35)
    def housing(bm):
        sphere(bm, c, .13) if False else None
        res = bmesh.ops.create_uvsphere(bm, u_segments=32, v_segments=16, radius=.12)
        for vv in res['verts']: vv.co = c + Vector((vv.co.x * .9, vv.co.y * 1.0, vv.co.z * .95))
        cyl(bm, c - Vector((0, .10, 0)), c - Vector((0, .02, 0)), .105, 32)             # cover
        cyl(bm, c + Vector((0, .08, 0)), c + Vector((0, .2, 0)), .045, 24)              # pinion nose
        cyl(bm, c + Vector((0, .2, 0)), c + Vector((0, .215, 0)), .06, 24)             # pinion flange
        for s in (-1, 1): cyl(bm, c, c + Vector((s * track / 2 * .92, 0, 0)), tube_r, 20)   # axle tubes
        for s in (-1, 1): cyl(bm, c + Vector((s * track / 2 * .92, 0, 0)), c + Vector((s * track / 2 * .96, 0, 0)), .075, 24)   # backing plates' flanges
    def bolts(bm):
        for k in range(10):
            t = 2 * math.pi * k / 10; p = c - Vector((0, .102, 0)) + Vector((math.cos(t) * .092, 0, math.sin(t) * .092))
            cyl(bm, p, p - Vector((0, .01, 0)), .006, 6)
    part(name + '_housing', housing, cast); part(name + '_bolts', bolts, bolt)
if 'shoot' in sys.argv:
    clear()
    coilover((-.55, .9, .55), (-.62, .9, .2)); control_arm((-.2, .78, .18), (-.2, 1.08, .18), (-.62, .92, .16))
    anti_roll_bar((-.5, .75, .25), (.5, .75, .25))
    leaf_spring((-.5, -1.0, .32), (-.5, -1.7, .32)); diff((0, -1.35, .30))
    propshaft((0, .55, .28), (0, -1.14, .30)); cv_shaft((.15, .85, .22), (.66, .9, .26))
    shoot(sys.argv[-1], at=(-.1, -.35, .25), eye=(1.9, -1.6, 1.3))
