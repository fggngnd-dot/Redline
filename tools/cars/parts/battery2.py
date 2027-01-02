"""Car batteries, round 2 (Z up, X along the battery, Y across, posts toward +Y). Three kinds, picked per make/era:

  'agm'      flat moulded lid, centre vent, fold-down carry handle in its recess, raised maker plate with lettering
  'flooded'  two removable vent-cap strips of three caps, green charge eye, side carry handle lugs, rib-moulded case
  'euro'     low box (H6/H7 style) with the posts sunk in corner wells under hinged covers, lid handle, lettering

Every kind gets real terminals: a tapered lead post, a clamp with its pinch bolt and nut, a crimped cable lug and
the cable leaving in a bend; the + side under a red boot. Hold-down: a steel strap over the lid on two J-bolts
hooked into the tray (nuts and washers), or a foot clamp wedge on the base ledge (euro). Lettering is real geometry
(Blender text turned to mesh, raised 0.6 mm) so it reads in the bay without a texture."""
import os, sys, math
sys.path.insert(0, os.path.dirname(os.path.abspath(globals().get("__file__", "/tmp/b5wt/tools/cars/parts/x"))))
from common import *
import bpy, bmesh
from mathutils import Vector, Matrix

def lettering(name, text, at, size, m, rot_x=0.0, rot_z=0.0, depth=.0006, align='CENTER'):
    """Raised lettering: a Blender text object turned into a mesh."""
    cu = bpy.data.curves.new(name, 'FONT'); cu.body = text; cu.size = size; cu.extrude = depth / 2
    cu.align_x = align; cu.align_y = 'CENTER'
    ob = bpy.data.objects.new(name, cu); bpy.context.scene.collection.objects.link(ob)
    ob.location = at; ob.rotation_euler = (rot_x, 0, rot_z)
    dg = bpy.context.evaluated_depsgraph_get(); me = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
    bpy.data.objects.remove(ob); out = bpy.data.objects.new(name, me)
    # (the placing baked into the mesh itself: the fit tool reads vertex positions, not object transforms)
    me.transform(Matrix.LocRotScale(Vector(at), Matrix.Rotation(rot_x, 4, 'X').to_quaternion() @ Matrix.Rotation(rot_z, 4, 'Z').to_quaternion(), None))
    me.materials.append(m); bpy.context.scene.collection.objects.link(out)
    for p in me.polygons: p.use_smooth = False
    return out

def tube(bm, pts, r, seg=12):
    """A round cable or hose through pts, with smooth joints."""
    for a, b in zip(pts, pts[1:]): cyl(bm, a, b, r, seg)
    for q in pts[1:-1]: sphere(bm, q, r)

def bend(a, b, c, n=6):
    """A quadratic bend from a to c pulled toward b (cable runs)."""
    a, b, c = Vector(a), Vector(b), Vector(c)
    return [tuple(a * (1 - t) ** 2 + b * 2 * t * (1 - t) + c * t * t) for t in (i / n for i in range(n + 1))]

