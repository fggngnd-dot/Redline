"""Round air cleaner for a carburettor (Z up, library space): the older car's open-element cleaner sitting on the
carb's throat. aircleaner2(at, r, H, neck_drop, snorkel_dir):

  at           the middle of the pan's floor
  r            the pan's outer radius
  H            pan floor to the top of the lid
  neck_drop    how far below the pan the throat adaptor goes down to the carburettor
  snorkel_dir  the way the intake snorkel points (a unit vector in X, Y), or None

Pan: pressed steel with a rolled rim, the raised dish in the middle and the throat neck; element: a pleated paper
ring between rubber-lipped end seals; lid: dished steel with two pressed stiffening rings and a raised centre, the
wing nut on its stud with a sealing washer; snorkel: a flattened tube with a crimped mouth."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
from mathutils import Vector
from pulleys2 import lathe

def aircleaner2(at=(0, 0, 0), r=.13, H=.09, neck_drop=.16, snorkel_dir=(0, 1), lid_rgb=(.04, .04, .045), pan_rgb=(.045, .045, .05),
                label=None):
    a = Vector(at); X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))
    pan_m = mat('ac2_pan', pan_rgb, .5, .45); lid_m = mat('ac2_lid', lid_rgb, .5, .35)
    paper = mat('ac2_paper', (.62, .52, .30), 0, .9); seal = mat('ac2_seal', (.03, .03, .03), 0, .8)
    nut = mat('ac2_nut', (.55, .55, .57), .9, .35)
    re = r - .012; ri = r - .042; eh = H - .022            # element outer/inner radius and height
    def pan(bm):
        lathe(bm, a, Z, X, Y, [(.045, -neck_drop), (.05, -neck_drop), (.05, -.012), (.07, -.004), (ri - .01, .004),
                               (ri - .004, 0), (r - .003, 0), (r, .002), (r, .016), (r + .004, .018), (r + .004, .022), (r - .002, .022),
                               (r - .002, .004), (ri - .01, .008), (.055, .03), (.04, .03)], 48)
    def element(bm):
        n = 72                                                  # the pleats: a zig-zag ring in plan
        top, bot = [], []
        for i in range(2 * n):
            q = 2 * math.pi * i / (2 * n); rr = re if i % 2 == 0 else ri + .004
            d = X * math.cos(q) + Y * math.sin(q)
            bot.append(bm.verts.new(a + d * rr + Z * .008)); top.append(bm.verts.new(a + d * rr + Z * (eh - .004)))
        for i in range(2 * n):
            j = (i + 1) % (2 * n); bm.faces.new((bot[i], bot[j], top[j], top[i]))
    def seals(bm):
        for z0, z1 in ((.004, .010), (eh - .006, eh)):
            lathe(bm, a, Z, X, Y, [(ri, z0), (re + .002, z0), (re + .002, z1), (ri, z1)], 48, True)
    def lid(bm):
        z0 = eh
        lathe(bm, a, Z, X, Y, [(r + .006, z0 - .006), (r + .006, z0), (r - .004, z0 + .004), (r * .80, z0 + .008), (r * .78, z0 + .0115),
                               (r * .74, z0 + .0115), (r * .72, z0 + .010), (r * .52, z0 + .013), (r * .50, z0 + .0165), (r * .46, z0 + .0165),
                               (r * .44, z0 + .015), (.03, z0 + .02), (.03, z0 + .026), (.006, z0 + .026)], 48)
    def wing(bm):
        z = eh + .026
        cyl(bm, a + Z * (z - .002), a + Z * (z + .003), .018, 24)                       # sealing washer
        cyl(bm, a + Z * (z + .003), a + Z * (z + .014), .008, 12)                       # the nut's barrel
        for s in (-1, 1):                                                                 # its two wings
            box(bm, a + X * s * .016 + Z * (z + .012), (.02, .004, .014))
        cyl(bm, a + Z * (z + .012), a + Z * (z + .02), .0025, 8)                        # the stud's end
    def snorkel(bm):
        if not snorkel_dir: return
        d = Vector((snorkel_dir[0], snorkel_dir[1], 0)).normalized(); side = d.cross(Z)
        z = .012 + eh * .35; p0 = a + d * (r - .01) + Z * z; p1 = a + d * (r + .11) + Z * z
        w, h = .034, .022; k = 10; rings = []
        for t in range(k + 1):
            c = p0 + (p1 - p0) * (t / k); rr = []
            for i in range(16):
                q = 2 * math.pi * i / 16; rr.append(bm.verts.new(c + side * math.cos(q) * w + Z * math.sin(q) * h))
            rings.append(rr)
        for t in range(k):
            for i in range(16): bm.faces.new((rings[t][i], rings[t + 1][i], rings[t + 1][(i + 1) % 16], rings[t][(i + 1) % 16]))
        for t0, t1, g in ((0, .006, .004),):                    # the rolled lip round the mouth
            lip = []
            for c, gg in ((p1 - d * .006, 0), (p1, g), (p1 + d * .003, g), (p1 + d * .003, 0)):
                lip.append([bm.verts.new(c + side * math.cos(2 * math.pi * i / 16) * (w + gg) + Z * math.sin(2 * math.pi * i / 16) * (h + gg)) for i in range(16)])
            for t in range(3):
                for i in range(16): bm.faces.new((lip[t][i], lip[t + 1][i], lip[t + 1][(i + 1) % 16], lip[t][(i + 1) % 16]))
    part('ac2_pan', pan, pan_m); part('ac2_element', element, paper); part('ac2_seals', seals, seal)
    part('ac2_lid', lid, lid_m); part('ac2_wing', wing, nut); part('ac2_snorkel', snorkel, pan_m)

if 'shoot' in sys.argv:
    clear()
    aircleaner2()
    shoot(sys.argv[-1], at=(0, 0, .03), eye=(.35, -.40, .30))
