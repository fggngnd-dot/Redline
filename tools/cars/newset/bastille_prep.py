"""Readies vvslov's Corvane Bastille (the military hand-over's rolling fortress: military-01-models-7/bastille/) for
heavy.py, as tracked_prep.py readies the tanks.

The Bastille runs on six track units, three a side, each with its own sprocket, idler, six road wheels and two
return rollers (`sprocket_U_L`, `wheel_Ua_L` ... `wheel_Uf_L`, `return_Ua_L`; unit 1 at the front). Its `.json`
gives no loop for the shoes, so this finds each unit's from its track: the outline of the track's mesh seen from
the side, brought in by half a shoe's thickness (to the shoes' middles), and the shoes' pitch from how their parts
repeat along the bottom run. Then, as tracked_prep.py:

  - thins the model to fit and centres it; the front unit's front road wheel and the back unit's back one are the
    game's physics wheels (wheel_FL ... wheel_RR), the others `roadwheel_N_L`;
  - cuts each unit's track into shoes (`track_U_L_NN`) with their way round that unit's loop;
  - gives each sprocket, idler, road wheel and roller its turn with its side's track.

The units' own steering (the outer four swing 7 degrees on their king pins) and their rocking are left still: the
game turns the Bastille by skid steering, as the file's notes say it turns sharply (every unit has its own motor).
The steering arms, rams and track frames are part of the hull.

Run with Blender's Python (bpy 5.3):
    v/bin/python bastille_prep.py SRC_DIR OUT_DIR [--budget 850000]
"""
import argparse
import json
import math
import os
import re
import sys

import bpy
import numpy as np
from scipy.spatial import ConvexHull

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import semis_prep as sp  # noqa: E402
import military_prep as mp  # noqa: E402
import tracked_prep as tp  # noqa: E402

KEY = "bastille"
UNITS = (1, 2, 3)
STILL = re.compile(r"^(arm_steer_\d|arm_ram_\d|track_frame_\d)")


def wheels_of(side, tail=""):
    ws = [o for o in sp.mesh_objects() if re.match(r"^wheel_\d[a-f]_%s%s$" % (side, tail), o.name)]
    return sorted(ws, key=lambda o: -float(np.mean(tp.verts(o)[:, 2])))


def rename():
    tails = [""] + sorted({m.group(1) for o in sp.mesh_objects() for m in [re.search(r"(_LOD\d)$", o.name)] if m})
    todo = []
    for tail in tails:
        for side in "LR":
            ws = wheels_of(side, tail)
            for i, o in enumerate(ws):
                new = ("wheel_F" + side if i == 0 else "wheel_R" + side if i == len(ws) - 1 else "roadwheel_%d_%s" % (i + 1, side)) + tail
                todo.append((o, new))
                o.name = "__" + new
    for o, new in todo:
        o.name = new


def thickness(track, wheel):
    """A shoe's thickness: from the ground under it to the road wheel's rim on it."""
    return float(np.min(tp.verts(wheel)[:, 1]) - np.min(tp.verts(track)[:, 1]))


def unit_loop(track, half):
    """The loop the shoes' middles run round (z, y): the track's side outline, brought in by half a shoe."""
    V = tp.verts(track)
    Q = V[:, [2, 1]]
    H = Q[ConvexHull(Q).vertices]
    # (dense enough that the bends round the sprocket and idler stay round)
    pts = []
    for a, b in zip(H, np.roll(H, -1, axis=0)):
        n = max(1, int(np.linalg.norm(b - a) / 0.02))
        pts += [a + (b - a) * t for t in np.arange(n) / n]
    P = np.array(pts)
    c = P.mean(axis=0)
    # Inwards along each point's normal (the outline is convex, counter-clockwise from ConvexHull).
    d = np.roll(P, -1, axis=0) - np.roll(P, 1, axis=0)
    nrm = np.c_[d[:, 1], -d[:, 0]]
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1)[:, None], 1e-9)
    nrm *= np.sign(np.sum((P - c) * nrm, axis=1))[:, None]  # (outwards)
    P = P - half * nrm
    bottom = P[:, 1] < P[:, 1].min() + 0.05
    dd = np.diff(np.vstack([P, P[:1]]), axis=0)
    if np.mean(dd[bottom, 0]) > 0:
        P = P[::-1]
    return P


def pitch_of(track):
    V = tp.verts(track)
    z = V[V[:, 1] < V[:, 1].min() + 0.05, 2]
    h, _ = np.histogram(z, bins=np.arange(z.min(), z.max(), 0.002))
    F = np.abs(np.fft.rfft(h - h.mean()))
    f = np.fft.rfftfreq(len(h), 0.002)
    F[(f < 1 / 0.5) | (f > 1 / 0.12)] = 0.0
    return 1.0 / f[int(np.argmax(F))]


