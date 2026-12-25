"""Thins a handed-over car's full .glb to the game's budget the way the first-24 package's export.py does: the
outside (paint, glass, lamps, chrome, badges, tyres, rims) is kept as it is, and everything else (engine,
cabin, underside, fittings) is collapsed until the whole car fits.

    python tools/cars/newset/thin.py IN.glb OUT.glb [--budget 860000]

Needs Blender's Python module (bpy). Node names, the piece hierarchy, materials and the frame stay as they were.
"""
import argparse
import sys

import bpy

OUTSIDE = ("paint", "paint2", "glass", "glass_dark", "lens", "lens_red", "lens_amber", "lens_blue", "chrome", "frit", "mirror",
           "plate", "tire", "rim", "rim_lip", "rubber", "reflector", "gloss_black")
OUTSIDE_START = ("badge", "led_", "lamp_", "neon")
# Pieces whose every triangle counts as outside: they're seen up close by the driver or whole from outside.
WHOLE = ("wiper", "needle", "steering_wheel")


def outside(name):
    return name in OUTSIDE or name.startswith(OUTSIDE_START)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--budget", type=int, default=860000)
    a = ap.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=a.src)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    tri = lambda o: sum(len(p.vertices) - 2 for p in o.data.polygons)  # noqa: E731
    total = sum(tri(o) for o in meshes)
    kit = {}
    for o in meshes:
        if o.name.startswith(WHOLE):
            continue
        names = [s.material.name.split(".")[0] if s.material else "" for s in o.material_slots]
        keep = [i for i, n in enumerate(names) if not outside(n)]
        faces = [p for p in o.data.polygons if p.material_index in keep]
        if faces:
            kit[o.name] = (o, faces)
    kit_tris = sum(sum(len(p.vertices) - 2 for p in f) for _, f in kit.values())
    if total <= a.budget or not kit_tris:
        ratio = 1.0
    else:
        ratio = max(0.15, (a.budget - (total - kit_tris)) / kit_tris)
    print("thin: %d triangles, %d inside/underneath, collapsing those to %.2f" % (total, kit_tris, ratio))
    if ratio < 1.0:
        for o, faces in kit.values():
            vg = o.vertex_groups.new(name="kit")
            # (Only the points no outside face uses: the outside's edges stay where they are.)
            keep_ids = {i for i, n in enumerate(o.material_slots) if outside(n.material.name.split(".")[0] if n.material else "")}
            fixed = {v for p in o.data.polygons if p.material_index in keep_ids for v in p.vertices}
            ids = sorted({v for p in faces for v in p.vertices} - fixed)
            vg.add(ids, 1.0, "REPLACE")
            out = sorted(set(range(len(o.data.vertices))) - set(ids))
            if out:
                vg.add(out, 0.0, "REPLACE")
            m = o.modifiers.new("thin", "DECIMATE")
            m.decimate_type = "COLLAPSE"
            # (The modifier's ratio is the whole object's: its outside stays, so aim the whole at outside + ratio x inside.)
            k = sum(len(p.vertices) - 2 for p in faces)
            m.ratio = (tri(o) - k + ratio * k) / tri(o)
            m.vertex_group = "kit"
            m.vertex_group_factor = 1000.0
            m.use_collapse_triangulate = True
            bpy.context.view_layer.objects.active = o
            bpy.ops.object.modifier_apply(modifier="thin")
    after = sum(tri(o) for o in meshes)
    print("thin: %d -> %d triangles" % (total, after))
    bpy.ops.export_scene.gltf(filepath=a.dst, export_format="GLB", export_yup=True, export_extras=True, export_apply=False)


if __name__ == "__main__":
    main()
