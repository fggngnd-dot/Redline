"""Builds the time car in Blender: the game's car pack, its measurements and the .blend.

    python build_time_car.py --out DIR [--samples 32] [--quick]

Needs Blender's Python (pip install bpy numpy scipy). Everything is drawn by these scripts: no
downloaded models, no textures, nothing from an AI generator. Writes time-car.carpack
(RLCARPK2, like tools/cars/build_car.py), time-car.json and time-car.blend.
"""
import argparse, json, os, struct, sys, time, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render import *
from shell import *
from lower import *
from wheels import *
from cabin import cabin, dim, steering, STEER, HIPS, EYE, TAN, LEA, CREAM, WARM, SUE, STITCH, stitches, SX, RUBB
from detail import nose, nose_middle, deck, tail, belly, gauges
from power import trash, core, bay, UP
import hover, panel as panel_
from hover import pose

GLS = look(GLASS, (.02, .02, .022))
HATCH_H = None
DOOR_DEG, HATCH_DEG = 68.0, 58.0


def skin_part(p, s, back=True, depth=.012, lk_in=BLK):
    s.put(p, PNT); s.hem(p, PNT, depth, lk_in=lk_in, where=lambda P: P[:, 0] > 1e-4)
    if back:
        (back if isinstance(back, Surf) else s).back(p, BLK, -depth)
    return p


def on_skin(skin, x, z, d=0.):
    P, N = skin.on(x, z, d); n = N[0]; r = unit(np.cross([0, 0, 1.], n)); return P[0], np.stack([r, np.cross(n, r), n], 1)


def door(skin, pn, g, fine=True):
    """The left gullwing: roof half, wraparound screen frame, side, with its inner card."""
    p = Part("door_left"); s = pn["door"]; D = .034
    s.put(p, PNT); s.hem(p, PNT, D, lk_in=BLK)
    for lk, f in ((SUE, lambda P: P[:, 1] - .80), (TAN, lambda P: np.minimum(.80 - P[:, 1], P[:, 1] - .672)), (BLK, lambda P: np.minimum(.672 - P[:, 1], P[:, 1] - .666)), (LEA, lambda P: .666 - P[:, 1])):
        s.cut(f).back(p, lk, -D)
    # black frame printed round the glass, and its rubber seal
    f = glass_f(skin); fr = g.offset(-.0035).cut(lambda P: .024 - f(P)); fr.put(p, BLK); fr.back(p, BLK, -.006)
    fr2 = g.offset(-.0095).cut(lambda P: .024 - f(P)); fr2.hem(p, BLK, .001, .003)
    if fine:
        z = np.linspace(-.13, .56, 30); y = np.full(30, .682); x = skin.wall_x(y, z) - D - .012
        L = np.stack([x, y, z], -1); led_strip(p, L[::2], .0055, (-1, 0, 0), WARM, 44); stitches(p, L + (0, .012, 0), STITCH); stitches(p, L - (0, .012, 0), STITCH)
        q = catmull([(x[17], .655, z[17]), (x[18] - .030, .648, z[18] + .01), (x[21] - .032, .648, z[21]), (x[23], .655, z[23])], 6); tube(p, q, .008, ALU, 10)
        box(p, (x[8] - .002, .640, z[8]), (.006, .012, .030), ALU, None, .003); text(p, "PULL", .012, (x[8] - .0084, .640, z[8]), (0, 0, 1), (0, 1, 0), RED, .0003)
        # reading lamp and vanity of switches in the roof half
        for zz in (.12, .02):
            P0, B = on_skin(skin, .22, zz, -D - .002); B = np.stack([-B[:, 0], B[:, 1], -B[:, 2]], 1); lathe(p, [(.017, 0), (.017, .004), (.013, .005), (0, .004)], P0, B[:, 2], ALU, 20, col=[ALU[1]] * 3 + [CREAM[1]])
        # flush electric handle outside with a lit edge
        P0 = np.array([float(skin.wall_x(.664, -.06)[0]) + .0005, .664, -.06]); box(p, P0, (.0016, .0085, .060), look(METAL, (.30, .31, .33), .3), None, .001); box(p, P0 + (.0012, -.0055, 0), (.001, .0009, .050), TIME)
    for zc in (.18, -.20):  # gooseneck hinges: arcs about the pivot, so they slide in the spine's slot
        a = np.radians(np.linspace(-38, -112, 14)); R_ = .072; tube(p, np.stack([PIVD[0] + R_ * np.cos(a), PIVD[1] + R_ * np.sin(a), np.full(14, zc)], 1), .008, ALU, 10, flat=.6)
        q = PIVD + (R_ * np.cos(a[0]), R_ * np.sin(a[0]), zc); P0, B = on_skin(skin, .20, zc, -D - .004); box(p, P0, (.030, .004, .022), ALU, B, .003); tube(p, [q, P0], .008, ALU, 10, flat=.6)
    return p


