"""Coil-on-plug ignition, round 2 (Z up, library space = the car's frame turned: see fit.to_lib). cop_row() takes the
plug points of one bank (where the car's stand-in coil boxes sat) and builds, per cylinder: the moulded coil head with
its ribbed top, the connector with its locking tab on the loom side, the hold-down ear with its flanged bolt, and the
rubber boot down into the plug well. The loom runs along the bank in corrugated conduit, held by push clips on the
cam cover, with a short taped branch and plug to each coil; at the end of the bank it drops off toward the firewall.
Styles vary by make and era:

  'jp'  slim round-topped heads, grey connectors, black conduit
  'us'  squat square heads with a cast-in rib and a part number pad, black connectors, the loom in a split-loom
  'de'  long pencil coils under a flat top, blue-grey connector bodies, the loom in a moulded channel with a lid"""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector
import bmesh

def conduit(bm, pts, r, pitch=.006):
    """Corrugated conduit through pts: rings that swell and pinch every half pitch."""
    pts = [Vector(p) for p in pts]; L = [0.0]
    for a, b in zip(pts, pts[1:]): L.append(L[-1] + (b - a).length)
    def at(s):
        for i in range(len(pts) - 1):
            if s <= L[i + 1] or i == len(pts) - 2:
                t = (s - L[i]) / max(L[i + 1] - L[i], 1e-6); return pts[i].lerp(pts[i + 1], min(max(t, 0), 1))
    n = max(2, int(L[-1] / (pitch / 2)))
    q = [at(L[-1] * k / n) for k in range(n + 1)]
    for k, (a, b) in enumerate(zip(q, q[1:])): cyl(bm, a, b, r if k % 2 == 0 else r * .84, 10)

def obox(bm, c, u, w, sx, sy, sz, bev=0.0):
    """A box on the frame (u, w, up) about c, bevelled by bev; its faces turned outward whatever the frame's hand."""
    before = set(bm.faces)
    # (the box is the same either way round: map it on a frame facing +X, +Y, where Blender's bevel comes out right)
    u = Vector(u); w = Vector(w)
    if u.x < -1e-6 or (abs(u.x) <= 1e-6 and u.y < 0): u = -u
    w = Vector((0, 0, 1)).cross(u) if abs(w.z) < .5 else w
    if u.cross(w).z < 0: w = -w
    q = bmesh.ops.create_cube(bm, size=1)['verts']
    for v in q: v.co = c + u * v.co.x * sx + w * v.co.y * sy + Vector((0, 0, v.co.z * sz))
    if bev > 0:
        bmesh.ops.bevel(bm, geom=list({e for v in q for e in v.link_edges}), offset=bev, segments=3, affect='EDGES', profile=.5, clamp_overlap=True)
    fs = [f for f in bm.faces if f not in before]
    o = c if isinstance(c, Vector) else Vector(c)    # (outward: each face's normal points away from the box centre)
    bmesh.ops.recalc_face_normals(bm, faces=fs)
    if sum((f.calc_center_median() - o).dot(f.normal) for f in fs) < 0: bmesh.ops.reverse_faces(bm, faces=fs)

