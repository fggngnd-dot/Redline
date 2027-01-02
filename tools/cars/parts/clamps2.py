"""Hose clamps, round 2 (Z up, library space). hose_clamp() puts one clamp round a hose end: centre and axis of the
hose where it should sit, the hose's radius. Two kinds, by make and era:

  'spring'  the factory constant-tension spring band (Japanese cars): a flat steel band round the hose with its two
            bent-up ears where pliers squeeze it open
  'worm'    the worm-drive band (American and German aftermarket and older cars): the slotted band, the housing that
            carries the screw, and the hex screw with its slot"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector
import bmesh

def _frame(axis, up_hint=(0, 0, 1)):
    a = Vector(axis).normalized(); u = Vector(up_hint)
    if abs(a.dot(u)) > .9: u = Vector((1, 0, 0))
    u = (u - a * a.dot(u)).normalized(); v = a.cross(u)
    return a, u, v

def band(bm, c, a, u, v, r, w, t, seg=28, gap=0.0):
    """A flat band (width w along a, thickness t) round c; an open gap (radians) at the u side."""
    q0 = gap / 2; q1 = 2 * math.pi - gap / 2; n = seg
    rings = []
    for i in range(n + 1):
        q = q0 + (q1 - q0) * i / n; d = u * math.cos(q) + v * math.sin(q)
        rings.append([bm.verts.new(c + d * rr + a * ww) for rr, ww in ((r, -w / 2), (r + t, -w / 2), (r + t, w / 2), (r, w / 2))])
    for i in range(n):
        for k in range(4):
            bm.faces.new((rings[i][k], rings[i + 1][k], rings[i + 1][(k + 1) % 4], rings[i][(k + 1) % 4]))   # (faces out)
    if gap > 0:
        bm.faces.new(rings[0]); bm.faces.new(rings[-1][::-1])
    else:
        pass

def hose_clamp(at, axis, r, kind='worm', up=(0, 0, 1), rgb=(.70, .71, .72)):
    steel = mat('clamp_steel', rgb, .9, .32); dark = mat('clamp_screw', (.55, .56, .57), .9, .4)
    c = Vector(at); a, u, v = _frame(axis, up)
    if kind == 'spring':
        def b(bm):
            band(bm, c, a, u, v, r + .0004, .006, .0012, 30, gap=.55)
            for s in (-1, 1):                                 # the two ears, bent out at the gap
                q = s * .27; d = u * math.cos(q) + v * math.sin(q)
                e0 = c + d * (r + .0012); e1 = e0 + u * .008 + v * s * .002
                cyl(bm, e0, e1, .0022, 8)
                cyl(bm, e1 - a * .0035, e1 + a * .0035, .0028, 10)
        part('clamp_band', b, steel)
    else:
        def b(bm): band(bm, c, a, u, v, r + .0004, .008, .001, 32)
        def h(bm):
            hc = c + u * (r + .0045)
            res = bmesh.ops.create_cube(bm, size=1)['verts']
            for vv in res: vv.co = hc + a * vv.co.x * .010 - v * vv.co.y * .013 + u * vv.co.z * .0065   # (a, -v, u): right-handed, faces out
        def s(bm):
            sc = c + u * (r + .0052)
            cyl(bm, sc - v * .010, sc + v * .008, .0026, 10)              # the screw along the band
            cyl(bm, sc + v * .008, sc + v * .0115, .0042, 6)               # its hex head
        part('clamp_band', b, steel); part('clamp_housing', h, steel); part('clamp_screw', s, dark)

if 'shoot' in sys.argv:
    clear()
    def hose(bm): cyl(bm, (0, -.08, 0), (0, .02, 0), .018, 24)
    part('hose', hose, mat('hose', (.04, .04, .045), 0, .7))
    hose_clamp((0, .0, 0), (0, 1, 0), .018, 'worm')
    hose_clamp((0, -.05, 0), (0, 1, 0), .018, 'spring')
    shoot(sys.argv[-1], at=(0, -.03, 0), eye=(.09, -.07, .08))