PIVD = np.array([.058, 1.037, 0.])  # level with the roof, at the spine's edge


def hatch(skin, pn, fine=True):
    """The lid over the power bay: painted frame, two louvred windows."""
    p = Part("fuel_hatch"); h = Part(); skin_part(h, pn["hatch"], True, .016)
    n = 11 if fine else 5
    for z in np.linspace(-.515, -1.005, n):
        xo = np.interp(-z, [.495, 1.018], [.350, .246]); xs = np.linspace(.046, xo, 8 if fine else 3)
        P, N = skin.on(xs, np.full(len(xs), z), -.006); tl = unit(np.array([0, .45, 1.])); ch = .021
        loft(h, np.stack([P - tl * ch - N * .002, P - tl * ch + N * .001, P + tl * ch + N * .002, P + tl * ch - N * .001], 1), CARB, cap0=True, cap1=True, crease=40)
        if fine and abs(z) > .6: tube(h, P + tl * ch + N * .002, .0013, TIME, 5) if n % 2 and int(round(z * 1000)) % 2 == 9 else None
    h.both(); p.ext(h)
    if fine:
        for s in (1, -1):
            P0, B = on_skin(skin, .33 * s, -.455, -.012); box(p, P0, (.03, .006, .02), ALU, B, .002)
        P0, B = on_skin(skin, 0, -1.050, .0002); B = np.stack([-B[:, 0], -B[:, 1], B[:, 2]], 1); text(p, "FUEL  DEPENDS ON YEAR", .0125, P0, B[:, 0], B[:, 1], look(PLAIN, (.12, .12, .13)), .0004)
    return p


