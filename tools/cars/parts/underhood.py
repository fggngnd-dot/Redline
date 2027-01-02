"""Under-hood ancillaries, Z up. fusebox(): the moulded box with its hinged lid, latch, the lid's fuse-map recess and
the main feed and loom leaving through a grommet. alternator(): the finned aluminium case with its cooling slots,
pulley and fan, the B+ stud and boot, mounted on its bracket. belt(): a ribbed serpentine belt wrapped round the
pulleys given (crank, alternator, water pump, idler, AC...). master_cylinder(): the booster drum with its bolts, the
master cylinder on its face and the translucent reservoir on top with the MIN/MAX moulding and cap.
reservoir(): a coolant or washer bottle with its cap and hose neck."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
def fusebox(at=(0, 0, 0), L=.22, W=.14, H=.09, rgb=(.05, .05, .055)):
    a = Vector(at); b = mat('fbx', rgb, 0, .55); lidm = mat('fbx_lid', tuple(c * 1.3 for c in rgb), 0, .45); red = mat('fbx_feed', (.60, .06, .05), 0, .6)
    loom = mat('loom', (.03, .03, .032), 0, .8)
    def body(bm):
        rbox(bm, a + Vector((0, 0, H * .35)), (L, W, H * .7), .01, 3)
        for s in (-1, 1): rbox(bm, a + Vector((s * (L / 2 + .012), 0, .01)), (.024, .03, .02), .004, 2)   # fixing lugs
    def lid(bm):
        rbox(bm, a + Vector((0, 0, H * .82)), (L + .004, W + .004, H * .3), .014, 4)
        rbox(bm, a + Vector((0, 0, H * .975)), (L * .6, W * .5, .004), .002, 1)          # fuse map recess
        rbox(bm, a + Vector((L / 2 + .004, 0, H * .72)), (.008, .04, .02), .003, 2)       # latch
        for s in (-1, 1): cyl(bm, a + Vector((-L / 2 - .003, s * W * .3, H * .72)), a + Vector((-L / 2 - .003, s * W * .3 + s * .02, H * .72)), .005, 10)   # hinges
    def feed(bm):                                           # the battery feed: out of its stud, down the side, into the bay
        o = a + Vector((L * .3, -W / 2, H * .5)); pts = [o, o + Vector((0, -.025, -.01)), o + Vector((0, -.035, -.05)), o + Vector((0, -.035, -.16))]
        for p0, p1 in zip(pts, pts[1:]): cyl(bm, p0, p1, .009, 12)
        for q in pts[1:-1]: sphere(bm, q, .009)
        box(bm, o + Vector((0, -.004, 0)), (.03, .008, .022))                   # its stud cover
    def harness(bm):                                        # the main loom leaves through a grommet and drops into the bay
        o = a + Vector((-L * .2, -W / 2, H * .3))
        cyl(bm, o, o + Vector((0, -.02, 0)), .02, 16)
        pts = [o + Vector((0, -.02, 0)), o + Vector((0, -.045, -.02)), o + Vector((-.01, -.05, -.07)), o + Vector((-.02, -.05, -.18))]
        for p0, p1 in zip(pts, pts[1:]): cyl(bm, p0, p1, .014, 14)
        for q in pts[1:-1]: sphere(bm, q, .014)
        for q in (pts[2] + Vector((0, 0, -.03)),): cyl(bm, q - Vector((0, 0, .006)), q + Vector((0, 0, .006)), .017, 14)   # a clip on it
    part('fbx_body', body, b); part('fbx_lid', lid, lidm); part('fbx_feed', feed, red); part('fbx_loom', harness, loom)
def alternator(at=(0, 0, 0), r=.065, length=.11, axis=(0, 1, 0)):
    a = Vector(at); d = Vector(axis).normalized(); alu = mat('alt_case', (.62, .62, .60), .8, .45); steel = mat('alt_steel', (.30, .30, .32), .9, .4)
    red = mat('alt_boot', (.60, .06, .05), 0, .6)
    u = d.orthogonal().normalized(); v = d.cross(u)
    def case(bm):
        cyl(bm, a - d * length / 2, a + d * length / 2, r, 32)
        for k in range(24):                                  # cooling slots' ribs round the front cover
            t = 2 * math.pi * k / 24; p = a + d * length * .42 + (u * math.cos(t) + v * math.sin(t)) * r * .92
            box(bm, p, (.004, .004, .004))
        for k in range(3):                                   # through-bolts along the case
            t = 2 * math.pi * k / 3 + .4; p = (u * math.cos(t) + v * math.sin(t)) * (r + .003)
            cyl(bm, a - d * length / 2 + p, a + d * length / 2 + p, .004, 8)
        for s in (-1, 1): rbox(bm, a + u * s * (r + .012), (.02, .03, .03), .004, 2)   # mounting ears
    def pulley(bm):
        cyl(bm, a + d * length / 2, a + d * (length / 2 + .006), r * .95, 32)          # fan
        for k in range(5):
            cyl(bm, a + d * (length / 2 + .006 + k * .005), a + d * (length / 2 + .009 + k * .005), .033 if k % 2 else .030, 28)   # grooved pulley
        cyl(bm, a + d * (length / 2 + .03), a + d * (length / 2 + .04), .012, 6)       # the nut
    def stud(bm):
        p = a - d * length * .35 + v * r; cyl(bm, p, p + v * .02, .009, 12)
    part('alt_case', case, alu); part('alt_pulley', pulley, steel); part('alt_boot', stud, red)
def belt(pulleys, width=.021, axis=(0, 1, 0), ribs=6):
    """pulleys: [(centre, radius)] in wrap order, all in one plane square to axis. A ribbed serpentine belt: the flat
    back outside, the V-ribs on the inside riding in the pulleys' grooves."""
    rub = mat('belt', (.045, .045, .047), 0, .8)
    prof = [(-width / 2, .0042), (width / 2, .0042), (width / 2, .0012)]
    for k in range(ribs, 0, -1):                         # V-ribs on the inner face
        x1 = -width / 2 + k * width / ribs; xm = x1 - width / ribs / 2
        prof += [(x1, .0012), (xm, -.0008)]
    prof += [(-width / 2, .0012)]
    def build(bm):
        sweep(bm, belt_path([(Vector(c), r + .0015) for c, r in pulleys], axis), prof, axis, closed=True)
    part('belt', build, rub)