def section_of(spec, lo, hi, shift, loops, shoes_made, shoes):
    own = spec["redline"]
    section = sp.redline_section({"pieces": {}, "drive": ""}, lo, hi, KEY, shift)
    objs = {o.name: o for o in sp.mesh_objects()}
    TV = np.vstack([tp.verts(objs[n]) for n in objs if re.match(r"^track_\d_L_\d+$", n)])
    ground = float(TV[:, 1].min())
    width = float(np.ptp(tp.verts(objs["track_1_L_00"])[:, 0])) if "track_1_L_00" in objs else float(np.ptp(TV[:, 0]))
    fl, rl = sp.gltf(objs["wheel_FL"]), sp.gltf(objs["wheel_RL"])
    track_w = float(fl[0] - sp.gltf(objs["wheel_FR"])[0])
    P1 = loops[(1, "L")]
    rim, _ = tp.contact_radius(objs["wheel_FL"], P1)
    phys = float(fl[1] - ground)
    axle = lambda name, c: {"z": float(c[2]), "name": name, "track": track_w, "wheel_centre_height": float(c[1]),  # noqa: E731
                            "tyre_radius": phys, "tyre_width": width, "rim_radius": rim, "twin": False, "twin_spacing": 0.0,
                            "steering_lock_deg": 0.0, "driven": True, "bump": 0.10, "droop": 0.08, "liftable": False}
    section["axles"] = [axle("F", fl), axle("R", rl)]
    section["steer_lock"] = 0.0
    section["tracked"] = True
    run1, _ = tp.arc(P1)
    section["track_length"] = round(float(run1[-1]), 4)
    moving = {}
    for n, v in own["moving"].items():
        if re.match(r"^track_\d_[LR]$", n) or STILL.match(n) or re.match(r"^(sprocket|idler|wheel|return)_\d", n):
            continue
        e = {k: v[k] for k in v if k not in ("pivot", "parent", "limits")}
        e["pivot"] = [round(v["pivot"][0], 4), round(v["pivot"][1], 4), round(v["pivot"][2] + shift, 4)]
        if v.get("parent") and not STILL.match(v["parent"]):
            e["parent"] = v["parent"]
        if "open" in v:
            lim = v.get("limits") or [0, v["open"]]
            a, b = float(lim[0]), float(lim[1])
            if abs(a) > abs(b):
                e["axis"] = [-x for x in v["axis"]]
            e["open"] = max(abs(a), abs(b))
        moving[n] = e
    for n, o in objs.items():
        m = re.match(r"^(sprocket_(\d)|idler_(\d)|roadwheel_\d+|return_(\d)[ab])_([LR])$", n)
        if not m:
            continue
        side = m.group(5)
        u = int(m.group(2) or m.group(3) or m.group(4) or 0)
        c = sp.gltf(o)
        if not u:  # (a road wheel: its unit by where it sits)
            u = min(UNITS, key=lambda k: float(np.min(np.hypot(loops[(k, side)][:, 0] - c[2], loops[(k, side)][:, 1] - c[1]))))
        r, c = tp.contact_radius(o, loops[(u, side)])
        ratio = round(8.0 * phys / max(r, 0.05)) / 8.0
        if n.startswith("return_"):
            ratio = -ratio
        moving[n] = {"pivot": [round(float(x), 4) for x in c], "axis": [1.0, 0.0, 0.0], "spin": True, "track_side": side, "ratio": ratio}
    for (u, side), made in shoes_made.items():
        P = loops[(u, side)]
        run, _ = tp.arc(P)
        for name, s0 in made:
            (y0, z0), rows = tp.shoe_rows(P, run, s0, shoes)
            x0 = float(np.mean(tp.verts(objs[name])[:, 0])) if name in objs else 0.0
            moving[name] = {"pivot": [round(x0, 4), round(y0, 4), round(z0, 4)], "axis": [1.0, 0.0, 0.0], "track_side": side, "track": rows}
    section["moving"] = moving
    shifted = lambda p: [round(p[0], 4), round(p[1], 4), round(p[2] + shift, 4)]  # noqa: E731
    seats = {n: shifted(p) for n, p in own.get("seats", {}).items()}
    seats.setdefault("seat_passenger", seats.get("seat_driver_right", seats.get("seat_radio")))
    section["seats"] = seats
    points = {n: shifted(p) for n, p in own.get("points", {}).items()}
    points.update(seats)
    for n in ("exhaust_tip_L", "exhaust_tip_R"):
        section["points"].pop(n, None)
    if "exhaust_tip_left" in points:
        points["exhaust_tip_L"] = points["exhaust_tip_left"]
        points["exhaust_tip_R"] = points["exhaust_tip_right"]
    section["points"] = points
    section["mass_kg"] = own["mass_kg"]
    return section


# The light copy (what the game draws past ~9 m from the hull) of the hull and the turret. The handover's LOD1 thinned
# the 1.73M-triangle fortress to 150k, the hull alone to 74k: over 20 m of flat plates, doors and rivets that left
# shards, slivers and gaps (vvslov, 01-01: "why are the textures so messed up"). Ours is the full model (already
# thinned to --budget), not thinned again unless it is over --lod1: a second collapse took the tops off every thin strip
# (the stern step's grating slats went, and with them the floor walked to the door).
OWN_LOD1 = ("body", "turret")