def cop_row(plugs, loom_side, style='jp', drop=None, rgb=None, loom_off=None):
    """plugs: stand-in points (x, y, z) of one bank, in order; loom_side: the unit (x, y) direction the loom lies
    off the bank (toward the intake valley or the firewall); drop: where the loom leaves the engine. loom_off: the
    distance to the car's own engine loom when one already runs along the bank: then the branches go to it (taped
    on) and no second loom is laid."""
    P = [Vector(p) for p in plugs]; side = Vector((loom_side[0], loom_side[1], 0)).normalized()
    along = (P[-1] - P[0]); along.z = 0; along = along.normalized() if along.length > 1e-6 else side.cross(Vector((0, 0, 1)))
    st = dict(jp=dict(head=(.030, .040, .022), r=.004, body=(.055, .055, .06), conn=(.30, .31, .32), loom=.0068),
              us=dict(head=(.044, .044, .028), r=.002, body=(.05, .05, .052), conn=(.06, .06, .065), loom=.0078),
              de=dict(head=(.028, .056, .020), r=.003, body=(.08, .08, .085), conn=(.30, .34, .40), loom=.0085))[style]
    body = mat('cop_body', rgb or st['body'], 0, .42); conn = mat('cop_conn', st['conn'], 0, .55)
    tabm = mat('cop_tab', {'jp': (.34, .31, .26), 'us': (.30, .085, .07), 'de': (.24, .28, .31)}[style], 0, .78)   # (matte locking tabs: bright ones read as lit in the bay)
    boot = mat('cop_boot', (.10, .10, .11), 0, .75); bolt = mat('cop_bolt', (.58, .59, .60), .9, .3)
    loom = mat('cop_loom', (.025, .025, .027), 0, .85); tape = mat('cop_tape', (.04, .04, .045), 0, .35)
    clip = mat('cop_clip', (.10, .10, .11), 0, .6)
    hx, hy, hz = st['head']
    wv = Vector((0, 0, 1)).cross(along)   # (cubes are mapped on a right-handed frame, or they come out inside out)
    # the head's long side lies across the bank (toward the loom)
    def frame(p): return p, along, side
    def heads(bm):
        for p in P:
            c = p + Vector((0, 0, hz / 2 + .004))
            obox(bm, c, along, wv, hx, hy, hz, min(st['r'] + .003, hz * .3, hx * .3))
            # cast-in ribs on top (us), a raised pad (jp), the flat cap's seam (de)
            for k in (-1, 1):
                if style == 'us':
                    rb = c + side * (k * hy * .22) + Vector((0, 0, hz / 2 + .0012)); cyl(bm, rb - along * hx * .38, rb + along * hx * .38, .0016, 6)
                elif style == 'jp' and k == 1:
                    cyl(bm, c + Vector((0, 0, hz / 2 - .002)), c + Vector((0, 0, hz / 2 + .0016)), hx * .36, 20)
                elif style == 'de' and k == 1:
                    cyl(bm, c - side * hy * .5 + Vector((0, 0, hz * .15)), c + side * hy * .5 + Vector((0, 0, hz * .15)), .0015, 6)
            # the ear out to the hold-down bolt
            e = c - side * (hy / 2 + .008) + Vector((0, 0, -hz * .25))
            obox(bm, e, along, wv, .018, .02, .007)
    def boots(bm):
        for p in P:
            cyl(bm, p + Vector((0, 0, .006)), p + Vector((0, 0, -.05)), .011, 16)
            cyl(bm, p + Vector((0, 0, .000)), p + Vector((0, 0, .006)), .0135, 16)   # the boot's lip on the well
    def bolts(bm):
        for p in P:
            e = p + Vector((0, 0, hz / 2 + .004)) - side * (hy / 2 + .012) + Vector((0, 0, -hz * .25))
            cyl(bm, e + Vector((0, 0, .0035)), e + Vector((0, 0, .0075)), .0062, 6)      # hex head
            cyl(bm, e + Vector((0, 0, .0030)), e + Vector((0, 0, .0040)), .0085, 16)     # its flange
    def conns(bm):
        for p in P:
            c = p + Vector((0, 0, hz * .62 + .004)) + side * (hy / 2 + .009)
            obox(bm, c, along, wv, .022, .018, .016, .002)
    def tabs(bm):
        for p in P:
            c = p + Vector((0, 0, hz * .62 + .0135)) + side * (hy / 2 + .010)
            obox(bm, c, along, wv, .010, .012, .003)
    own = loom_off is not None
    off = loom_off if own else hy / 2 + .040; lz = hz * .45 + .004
    line = [P[0] - along * .05 + side * off + Vector((0, 0, lz))] + [p + side * off + Vector((0, 0, lz)) for p in P] + [P[-1] + along * .03 + side * off + Vector((0, 0, lz))]
    if drop is not None:
        d = Vector(drop); e = line[-1]
        line += [e + along * .04 + Vector((0, 0, -.01)), e.lerp(d, .6) + Vector((0, 0, .01)), d]
    def main(bm):
        if not own: conduit(bm, line, st['loom'])
        else: sphere(bm, line[0], .001)
    def branches(bm):
        for p in P:
            a = p + side * off + Vector((0, 0, lz)); b = p + Vector((0, 0, hz * .62 + .004)) + side * (hy / 2 + .018)
            m = a.lerp(b, .5) + Vector((0, 0, .012))
            pts = [a.lerp(m, t) if t < 1 else m for t in (0, .5, 1)] + [m.lerp(b, .5), b]
            for u, v in zip(pts, pts[1:]): cyl(bm, u, v, .0032, 8)
            for u in pts[1:-1]: sphere(bm, u, .0032)
    def tapes(bm):
        for p in P:
            a = p + side * off + Vector((0, 0, lz)); cyl(bm, a - along * .009, a + along * .009, st['loom'] * 1.12, 12)
    def clips(bm):
        for a, b in (zip(P, P[1:]) if not own else ()):
            m = (a + b) / 2 + side * off + Vector((0, 0, lz))
            cyl(bm, m - along * .006, m + along * .006, st['loom'] * 1.35, 12)
            obox(bm, m + Vector((0, 0, -st['loom'] - .008)), along, wv, .010, .010, .016)
        if own: sphere(bm, P[0], .0005)
    part('cop_heads', heads, body); part('cop_boots', boots, boot); part('cop_bolts', bolts, bolt)
    part('cop_conns', conns, conn); part('cop_tabs', tabs, tabm); part('cop_loom', main, loom)
    part('cop_branches', branches, loom); part('cop_tapes', tapes, tape); part('cop_clips', clips, clip)

if 'shoot' in sys.argv:
    clear()
    sty = sys.argv[-2]
    cop_row([(-.13 + i * .09, 0, 0) for i in range(4)], (0, -1), sty, drop=(.30, -.15, -.12))
    shoot(sys.argv[-1], at=(0, -.03, 0), eye=(.18, -.30, .26))