def master_cylinder(at=(0, 0, 0), booster_r=.13):
    a = Vector(at); blk = mat('booster', (.10, .10, .11), .6, .45); cast = mat('mc_cast', (.50, .50, .50), .8, .55)
    res = mat('mc_res', (.78, .74, .58), 0, .25); cap = mat('mc_cap', (.08, .08, .085), 0, .5); bolt = mat('mc_bolt', (.55, .55, .56), .9, .35)
    def booster(bm):
        cyl(bm, a, a + Vector((0, .09, 0)), booster_r, 48)
        cyl(bm, a + Vector((0, .04, 0)), a + Vector((0, .05, 0)), booster_r + .004, 48)   # the crimped seam
    def mc(bm):
        cyl(bm, a + Vector((0, .09, 0)), a + Vector((0, .24, 0)), .024, 20)
        rbox(bm, a + Vector((0, .10, 0)), (.09, .014, .06), .006, 2)                      # flange
        for s in (-1, 1): cyl(bm, a + Vector((s * .05, .2, -.018)), a + Vector((s * .05, .22, -.05)), .005, 8)   # brake pipes' unions
    def bolts(bm):
        for s in (-1, 1): cyl(bm, a + Vector((s * .036, .10, 0)), a + Vector((s * .036, .112, 0)), .008, 6)
    def reservoir(bm):
        rbox(bm, a + Vector((0, .17, .055)), (.05, .11, .05), .012, 3)
        for k in range(2): box(bm, a + Vector((.0255, .13 + k * .06, .05 + k * .01)), (.001, .02, .002))   # MIN/MAX marks
    def capf(bm): cyl(bm, a + Vector((0, .15, .08)), a + Vector((0, .15, .095)), .02, 24)
    part('booster', booster, blk); part('mc_body', mc, cast); part('mc_bolts', bolts, bolt); part('mc_res', reservoir, res); part('mc_cap', capf, cap)
def reservoir(at=(0, 0, 0), size=(.14, .10, .16), rgb=(.82, .80, .72), cap_rgb=(.75, .50, .08)):
    a = Vector(at); b = mat('res_bottle', rgb, 0, .3); c = mat('res_cap', cap_rgb, 0, .5)
    def bottle(bm):
        rbox(bm, a + Vector((0, 0, size[2] / 2)), size, .025, 4)
        cyl(bm, a + Vector((size[0] * .25, 0, size[2])), a + Vector((size[0] * .25, 0, size[2] + .025)), .018, 20)
        cyl(bm, a + Vector((-size[0] / 2, 0, size[2] * .2)), a + Vector((-size[0] / 2 - .03, 0, size[2] * .2)), .007, 10)
    def capf(bm): cyl(bm, a + Vector((size[0] * .25, 0, size[2] + .025)), a + Vector((size[0] * .25, 0, size[2] + .045)), .024, 24)
    part('res_bottle', bottle, b); part('res_cap', capf, c)
if 'shoot' in sys.argv:
    clear(); fusebox((-.35, 0, 0)); alternator((0, 0, .08)); belt([((0, .075, .08), .032), ((.16, .075, -.05), .05), ((.02, .075, -.18), .075)])
    master_cylinder((.42, -.05, .12)); reservoir((.18, .25, 0))
    shoot(sys.argv[-1], at=(.05, .05, .05), eye=(.55, -.95, .55))