def body(skin, pn, fine=True):
    """Everything that never moves. Returns the part and the date screens."""
    H = Part("half"); coarse = panels(Skin(.036, 32, 12)) if fine else None  # the unseen inner faces are drawn coarser
    for k in ("body", "hood"):
        skin_part(H, pn[k], coarse[k] if fine else False)
    H.ext(front_pod(skin, fine), side(skin, fine), rear(skin, fine), dorsal(skin), nose(skin, fine), tail(skin, fine))
    n = (44, 9) if fine else (16, 4)
    arch_liner(H, skin, FZ, FR, FA + .006, .60, 1.02, n=n[0], m=n[1]); arch_liner(H, skin, RZ, RR, RA + .006, .58, 1.03, n=n[0], m=n[1])
    if fine:
        H.ext(rails(True), rails(False), dampers(True), dampers(False))
        # the vent behind the wing's crest: a dark slot with fins
        v = np.array(VENT); c = v.mean(0)
        for i in range(8):
            z = .905 + .035 * i; P, N = skin.on([.602, .628], [z, z + .004], -.014); box(H, P.mean(0), (.016, .0012, .012), BLK, rot((1, 0, 0), 35))
        # time-coil loom down the side tunnel
        z = np.linspace(1.00, -.42, 40)
        for y0, r, lk, off in ((.520, .0095, BLK, 0), (.496, .0060, look(METAL, (.80, .46, .30), .28), .0), (.478, .0050, TIME, .0)):
            v_ = (y0 - np.array([YSILL(k) for k in z])) / (np.array([low_y(k) for k in z]) + .012 - np.array([YSILL(k) for k in z])); xr = np.array([XREC(k) for k in z])
            xt = np.minimum(skin.wall_x(low_y(z) + .012, z), 1.02) - .014; x = xr + (xt - xr) * sstep(.42, 1., v_) + r + .003
            q = np.stack([x, np.full(40, y0) + .012 * np.sin(z * 3), z], -1); tube(H, q, r, lk, 10)
            if lk is BLK:
                for j in range(1, 39): torus(H, q[j], q[j + 1] - q[j], r, .0016, look(PLAIN, (.09, .09, .1)), 12, 5)
                for j in (4, 13, 22, 31): box(H, q[j] + (-.003, -.020, 0), (.010, .034, .008), ALU, None, .002); bolt(H, q[j] + (.0075, -.012, 0), (1, 0, 0), .004, TI)
        # camera stalk in place of a mirror
        P0 = np.array([.985, .672, .860]); tube(H, catmull([P0 + (-.02, -.02, 0), P0 + (.03, .030, -.008), P0 + (.075, .046, -.02)], 6), .009, CARB, 10, flat=.5)
        ball(H, P0 + (.092, .048, -.026), (.030, .017, .040), CARB, 20, 12, .8); lathe(H, [(.0105, 0), (.0105, .003), (.008, .004), (0, .002)], P0 + (.094, .048, -.064), (0, 0, -1), CHR, 18, col=[CHR[1]] * 3 + [(.01, .01, .03)])
        led_strip(H, [P0 + (.070, .049, .012), P0 + (.112, .049, .008)], .004, (0, .2, 1), IND, 8)
    H.both(); B = Part("body"); B.ext(H, floor(fine), tail_bay(fine), underfloor(fine))
    disp = []
    if fine:
        B.ext(nose_middle(skin), deck(skin), belly())
        c, disp = cabin(skin, True); B.ext(c, bay(skin, True))
        for x, z, s, turn in ((0, 1.965, .092, 1), (0, -1.900, .070, -1)):
            P0, K = on_skin(skin, x, z, -.0004); q = Part(); badge(q, s, look(METAL, (.20, .21, .23), .22), .0022); K = np.stack([K[:, 0] * turn, K[:, 1] * turn, K[:, 2]], 1); B.ext(q.moved(K, P0))
        P0, K = on_skin(skin, 0, -2.055, .0); K = np.stack([-K[:, 0], -K[:, 1], K[:, 2]], 1); text(B, "A  E  O  N", .040, P0, K[:, 0], K[:, 1], look(METAL, (.20, .21, .23), .22), .0009)
        for s in (1, -1):  # flush fixings along the front and tail panels
            for z in (1.30, 1.55, 1.80): P0, K = on_skin(skin, .575 * s, z, -.0006); lathe(B, [(.0062, 0), (.0062, .0010), (.0030, .0011), (.0026, .0004), (0, .0004)], P0, K[:, 2], TI, 12)
    else:
        c, _ = cabin(skin, False); B.ext(c, bay(skin, False))
    return B, disp


# --- shading and files ---

def bake_ao(part, others, samples, dist):
    s = bpy.context.scene; s.cycles.samples = samples; s.world = s.world or bpy.data.worlds.new("W"); s.world.light_settings.distance = dist
    ob = to_object(part, "bake"); oc = [to_object(o, "occ") for o in others]; me = ob.data
    a = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT"); me.color_attributes.active_color = a; me.attributes.active_color = a
    for o in [ob] + oc: o.select_set(o is ob)
    bpy.context.view_layer.objects.active = ob; bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    v = np.zeros(len(me.vertices) * 4, np.float32); me.color_attributes["AO"].data.foreach_get("color", v); v = v.reshape(-1, 4)[:, 0].copy()
    for o in [ob] + oc: bpy.data.objects.remove(o, do_unlink=True)
    return v


def shade(part, ao, k=.66):
    P, N, C, M, U, T = part.arrays(); red = C[:, 0] > 2.5 * np.maximum(C[:, 1], .02); ao = np.where(red, np.maximum(ao, .75), ao)   # belts lie on the seats: keep them red
    a = 1 - k * (1 - np.clip(ao, 0, 1)); a = np.where(np.isin(M, (EMIT, LAMP, GLASS)), 1, a); a = np.where(M == METAL, .35 + .65 * a, a); a = np.where(M == PAINT, .25 + .75 * a, a)
    o = Part(part.name); o.ch = [(P, N, C * a[:, None], M, U, T)]; return o


