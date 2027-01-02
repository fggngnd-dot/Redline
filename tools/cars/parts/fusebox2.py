"""Under-hood fuse and relay boxes, round 2 (Z up, X along the box; the feed side toward -Y). Layouts per make:

  'jp'  Japanese compact: two-tone box, lid with a pull latch at each end and moulded FUSE lettering, a fusible-link
        block beside it with its clear window, the battery feed on a B+ stud under a hinged red cap.
  'us'  American power distribution centre: big rectangular lid with its POWER DISTRIBUTION lettering, side snap
        latches, a raised B+ stud with its nut and a flip cover, the loom leaving in corrugated conduit.
  'de'  German E-box: long low box with a lid held by four quarter-turn screws, a relay block at one end.

Every kind: the main loom leaving through a rubber grommet in split corrugated conduit (the rings modelled), taped
where it branches, held in a push clip; the red feed in its own conduit. Ends are given in box space (feed_to,
loom_to) so the fit tool can route them into the car's own harness."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from battery2 import lettering, tube, bend
from mathutils import Vector

def conduit(bm, pts, r, pitch=.006):
    """Split corrugated conduit along pts: a tube with a ring every pitch."""
    tube(bm, pts, r * .9, 14)
    P = [Vector(p) for p in pts]
    for a, b in zip(P, P[1:]):
        d = b - a; n = max(1, int(d.length / pitch))
        for k in range(n):
            c = a + d * ((k + .5) / n); t = d.normalized()
            cyl(bm, c - t * pitch * .25, c + t * pitch * .25, r, 14)

def fusebox2(kind='jp', L=.20, W=.12, H=.085, rgb=(.05, .05, .055), lid_rgb=None, feed_to=None, loom_to=None, label=None):
    lid_rgb = lid_rgb or tuple(min(1, c * 1.4) for c in rgb)
    body = mat('fb2_body', rgb, 0, .55); lid = mat('fb2_lid', lid_rgb, 0, .45); red = mat('fb2_red', (.27, .042, .036), 0, .62)
    blk = mat('fb2_conduit', (.025, .025, .027), 0, .75); tape = mat('fb2_tape', (.04, .04, .04), 0, .35)
    zinc = mat('fb2_zinc', (.72, .73, .70), .9, .35); clear_ = mat('fb2_window', (.55, .58, .60), 0, .15)
    txt = mat('fb2_text', tuple(min(1, c * 2.2 + .08) for c in lid_rgb), 0, .5); fuse = mat('fb2_fuse', (.52, .40, .12), 0, .55)
    rub = mat('fb2_rubber', (.03, .03, .03), 0, .85)
    obs = []
    lo = kind == 'de'
    if lo: H = min(H, .065)
    def box_(bm):
        rbox(bm, (0, 0, H * .35), (L, W, H * .7), .006, 2)
        for s in (-1, 1): rbox(bm, (s * (L / 2 + .012), W * .2, .008), (.024, .026, .016), .003, 1)    # fixing lugs
        if kind == 'jp': rbox(bm, (L / 2 + .035, -W * .1, H * .3), (.05, W * .6, H * .6), .004, 1)     # fusible-link block
        if lo: rbox(bm, (-L / 2 - .03, 0, H * .45), (.055, W * .8, H * .9), .004, 1)                  # relay block
    def lid_(bm):
        rbox(bm, (0, 0, H * .85), (L + .004, W + .004, H * .3), .010, 3)
        rbox(bm, (0, 0, H + .001), (L * .7, W * .55, .004), .003, 1)                                    # moulded panel
        if kind == 'jp':
            for s in (-1, 1): rbox(bm, (s * (L / 2 + .004), 0, H * .78), (.008, .032, .022), .003, 1)   # pull latches
            rbox(bm, (L / 2 + .035, -W * .1, H * .62), (.052, W * .62, .012), .003, 1)                  # link block cover
        elif kind == 'us':
            for s in (-1, 1): rbox(bm, (s * L * .28, W / 2 + .004, H * .72), (.03, .008, .026), .003, 1)   # snap latches
            for s in (-1, 1): rbox(bm, (s * L * .28, -W / 2 - .004, H * .72), (.03, .008, .026), .003, 1)
        else:
            for sx in (-1, 1):
                for sy in (-1, 1):
                    cyl(bm, (sx * L * .42, sy * W * .36, H + .0), (sx * L * .42, sy * W * .36, H + .006), .007, 16)   # quarter-turn screws
            rbox(bm, (-L / 2 - .03, 0, H * .92), (.057, W * .82, .008), .003, 1)
    def window(bm):
        if kind == 'jp': box(bm, (L / 2 + .035, -W * .1, H * .69), (.04, W * .4, .003))
    def links(bm):
        if kind == 'jp':
            for k in range(3): box(bm, (L / 2 + .035 - .012 + k * .012, -W * .1, H * .66), (.007, W * .3, .006))
    def stud(bm):
        x, y = (L * .3, -W / 2 - .01) if kind != 'jp' else (L / 2 + .035, W * .30)
        rbox(bm, (x, y, H * .5), (.03, .024, H * .35), .003, 1)                                        # stud boss
        cyl(bm, (x, y, H * .67), (x, y, H * .67 + .016), .004, 10)                                      # the stud
        cyl(bm, (x, y, H * .67 + .006), (x, y, H * .67 + .012), .0075, 6)                               # its nut
        cyl(bm, (x, y, H * .67), (x, y, H * .67 + .003), .011, 14)                                      # ring lug under it
    def cap(bm):
        x, y = (L * .3, -W / 2 - .01) if kind != 'jp' else (L / 2 + .035, W * .30)
        rbox(bm, (x + .006, y, H * .67 + .02), (.03, .026, .012), .004, 2)                              # hinged red cap, open
    def grommet(bm):
        cyl(bm, (-L * .2, -W / 2 + .002, H * .3), (-L * .2, -W / 2 - .012, H * .3), .022, 20)
    fx, fy = (L * .3, -W / 2 - .01) if kind != 'jp' else (L / 2 + .035, W * .30)
    def feed(bm):
        a = Vector((fx, fy, H * .67 + .002)); end = Vector(feed_to) if feed_to else a + Vector((.0, -.06, -.16))
        conduit(bm, [tuple(a + Vector((0, -.012, 0)))] + bend(a + Vector((0, -.03, -.01)), a + Vector((0, -.05, -.03)), end, 6), .0085)
    def loom(bm):
        a = Vector((-L * .2, -W / 2 - .012, H * .3)); end = Vector(loom_to) if loom_to else a + Vector((-.03, -.06, -.18))
        pts = bend(a, a + Vector((0, -.05, 0)), end, 8)
        conduit(bm, pts, .016)
        # a branch taped off it halfway, going to the side
        m = Vector(pts[4]); conduit(bm, bend(m, m + Vector((.05, -.01, -.01)), m + Vector((.09, -.02, -.06)), 5), .008)
    def tape_(bm):
        a = Vector((-L * .2, -W / 2 - .012, H * .3)); end = Vector(loom_to) if loom_to else a + Vector((-.03, -.06, -.18))
        pts = bend(a, a + Vector((0, -.05, 0)), end, 8); m = Vector(pts[4])
        sphere(bm, tuple(m), .02)                                                                       # tape wrap at the branch
        c = Vector(pts[6]); rbox(bm, tuple(c + Vector((0, .0, .0))), (.03, .012, .03), .004, 1)       # push clip
    def fuses(bm):                                                                                      # spare fuses in the lid clips
        for k in range(4): box(bm, (-L * .3 + k * .012, W * .32, H + .003), (.008, .0035, .012))
    obs += [part('fb2_box', box_, body), part('fb2_lid', lid_, lid), part('fb2_stud', stud, zinc), part('fb2_cap', cap, red),
            part('fb2_grommet', grommet, rub), part('fb2_feed', feed, red), part('fb2_loom', loom, blk), part('fb2_tape', tape_, tape),
            part('fb2_fuses', fuses, fuse)]
    if kind == 'jp': obs += [part('fb2_window', window, clear_), part('fb2_links', links, fuse)]
    words = label or {'jp': 'FUSE', 'us': 'POWER  DISTRIBUTION', 'de': 'E-BOX'}[kind]
    obs.append(lettering('fb2_txt', words, (0, -W * .06, H + .0035), .016 if kind != 'us' else .0115, txt))
    obs.append(lettering('fb2_txt2', 'SEE OWNER MANUAL FOR FUSE MAP' if kind != 'de' else 'RELAIS  /  SICHERUNGEN', (0, -W * .2, H + .0035), .0055, txt))
    return obs

if 'shoot' in sys.argv:
    clear(); k = os.environ.get('KIND', 'jp')
    fusebox2(k, **({'L': .26, 'W': .16} if k == 'us' else {}))
    shoot(sys.argv[-1], at=(.03, -.03, .05), eye=(.30, -.42, .36))
