"""An air box (modern injected engine), Z up: the moulded lower shell with its mounting feet and grommets, the lid
with stiffening ribs, four spring clips round the seam, the pleated panel filter seen at the seam, the snorkel
inlet to the front, and the rubber outlet bellows (accordion ribs) with its worm-drive clamp to the throttle body."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
def airbox(L=.34, W=.24, H=.15, rgb=(.055, .055, .06), outlet=(.24, -.02, .09), out_dir=(1, 0, 0), bellows=True, snorkel=True):
    bellows_on = bellows
    pl = mat('abx_plastic', rgb, 0, .6); lidm = mat('abx_lid', tuple(c * 1.15 for c in rgb), 0, .5); rub = mat('abx_rubber', (.035, .035, .035), 0, .85)
    clipm = mat('abx_clip', (.55, .56, .57), .9, .4); filt = mat('abx_filter', (.85, .80, .62), 0, .9); steel = mat('abx_clamp', (.70, .71, .72), .9, .35)
    def shell(bm):
        rbox(bm, (0, 0, H * .32), (L, W, H * .64), .018, 4)
        for s in (-1, 1): box(bm, (s * L * .30, -W * .52, .012), (.03, .03, .024))          # mounting feet
        if snorkel:
            cyl(bm, (0, W * .5, H * .25), (0, W * .5 + .09, H * .25), .038, 24)              # snorkel inlet
            box(bm, (0, W * .5 + .09, H * .25), (.11, .012, .07))                              # its flared mouth
        else: cyl(bm, (0, W * .5 - .01, H * .25), (0, W * .5 + .012, H * .25), .042, 24)   # inlet neck for the car's own duct
    def lid(bm):
        rbox(bm, (0, 0, H * .80), (L + .006, W + .006, H * .34), .03, 5)
        for i in range(9): box(bm, (-L * .40 + i * L * .10, 0, H * .975), (.005, W * .80, .008))   # ribs
        rbox(bm, (0, -W * .30, H * .985), (L * .55, W * .14, .006), .003, 1)                     # the moulded maker plate
        box(bm, (0, 0, H * .64), (L + .014, W + .014, .008))                                    # the seam flange
    def filter_(bm):
        for i in range(44): box(bm, (-L / 2 + .006 + i * (L - .012) / 43, 0, H * .64 - .009), (.0035, W - .01, .010))
    def clips(bm):
        for x, y in ((-L * .28, -1), (L * .28, -1), (-L * .28, 1), (L * .28, 1)):
            box(bm, (x, y * (W / 2 + .010), H * .64), (.022, .004, .06)); box(bm, (x, y * (W / 2 + .014), H * .67), (.018, .006, .008))
    def bellows(bm):
        o = Vector(outlet); d = Vector(out_dir).normalized()
        base = Vector((L / 2, 0, H * .55))
        cyl(bm, base, base + d * .02, .036, 24)
        for i in range(8):                                                                 # accordion convolutions
            p = base.lerp(o, (i + .5) / 8)
            cyl(bm, p - d * .006, p + d * .006, .041 if i % 2 else .035, 24)
        cyl(bm, base, o, .034, 24)
    def clamp(bm):
        o = Vector(outlet); d = Vector(out_dir).normalized()
        cyl(bm, o - d * .02, o - d * .008, .038, 28); box(bm, o - d * .014 + Vector((0, 0, .04)), (.012, .02, .012))
    part('abx_shell', shell, pl); part('abx_lid', lid, lidm); part('abx_filter', filter_, filt); part('abx_clips', clips, clipm)
    if bellows_on: part('abx_bellows', bellows, rub); part('abx_clamp', clamp, steel)
if 'shoot' in sys.argv:
    clear(); airbox(); shoot(sys.argv[-1], at=(.04, 0, .08), eye=(.45, -.62, .40))