def clean(part):
    """Drops triangles with no area and points any missing normal along its face."""
    P, N, C, M, U, T = part.arrays(); f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); T = T[np.linalg.norm(f, axis=1) > 1e-11]; bad = np.linalg.norm(N, axis=1) < .5
    if bad.any():
        f = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]); A = np.zeros_like(P); [np.add.at(A, T[:, k], f) for k in range(3)]; N = N.copy(); N[bad] = unit(A[bad] + (0, 1e-15, 0))
    used, inv = np.unique(T, return_inverse=True); o = Part(part.name); o.ch = [(P[used], N[used], C[used], M[used], U[used], inv.reshape(-1, 3))]; return o


def write_pack(path, meshes):
    with open(path, "wb") as f:
        f.write(b"RLCARPK2" + struct.pack("<I", len(meshes)))
        for name, part in meshes:
            P, N, C, M, U, T = part.arrays()
            raw = b"".join([P.astype("<f4").tobytes(), np.round(np.clip(N, -1, 1) * 32767).astype("<i2").tobytes(), np.round(np.clip(C, 0, 1) * 65535).astype("<u2").tobytes(),
                            M.astype("<u2").tobytes(), U.astype("<f4").tobytes(), T.astype("<u4").tobytes()])
            z = zlib.compress(raw, 9); b = name.encode(); f.write(struct.pack("<I", len(b)) + b + struct.pack("<III", len(P), T.size, len(z)) + z)


def decimate(part, target):
    """Blender's collapse decimator, material by material, so colours and materials stay put."""
    out = Part(part.name); P, N, C, M, U, T = part.arrays(); ratio = target / len(T)
    key = np.c_[M, np.round(C * 12).astype(int), np.round(U[:, 0] * 20).astype(int)]; _, g = np.unique(key, axis=0, return_inverse=True); g = g.ravel(); gt = g[T[:, 0]]
    for i in np.unique(gt):
        t = T[gt == i]; used, inv = np.unique(t, return_inverse=True); q = Surf(P[used], N[used], inv.reshape(-1, 3)).weld(1e-4)
        me = bpy.data.meshes.new("d"); me.from_pydata(q.P.tolist(), [], q.T.tolist()); ob = bpy.data.objects.new("d", me); bpy.context.scene.collection.objects.link(ob)
        m = ob.modifiers.new("d", "DECIMATE"); m.ratio = min(1, ratio); ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh(); ev.calc_loop_triangles()
        v = np.zeros(len(ev.vertices) * 3); ev.vertices.foreach_get("co", v); tt = np.zeros(len(ev.loop_triangles) * 3, int); ev.loop_triangles.foreach_get("vertices", tt)
        if len(tt): out.add(v.reshape(-1, 3), tt.reshape(-1, 3), look(int(M[used[0]]), C[used].mean(0), *U[used].mean(0)), 50)
        bpy.data.objects.remove(ob); bpy.data.meshes.remove(me)
    return out


def assemble(fine=True):
    sk = Skin(.0165, 64, 24) if fine else Skin(.045, 28, 9)
    pn = panels(sk); g = glass_surf(sk, .015 if fine else .04)
    return sk, pn, g


M_INFO = {}


def parts():
    sk, pn, g = assemble(); M = {}
    M["body"], disp = body(sk, pn)
    M["door_left"] = door(sk, pn, g); M["door_right"] = M["door_left"].mirrored()
    dg = Part("door_glass_left"); g.put(dg, GLS); g.back(dg, GLS, -.0032); M["door_glass_left"] = dg; M["door_glass_right"] = dg.mirrored()
    # the only fixed glass: the splash screen between the seats and the power bay
    gl = Part("glass"); prism(gl, fillet([(-.16, .80), (.16, .80), (.13, .945), (-.13, .945)], .02, 4), (0, 0, -.4215), (1, 0, 0), UP, .004, GLS); M["glass"] = gl
    M["fuel_hatch"] = hatch(sk, pn); M["steering"], ax = steering(); M["steering"] = dim(M["steering"])
    for f, n in ((True, "front"), (False, "rear")):
        M["wheel_" + n] = wheel(f); M["hover_arm_" + n] = hover_arm(f); M["hover_slide_" + n] = hover_slide(f)
    M["caliper"] = caliper(True); M["caliper_rear"] = caliper(False)
    M["reactor_trash"] = trash(sk); M["reactor_core"] = core(sk); M["plate_panel"] = plate_panel(); M["booster"] = booster()
    _, keys, M["lever_jump"], M_INFO["panel"] = panel_.panel(); M["lever_jump"] = dim(M["lever_jump"]); M.update(keys)
    for k, v in M.items(): v.name = k
    return sk, M, disp, ax


