#!/usr/bin/env python3
"""A quick look at a machine's pack in a pose (the pieces placed as the game places them, sweep_machine.py's port of
posePieces), drawn by Blender's Cycles (CPU, a few samples) in the pack's own vertex colours: for checking a fix by eye.

    ufo-venv/bin/python -I tools/cars/newset/pose_view.py SLUG OUT.png --pose work:arm_lift=1,steer=25 \
        --eye X Y Z --at X Y Z [--lens 35] [--size 960x540] [--mark piece,piece]

Game frame: x left, y up, z forward. --mark paints those pieces red.
"""
import argparse
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402
from check import read, pack_folder  # noqa: E402
from sweep_machine import parse, pose_pieces  # noqa: E402


def to_blender(P):
    # game (x left, y up, z fwd) -> Blender (x, y, z up): x -> -x?, keep handedness: (x, z, y) mirrored
    return np.c_[-P[:, 0], P[:, 2], P[:, 1]]


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("slug")
    ap.add_argument("out")
    ap.add_argument("--pose", default="")
    ap.add_argument("--eye", nargs=3, type=float, required=True)
    ap.add_argument("--at", nargs=3, type=float, required=True)
    ap.add_argument("--lens", type=float, default=35.0)
    ap.add_argument("--size", default="960x540")
    ap.add_argument("--mark", default="")
    ap.add_argument("--hide", default="")
    ap.add_argument("--light", type=int, default=0, help="draw the light pack's step N (1-3) in place of the near pack")
    ap.add_argument("--cut", type=float, default=None, help="leave out every face above this height (a cutaway)")
    ap.add_argument("--cull", action="store_true", help="draw only the faces the game draws (their fronts), as it culls the backs")
    a = ap.parse_args(argv)
    pose = {}
    for kv in filter(None, a.pose.split(",")):
        k, v = kv.split("=")
        v = float(v)
        pose[k] = math.radians(v) if k == "steer" else v
    spec = parse(a.slug)
    posed = pose_pieces(spec, pose)
    near = read(os.path.join(pack_folder(a.slug), a.slug + ".near.carpack"))
    if a.light:
        lp = read(os.path.join(pack_folder(a.slug), a.slug + ".carpack"))
        step = "lp%d:" % a.light
        near = {k[len(step):]: v for k, v in lp.items() if k.startswith(step)}
        near.update({k: v for k, v in lp.items() if k in ("body", "glass") or k.startswith("glass_")})
    mark = set(filter(None, a.mark.split(",")))
    hide = set(filter(None, a.hide.split(",")))
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    mat = bpy.data.materials.new("vc")
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    attr = nt.nodes.new("ShaderNodeAttribute")
    attr.attribute_name = "c"
    nt.links.new(attr.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.6
    if a.cull:
        # (a back face lets the eye straight through, as the game's culling does: a hole where a face looks away)
        geo = nt.nodes.new("ShaderNodeNewGeometry")
        clear = nt.nodes.new("ShaderNodeBsdfTransparent")
        mix = nt.nodes.new("ShaderNodeMixShader")
        out = nt.nodes["Material Output"]
        nt.links.new(geo.outputs["Backfacing"], mix.inputs["Fac"])
        nt.links.new(bsdf.outputs["BSDF"], mix.inputs[1])
        nt.links.new(clear.outputs["BSDF"], mix.inputs[2])
        nt.links.new(mix.outputs["Shader"], out.inputs["Surface"])
    glass = bpy.data.materials.new("glass")
    glass.use_nodes = True
    gb = glass.node_tree.nodes["Principled BSDF"]
    gb.inputs["Base Color"].default_value = (0.5, 0.6, 0.7, 1)
    gb.inputs["Alpha"].default_value = 0.25
    for nm, m in near.items():
        base = nm[6:] if nm.startswith("glass_") else nm
        if base in hide:
            continue
        P = m["P"].astype(float)
        if base in posed:
            T, S = posed[base]
            P = P @ T.T + S
        T = m["T"]
        if a.cut is not None:
            T = T[P[T].mean(1)[:, 1] < a.cut]
        m = dict(m, T=T)
        me = bpy.data.meshes.new(nm)
        # (Blender's frame is the game's mirrored: a face's winding turns over with it)
        me.from_pydata([tuple(p) for p in to_blender(P)], [], [tuple(int(i) for i in t) for t in m["T"]])
        C = np.tile([0.85, 0.1, 0.1], (len(P), 1)) if base in mark else m["C"]
        col = me.color_attributes.new("c", "FLOAT_COLOR", "POINT")
        rgba = np.c_[C, np.ones(len(C))].astype(np.float32)
        col.data.foreach_set("color", rgba.ravel())
        me.materials.append(glass if nm.startswith("glass_") else mat)
        ob = bpy.data.objects.new(nm, me)
        sc.collection.objects.link(ob)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    sc.collection.objects.link(cam)
    eye = Vector(to_blender(np.array([a.eye]))[0])
    at = Vector(to_blender(np.array([a.at]))[0])
    cam.location = eye
    cam.rotation_euler = (at - eye).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = a.lens
    cam.data.clip_start = 0.02
    sc.camera = cam
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = True
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.0
    sun.rotation_euler = (0.7, 0.2, 0.8)
    sc.collection.objects.link(sun)
    w, h = (int(x) for x in a.size.split("x"))
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.film_transparent = False
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.55, 0.6, 0.66, 1)
    sc.world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
    sc.render.filepath = os.path.abspath(a.out)
    bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main(sys.argv[1:])
