"""Air boxes, round 2 (Z up; X along the box, the outlet toward +X, the inlet toward +Y). Kinds, per make/era:

  'panel'   modern injected car: moulded lower shell with mounting feet, a lid with ribs and moulded text, the seam
            flange between the halves, four wire spring clips (bail + latch), the pleated filter's edge at the seam,
            a snorkel to the front, a MAF sensor on the outlet (two screws, a 5-pin plug and its wire), the rubber
            boot with its convolutions and worm-drive clamps at both ends, and a crankcase breather nipple + hose.
  'long'    the same, long and low (German inline six style): six clips, resonator bulge under the shell.
  'round'   older carb / throttle-body car: a round pan with its filter ring showing, a lid on a wing nut, a snorkel.

The MAF wire runs back to `loom_to` in a bend (clipped to the boot) when given."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from battery2 import lettering, tube, bend
from mathutils import Vector

def worm_clamp(bm, c, axis, r):
    """A worm-drive hose clamp round a hose of radius r at c, along axis: the band, its screw housing and the screw."""
    c = Vector(c); d = Vector(axis).normalized()
    cyl(bm, c - d * .006, c + d * .006, r + .0015, 32)
    up = Vector((0, 0, 1)) if abs(d.z) < .9 else Vector((0, 1, 0)); side = d.cross(up).normalized(); top = side.cross(d).normalized()
    h = c + top * (r + .006)
    box(bm, tuple(h), (.014 if abs(d.x) < .5 else .016, .014 if abs(d.y) < .5 else .016, .009))
    cyl(bm, h - side * .012, h + side * .012, .0035, 10)
    cyl(bm, h + side * .012, h + side * .017, .0055, 6)

def spring_clip(bm, x, y, z, s):
    """A wire bail spring clip across the seam at (x, y, z), on side s (+/-Y)."""
    yo = y + s * .006
    box(bm, (x, y + s * .002, z - .02), (.026, .006, .014))                 # lower hook moulding
    for dx in (-.008, .008):
        tube(bm, [(x + dx, yo, z - .018), (x + dx, yo + s * .004, z + .004), (x + dx, yo, z + .022)], .0018, 6)
    tube(bm, [(x - .008, yo, z + .022), (x + .008, yo, z + .022)], .0018, 6)
    rbox(bm, (x, yo + s * .002, z + .004), (.024, .005, .016), .0015, 1)     # pressed-steel latch plate

def airbox2(kind='panel', L=.34, W=.24, H=.16, rgb=(.06, .06, .065), lid_rgb=None, brand='', maf=True, boot_len=.16,
            boot_dir=(1, 0, 0), snorkel=True, loom_to=None, breather=True, duct_at=None, duct_dir=None, duct_r=.035):
    lid_rgb = lid_rgb or tuple(min(1, c * 1.35) for c in rgb)
    pl = mat('ab2_shell', rgb, 0, .6); lidm = mat('ab2_lid', lid_rgb, 0, .45); rub = mat('ab2_rubber', (.03, .03, .03), 0, .8)
    wire = mat('ab2_wire', (.58, .59, .6), .95, .3); filt = mat('ab2_filter', (.86, .80, .60), 0, .9)
    steel = mat('ab2_band', (.74, .75, .76), .95, .28); mafm = mat('ab2_maf', (.07, .07, .075), 0, .5)
    plug = mat('ab2_plug', (.05, .05, .05), 0, .55); loom = mat('ab2_loom', (.02, .02, .02), 0, .7)
    txt = mat('ab2_text', tuple(c * 1.8 for c in lid_rgb), 0, .5); alu = mat('ab2_alu', (.62, .63, .64), .9, .4)
    obs = []
    rnd = kind == 'round'
    seam = H * .55
    if kind == 'long': L, H = L * 1.25, H * .85; seam = H * .55
    # Outlet and the boot, the MAF housing sitting between the box and the boot.
    o0 = Vector((L / 2, 0, H * .50)) if not rnd else Vector((0, 0, H))
    d = Vector(boot_dir).normalized()
    maf_len = .07 if (maf and not rnd and duct_at is None and boot_len > 0) else 0.0
    b0 = o0 + d * (maf_len + .01)
    b1 = b0 + d * boot_len
    def shell(bm):
        if rnd:
            cyl(bm, (0, 0, 0), (0, 0, H * .35), L / 2, 48)
            cyl(bm, (0, 0, H * .35), (0, 0, H * .38), L / 2 + .006, 48)    # rolled rim
            if snorkel:
                cyl(bm, (0, L / 2 - .02, H * .20), (0, L / 2 + .12, H * .20), .036, 24)
                cyl(bm, (0, L / 2 + .12, H * .20), (0, L / 2 + .13, H * .20), .044, 24)
            return
        rbox(bm, (0, 0, seam * .5), (L, W, seam), .02, 4)
        rbox(bm, (0, 0, seam - .004), (L + .012, W + .012, .008), .002, 1)   # lower flange
        for sx in (-1, 1):
            rbox(bm, (sx * L * .32, -W * .5 - .012, .016), (.034, .03, .02), .003, 1)   # mounting feet
            cyl(bm, (sx * L * .32, -W * .5 - .016, .0), (sx * L * .32, -W * .5 - .016, .028), .008, 14)   # rubber grommet
        if kind == 'long': rbox(bm, (-L * .15, 0, -.03), (L * .45, W * .6, .06), .025, 3)   # resonator
        if snorkel:
            p = [(0, W * .5, seam * .55), (0, W * .5 + .05, seam * .55), (-.01, W * .5 + .11, seam * .62)]
            for a, b in zip(p, p[1:]): cyl(bm, a, b, .04, 28)
            sphere(bm, p[1], .04)
            rbox(bm, (-.01, W * .5 + .125, seam * .62), (.13, .018, .085), .008, 2)    # flared mouth
        if breather: cyl(bm, (-L * .2, -W * .5, seam * .6), (-L * .2, -W * .5 - .025, seam * .6), .008, 14)
    def lid(bm):
        if rnd:
            cyl(bm, (0, 0, H * .62), (0, 0, H * .66), L / 2 + .008, 48)
            res = bmesh.ops.create_cone(bm, cap_ends=True, segments=48, radius1=L / 2 + .008, radius2=L * .38, depth=.03)
            bmesh.ops.translate(bm, vec=Vector((0, 0, H * .68)), verts=res['verts'])
            cyl(bm, (0, 0, H * .70), (0, 0, H * .72), .03, 24)
            return
        rbox(bm, (0, 0, seam + (H - seam) * .5), (L + .004, W + .004, H - seam), .022, 4)
        rbox(bm, (0, 0, seam + .004), (L + .012, W + .012, .008), .002, 1)   # upper flange
        for i in range(7 if kind == 'panel' else 10):
            x = -L * .42 + i * (L * .84) / (6 if kind == 'panel' else 9)
            rbox(bm, (x, W * .12, H + .002), (.006, W * .55, .008), .002, 1)       # stiffening ribs
        rbox(bm, (0, -W * .30, H + .002), (L * .55, W * .16, .006), .003, 1)      # text panel
        if maf_len == 0.0:
            cyl(bm, o0 - d * .02, o0 + d * .012, .038, 28)                           # outlet neck
    def filter_(bm):
        if rnd:
            for i in range(120):
                a = i / 120 * math.tau
                box(bm, (math.cos(a) * (L / 2 - .004), math.sin(a) * (L / 2 - .004), H * .50), (.004, .004, H * .22))
            return
        for i in range(56): box(bm, (-L / 2 + .006 + i * (L - .012) / 55, 0, seam + .0), (.0032, W - .006, .006))
    def clips(bm):
        if rnd: return
        n = 2 if kind == 'panel' else 3
        for k in range(n):
            x = -L * .33 + k * (L * .66) / max(1, n - 1)
            for s in (-1, 1): spring_clip(bm, x, s * (W / 2 + .006), seam, s)
    def wing(bm):
        if not rnd: return
        cyl(bm, (0, 0, H * .72), (0, 0, H * .78), .012, 16)
        for s in (-1, 1): rbox(bm, (s * .018, 0, H * .78), (.024, .006, .02), .004, 2)
    def maf_(bm):
        if not maf_len: return
        cyl(bm, o0, o0 + d * maf_len, .036, 28)
        cyl(bm, o0, o0 + d * .008, .042, 28); cyl(bm, o0 + d * (maf_len - .008), o0 + d * maf_len, .042, 28)
        top = o0 + d * (maf_len / 2) + Vector((0, 0, .04))
        rbox(bm, tuple(top), (.042, .028, .014), .003, 1)                         # sensor body on top
        for sx in (-1, 1): cyl(bm, tuple(top + Vector((sx * .016, 0, .004))), tuple(top + Vector((sx * .016, 0, .009))), .003, 8)   # its 2 screws
    def plug_(bm):
        if not maf_len: return
        top = o0 + d * (maf_len / 2) + Vector((0, .022, .04))
        rbox(bm, tuple(top), (.022, .02, .016), .002, 1)                           # 5-pin plug
        box(bm, tuple(top + Vector((0, 0, .009))), (.008, .016, .003))            # its lock tab
    def wire_(bm):
        if not maf_len: return
        a = o0 + d * (maf_len / 2) + Vector((0, .035, .04))
        end = Vector(loom_to) if loom_to else a + Vector((-.05, .09, -.05))
        tube(bm, bend(a, a + Vector((0, .04, .0)), end, 8), .0045, 10)
    def boot(bm):
        if rnd:
            cyl(bm, (0, 0, H * .35), (0, 0, H * .62), L / 2 - .01, 48)         # (inside the filter ring: the throttle neck under)
            return
        n = 7
        for i in range(n):
            p = b0.lerp(b1, (i + .5) / n)
            cyl(bm, p - d * .0065, p + d * .0065, .046 if i % 2 == 0 else .039, 28)
        cyl(bm, b0, b1, .039, 28)
        cyl(bm, b0 - d * .012, b0 + d * .012, .040, 28); cyl(bm, b1 - d * .012, b1 + d * .012, .040, 28)
    def clamps_(bm):
        if rnd: return
        worm_clamp(bm, b0 + d * .002, d, .040); worm_clamp(bm, b1 - d * .002, d, .040)
    def hose(bm):
        if not breather or rnd: return
        a = Vector((-L * .2, -W * .5 - .025, seam * .6))
        tube(bm, bend(a, a + Vector((0, -.04, .0)), a + Vector((.06, -.09, .05)), 8), .0085, 12)
    def duct_fit(bm):
        # The car's own intake duct comes into the box here: a collar on the box, the hose's worm-drive clamp round it,
        # and a plug-in MAF sensor in the collar with its plug and wire.
        c = Vector(duct_at); dd = Vector(duct_dir or (0, 0, 1)).normalized()
        cyl(bm, c - dd * .02, c + dd * .005, duct_r + .004, 28)
        worm_clamp(bm, c + dd * .012, dd, duct_r + .003)
    def duct_maf(bm):
        c = Vector(duct_at); dd = Vector(duct_dir or (0, 0, 1)).normalized()
        up = Vector((0, 0, 1)) if abs(dd.z) < .9 else Vector((0, 1, 0)); side = dd.cross(up).normalized(); top = side.cross(dd).normalized()
        if top.z < 0: top = -top
        b = c - dd * .008 + top * (duct_r + .012)
        rbox(bm, tuple(b), (.03, .03, .022), .003, 1)
        for k in (-1, 1): cyl(bm, tuple(b + side * k * .018), tuple(b + side * k * .018 + top * .012), .0028, 8)
    def duct_plug(bm):
        c = Vector(duct_at); dd = Vector(duct_dir or (0, 0, 1)).normalized()
        up = Vector((0, 0, 1)) if abs(dd.z) < .9 else Vector((0, 1, 0)); side = dd.cross(up).normalized(); top = side.cross(dd).normalized()
        if top.z < 0: top = -top
        b = c - dd * .008 + top * (duct_r + .028)
        rbox(bm, tuple(b), (.022, .018, .016), .002, 1); box(bm, tuple(b + top * .009), (.008, .014, .003))
    def duct_wire(bm):
        c = Vector(duct_at); dd = Vector(duct_dir or (0, 0, 1)).normalized()
        up = Vector((0, 0, 1)) if abs(dd.z) < .9 else Vector((0, 1, 0)); side = dd.cross(up).normalized(); top = side.cross(dd).normalized()
        if top.z < 0: top = -top
        a = c - dd * .008 + top * (duct_r + .036)
        # over the lid to its nearest long edge, down the side past the seam, into a clip on the lower shell
        sy = 1.0 if a.y >= 0 else -1.0; ey = sy * (W / 2 + .012)
        p1 = Vector((a.x, ey * .8, H + .012)); p2 = Vector((a.x + .01, ey, H * .85)); p3 = Vector((a.x + .02, ey, seam - .03))
        if loom_to: p3 = Vector(loom_to)
        tube(bm, bend(a, (a + p1) / 2 + Vector((0, 0, .015)), p1, 6) + bend(p1, Vector((a.x, ey, H + .008)), p2, 4)[1:] + [tuple(p3)], .0042, 10)
        rbox(bm, (p3.x, ey - sy * .003, p3.z + .012), (.012, .006, .014), .002, 1)   # the clip
    if duct_at is not None:
        obs += [part('ab2_maf', duct_maf, mafm), part('ab2_plug', duct_plug, plug), part('ab2_wire', duct_wire, loom)]
        boot_len = 0
    obs += [part('ab2_shell', shell, pl), part('ab2_lid', lid, lidm), part('ab2_filter', filter_, filt), part('ab2_clips', clips, wire),
            ]
    if boot_len > 0: obs += [part('ab2_boot', boot, rub), part('ab2_clamps', clamps_, steel)]
    if rnd: obs.append(part('ab2_wing', wing, alu))
    if maf_len: obs += [part('ab2_maf', maf_, mafm), part('ab2_plug', plug_, plug), part('ab2_wire', wire_, loom)]
    if breather and not rnd: obs.append(part('ab2_hose', hose, rub))
    if not rnd:
        obs.append(lettering('ab2_txt', brand or 'AIR CLEANER', (0, -W * .30 + .006, H + .0055), .014, txt))
        obs.append(lettering('ab2_arrow', '>>  AIR FLOW  >>', (0, -W * .30 - .022, H + .0055), .0075, txt))
    return obs

if 'shoot' in sys.argv:
    clear(); k = os.environ.get('KIND', 'panel')
    airbox2(k, brand={'panel': 'TOYOYO  1.8', 'long': 'BMV  M-SIX', 'round': ''}[k])
    shoot(sys.argv[-1], at=(.08, .02, .08), eye=(.42, -.62, .42))