def lods():
    sk, pn, g = assemble(False); B, _ = body(sk, pn, False); d = door(sk, pn, g, False); q = Part(); q.ext(d); g.put(q, GLS); q.both(); B.ext(q, hatch(sk, pn, False))
    F = Part("far"); h = Part()
    for s in pn.values(): s.put(h, PNT)
    g.put(h, GLS); h.ext(front_pod(sk, False), side(sk, False), rear(sk, False)); h.both(); F.ext(h, floor(False), plate_panel(False))
    return B, F


def save_blend(path, M, F):
    """The .blend: every part a named object turning about its own hinge. Frames 1-97 change over to hover, 110-150 open the doors and lid."""
    s = fresh(); s.render.fps = 60; s.frame_start, s.frame_end = 1, 160; H = F["hover"]; tm = H["timing"]
    def group(n): c = bpy.data.collections.new(n); s.collection.children.link(c); return c
    G = {n: group(n) for n in ("Body", "Doors and hatch", "Wheels", "Power - trash", "Power - core", "Booster", "Distance models")}
    def put(name, part, g, pivot=(0, 0, 0)):
        o = to_object(part, name, pivot); [c.objects.unlink(o) for c in list(o.users_collection)]; G[g].objects.link(o); o.rotation_mode = "AXIS_ANGLE"; return o
    def key(o, base, axis, frames, state):
        for f in frames:
            deg, mv = state(f); a = TO_BL @ np.asarray(axis, float); o.rotation_axis_angle = (np.radians(deg), *a); o.location = TO_BL @ (np.asarray(base, float) + mv)
            o.keyframe_insert("rotation_axis_angle", frame=f); o.keyframe_insert("location", frame=f)
    hf = list(range(1, 98, 6)); e = lambda k, f: hover.ease(*tm[k], (f - 1) / 96); df = list(range(110, 151, 8)); zero = np.zeros(3)
    for k in ("body", "glass"): put(k, M[k], "Body")
    for k in ("mid", "far"): put(k, M[k], "Distance models")
    for u, g in (("reactor_trash", "Power - trash"), ("reactor_core", "Power - core")): put(u, M[u], g)
    for d in ("door_left", "door_right"):
        h = F["hinges"][d]
        for k in (d, d.replace("door_", "door_glass_")): key(put(k, M[k], "Doors and hatch", h["pivot"]), h["pivot"], h["axis"], df, lambda f: (h["openDegrees"] * hover.ease(110, 150, f), zero))
    h = F["hinges"]["fuel_hatch"]; key(put("fuel_hatch", M["fuel_hatch"], "Doors and hatch", h["pivot"]), h["pivot"], h["axis"], df, lambda f: (h["openDegrees"] * hover.ease(110, 150, f), zero))
    for k in [k for k in M if k.startswith("key_")]: put(k, M[k], "Body", F["panel"]["keys"][k]["centre"])
    h = F["hinges"]["lever_jump"]; key(put("lever_jump", M["lever_jump"], "Body", h["pivot"]), h["pivot"], h["axis"], df, lambda f: (h["openDegrees"] * hover.ease(110, 150, f), zero))
    put("steering", M["steering"], "Body", F["hinges"]["steering"]["pivot"])
    for f_, n in ((True, "front"), (False, "rear")):
        h = H[n]; hub = np.array([HUBX[f_], FR if f_ else RR, FZ if f_ else RZ])
        for sd, tag in ((1, "left"), (-1, "right")):
            m = np.array([sd, 1, 1]); mir = (lambda p: p) if sd > 0 else (lambda p: p.mirrored()); slide = lambda f: np.array([sd * h["slideOut"] * e("slideOut", f), 0, 0])
            for k, p in (("wheel_" + n, M["wheel_" + n].moved(t=hub)), ("caliper_" + n, M["caliper" if f_ else "caliper_rear"].moved(t=hub)), ("hover_arm_" + n, M["hover_arm_" + n])):
                key(put(k + "_" + tag, mir(p), "Wheels", np.array(h["pivot"]) * m), np.array(h["pivot"]) * m, [0, 0, -sd], hf, lambda f: (h["degrees"] * e("swing", f), slide(f)))
            key(put("hover_slide_%s_%s" % (n, tag), mir(M["hover_slide_" + n]), "Wheels"), zero, (0, 0, 1), hf, lambda f: (0, slide(f)))
    h = H["plate"]; key(put("plate_panel", M["plate_panel"], "Booster", h["pivot"]), h["pivot"], h["axis"], hf, lambda f: (h["degrees"] * e("plate", f), zero))
    b = np.array(H["booster"]["stowed"]); key(put("booster", M["booster"], "Booster"), zero, (0, 0, 1), hf, lambda f: (0, b * (1 - e("booster", f))))
    s.frame_set(1); G["Distance models"].hide_viewport = G["Distance models"].hide_render = True; G["Power - core"].hide_viewport = G["Power - core"].hide_render = True
    bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(path), compress=True)


