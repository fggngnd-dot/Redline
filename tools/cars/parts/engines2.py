"""Engine tops: the layer you see with the hood up, built per engine so cars that shared one bay look like the engines
they really have (Z up, library space: X across the car, Y back to front, Z up).

Each builder takes c = the middle of the cylinder head's deck (the joint under the cam cover), the engine's length L
across the car, and where the air comes from (air_at, the air box outlet) and builds:

  v6_top       a transverse V6: two cam covers leaning out of the vee, six coil-on-plug units with their loom,
               a cast plenum in the valley with six runner necks, a moulded engine cover on top with raised
               lettering and rubber-grommet bolts, throttle body with actuator and a ribbed rubber boot to the air box
  hybrid_top   an Atkinson-cycle hybrid four: cam cover under a two-piece cover (black and silver, raised badge),
               the intake manifold moved to the firewall side with four long runners, a stamped heat shield with
               dimples over the exhaust side, four coils, throttle body with its boot
  i4_open_top  a working four with nothing hidden: crinkle-black cam cover with raised lettering, oil filler cap,
               PCV valve and hose, cast aluminium log plenum with four curved runners over the front, throttle body
               with its cable quadrant, fuel rail with injectors, coil packs; and (taxi) an LPG vaporiser with its
               coolant and gas hoses

inverter() is a hybrid's power inverter: finned cast case, lid bolts, the thick orange high-voltage cables in their
corrugated sleeves with their clamped connectors.
"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector, Matrix
import bmesh
from battery2 import lettering
from pulleys2 import lathe

BLACK = (.040, .040, .045)
def _m(): return dict(
    cover=mat('e2_cover', (.045, .045, .05), 0, .62), cover2=mat('e2_cover_silver', (.30, .31, .32), .5, .45),
    cam=mat('e2_cam', (.055, .055, .06), 0, .72), cast=mat('e2_cast', (.33, .34, .35), .7, .5),
    rubber=mat('e2_rubber', (.03, .03, .032), 0, .85), bolt=mat('e2_bolt', (.50, .50, .52), .9, .35),
    coil=mat('e2_coil', (.05, .05, .055), 0, .6), conn=mat('e2_conn', (.22, .20, .17), 0, .7),
    loom=mat('e2_loom', (.025, .025, .027), 0, .8), letter=mat('e2_letter', (.15, .15, .16), .3, .45),
    shield=mat('e2_shield', (.36, .36, .35), .85, .4), accent=mat('e2_accent', (.10, .26, .55), 0, .5),
    orange=mat('e2_orange', (.20, .066, .016), 0, .75), brass=mat('e2_brass', (.45, .36, .16), .8, .4))

def _in(bm, M, fn):
    """fn(bm) builds at the origin; its new verts are moved by M."""
    before = set(bm.verts); fn(bm); new = [v for v in bm.verts if v not in before]
    bmesh.ops.transform(bm, matrix=M, verts=new)

def _tube(bm, pts, r, seg=14):
    """A round hose or pipe along pts (faces out)."""
    pts = [Vector(p) for p in pts]; rings = []
    for i, p in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        u = t.orthogonal().normalized(); v = t.cross(u)
        rings.append([bm.verts.new(p + (u * math.cos(2 * math.pi * k / seg) + v * math.sin(2 * math.pi * k / seg)) * r) for k in range(seg)])
    for i in range(len(rings) - 1):
        for k in range(seg):
            k1 = (k + 1) % seg
            bm.faces.new((rings[i][k], rings[i][k1], rings[i + 1][k1], rings[i + 1][k]))
    for ring, fl in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(ring[::-1] if fl else ring)

def _ribbed(bm, a, b, r, n=9, rr=.004):
    """A corrugated rubber boot from a to b."""
    a, b = Vector(a), Vector(b)
    for k in range(n):
        t0, t1 = k / n, (k + .5) / n
        cyl(bm, a.lerp(b, t0), a.lerp(b, t1), r, 20); cyl(bm, a.lerp(b, t1), a.lerp(b, (k + 1) / n), r + rr, 20)

def _bez(p0, p1, p2, p3, n=14):
    p0, p1, p2, p3 = map(Vector, (p0, p1, p2, p3))
    return [p0 * (1 - t) ** 3 + p1 * 3 * t * (1 - t) ** 2 + p2 * 3 * t * t * (1 - t) + p3 * t ** 3 for t in (i / n for i in range(n + 1))]

def _letters(text, at, size, m, rot_x=0.0, rot_z=0.0, front=True):
    # (on a top face: turned to read from in front of the car, where you stand with the hood up)
    if front and rot_x == 0.0: rot_z += math.pi
    lettering('e2_txt_%d' % abs(hash((text, tuple(at)))), text, Vector(at), size, m, rot_x=rot_x, rot_z=rot_z, depth=.0012)

def _coil(bm, foot, up, lean_dir=None, h=.075):
    """A coil-on-plug: rubber boot into the plug well, ribbed body, head with its connector."""
    foot, up = Vector(foot), Vector(up).normalized()
    cyl(bm, foot - up * .02, foot + up * .012, .0115, 16)
    cyl(bm, foot + up * .012, foot + up * (h - .022), .0135, 16)
    for k in range(4): cyl(bm, foot + up * (.02 + k * .011), foot + up * (.026 + k * .011), .0150, 16)
    hd = foot + up * (h - .011)
    rbox(bm, hd, (.040, .030, .022), .004, 2)

def _bolt(bm, at, up=(0, 0, 1), r=.0055):
    at, up = Vector(at), Vector(up).normalized()
    cyl(bm, at, at + up * .004, r * 1.35, 12); cyl(bm, at + up * .004, at + up * .0085, r, 6)

def _throttle(m, at, axis, air_at, r=.033):
    """Throttle body on its flange, actuator with connector, a ribbed boot to the air box, band clamps."""
    at, ax = Vector(at), Vector(axis).normalized(); end = at + ax * .06
    part('e2_tb', lambda bm: (cyl(bm, at - ax * .008, at, r + .014, 24), cyl(bm, at, end, r + .004, 24),
                              cyl(bm, end, end + ax * .012, r + .007, 24)), m['cast'])
    up = Vector((0, 0, 1)); side = ax.cross(up).normalized()
    part('e2_tb_act', lambda bm: (rbox(bm, at + ax * .03 + side * (r + .022), (.05, .045, .055), .006, 2),
                                  rbox(bm, at + ax * .03 + side * (r + .048) + up * .012, (.02, .026, .018), .003, 2)), m['coil'])
    if air_at is not None:
        tgt = Vector(air_at); p0 = end + ax * .012
        pts = _bez(p0, p0 + ax * .09, tgt + (p0 - tgt).normalized() * .05 + Vector((0, 0, .02)), tgt, 10)
        def boot(bm):
            for i in range(len(pts) - 1):
                cyl(bm, pts[i], pts[i + 1], r + (.007 if i % 2 else .0035), 20)
        part('e2_boot', boot, m['rubber'])
        part('e2_boot_clamps', lambda bm: (cyl(bm, pts[1] - (pts[1] - pts[0]).normalized() * .006, pts[1], r + .010, 20),
                                           cyl(bm, pts[-2], pts[-2] + (pts[-1] - pts[-2]).normalized() * .007, r + .010, 20)), m['bolt'])
    return end

def v6_top(c=(0, 1.75, .74), L=.40, air_at=None, tb_side=-1, brand='HOSHIDA', badge='V6  24V  3.5'):
    """c = the middle of the vee at deck height; banks lean 30 degrees out front and back."""
    m = _m(); c = Vector(c); lean = math.radians(30)
    for sgn in (1, -1):                                  # front bank (+Y) and rear bank
        M = Matrix.Translation(c + Vector((0, sgn * .125, .035))) @ Matrix.Rotation(-sgn * lean, 4, 'X')
        def cover(bm):
            rbox(bm, (0, 0, .032), (L * .50, .125, .064), .014, 3)
            for k in range(5): rbox(bm, (0, -.03 + k * .015, .066), (L * .42, .006, .006), .002, 1)   # cast ribs on top
        part('e2_cam%d' % sgn, lambda bm: _in(bm, M, cover), m['cam'])
        def bolts(bm):
            for k in range(6):
                x = -L * .23 + k * L * .092
                _in(bm, M, lambda b, x=x: _bolt(b, (x, sgn * .058, .058)))
        part('e2_cam_bolts%d' % sgn, bolts, m['bolt'])
        def coils(bm):                                   # three plugs per bank, along the vee side of each cover
            for k in range(3):
                x = -L * .16 + k * L * .16
                _in(bm, M, lambda b, x=x: _coil(b, (x, -sgn * .028, .05), (0, 0, 1)))
        part('e2_coils%d' % sgn, coils, m['coil'])
        def conns(bm):
            for k in range(3):
                x = -L * .16 + k * L * .16
                _in(bm, M, lambda b, x=x: rbox(b, (x, -sgn * .046, .121), (.018, .014, .014), .002, 1))
        part('e2_conn%d' % sgn, conns, m['conn'])
        pts = [M @ Vector((-L * .26 + t * L * .52, -sgn * .058, .125)) for t in (i / 8 for i in range(9))]
        part('e2_loom%d' % sgn, lambda bm, pts=pts: _tube(bm, pts, .0065, 10), m['loom'])
    # the plenum in the valley: cast body with six runner necks to the ports
    def plenum(bm):
        rbox(bm, c + Vector((0, 0, .125)), (L * .92, .105, .075), .03, 3)
        for k in range(3):
            x = -L * .28 + k * L * .28
            for sgn in (1, -1):
                cyl(bm, c + Vector((x + sgn * .02, sgn * .03, .105)), c + Vector((x + sgn * .02, sgn * .075, .06)), .018, 14)
    part('e2_plenum', plenum, m['cast'])
    # the moulded engine cover: domed, with raised lettering, a recessed badge panel and four grommet bolts
    top = c + Vector((0, 0, .168))
    def ecover(bm):
        rbox(bm, top, (L * .86, .215, .030), .014, 3)
        rbox(bm, top + Vector((0, 0, .016)), (L * .70, .17, .010), .006, 2)
        for k in range(6): rbox(bm, top + Vector((-L * .36 + k * L * .144, -.094, .012)), (.05, .008, .006), .002, 1)
    part('e2_ecover', ecover, m['cover'])
    part('e2_ecover_grom', lambda bm: [(_bolt(bm, top + Vector((sx * L * .38, sy * .085, .015)), r=.007)) for sx in (1, -1) for sy in (1, -1)], m['rubber'])
    _letters(brand, top + Vector((0, .035, .0225)), .030, m['letter'])
    _letters(badge, top + Vector((0, -.025, .0225)), .022, m['letter'])
    ax = Vector((tb_side, 0, 0))
    _throttle(m, c + Vector((tb_side * L * .46, .0, .125)), ax, air_at)

def hybrid_top(c=(0, 1.75, .75), L=.40, air_at=None, tb_side=-1, brand='HOSHIDA', badge='HYBRID'):
    """c = the middle of the head deck; intake on the firewall side (-Y), exhaust under a heat shield at the front."""
    m = _m(); c = Vector(c)
    part('e2_cam', lambda bm: (rbox(bm, c + Vector((0, 0, .040)), (L * .98, .165, .080), .02, 3)), m['cam'])
    part('e2_cam_bolts', lambda bm: [_bolt(bm, c + Vector((-L * .44 + k * L * .125, s * .074, .081))) for k in range(8) for s in (1, -1)], m['bolt'])
    # the two-piece cover: black frame with the silver centre panel and its blue accent line
    top = c + Vector((0, 0, .094))
    part('e2_hcover', lambda bm: rbox(bm, top, (L * .92, .15, .022), .010, 3), m['cover'])
    part('e2_hcover_s', lambda bm: rbox(bm, top + Vector((L * .08, .005, .012)), (L * .58, .10, .008), .012, 3), m['cover2'])
    part('e2_hcover_a', lambda bm: rbox(bm, top + Vector((L * .08, -.052, .013)), (L * .58, .006, .006), .002, 1), m['accent'])
    _letters(badge, top + Vector((L * .08, .012, .0168)), .028, m['cover'])
    _letters(brand, top + Vector((-L * .37, .0, .012)), .016, m['letter'], rot_z=math.pi / 2)
    # coils standing through the cover's front edge
    part('e2_coils', lambda bm: [_coil(bm, c + Vector((-L * .33 + k * L * .22, .062, .05)), (0, 0, 1), None, .068) for k in range(4)], m['coil'])
    part('e2_conns', lambda bm: [rbox(bm, c + Vector((-L * .33 + k * L * .22, .078, .112)), (.018, .014, .014), .002, 1) for k in range(4)], m['conn'])
    part('e2_loom', lambda bm: _tube(bm, [c + Vector((-L * .46 + t * L * .92, .094, .11)) for t in (i / 8 for i in range(9))], .0065, 10), m['loom'])
    # intake manifold on the firewall side: moulded plenum log with four long runners arching into the head
    def intake(bm):
        base = c + Vector((0, -.235, .0))
        rbox(bm, base, (L * .95, .085, .075), .03, 3)
        for k in range(4):
            x = -L * .33 + k * L * .22
            _tube(bm, _bez(c + Vector((x, -.088, .03)), c + Vector((x, -.19, .04)), base + Vector((x, .005, .11)), base + Vector((x, 0, .035)), 14), .020, 16)
    part('e2_intake', intake, m['cover'])
    # stamped heat shield over the exhaust manifold at the front, with its pressed dimples and three bolts
    # stamped heat shield over the exhaust manifold at the front (sloping down to the front), its pressed dimples, bolts
    Ms = Matrix.Translation(c + Vector((0, .15, .035))) @ Matrix.Rotation(math.radians(-22), 4, 'X')
    def shield(bm):
        _in(bm, Ms, lambda b: rbox(b, (0, 0, 0), (L * .78, .15, .008), .004, 2))
        for i in range(8):
            for j in range(3): _in(bm, Ms, lambda b, i=i, j=j: sphere(b, (-L * .34 + i * L * .097, -.045 + j * .045, .003), .007))
    part('e2_shield', shield, m['shield'])
    part('e2_shield_b', lambda bm: [_in(bm, Ms, lambda b, x=x: _bolt(b, (x, -.06, .004))) for x in (-L * .36, 0, L * .36)], m['bolt'])
    _throttle(m, c + Vector((tb_side * L * .48, -.235, .0)), Vector((tb_side, 0, 0)), air_at, .028)

def i4_open_top(c=(0, 1.75, .75), L=.40, air_at=None, tb_side=-1, brand='HOSHIDA', badge='2.4  VVT', lpg_at=None):
    """c = the middle of the head deck; cast log plenum over the front, everything in the open."""
    m = _m(); c = Vector(c)
    crinkle = mat('e2_crinkle', (.035, .035, .038), 0, .9)
    part('e2_cam', lambda bm: (rbox(bm, c + Vector((0, 0, .038)), (L * .96, .17, .076), .012, 2),
                               [rbox(bm, c + Vector((-L * .42 + k * L * .12, 0, .078)), (.012, .12, .008), .003, 1) for k in range(8)]), crinkle)
    part('e2_cam_bolts', lambda bm: [_bolt(bm, c + Vector((-L * .45 + k * L * .15, s * .077, .077))) for k in range(7) for s in (1, -1)], m['bolt'])
    _letters(brand, c + Vector((L * .08, -.035, .0775)), .026, m['letter'])
    _letters(badge, c + Vector((L * .08, -.062, .0775)), .016, m['letter'])
    oil = c + Vector((-L * .30, -.03, .076))            # oil filler cap: ribbed edge, finger bar
    part('e2_oilcap', lambda bm: (cyl(bm, oil, oil + Vector((0, 0, .012)), .030, 28), rbox(bm, oil + Vector((0, 0, .016)), (.044, .010, .010), .003, 1)), m['coil'])
    _letters('OIL', oil + Vector((0, -.018, .0125)), .009, m['letter'])
    pcv = c + Vector((L * .32, -.05, .076))             # PCV valve and its hose to the plenum
    part('e2_pcv', lambda bm: _tube(bm, _bez(pcv + Vector((0, 0, .012)), pcv + Vector((0, 0, .06)), c + Vector((L * .30, .15, .16)), c + Vector((L * .30, .19, .11)), 10), .0075, 12), m['rubber'])
    # coil packs along the centre line
    part('e2_coils', lambda bm: [_coil(bm, c + Vector((-L * .33 + k * L * .22, .03, .06)), (0, 0, 1), None, .06) for k in range(4)], m['coil'])
    part('e2_conns', lambda bm: [rbox(bm, c + Vector((-L * .33 + k * L * .22, .045, .112)), (.018, .014, .014), .002, 1) for k in range(4)], m['conn'])
    part('e2_loom', lambda bm: _tube(bm, [c + Vector((-L * .46 + t * L * .92, .062, .105)) for t in (i / 8 for i in range(9))], .0065, 10), m['loom'])
    # cast log plenum ahead of the head, four runners curving up and back into the ports
    log = c + Vector((0, .225, -.005))
    def plenum(bm):
        cyl(bm, log + Vector((-L * .47, 0, 0)), log + Vector((L * .47, 0, 0)), .042, 28)
        for s in (-1, 1): cyl(bm, log + Vector((s * L * .47, 0, 0)), log + Vector((s * L * .49, 0, 0)), .046, 28)
        for k in range(4):
            x = -L * .33 + k * L * .22
            _tube(bm, _bez(c + Vector((x, .088, .03)), c + Vector((x, .19, .036)), log + Vector((x, -.005, .105)), log + Vector((x, 0, .03)), 14), .019, 16)
            cyl(bm, c + Vector((x, .083, .03)), c + Vector((x, .097, .03)), .029, 16)   # runner flanges at the head
    part('e2_plenum', plenum, m['cast'])
    rail = c + Vector((0, .12, .0))                   # fuel rail and injectors under the runners
    part('e2_rail', lambda bm: (cyl(bm, rail + Vector((-L * .45, 0, 0)), rail + Vector((L * .45, 0, 0)), .008, 14),
                                [cyl(bm, rail + Vector((-L * .33 + k * L * .22, 0, -.005)), rail + Vector((-L * .33 + k * L * .22, -.01, -.04)), .008, 12) for k in range(4)]), m['bolt'])
    part('e2_plenum_b', lambda bm: [_bolt(bm, log + Vector((-L * .44 + k * L * .22, -.03, .03)), (0, -.6, .8)) for k in range(5)], m['bolt'])
    end = _throttle(m, log + Vector((tb_side * L * .49, 0, 0)), Vector((tb_side, 0, 0)), air_at, .030)
    q = log + Vector((tb_side * L * .52, -.045, 0))      # throttle cable quadrant and its cable
    part('e2_quad', lambda bm: cyl(bm, q + Vector((0, 0, -.004)), q + Vector((0, 0, .004)), .022, 20), m['cast'])
    part('e2_cable', lambda bm: _tube(bm, _bez(q + Vector((0, -.02, 0)), q + Vector((0, -.12, .02)), c + Vector((tb_side * L * .7, -.40, .10)), c + Vector((tb_side * L * .8, -.55, .05)), 10), .0035, 8), m['loom'])
    if lpg_at is not None:                               # taxi LPG: vaporiser on the wing, coolant hoses, gas line
        v = Vector(lpg_at)
        part('e2_lpg', lambda bm: (cyl(bm, v, v + Vector((0, 0, .07)), .065, 32), cyl(bm, v + Vector((0, 0, .07)), v + Vector((0, 0, .078)), .058, 32),
                                   [cyl(bm, v + Vector((math.cos(a) * .066, math.sin(a) * .066, .02)), v + Vector((math.cos(a) * .066, math.sin(a) * .066, .06)), .004, 8) for a in (i * math.pi / 6 for i in range(12))]), m['cast'])
        part('e2_lpg_sol', lambda bm: (rbox(bm, v + Vector((0, .085, .035)), (.03, .04, .045), .005, 2)), m['coil'])
        part('e2_lpg_brass', lambda bm: [cyl(bm, v + Vector((s * .04, -.06, .03)), v + Vector((s * .04, -.085, .03)), .008, 14) for s in (-1, 1)], m['brass'])
        part('e2_lpg_hoses', lambda bm: [_tube(bm, _bez(v + Vector((s * .04, -.085, .03)), v + Vector((s * .04, -.2, .03)), c + Vector((tb_side * L * .2 + s * .03, .0, .12)), c + Vector((tb_side * L * .2 + s * .03, -.05, .08)), 12), .0085, 12) for s in (-1, 1)], m['rubber'])
        gas = mat('e2_gasline', (.08, .16, .42), 0, .6)
        part('e2_lpg_gas', lambda bm: _tube(bm, _bez(v + Vector((0, .105, .035)), v + Vector((0, .20, .04)), log + Vector((tb_side * L * .3, .05, .06)), log + Vector((tb_side * L * .25, .0, .045)), 12), .006, 10), gas)

def inverter(at=(0, 0, 0), L=.26, W=.20, H=.14, cables_to=(), rgb=(.46, .47, .48)):
    """A hybrid's power inverter on its foot: cast case with fins on the lid, lid bolts, the orange HV cables."""
    m = _m(); a = Vector(at); case = mat('e2_inv', rgb, .15, .7)
    part('e2_inv_case', lambda bm: (rbox(bm, a + Vector((0, 0, H * .42)), (L, W, H * .84), .012, 3),
                                    rbox(bm, a + Vector((0, 0, H * .88)), (L * 1.02, W * 1.02, H * .08), .006, 2)), case)
    part('e2_inv_fins', lambda bm: [rbox(bm, a + Vector((-L * .42 + k * L * .085, 0, H * .94)), (.006, W * .86, H * .06), .002, 1) for k in range(11)], case)
    part('e2_inv_bolts', lambda bm: [_bolt(bm, a + Vector((sx * L * .47, sy * W * .47, H * .92))) for sx in (-1, 0, 1) for sy in (-1, 1)], m['bolt'])
    _letters('HIGH VOLTAGE', a + Vector((0, -W * .515, H * .5)), .014, m['orange'], rot_x=math.pi / 2)
    for i, tgt in enumerate(cables_to):
        p0 = a + Vector((L * (.2 - .2 * i), W * .5, H * .55)); tgt = Vector(tgt)
        pts = _bez(p0, p0 + Vector((0, .10, -.01)), tgt + Vector((0, -.05, .02)), tgt, 14)
        part('e2_hv%d' % i, lambda bm, pts=pts: _tube(bm, pts, .0115, 14), m['orange'])
        part('e2_hv_rings%d' % i, lambda bm, pts=pts: [cyl(bm, pts[j] - (pts[j + 1] - pts[j]).normalized() * .002, pts[j] + (pts[j + 1] - pts[j]).normalized() * .002, .0125, 14) for j in range(1, len(pts) - 1)], m['orange'])
        part('e2_hv_conn%d' % i, lambda bm, p0=p0: rbox(bm, p0 - Vector((0, .008, 0)), (.045, .03, .04), .005, 2), mat('e2_hv_c', (.18, .06, .015), 0, .75))

if __name__ == "__main__" or "shoot" in sys.argv:
    clear(); v6_top(air_at=(-.35, 1.95, .80))
    shoot(sys.argv[-1] if sys.argv[-1].endswith('.png') else '/tmp/lib2/v6.png', at=(0, 1.75, .85), eye=(.35, .55, .45))
