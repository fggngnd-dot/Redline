"""Belt pulleys, round 2 (Z up, library space). drum() puts one real accessory-drive pulley with its ribbed belt where a
car had a ring of box slats standing in for them.

  centre, axis   the pulley's middle and the way its shaft points
  r              the belt's inside radius (where the slats were)
  w              the pulley's width along the shaft
  wb             the belt's width (a 6-rib serpentine belt is 21 mm; a wide drum gets a second, empty groove track)
  style          'crank'  a crank pulley with its rubber damper ring between hub and rim and a timing notch
                 'plain'  a pressed accessory pulley: hub, dished web with lightening holes' bosses, grooved rim

Every piece is turned on a lathe profile (radius, offset along the shaft), so the grooves, flanges and the belt's
V-ribs are real geometry, not painted on."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector

def _frame(axis):
    a = Vector(axis).normalized(); u = Vector((0, 0, 1)) if abs(a.z) < .9 else Vector((1, 0, 0))
    u = (u - a * a.dot(u)).normalized(); return a, u, a.cross(u)

def lathe(bm, c, a, u, v, prof, seg=48, closed_prof=False):
    """Turn a profile [(radius, t along a)] about the axis through c."""
    rings = []
    for i in range(seg):
        q = 2 * math.pi * i / seg; d = u * math.cos(q) + v * math.sin(q)
        rings.append([bm.verts.new(c + d * rr + a * tt) for rr, tt in prof])
    n = len(prof) if closed_prof else len(prof) - 1
    for i in range(seg):
        r0, r1 = rings[i], rings[(i + 1) % seg]
        for k in range(n):
            k1 = (k + 1) % len(prof)
            bm.faces.new((r0[k], r1[k], r1[k1], r0[k1]))           # (this winding faces out for the profiles here)

def grooves(r, t0, t1, pitch=.00356, depth=.0024):
    """A poly-V groove run on a rim from t0 to t1 (a zig-zag in radius)."""
    n = max(2, int(round((t1 - t0) / pitch))); p = (t1 - t0) / n; out = []
    for k in range(n):
        out += [(r, t0 + k * p), (r - depth, t0 + (k + .5) * p)]
    return out + [(r, t1)]

def drum(centre, axis, r, w, wb=.021, style='plain', rgb=(.40, .40, .41), belt_rgb=(.045, .045, .047)):
    c = Vector(centre); a, u, v = _frame(axis)
    cast = mat('pulley_cast', rgb, .8, .5); rub = mat('belt', belt_rgb, 0, .82); damp = mat('pulley_damper', (.05, .05, .052), 0, .9)
    bolt = mat('pulley_bolt', (.50, .50, .52), .9, .38)
    rim = r - .0006                                  # the groove tops: the belt's ribs sit in them
    wb = min(wb, w - .008); tb0 = -w / 2 + .004; tb1 = tb0 + wb     # the belt track at the front of the drum
    face = -w / 2                                     # the outer face (toward -a)
    def body(bm):
        prof = [(.012, face - .001), (.0245, face - .001), (.026, face + .002)]          # hub boss the bolt's washer sits on
        if style == 'crank':
            prof += [(r * .55, face + .002), (r * .55, face + .006), (rim - .0045, face + .006), (rim - .0045, face + .002)]   # hub disc, the damper's groove
        else:
            prof += [(r * .30, face + .002), (r * .45, face + .010), (r * .82, face + .012)]   # dished pressed web
        prof += [(rim - .004, face + .002), (rim - .001, face), (rim + .0028, face), (rim + .0028, tb0 - .0008), (rim, tb0)]   # front flange
        prof += grooves(rim, tb0, tb1)
        if w - (tb1 - face) > .018:                                                    # a second, empty groove track
            prof += [(rim + .0012, tb1 + .002), (rim - .004, tb1 + .006), (rim, tb1 + .009)]
            prof += grooves(rim, tb1 + .009, w / 2 - .004)
        prof += [(rim + .0028, w / 2 - .003), (rim + .0028, w / 2), (rim - .008, w / 2), (r * .5, w / 2 - .006), (.02, w / 2 - .006), (.02, face + .006)]
        lathe(bm, c, a, u, v, prof, 40, closed_prof=True)
    def damper(bm):                                  # the crank pulley's rubber ring between hub and rim, face set back
        lathe(bm, c, a, u, v, [(r * .55, face + .0015), (rim - .0045, face + .0015), (rim - .0045, face + .006), (r * .55, face + .006)], 56, True)
        # the timing notch and a painted TDC mark on the rim's face
        q = u * (rim - .002); box(bm, c + q + a * (face - .0004), (.0015, .0015, .004))
    def belt(bm):
        prof = [(rim + .0045, tb0 + .0004), (rim + .0045, tb1 - .0004), (rim + .0012, tb1 - .0004)]
        n = 6; p = (tb1 - tb0 - .0008) / n
        for k in range(n, 0, -1):
            prof += [(rim - .0018, tb0 + .0004 + (k - .5) * p), (rim + .0012, tb0 + .0004 + (k - 1) * p)]
        lathe(bm, c, a, u, v, prof, 48, closed_prof=True)
    def bolts(bm):
        cyl(bm, c + a * (face - .0008), c + a * (face - .004), .0175, 24)             # the thick washer
        cyl(bm, c + a * (face - .004), c + a * (face - .0125), .0115, 6)              # the hex head
    part('pulley_body', body, cast); part('belt_ring', belt, rub); part('pulley_bolt', bolts, bolt)
    if style == 'crank': part('pulley_damper', damper, damp)

if 'shoot' in sys.argv:
    clear()
    drum((0, 0, 0), (1, 0, 0), .06, .085, style='crank')
    drum((0, .2, 0), (1, 0, 0), .045, .03)
    shoot(sys.argv[-1], at=(0, .1, 0), eye=(-.35, -.25, .18))