def facts(skin, disp, ax):
    hz = float(skin.top_y([0.], [-.412])[0]) + .003  # above the lid's front edge, so all of it lifts away
    c = lambda f: np.array([HUBX[f], FR if f else RR, FZ if f else RZ])
    thr = {n: hover.about(Part().raw([c(f) + (.075, 0, 0)], [(1, 0, 0)], [(0, 0, 0)], PNT), PIV[f], (0, 0, -1), hover.SWING).arrays()[0][0] + (SLIDE[f], 0, 0) for f, n in ((True, "front"), (False, "rear"))}
    r = lambda v: [round(float(x), 4) for x in v]
    hv = {n: dict(pivot=r(PIV[f]), axis=[0, 0, -1], degrees=hover.SWING, slideOut=SLIDE[f]) for f, n in ((True, "front"), (False, "rear"))}
    hv |= dict(plate=dict(pivot=r(PLATE_H), axis=[-1, 0, 0], degrees=hover.PLATE_DEG, slide=[0, 0, 0]), booster=dict(stowed=r(BOO_IN), nozzle=r(BOO_C)), thrusters={k: r(v) for k, v in thr.items()},
               minLift=.35, liftBeforeSwing=True, timing=dict(seconds=1.6, slideOut=[0, .25], swing=[.20, .85], plate=[0, .45], booster=[.40, 1.0]))
    pi = M_INFO["panel"]
    return dict(name="AEON", length=4.669, width=2.178, height=1.033, clearance=.066, frontAxleZ=FZ, rearAxleZ=RZ, frontTrack=2 * HUBX[True], rearTrack=2 * HUBX[False], frontWheelRadius=FR, rearWheelRadius=RR,
                frontTyreWidth=TWF, rearTyreWidth=TWR,
                hinges=dict(door_left=dict(pivot=r(PIVD), axis=[0, 0, 1], openDegrees=DOOR_DEG), door_right=dict(pivot=r(PIVD * (-1, 1, 1)), axis=[0, 0, -1], openDegrees=DOOR_DEG),
                            fuel_hatch=dict(pivot=[0, round(hz, 4), -.408], axis=[1, 0, 0], openDegrees=HATCH_DEG), steering=dict(pivot=r(STEER), axis=r(ax), openDegrees=170), lever_jump=pi["lever"]), panel=pi["panel"],
                driverHips=r(HIPS), passengerHips=r(HIPS * (-1, 1, 1)), driverEye=r(EYE), fuelPort=[0, .75, -.745], displays=disp, exhausts=[], trashStacks=[[.070, .885, -1.67], [-.070, .885, -1.67]], hover=hv)