def battery2(kind='agm', L=.278, W=.175, H=.19, case_rgb=(.06, .06, .065), lid_rgb=None, brand='IRONCELL',
             spec='12V  70Ah  760 CCA', accent=(.85, .55, .08), pos_lead=None, neg_lead=None, holddown='strap', pos_cable=True):
    lid_rgb = lid_rgb or tuple(min(1, c * 1.5) for c in case_rgb)
    case = mat('b2_case', case_rgb, 0, .55); lid = mat('b2_lid', lid_rgb, 0, .45)
    lead = mat('b2_lead', (.55, .55, .57), .85, .45); tin = mat('b2_tin', (.78, .76, .70), .9, .35)
    red = mat('b2_boot', (.40, .055, .045), 0, .62); blk = mat('b2_boot_blk', (.03, .03, .03), 0, .6)
    cab = mat('b2_cable', (.025, .025, .025), 0, .65); cabr = mat('b2_cable_red', (.32, .045, .036), 0, .58)
    steel = mat('b2_steel', (.10, .10, .11), .7, .45); zinc = mat('b2_zinc', (.70, .72, .70), .9, .35)
    txt = mat('b2_letters', (.92, .92, .90), 0, .4); acc = mat('b2_accent', accent, 0, .4)
    eye_m = mat('b2_eye', (.05, .55, .12), 0, .1)
    low = kind == 'euro'
    post_y = W * .5 - (.03 if not low else .024); post_x = L * .5 - (.045 if not low else .035)
    top = H                                                                  # lid top
    post_base = top - (.018 if low else 0.0)                                 # euro posts sit in wells
    def case_(bm):
        rbox(bm, (0, 0, H * .47), (L, W, H * .94), .005, 2)
        if kind == 'flooded':
            for i in range(11):
                x = -L / 2 + .016 + i * (L - .032) / 10
                if abs(x) < L * .36: continue                              # (smooth panel for the label on the front side)
                for s in (-1, 1): rbox(bm, (x, s * (W / 2 + .0015), H * .45), (.007, .003, H * .70), .0012, 1)
            for s in (-1, 1): rbox(bm, (s * (L / 2 + .007), 0, H * .84), (.014, W * .5, .016), .003, 1)   # handle lugs
        if low:
            for s in (-1, 1): box(bm, (0, s * (W / 2 + .006), .008), (L * .96, .012, .016))            # foot ledge
        box(bm, (0, 0, H * .94 + .002), (L + .002, W + .002, .004))                                      # lid weld seam
    def lid_(bm):
        rbox(bm, (0, 0, H * .97), (L - .002, W - .002, H * .06), .004, 2)
        if kind == 'agm':
            rbox(bm, (L * .08, -.01, top + .001), (L * .50, W * .34, .004), .006, 2)        # raised maker plate
            box(bm, (L * .08, -W * .40, top - .002), (L * .50, .022, .006))                 # handle recess floor
            cyl(bm, (-L * .36, -W * .30, top), (-L * .36, -W * .30, top + .004), .007, 16)          # vent
        elif kind == 'flooded':
            for s in (-1, 1):                                                         # two 3-cap strips
                rbox(bm, (s * L * .2, -W * .08, top + .004), (L * .34, .04, .008), .003, 1)
                for i in range(3):
                    cx = s * L * .2 + (i - 1) * L * .105
                    cyl(bm, (cx, -W * .08, top + .008), (cx, -W * .08, top + .012), .0105, 18)
                    for k in range(4):                                               # grip flutes on each cap
                        a = k * math.pi / 4
                        box(bm, (cx + math.cos(a) * .0, -W * .08, top + .013), (.016 * abs(math.cos(a)) + .002, .016 * abs(math.sin(a)) + .002, .0015))
            cyl(bm, (L * .05, W * .22, top), (L * .05, W * .22, top + .003), .009, 18)   # charge eye bezel
        else:
            rbox(bm, (L * .08, -.004, top + .002), (L * .52, W * .46, .004), .004, 1)          # lettering panel
            for s in (-1, 1):                                                         # post wells
                box(bm, (s * post_x, post_y, post_base - .001), (.05, .05, .002))
    def eye(bm):
        if kind == 'flooded': cyl(bm, (L * .05, W * .22, top + .003), (L * .05, W * .22, top + .0045), .0055, 16)
    def handle(bm):
        if kind == 'agm':                                                            # fold-down handle lying in its recess
            pts = [(L * .08 - L * .24, -W * .40, top + .001), (L * .08 - L * .22, -W * .40, top + .006), (L * .08 + L * .22, -W * .40, top + .006), (L * .08 + L * .24, -W * .40, top + .001)]
            tube(bm, pts, .0045, 10)
            for s in (-1, 1): cyl(bm, (L * .08 + s * L * .245, -W * .40 - .01, top + .001), (L * .08 + s * L * .245, -W * .40 + .01, top + .001), .006, 12)
        elif low:
            for s in (-1, 1): rbox(bm, (s * (L / 2 + .004), 0, H * .82), (.008, W * .42, .02), .003, 1)
    def posts(bm):
        for s in (-1, 1):
            x = s * post_x
            res = bmesh.ops.create_cone(bm, cap_ends=True, segments=24, radius1=.0098 if s > 0 else .0088, radius2=.0084 if s > 0 else .0075, depth=.020)
            bmesh.ops.translate(bm, vec=Vector((x, post_y, post_base + .010)), verts=res['verts'])
            cyl(bm, (x, post_y, post_base - .001), (x, post_y, post_base + .003), .016, 24)       # moulded collar
    def clamp_at(bm, s):
        x = s * post_x; y = post_y; z0 = post_base + .004
        cyl(bm, (x, y, z0), (x, y, z0 + .013), .0145, 24)                            # ring round the post
        for dy in (-.0055, .0055): rbox(bm, (x - s * .021, y + dy, z0 + .0065), (.024, .004, .013), .0012, 1)   # pinch ears
        rbox(bm, (x - s * .044, y, z0 + .0065), (.026, .016, .011), .002, 1)         # crimp barrel seat
    def clamps(bm):
        for s in (-1, 1): clamp_at(bm, s)
    def bolts(bm):
        for s in (-1, 1):
            x = s * post_x - s * .021; y = post_y; z = post_base + .0105
            cyl(bm, (x, y - .013, z), (x, y + .013, z), .0032, 10)                   # pinch bolt
            cyl(bm, (x, y - .013, z), (x, y - .018, z), .0055, 6)                    # its hex head
            cyl(bm, (x, y + .013, z), (x, y + .018, z), .0058, 6)                    # the nut
            cyl(bm, (x, y + .0115, z), (x, y + .013, z), .0075, 14)                  # washer
    def lugs(bm):
        for s in (-1, 1):
            x = s * post_x - s * .044; y = post_y; z = post_base + .0105
            cyl(bm, (x + s * .012, y, z), (x - s * .018, y, z), .0085, 16)          # crimped lug barrel
            for k in range(3): cyl(bm, (x - s * (.002 + k * .006), y, z), (x - s * (.0035 + k * .006), y, z), .0091, 16)   # crimp rings
    def cable(bm, s, end):
        x = s * post_x - s * .06; y = post_y; z = post_base + .0105
        end = Vector(end) if end else Vector((x - s * .10, y + .05, -.05))
        a0 = Vector((x, y, z))
        if s > 0 and pos_lead:   # to the car's own lead: out of the boot, then a natural arch over to where it ends
            out = a0 + Vector((-.025, 0, .004)); mid = (out + end) / 2 + Vector((0, 0, .015 + .12 * (end - out).length))
            if (end.x - a0.x) * s > 0:           # (the lead is back past the boot: the cable loops up over the boot, not through it)
                up = a0 + Vector((-.03, 0, .028)); top = Vector((x + s * .04, y - .01, post_base + .05))
                mid = Vector((end.x - s * .01, (top.y + end.y) / 2, max(top.z - .01, end.z + .03)))
                pts = [tuple(a0)] + bend(out, up + Vector((-.01, 0, .01)), top, 5)[:-1] + bend(top, mid, end, 7)
            else:
                pts = [tuple(a0)] + bend(out, mid, end, 9)
        else:
            pts = bend((x, y, z), (x - s * .05, y + .01, z + .012), end, 8)
        tube(bm, pts, .0078, 14)
        if s > 0 and pos_lead:                   # heat-shrink sleeve over the join with the car's own lead
            a, b = Vector(pts[-1]), Vector(pts[-2]); t = (a - b).normalized()
            cyl(bm, a - t * .025, a + t * .006, .0095, 14)
    def cable_pos(bm): cable(bm, 1, pos_lead)
    def cable_neg(bm): cable(bm, -1, neg_lead)
    def boot(bm):                                                                    # the red boot over the + clamp
        x = post_x; y = post_y; z = post_base + .004
        rbox(bm, (x - .02, y, z + .012), (.062, .030, .022), .009, 3)
        cyl(bm, (x - .05, y, z + .0105), (x - .066, y, z + .0105), .0105, 16)
    def cover_neg(bm):
        if low:
            x = -post_x; y = post_y; z = post_base + .004
            rbox(bm, (x + .02, y, z + .011), (.056, .028, .018), .007, 2)
    def hold(bm):
        if holddown == 'strap':
            sx = -L * .22                                                             # (clear of the plate and the posts)
            rbox(bm, (sx, 0, top + .008 + (.012 if kind == 'flooded' else 0)), (.032, W + .044, .004), .0015, 1)
            for s in (-1, 1):
                y = s * (W / 2 + .02); zt = top + .009 + (.012 if kind == 'flooded' else 0)
                rbox(bm, (sx, y, zt - .008), (.032, .006, .018), .0015, 1)             # strap ends bent down
                cyl(bm, (sx, y, zt + .012), (sx, y, -.004), .0042, 10)                 # J-bolt shank
                tube(bm, [(sx, y, -.004), (sx, y + s * .006, -.012), (sx, y + s * .014, -.008)], .0042, 8)   # its hook under the tray
                cyl(bm, (sx, y, zt + .002), (sx, y, zt + .010), .0072, 6)              # nut
                cyl(bm, (sx, y, zt), (sx, y, zt + .002), .010, 16)                     # washer
        else:                                                                         # foot clamp over the ledge
            for s in (-1, 1):
                rbox(bm, (0, s * (W / 2 + .02), .02), (.05, .025, .018), .003, 1)
                cyl(bm, (0, s * (W / 2 + .028), .03), (0, s * (W / 2 + .028), -.004), .0045, 10)
                cyl(bm, (0, s * (W / 2 + .028), .03), (0, s * (W / 2 + .028), .037), .0072, 6)
    def tray(bm):
        rbox(bm, (0, 0, -.006), (L + .03, W + .055, .012), .003, 1)
        for s in (-1, 1): box(bm, (s * (L / 2 + .012), 0, .008), (.006, W + .05, .02))   # tray lips
        for s in (-1, 1): box(bm, (-L * .22, s * (W / 2 + .026), -.010), (.02, .012, .006))     # J-bolt slots
    obs = []
    obs += [part('b2_case', case_, case), part('b2_lid', lid_, lid), part('b2_posts', posts, lead), part('b2_clamps', clamps, lead),
            part('b2_bolts', bolts, zinc), part('b2_lugs', lugs, tin), 
            part('b2_cable_neg', cable_neg, cab), part('b2_boot', boot, red), part('b2_hold', hold, steel), part('b2_tray', tray, steel)]
    if pos_cable: obs.append(part('b2_cable_pos', cable_pos, cabr))   # (off where the car's own red lead comes to the boot)
    if kind in ('agm', 'euro'): obs.append(part('b2_handle', handle, blk))
    if kind == 'flooded': obs.append(part('b2_eye', eye, eye_m))
    if low: obs.append(part('b2_cover_neg', cover_neg, blk))
    # Lettering: brand + spec on the lid (AGM plate, euro panel) or the long side (flooded), + and - by the posts.
    if kind == 'flooded':
        obs.append(lettering('b2_brand', brand, (0, -W / 2 - .0022, H * .62), .030, acc, rot_x=math.pi / 2))
        obs.append(lettering('b2_spec', spec, (0, -W / 2 - .0022, H * .45), .013, txt, rot_x=math.pi / 2))
        obs.append(lettering('b2_brand_top', brand, (-L * .05, -W * .33, top + .0006), .017, acc))
        obs.append(lettering('b2_spec_top', spec, (-L * .05, -W * .43, top + .0006), .0072, txt))
        obs.append(lettering('b2_warn', 'DANGER  -  EXPLOSIVE GASES  -  ACID', (0, -W / 2 - .0022, H * .30), .0065, txt, rot_x=math.pi / 2))
    else:
        zt = top + (.0054 if kind == 'agm' else .0064)
        obs.append(lettering('b2_brand', brand, (L * .08, -.005, zt), .024, acc))
        obs.append(lettering('b2_spec', spec, (L * .08, -.030, zt), .0095, txt))
        obs.append(lettering('b2_type', 'AGM  START-STOP' if kind == 'agm' else 'EN 680A  H6', (L * .08, .016, zt), .0075, txt))
    for s, t in ((1, '+'), (-1, '-')):
        obs.append(lettering('b2_mark' + ('p' if s > 0 else 'n'), t, (s * post_x, post_y - .028, top + .001), .016, txt))
    return obs

if 'shoot' in sys.argv:
    clear()
    k = os.environ.get('KIND', 'agm')
    battery2(k, **({'H': .175, 'L': .278} if k == 'euro' else {}), holddown='foot' if k == 'euro' else 'strap')
    shoot(sys.argv[-1], at=(0, .02, .12), eye=(.30, -.42, .34))
