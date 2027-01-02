"""Small underhood parts that cars had as plain boxes (Z up, library space; each stands on at = the middle of its
foot, L along X, W along Y, H up):

  ecu2        an engine or ignition control unit: a cast aluminium case with cooling fins across its lid, a flange
              with four bolts, a maker's plate, and its connectors with locking levers and the wires out of them
  bottle2     a fluid reservoir: moulded translucent HDPE with rounded edges, the parting seam, MIN and MAX ribs, the
              fluid's shadow inside up to its level, a mounting tab with its bolt, a ribbed screw cap
  valvebody2  a coolant valve / pump manifold (electric cars): moulded glass-filled plastic with a rib grid on its
              top and sides, a bolted seam round its middle, lugs with bolts, a label plate

ports=[(point, radius)] gives each part a spigot with a bead on the face nearest each of the car's own hose ends."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector

def _spigots(bm, a, L, W, H, ports):
    for p, r in ports:
        p = Vector(p); q = p - a - Vector((0, 0, H / 2))
        # the face nearest the hose end: out of it square, then most of the way to the end
        k = max(range(3), key=lambda i: abs(q[i]) / (L, W, H)[i])
        n = Vector((0, 0, 0)); n[k] = math.copysign(1, q[k]); half = (L, W, H)[k] / 2
        b0 = Vector(p); b0[k] = (a + Vector((0, 0, H / 2)))[k] + n[k] * (half - .004)
        for i in range(3):
            if i != k: b0[i] = max((a + Vector((0, 0, H / 2)))[i] - (L, W, H)[i] / 2 + r + .006, min((a + Vector((0, 0, H / 2)))[i] + (L, W, H)[i] / 2 - r - .006, p[i]))
        tip = b0 + n * max(.012, (p - b0).dot(n) * .8)
        cyl(bm, b0, tip, r * .92, 16)
        cyl(bm, tip - n * .006, tip - n * .001, r * .92 + .0025, 16)
        cyl(bm, b0 - n * .002, b0 + n * .004, r * .92 + .006, 16)                        # the moulded boss round it

def ecu2(at=(0, 0, 0), L=.12, W=.11, H=.05, rgb=(.10, .10, .105), plate='IGNITION MODULE', connectors=2, wires_to=(0, -1, 0)):
    a = Vector(at); case = mat('ecu2_case', rgb, .7, .45); plate_m = mat('ecu2_plate', (.55, .56, .57), .9, .4)
    con = mat('ecu2_conn', (.05, .05, .055), 0, .6); lever = mat('ecu2_lever', (.30, .30, .32), 0, .55)
    wire = mat('ecu2_wire', (.03, .03, .03), 0, .65); bolt = mat('ecu2_bolt', (.55, .55, .57), .9, .35)
    fh = .006; body_h = H - .012
    def body(bm):
        rbox(bm, a + Vector((0, 0, .004)), (L + .014, W + .014, .008), .003, 2)               # the mounting flange
        rbox(bm, a + Vector((0, 0, .008 + body_h / 2)), (L, W, body_h), .006, 3)
        n = max(4, int(L / .009))
        for i in range(n):                                                                     # cooling fins across the lid
            x = -L / 2 + .006 + i * (L - .012) / (n - 1)
            box(bm, a + Vector((x, -W * .08, .008 + body_h + fh / 2)), (.0022, W * .70, fh))
    def plate(bm): box(bm, a + Vector((0, W * .36, .008 + body_h + .0006)), (L * .70, W * .16, .0012))
    def bolts(bm):
        for sx in (-1, 1):
            for sy in (-1, 1):
                c = a + Vector((sx * (L / 2 + .0035), sy * (W / 2 + .0035), .008))
                cyl(bm, c, c + Vector((0, 0, .004)), .0045, 6)
    def conns(bm):
        d = Vector(wires_to).normalized(); side = Vector((-d.y, d.x, 0))
        face = a + d * (W / 2 if abs(d.y) > .5 else L / 2) + Vector((0, 0, .008 + body_h * .5))
        for k in range(connectors):
            off = side * ((k - (connectors - 1) / 2) * min(L, W) * .42)
            rbox(bm, face + off + d * .012, (.036 if abs(d.y) > .5 else .02, .02 if abs(d.y) > .5 else .036, .018), .003, 2)
    def levers(bm):
        d = Vector(wires_to).normalized(); side = Vector((-d.y, d.x, 0))
        face = a + d * (W / 2 if abs(d.y) > .5 else L / 2) + Vector((0, 0, .008 + body_h * .5))
        for k in range(connectors):
            off = side * ((k - (connectors - 1) / 2) * min(L, W) * .42)
            box(bm, face + off + d * .013 + Vector((0, 0, .0105)), (.03 if abs(d.y) > .5 else .006, .006 if abs(d.y) > .5 else .03, .003))
    def wires(bm):
        d = Vector(wires_to).normalized(); side = Vector((-d.y, d.x, 0))
        face = a + d * (W / 2 if abs(d.y) > .5 else L / 2) + Vector((0, 0, .008 + body_h * .5))
        for k in range(connectors):
            off = side * ((k - (connectors - 1) / 2) * min(L, W) * .42)
            for j in range(4):
                s0 = face + off + d * .022 + side * ((j - 1.5) * .006)
                pts = [s0, s0 + d * .02, s0 + d * .035 - Vector((0, 0, .012)), s0 + d * .04 - Vector((0, 0, .04))]
                for u, v in zip(pts, pts[1:]): cyl(bm, u, v, .0018, 6)
    part('ecu2_case', body, case); part('ecu2_plate', plate, plate_m); part('ecu2_bolts', bolts, bolt)
    part('ecu2_conn', conns, con); part('ecu2_lever', levers, lever); part('ecu2_wire', wires, wire)

def bottle2(at=(0, 0, 0), L=.13, W=.13, H=.15, rgb=(.86, .85, .80), fluid=(.55, .42, .12), level=.62, cap_at=None, cap_r=.026,
            cap_rgb=(.06, .06, .065), ports=()):
    a = Vector(at); hd = mat('bt2_body', rgb, 0, .35); fl = mat('bt2_fluid', tuple(rgb[i] * .55 + fluid[i] * .45 for i in range(3)), 0, .3)
    cap = mat('bt2_cap', cap_rgb, 0, .55); bolt = mat('bt2_bolt', (.55, .55, .57), .9, .35)
    c = Vector(cap_at) if cap_at else a + Vector((L * .22, 0, H))
    def body(bm):
        # below the level the fluid darkens the translucent wall: a skin just outside it, its rounded top the meniscus
        rbox(bm, a + Vector((0, 0, H * level / 2 - .0005)), (L + .001, W + .001, H * level + .001), .018, 3)
    def upper(bm):
        rbox(bm, a + Vector((0, 0, H / 2)), (L, W, H), .018, 3)
        box(bm, a + Vector((0, 0, H * .5)), (L + .002, .0016, H - .03))                        # the parting seam
        for z, w in ((.30, .022), (.78, .022)):                                                 # MIN and MAX ribs on the front
            box(bm, a + Vector((L / 2 + .0008, -W * .22, H * z)), (.0016, w, .0022))
        box(bm, a + Vector((-L / 2 - .012, 0, H * .72)), (.026, .03, .006))                      # the mounting tab
        cyl(bm, c + Vector((0, 0, -.004)), c + Vector((0, 0, .014)), cap_r * .82, 24)            # the filler neck
        _spigots(bm, a, L, W, H, ports)
    def capf(bm):
        cyl(bm, c + Vector((0, 0, .010)), c + Vector((0, 0, .030)), cap_r, 32)
        for i in range(18):                                                                     # the grip ribs
            q = 2 * math.pi * i / 18; d = Vector((math.cos(q), math.sin(q), 0))
            box(bm, c + d * (cap_r + .0008) + Vector((0, 0, .020)), (.003, .003, .018))
        cyl(bm, c + Vector((0, 0, .030)), c + Vector((0, 0, .033)), cap_r * .75, 32)
    def boltf(bm):
        t = a + Vector((-L / 2 - .016, 0, H * .72 + .003)); cyl(bm, t, t + Vector((0, 0, .006)), .006, 6)
    part('bt2_fluid', body, fl); part('bt2_body', upper, hd); part('bt2_cap', capf, cap); part('bt2_bolt', boltf, bolt)

def valvebody2(at=(0, 0, 0), L=.24, W=.20, H=.08, rgb=(.42, .43, .45), ports=(), label='COOLANT'):
    a = Vector(at); body_m = mat('vb2_body', rgb, 0, .6); rib_m = mat('vb2_rib', tuple(x * .9 for x in rgb), 0, .65)
    bolt = mat('vb2_bolt', (.55, .55, .57), .9, .35); plate = mat('vb2_plate', (.80, .80, .78), 0, .5)
    def body(bm):
        rbox(bm, a + Vector((0, 0, H * .25)), (L, W, H * .5), .008, 3)
        rbox(bm, a + Vector((0, 0, H * .75)), (L - .006, W - .006, H * .5), .010, 3)
        _spigots(bm, a, L, W, H, ports)
    def ribs(bm):
        box(bm, a + Vector((0, 0, H * .5)), (L + .008, W + .008, .006))                         # the bolted seam flange
        for i in range(1, 6): box(bm, a + Vector((-L / 2 + i * L / 6, 0, H + .002)), (.003, W - .03, .004))
        for i in range(1, 4): box(bm, a + Vector((0, -W / 2 + i * W / 4, H + .002)), (L - .03, .003, .004))
        for s in (-1, 1):
            for i in range(1, 6): box(bm, a + Vector((-L / 2 + i * L / 6, s * (W / 2 + .001), H * .25)), (.003, .003, H * .4))
        for sx in (-1, 1):                                                                       # mounting lugs
            box(bm, a + Vector((sx * (L / 2 + .012), W * .3, .004)), (.024, .02, .008))
    def bolts(bm):
        n = 8
        for i in range(n):
            x = -L / 2 + .015 + i * (L - .03) / (n - 1)
            for s in (-1, 1): cyl(bm, a + Vector((x, s * (W / 2 + .002), H * .5 + .003)), a + Vector((x, s * (W / 2 + .002), H * .5 + .008)), .0035, 6)
        for sx in (-1, 1): cyl(bm, a + Vector((sx * (L / 2 + .012), W * .3, .008)), a + Vector((sx * (L / 2 + .012), W * .3, .014)), .005, 6)
    def plt(bm): box(bm, a + Vector((L * .25, -W * .30, H + .0045)), (L * .32, W * .16, .001))
    part('vb2_body', body, body_m); part('vb2_rib', ribs, rib_m); part('vb2_bolt', bolts, bolt); part('vb2_plate', plt, plate)

if 'shoot' in sys.argv:
    clear()
    ecu2(at=(-.2, 0, 0)); bottle2(at=(0, 0, 0), ports=[((.0, -.12, .02), .008)]); valvebody2(at=(.25, 0, 0), ports=[((.25, 0, .16), .011), ((.25, -.16, .03), .011)])
    shoot(sys.argv[-1], at=(0, 0, .05), eye=(.35, -.75, .45))
