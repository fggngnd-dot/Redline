"""Ignition, Z up. coil_rail(): modern coil-on-plug, one coil per cylinder sitting in its plug well: the moulded coil
head with its connector and locking tab, the boot down into the well, the hold-down bolt, and the loom running along
the rail with a branch and clip to each coil. distributor(): the older engines' distributor (cap with its towers,
rotor housing, vacuum advance can, clamp) and the plug leads in their separators, each running to its plug."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
def tube_path(bm, pts, r, seg=10):
    for a, b in zip(pts, pts[1:]): cyl(bm, a, b, r, seg)
    for q in pts[1:-1]: sphere(bm, q, r)
def bezier(a, b, c, n=8):
    a, b, c = Vector(a), Vector(b), Vector(c)
    return [((1 - t) ** 2) * a + 2 * (1 - t) * t * b + t * t * c for t in (i / n for i in range(n + 1))]
def coil_rail(n=4, pitch=.088, rgb=(.06, .06, .065), conn_rgb=(.12, .12, .13)):
    body = mat('coil_body', rgb, 0, .45); conn = mat('coil_conn', conn_rgb, 0, .55); bolt = mat('coil_bolt', (.55, .56, .57), .9, .35)
    loom = mat('loom', (.03, .03, .032), 0, .8); tab = mat('coil_tab', (.75, .45, .10), 0, .5)
    x0 = -(n - 1) * pitch / 2
    def heads(bm):
        for i in range(n):
            x = x0 + i * pitch
            rbox(bm, (x, 0, .035), (.052, .040, .030), .008, 3)                       # the head
            cyl(bm, (x, 0, .02), (x, 0, -.06), .013, 16)                              # boot into the well
            rbox(bm, (x + .030, -.004, .022), (.018, .022, .014), .003, 2)            # bolt ear
    def connectors(bm):
        for i in range(n):
            x = x0 + i * pitch
            rbox(bm, (x - .006, -.030, .040), (.026, .020, .018), .003, 2)
    def tabs(bm):
        for i in range(n): box(bm, (x0 + i * pitch - .006, -.041, .046), (.012, .003, .006))
    def bolts(bm):
        for i in range(n):
            x = x0 + i * pitch + .030
            cyl(bm, (x, -.004, .029), (x, -.004, .036), .0065, 6); cyl(bm, (x, -.004, .036), (x, -.004, .038), .0085, 16)
    def harness(bm):
        y = -.072
        tube_path(bm, [(x0 - .09, y, .05), (x0 - .03, y, .045), (x0 + (n - 1) * pitch + .03, y, .045)], .007, 12)
        for i in range(n):
            x = x0 + i * pitch - .006
            tube_path(bm, bezier((x - .012, y, .045), (x - .006, -.055, .058), (x, -.040, .048)), .0035, 8)
            rbox(bm, (x - .012, y, .045), (.014, .018, .018), .003, 1)                # the branch clip
    part('coil_heads', heads, body); part('coil_conns', connectors, conn); part('coil_tabs', tabs, tab)
    part('coil_bolts', bolts, bolt); part('coil_loom', harness, loom)
def distributor(plugs, at=(0, 0, 0), lead_rgb=(.05, .05, .055), cap_rgb=(.06, .06, .065)):
    """plugs: the plug positions the leads run to (in the engine's frame)."""
    capm = mat('dist_cap', cap_rgb, 0, .35); body = mat('dist_body', (.58, .58, .56), .7, .5); lead = mat('plug_lead', lead_rgb, 0, .6)
    bootm = mat('plug_boot', (.12, .12, .13), 0, .6); clamp = mat('dist_clamp', (.35, .35, .36), .8, .5)
    a = Vector(at)
    def housing(bm):
        cyl(bm, a + Vector((0, 0, -.09)), a + Vector((0, 0, .0)), .032, 20)
        cyl(bm, a + Vector((0, 0, -.13)), a + Vector((0, 0, -.09)), .018, 16)          # shank down into the block
        cyl(bm, a + Vector((.03, 0, -.03)), a + Vector((.085, 0, -.03)), .028, 20)     # vacuum advance can
        cyl(bm, a + Vector((.085, 0, -.03)), a + Vector((.10, 0, -.03)), .008, 8)
    def cap(bm):
        cyl(bm, a, a + Vector((0, 0, .035)), .046, 28)
        cyl(bm, a + Vector((0, 0, .035)), a + Vector((0, 0, .06)), .013, 16)           # king tower (coil lead)
        for k in range(len(plugs)):
            t = 2 * math.pi * k / len(plugs)
            p = a + Vector((math.cos(t) * .034, math.sin(t) * .034, .03))
            cyl(bm, p, p + Vector((0, 0, .02)), .008, 12)
    def clampf(bm): rbox(bm, a + Vector((-.045, 0, -.07)), (.03, .02, .008), .003, 1)
    def leads(bm):
        for k, pl in enumerate(plugs):
            t = 2 * math.pi * k / len(plugs)
            s = a + Vector((math.cos(t) * .034, math.sin(t) * .034, .052))
            pl = Vector(pl)
            mid = (s + pl) / 2 + Vector((0, 0, .08))
            tube_path(bm, bezier(s, mid, pl + Vector((0, 0, .05))), .0042, 8)
    def boots(bm):
        for pl in plugs:
            pl = Vector(pl); cyl(bm, pl + Vector((0, 0, .05)), pl, .008, 12)
    part('dist_housing', housing, body); part('dist_cap', cap, capm); part('dist_clamp', clampf, clamp)
    part('plug_leads', leads, lead); part('plug_boots', boots, bootm)
if 'shoot' in sys.argv:
    clear(); coil_rail(4)
    distributor([(-.13 + i * .088, .25, .0) for i in range(4)] + [(-.13 + i * .088, .35, .0) for i in range(2)], at=(.2, .34, .04))
    shoot(sys.argv[-1], at=(0, .12, .02), eye=(.35, -.55, .45))
