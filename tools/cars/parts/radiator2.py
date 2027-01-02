"""Radiators, round 2 (Z up, library space: X across the car, Y forward, Z up). radiator2() stands one radiator with
its core square to Y, centred on at, where a car had a flat slab standing in for it.

  kind 'downflow'   the older car's radiator: soldered brass top and bottom tanks with a seam flange, a black-painted
                    copper core of flat tubes and zig-zag fins, the pressure cap on a filler neck on the top tank,
                    side channels bolted to the core support, a drain cock on the bottom tank
  kind 'crossflow'  the modern one: aluminium core, moulded plastic side tanks with ribs, crimped header strips

  necks             [(point, radius)]: where the car's own hoses end. Each gets a neck out of the nearest tank,
                    bent toward the hose end, with a bead, so the hose has something to push onto."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector

def _sheet2(bm, vs):
    """A thin fin sheet seen from both sides (the game draws front faces only): a second skin, wound the other way."""
    back = [(bm.verts.new(p.co), bm.verts.new(q.co)) for p, q in vs]
    for j in range(len(vs) - 1):
        bm.faces.new((vs[j][0], vs[j + 1][0], vs[j + 1][1], vs[j][1]))
        bm.faces.new((back[j][1], back[j + 1][1], back[j + 1][0], back[j][0]))

def radiator2(at=(0, 0, 0), w=.58, h=.48, d=.045, kind='downflow', necks=(), paint=(.035, .035, .037)):
    a = Vector(at)
    if kind == 'downflow':
        tank_m = mat('rad2_tank', (.045, .044, .042), .4, .55)     # painted brass: black with the edges worn to metal
        core_m = mat('rad2_core', paint, .3, .7); fin_m = mat('rad2_fin', (.06, .058, .055), .3, .75)
        side_m = mat('rad2_side', (.05, .05, .052), .5, .5); brass = mat('rad2_brass', (.55, .43, .20), 1, .35)
        th = .07; core_h = h - 2 * th; core_w = w - .05
    else:
        tank_m = mat('rad2_tank', (.05, .05, .055), 0, .55); core_m = mat('rad2_core', (.60, .61, .62), .9, .45)
        fin_m = mat('rad2_fin', (.48, .49, .50), .8, .6); side_m = mat('rad2_side', (.5, .5, .52), .8, .5)
        brass = mat('rad2_brass', (.08, .08, .085), 0, .5)
        th = .05; core_h = h - .03; core_w = w - 2 * th
    pitch = .0105; ct = min(d, .032)
    def core(bm):
        if kind == 'downflow':                               # vertical flat tubes between the tanks
            n = int(core_w / pitch)
            for i in range(n):
                x = -core_w / 2 + (i + .5) * pitch; box(bm, a + Vector((x, 0, 0)), (.0018, ct, core_h))
        else:
            n = int(core_h / pitch)
            for i in range(n):
                z = -core_h / 2 + (i + .5) * pitch; box(bm, a + Vector((0, 0, z)), (core_w, ct, .0018))
    def fins(bm):                                            # zig-zag fins between the tubes, seen as the fine face
        if kind == 'downflow':
            n = int(core_w / pitch)
            for i in range(n - 1):
                x0 = -core_w / 2 + (i + 1) * pitch; k = int(core_h / .0026); vs = []
                for j in range(k + 1):
                    z = -core_h / 2 + j * core_h / k; xx = x0 + (.0042 if j % 2 else -.0042)
                    vs.append((bm.verts.new(a + Vector((xx, -ct / 2, z))), bm.verts.new(a + Vector((xx, ct / 2, z)))))
                _sheet2(bm, vs)
        else:
            n = int(core_h / pitch)
            for i in range(n - 1):
                z0 = -core_h / 2 + (i + 1) * pitch; k = int(core_w / .0026); vs = []
                for j in range(k + 1):
                    x = -core_w / 2 + j * core_w / k; zz = z0 + (.0042 if j % 2 else -.0042)
                    vs.append((bm.verts.new(a + Vector((x, -ct / 2, zz))), bm.verts.new(a + Vector((x, ct / 2, zz)))))
                _sheet2(bm, vs)
    def tanks(bm):
        if kind == 'downflow':
            for s in (-1, 1):
                zc = s * (core_h / 2 + th / 2)
                rbox(bm, a + Vector((0, 0, zc)), (core_w + .012, d, th), .014, 3)
                box(bm, a + Vector((0, 0, s * core_h / 2 + s * .003)), (core_w + .03, d + .012, .006))   # the soldered seam flange
                for k in range(5):                                                                  # pressed stiffening beads
                    box(bm, a + Vector((-core_w / 2 + (k + .5) * core_w / 5, d / 2 + .001, zc)), (.05, .003, th * .45))
        else:
            for s in (-1, 1):
                xc = s * (core_w / 2 + th / 2)
                rbox(bm, a + Vector((xc, 0, 0)), (th, d + .012, h), .012, 4)
                for k in range(7): box(bm, a + Vector((xc, 0, -h / 2 + .04 + k * (h - .08) / 6)), (th + .008, d + .018, .004))
                box(bm, a + Vector((s * (core_w / 2 + .002), 0, 0)), (.006, d + .016, h - .02))
    def sides(bm):                                           # the side channels bolted to the core support
        for s in (-1, 1):
            box(bm, a + Vector((s * (core_w / 2 + .012), 0, 0)), (.012 if kind == 'downflow' else .006, d + .004, h - .01))
            for z in (-h * .3, h * .3):
                cyl(bm, a + Vector((s * (core_w / 2 + .012), 0, z)) + Vector((s * .006, 0, 0)), a + Vector((s * (core_w / 2 + .03), 0, z)), .006, 6)
    def cap(bm):
        if kind == 'downflow':
            fc = a + Vector((core_w * .22, 0, h / 2 - .01))
            cyl(bm, fc, fc + Vector((0, 0, .035)), .021, 24)                                 # filler neck
            cyl(bm, fc + Vector((0, 0, .035)), fc + Vector((0, 0, .046)), .030, 32)         # the pressure cap
            for k in range(2):                                                               # its two ears
                q = k * math.pi; e = Vector((math.cos(q), math.sin(q), 0)) * .032
                box(bm, fc + Vector((0, 0, .041)) + e, (.012, .012, .008))
            dc = a + Vector((-core_w * .35, d / 2, -h / 2 + .02))                           # drain cock
            cyl(bm, dc, dc + Vector((0, .02, 0)), .006, 8); box(bm, dc + Vector((0, .022, 0)), (.018, .004, .006))
    def neck(bm):
        for p, r in necks:
            p = Vector(p)
            if kind == 'downflow':                           # from the top tank or the bottom one, whichever is nearer
                zt = h / 2 - th / 2 if p.z > a.z else -h / 2 + th / 2
                b0 = Vector((max(-core_w / 2 + .04, min(core_w / 2 - .04, p.x - a.x)), 0, zt)) + a
            else:
                xt = core_w / 2 + th / 2 if p.x > a.x else -core_w / 2 - th / 2
                b0 = Vector((xt, 0, max(-h / 2 + .04, min(h / 2 - .04, p.z - a.z)))) + a
            out = b0 + Vector((0, -math.copysign(1, a.y - p.y) * (d / 2 + .02), 0))           # straight out of the tank
            tip = out + (p - out) * .55
            cyl(bm, b0, out, r - .001, 16); cyl(bm, out, tip, r - .001, 16)
            cyl(bm, tip - (tip - out).normalized() * .006, tip, r + .0025, 16)              # the bead the hose pushes over
    part('rad2_core', core, core_m); part('rad2_fins', fins, fin_m); part('rad2_tanks', tanks, tank_m)
    part('rad2_sides', sides, side_m); part('rad2_neck', neck, tank_m)
    if kind == 'downflow': part('rad2_cap', cap, brass)

if 'shoot' in sys.argv:
    clear()
    radiator2(necks=[((.05, -.2, .25), .02), ((.2, -.2, -.25), .022)])
    shoot(sys.argv[-1], at=(0, 0, 0), eye=(.6, -.9, .45))