# Parts that ride with the wheels (or were built from the lifted hover hinges): everything else is
# the body and goes up by RIDE_LIFT (lower.py).
ON_WHEELS = ("wheel_", "caliper", "hover_arm_", "hover_slide_")


def lift_facts(F):
    """The measurements in time-car.json follow the body up by RIDE_LIFT: every point on it (hinges,
    panel, seats, eyes, displays, ports), not directions, sizes or the hover hinges (already up)."""
    up = lambda v: [v[0], round(v[1] + RIDE_LIFT, 4), v[2]]
    points = ("pivot", "centre", "eye", "target", "nozzle")
    def walk(x, skip=False):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in points and not skip and isinstance(v, list) and len(v) == 3:
                    x[k] = up(v)
                elif k in ("front", "rear") and isinstance(v, dict) and "slideOut" in v:
                    continue
                elif k == "thrusters":
                    continue
                else:
                    walk(v)
        elif isinstance(x, list):
            for v in x:
                walk(v)
    walk(F)
    for k in ("driverHips", "passengerHips", "driverEye", "fuelPort"):
        F[k] = up(F[k])
    F["trashStacks"] = [up(v) for v in F["trashStacks"]]
    F["clearance"] = round(F["clearance"] + RIDE_LIFT, 4)
    F["height"] = round(F["height"] + RIDE_LIFT, 4)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--out", required=True); ap.add_argument("--samples", type=int, default=32); ap.add_argument("--quick", action="store_true"); a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True); t = time.time(); fresh(); sk, M, disp, ax = parts(); F = facts(sk, disp, ax)
    allp = np.concatenate([M[k].arrays()[0] for k in ("body", "door_left", "fuel_hatch", "plate_panel")])
    stalk = (np.abs(allp[:, 0]) > .99) & (allp[:, 1] > .68) & (np.abs(allp[:, 2] - .83) < .08); F["length"], F["width"] = [round(float(np.ptp(allp[~stalk][:, i])), 4) for i in (2, 0)]; F["widthWithCameras"] = round(float(np.ptp(allp[:, 0])), 4); F["height"] = round(float(sk.top_y(np.linspace(0, .5, 60), np.linspace(.2, -.3, 60)).max()), 4); F["height"] = max(F["height"], round(float(sk.top_y(np.zeros(60), np.linspace(.2, -.3, 60)).max()), 4))
    B, FA_ = lods(); print("built %.0f s" % (time.time() - t))
    if not a.quick:
        occ = {"body": ["fuel_hatch"], "reactor_trash": ["body"], "reactor_core": ["body"], "steering": ["body"], "lever_jump": ["body"]}; raw = dict(M); out = {}
        for k in M:
            if k.startswith(("door_glass", "glass", "door_right", "key_")): out[k] = M[k]; continue
            out[k] = shade(M[k], bake_ao(raw[k], [raw[o] for o in occ.get(k, [])], a.samples, .30 if k in ("body", "door_left") else .12)); print("  shaded %-18s %6d triangles  %.0f s" % (k, M[k].tris(), time.time() - t), flush=True)
        out["door_right"] = out["door_left"].mirrored(); out["door_right"].name = "door_right"; M = out; B = shade(B, bake_ao(B, [], a.samples, .30))
    M["mid"] = decimate(B, 60000) if B.tris() > 66000 else B; M["far"] = decimate(FA_, 3800); order = ["body", "glass", "mid", "far"]; M = {k: M[k] for k in order + [k for k in M if k not in order]}
    M = {k: (v if k.startswith(ON_WHEELS) else v.moved(t=(0, RIDE_LIFT, 0))) for k, v in M.items()}; lift_facts(F)
    M = {k: clean(v) for k, v in M.items()}; write_pack(os.path.join(a.out, "time-car.carpack"), list(M.items())); F["meshes"] = {k: v.tris() for k, v in M.items()}
    save_blend(os.path.join(a.out, "time-car.blend"), M, F)
    json.dump(F, open(os.path.join(a.out, "time-car.json"), "w"), indent=1); print(json.dumps(F["meshes"])); print({k: F[k] for k in ("length", "width", "height")}, "%.0f s" % (time.time() - t))


if __name__ == "__main__":
    main()
