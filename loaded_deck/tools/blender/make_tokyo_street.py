"""Builds Loaded Deck's street kit in Blender, headless, as one glTF file.

    blender -b --python-exit-code 1 -P loaded_deck/tools/blender/make_tokyo_street.py -- loaded_deck/assets/models
    ... --preview <dir>            also renders every piece, and a street at night
    ... --only yatai,phone_box     just these (for previews: the kit is not written)

The texture sheets come from paint_tokyo_street.py, which runs first. The pieces are in
street_pieces.py. Blender 5.2 or later. No downloads, no AI-generated meshes or images.
Writes tokyo_street.gltf + tokyo_street.bin. docs/STREET-KIT.md lists the nodes.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from street_pieces import PIECES  # noqa: E402
from street_shapes import Piece  # noqa: E402

argv = sys.argv[sys.argv.index("--") + 1:]
OUT = os.path.abspath(argv[0])
PREVIEW = os.path.abspath(argv[argv.index("--preview") + 1]) if "--preview" in argv else None
ONLY = argv[argv.index("--only") + 1].split(",") if "--only" in argv else None
LIMIT = 8000  # triangles, one piece with all its nodes
FAR = 0.45  # the detail of the ".far" versions

SHEETS = ("street_wood", "street_metal", "street_print")
# Plain colours: (sRGB, roughness, glow strength, see-through)
PLAIN = {
    "glow_warm": ((1.0, 0.80, 0.52), 0.4, 6, False), "glow_mercury": ((0.88, 0.97, 1.0), 0.4, 6, False),
    "lens_green": ((0.10, 0.80, 0.55), 0.2, 0, False), "lens_amber": ((0.95, 0.60, 0.08), 0.2, 0, False),
    "lens_red": ((0.80, 0.06, 0.04), 0.2, 0, False), "lamp_red": ((1.0, 0.10, 0.05), 0.2, 5, False),
    "glass": ((0.62, 0.72, 0.72), 0.05, 0, True),
}


def linear(c):
    return tuple(((v + 0.055) / 1.055) ** 2.4 if v > 0.04045 else v / 12.92 for v in c) + (1.0,)


def materials():
    for name in SHEETS:
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        t, b = m.node_tree, m.node_tree.nodes["Principled BSDF"]

        def image(kind, srgb):
            n = t.nodes.new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(os.path.join(OUT, f"{name}_{kind}.jpg"))
            if not srgb:
                n.image.colorspace_settings.name = "Non-Color"
            return n.outputs["Color"]
        t.links.new(image("color", True), b.inputs["Base Color"])
        sep, nm = t.nodes.new("ShaderNodeSeparateColor"), t.nodes.new("ShaderNodeNormalMap")
        t.links.new(image("arm", False), sep.inputs[0])
        t.links.new(sep.outputs[1], b.inputs["Roughness"])
        t.links.new(sep.outputs[2], b.inputs["Metallic"])
        t.links.new(image("normal", False), nm.inputs["Color"])
        t.links.new(nm.outputs[0], b.inputs["Normal"])
    for name, (c, rough, glow, clear) in PLAIN.items():
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = linear(c)
        b.inputs["Roughness"].default_value = rough
        b.inputs["Emission Color"].default_value = linear(c)
        b.inputs["Emission Strength"].default_value = glow
        if clear:
            b.inputs["Alpha"].default_value = 0.22


def mesh_of(name, part):
    """One node. Game axes (y up, front +z) to Blender's (z up, front -y); the exporter turns them back."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([(v.x, -v.z, v.y) for v in part.verts], [], [p[0] for p in part.polys])
    mats = sorted({p[2] for p in part.polys})
    for m in mats:
        me.materials.append(bpy.data.materials[m])
    uv = me.uv_layers.new(name="UVMap")
    for poly, (_, uvs, m, smooth) in zip(me.polygons, part.polys):
        poly.material_index = mats.index(m)
        poly.use_smooth = smooth
        for li, c in zip(poly.loop_indices, uvs):
            uv.data[li].uv = c
    me.set_sharp_from_angle(angle=math.radians(50))
    bad = sum(1 for p in me.polygons if p.area < 1e-10)
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o, bad


def patch(path):
    """Points the exported materials at the shared sheets, and keeps the file tidy."""
    with open(path, encoding="utf-8") as f:
        g = json.load(f)
    g["images"], g["textures"], g["samplers"] = [], [], [{"magFilter": 9729, "minFilter": 9987, "wrapS": 10497, "wrapT": 10497}]

    def tex(sheet, kind):
        g["images"].append({"uri": f"{sheet}_{kind}.jpg", "mimeType": "image/jpeg"})
        g["textures"].append({"sampler": 0, "source": len(g["images"]) - 1})
        return {"index": len(g["textures"]) - 1}
    for m in g["materials"]:
        if m["name"] in SHEETS:
            arm = tex(m["name"], "arm")
            m["pbrMetallicRoughness"] = {"baseColorTexture": tex(m["name"], "color"), "metallicRoughnessTexture": arm}
            m["normalTexture"], m["occlusionTexture"] = tex(m["name"], "normal"), dict(arm)
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(g, f, ensure_ascii=False, separators=(",", ":"))


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    materials()
    built, rows, trouble = {}, [], []
    for name, fn in PIECES.items():
        if ONLY and name not in ONLY:
            continue
        for far in (False, True):
            k = Piece(name + (".far" if far else ""), FAR if far else 1.0)
            fn(k)
            if far and k.count() > 0.7 * built[name][1]:
                continue  # nothing to gain
            objs = []
            for part, p in k.parts.items():
                if not p.polys or (far and part):  # the far version borrows the near one's lit parts
                    continue
                o, bad = mesh_of(k.name + (f".{part}" if part else ""), p)
                objs.append(o)
                if bad:
                    trouble.append(f"{o.name}: {bad} empty faces")
            tris = k.count("") if far else k.count()
            if not far:
                built[name] = [objs, tris, None]
                vs = [v for p in k.parts.values() for v in p.verts]
                size = [max(v[i] for v in vs) - min(v[i] for v in vs) for i in range(3)]
                rows.append([name, tris, size, [n for n in k.parts if n], None])
                if tris >= LIMIT:
                    trouble.append(f"{name}: {tris} triangles, over {LIMIT}")
            else:
                built[name][2] = objs
                rows[-1][4] = tris
    for name, tris, s, parts, far in rows:
        print(f"PIECE | {name} | {tris} | {far or '-'} | {s[0]:.2f} x {s[1]:.2f} x {s[2]:.2f} | {' '.join(parts)}")
    print("TOTAL", len(rows), "pieces,", sum(r[1] for r in rows), "triangles")
    for t in trouble:
        print("TROUBLE", t)
    if any("over" in t for t in trouble):
        sys.exit(1)
    if not ONLY:
        path = os.path.join(OUT, "tokyo_street.gltf")
        bpy.ops.export_scene.gltf(filepath=path, export_format="GLTF_SEPARATE", export_apply=True, export_materials="EXPORT",
                                  export_image_format="NONE", export_texcoords=True, export_normals=True, export_yup=True,
                                  export_animations=False, export_skins=False, export_morph=False)
        patch(path)
        print("wrote", path)
    if PREVIEW:
        os.makedirs(PREVIEW, exist_ok=True)
        import street_preview
        street_preview.render(built, PREVIEW, full=not ONLY)


main()
