"""A lead-acid car battery (group 24/35 size by default), built Z up: polypropylene case with the moulded ribs down its
sides and the carry-handle lugs, a lid with its six cell caps under a vent strip, the two posts (positive bigger,
red boot), cable clamps with their bolts, the cables leaving in a bend, the hold-down frame and its two J-bolts."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
def battery(L=.26, W=.173, H=.225, case_rgb=(.05, .05, .055), label_rgb=(.75, .12, .10), era='modern'):
    case = mat('bat_case', case_rgb, 0, .55); lid = mat('bat_lid', tuple(c * 1.4 for c in case_rgb), 0, .5)
    lead = mat('lead', (.42, .42, .44), .8, .5); red = mat('boot_red', (.70, .06, .05), 0, .6); cab = mat('cable', (.03, .03, .03), 0, .7)
    steel = mat('steel_black', (.08, .08, .09), .6, .5); lab = mat('bat_label', label_rgb, 0, .45)
    def body(bm):
        n0 = len(bm.verts); box(bm, (0, 0, H / 2 - .01), (L, W, H - .02)); bm.verts.ensure_lookup_table()
        bmesh.ops.bevel(bm, geom=[e for e in bm.edges if e.verts[0].index >= n0], offset=.006, segments=3, affect='EDGES')
        for i in range(9):                                   # vertical moulded ribs on the long sides
            x = -L / 2 + .02 + i * (L - .04) / 8
            for s in (-1, 1): box(bm, (x, s * (W / 2 + .002), H * .42), (.006, .004, H * .62))
        for s in (-1, 1): box(bm, (s * (L / 2 + .006), 0, H * .80), (.012, W * .55, .018))   # handle lugs
    def top(bm):
        n0 = len(bm.verts); box(bm, (0, 0, H - .005), (L - .004, W - .004, .014)); bm.verts.ensure_lookup_table()
        bmesh.ops.bevel(bm, geom=[e for e in bm.edges if e.verts[0].index >= n0], offset=.004, segments=2, affect='EDGES')
        box(bm, (0, .012, H + .004), (L * .78, .034, .006))    # vent strip over the cell caps
        for i in range(6): cyl(bm, (-L * .34 + i * L * .136, -.035, H), (-L * .34 + i * L * .136, -.035, H + .006), .011, 14)
    def label(bm): box(bm, (0, -(W / 2 + .0048), H * .55), (L * .62, .0012, H * .36))   # (over the ribs)
    def posts(bm):
        for s, r in ((-1, .0095), (1, .0085)):
            cyl(bm, (s * L * .38, W * .28, H), (s * L * .38, W * .28, H + .022), r, 20)
    def clamps(bm):
        for s in (-1, 1):
            x, y = s * L * .38, W * .28
            cyl(bm, (x, y, H + .006), (x, y, H + .02), .016, 20)                 # ring round the post
            box(bm, (x + s * .022, y, H + .013), (.028, .014, .012))               # clamp ear
            cyl(bm, (x + s * .022, y - .012, H + .013), (x + s * .022, y + .012, H + .013), .004, 8)   # its bolt
            cyl(bm, (x + s * .022, y + .012, H + .013), (x + s * .022, y + .018, H + .013), .0065, 6)  # the nut
    def boot(bm):
        x, y = -L * .38, W * .28
        cyl(bm, (x, y, H + .02), (x, y, H + .034), .019, 20)
    def cables(bm):
        for s in (-1, 1):
            x, y = s * L * .38 + s * .036, W * .28
            pts = [(x, y, H + .013), (x + s * .03, y, H + .02), (x + s * .06, y + .02, H + .01), (x + s * .08, y + .06, H - .04)]
            for a, b in zip(pts, pts[1:]): cyl(bm, a, b, .0075, 12)
    def holddown(bm):
        box(bm, (0, W * .05, H + .012), (.03, W + .04, .006))                      # strap across the lid
        for s in (-1, 1):
            cyl(bm, (0, s * (W / 2 + .018), H + .012), (0, s * (W / 2 + .018), .0), .0045, 8)   # J-bolts down to the tray
            cyl(bm, (0, s * (W / 2 + .018), H + .016), (0, s * (W / 2 + .018), H + .024), .0075, 6)
        box(bm, (0, 0, -.006), (L + .03, W + .05, .012))                            # the tray
    part('bat_case', body, case); part('bat_lid', top, lid); part('bat_label', label, lab); part('bat_posts', posts, lead)
    part('bat_clamps', clamps, lead); part('bat_boot', boot, red); part('bat_cables', cables, cab); part('bat_hold', holddown, steel)
if __name__ == '__main__' or 'shoot' in sys.argv:
    clear(); battery(); shoot(sys.argv[-1], at=(0, 0, .12), eye=(.42, -.55, .38))