def own_lod1(path, budget):
    """Thins this scene's (the full model's) hull and turret to budget triangles together and saves them as X_LOD1."""
    keep = [o for o in sp.mesh_objects() if o.name in OWN_LOD1]
    for o in sp.mesh_objects():
        if o not in keep:
            bpy.data.objects.remove(o, do_unlink=True)
    ratio = min(1.0, budget / max(sp.world_tris(keep), 1))
    for o in keep:
        if ratio < 1.0:
            mod = o.modifiers.new("thin", "DECIMATE")
            mod.decimate_type = "COLLAPSE"
            mod.ratio = ratio
            mod.use_collapse_triangulate = True
            with bpy.context.temp_override(object=o, active_object=o):
                bpy.ops.object.modifier_apply(modifier=mod.name)
        mw = o.matrix_world.copy()
        o.parent = None  # (the file's root goes; the piece keeps its place in the world)
        o.matrix_world = mw
        o.name = o.name + "_LOD1"
    print("own LOD1: %s, %d triangles (ratio %.3f)" % (", ".join(o.name for o in keep), sp.world_tris(keep), ratio))
    sp.export(path)


def put_own_lod1(path):
    """Swaps this scene's (the LOD file's) hull and turret LOD1 meshes for ours, each kept on its own object (its
    place, parent and children stay)."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    for src in new:
        dst = bpy.data.objects.get(src.name.split(".")[0])
        if dst is None or dst is src:
            dst = next((o for o in bpy.data.objects if o not in new and o.name == src.name.rsplit(".", 1)[0]), None)
        assert dst is not None, src.name
        mesh = src.data.copy()
        mesh.transform(dst.matrix_world.inverted() @ src.matrix_world)
        dst.data = mesh
    for o in [o for o in bpy.data.objects if o not in before]:
        bpy.data.objects.remove(o, do_unlink=True)
    os.remove(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("--budget", type=int, default=850000)
    ap.add_argument("--lod1", type=int, default=450000, help="the light body's hull and turret, thinned from the full model")
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    spec = json.load(open(os.path.join(a.src, KEY + ".json")))
    dst = os.path.join(a.out, KEY)
    os.makedirs(dst, exist_ok=True)

    sp.load(os.path.join(a.src, KEY + ".glb"))
    lo, hi = sp.bounds()
    shift = 0.5 * (lo[1] + hi[1])
    sp.centre(shift)
    rename()
    lo, hi = sp.bounds()
    t = thickness(bpy.data.objects["track_1_L"], bpy.data.objects["wheel_FL"])
    pitch = pitch_of(bpy.data.objects["track_1_L"])
    loops = {(u, s): unit_loop(bpy.data.objects["track_%d_%s" % (u, s)], 0.5 * t) for u in UNITS for s in "LR"}
    run1, _ = tp.arc(loops[(1, "L")])
    shoes = int(round(run1[-1] / pitch))
    allP = np.vstack(list(loops.values()))
    lamps = mp.lens_lamps(*tp.hull(lo, hi, allP))
    before, after = sp.decimate(a.budget)
    made = {}
    for u in UNITS:
        for s in "LR":
            made[(u, s)], _ = tp.split_shoes(bpy.data.objects["track_%d_%s" % (u, s)], loops[(u, s)], tp.arc(loops[(u, s)])[0], shoes, "%d_%s" % (u, s))
    section = section_of(spec, lo, hi, shift, loops, made, shoes)
    sp.export(os.path.join(dst, KEY + ".glb"))

    own = os.path.join(dst, "_own_lod1.glb")
    own_lod1(own, a.lod1)

    sp.load(os.path.join(a.src, KEY + "_lods.glb"))
    sp.centre(shift)
    rename()
    l2, h2 = sp.bounds()
    mp.lens_lamps(*tp.hull(l2, h2, allP))
    put_own_lod1(own)
    sp.export(os.path.join(dst, KEY + "_lods.glb"))

    spec["redline"] = section
    spec["track"] = {"shoes": shoes, "pitch": round(float(run1[-1]) / shoes, 4), "thickness": round(t, 4)}
    spec["frame"] = "glTF: metres, Y up, nose +Z, left (driver) +X. Centred on the overall length (bastille_prep.py)."
    json.dump(spec, open(os.path.join(dst, KEY + ".json"), "w"), indent=1)
    print(KEY, "near triangles", before, "->", after, "lamps", lamps, "shoes per unit", shoes, "pitch", round(pitch, 4),
          "thickness", round(t, 4), "loop", round(float(run1[-1]), 3), "physics radius", round(section["axles"][0]["tyre_radius"], 3))


if __name__ == "__main__":
    main()
