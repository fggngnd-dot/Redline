# A cross-flow radiator: aluminium core of flat tubes with louvred fin rows between, plastic end tanks with filler
# neck, upper/lower hose necks, drain cock, mounting pegs with rubber bushes. Units m; X across, Y up, Z forward.
import bpy, bmesh, math
from mathutils import Vector, Matrix
def mat(name, rgb, metal=0.0, rough=.5):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*rgb, 1); b.inputs['Metallic'].default_value = metal; b.inputs['Roughness'].default_value = rough
    m.diffuse_color = (*rgb, 1); m.metallic = metal; m.roughness = rough
    return m
def box(bm, c, s):
    r = bmesh.ops.create_cube(bm, size=1)['verts']
    for v in r: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
def rbox(bm, c, s, r=.01, seg=3):
    res = bmesh.ops.create_cube(bm, size=1); vs = res['verts']
    for v in vs: v.co = Vector((c[0] + v.co.x * s[0], c[1] + v.co.y * s[1], c[2] + v.co.z * s[2]))
    bmesh.ops.bevel(bm, geom=list({e for v in vs for e in v.link_edges}), offset=min(r, min(s) * .45), segments=seg, affect='EDGES', profile=.5)
def cyl(bm, a, b, r, seg=16):
    a, b = Vector(a), Vector(b); d = b - a
    res = bmesh.ops.create_cone(bm, cap_ends=True, segments=seg, radius1=r, radius2=r, depth=d.length)
    rot = d.normalized().to_track_quat('Z', 'Y').to_matrix().to_4x4()
    bmesh.ops.transform(bm, matrix=Matrix.Translation((a + b) / 2) @ rot, verts=res['verts'])
def part(name, build, m):
    bm = bmesh.new(); build(bm)
    for f in bm.faces: f.smooth = True
    for e in bm.edges:                                   # hard edges stay hard (cylinder caps, box corners), curves smooth
        if not e.is_manifold or e.calc_face_angle(0) > math.radians(35): e.smooth = False
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    ob = bpy.data.objects.new(name, me); ob.data.materials.append(m); bpy.context.scene.collection.objects.link(ob); return ob
def radiator(w=.66, h=.42, core_d=.026, tube_pitch=.0105, fin_pitch=.0022):
    alu = mat('alu', (.62, .63, .64), .9, .45); fin = mat('fin', (.50, .51, .52), .8, .6); tank = mat('tank', (.06, .06, .065), 0, .55)
    rub = mat('rubber', (.03, .03, .03), 0, .8); brass = mat('brass', (.60, .48, .24), 1, .35)
    cw = w - .09
    def core(bm):
        n = int(h / tube_pitch)
        for i in range(n):                      # flat tubes across
            y = -h / 2 + (i + .5) * tube_pitch
            box(bm, (0, y, 0), (cw, .0016, core_d))
    def fins(bm):                                # zig-zag fin rows between tubes (seen as the fine louvred face)
        n = int(h / tube_pitch)
        for i in range(n - 1):
            y0 = -h / 2 + (i + 1) * tube_pitch
            k = int(cw / fin_pitch)
            verts = []
            for j in range(k + 1):
                x = -cw / 2 + j * fin_pitch; yy = y0 + (.0042 if j % 2 else -.0042)
                verts.append((bm.verts.new((x, yy, -core_d / 2)), bm.verts.new((x, yy, core_d / 2))))
            for j in range(k):
                bm.faces.new((verts[j][0], verts[j + 1][0], verts[j + 1][1], verts[j][1]))
    def tanks(bm):
        for s in (-1, 1):
            rbox(bm, (s * (cw / 2 + .022), 0, 0), (.044, h + .02, core_d + .018), .012, 4)
            for k in range(7):                          # the moulded stiffening ribs across the tank
                box(bm, (s * (cw / 2 + .030), -h / 2 + .04 + k * (h - .08) / 6, 0), (.030, .004, core_d + .024))
            for yy in (-h / 2 + .02, h / 2 - .02):    # crimped header strips
                box(bm, (s * (cw / 2 + .002), yy * 1.0, 0), (.006, .012, core_d + .022))
        box(bm, (0, h / 2 + .006, 0), (cw, .012, core_d + .004))   # top and bottom side plates
        box(bm, (0, -h / 2 - .006, 0), (cw, .012, core_d + .004))
    def necks(bm):
        cyl(bm, (-(cw / 2 + .022), h / 2 - .06, 0), (-(cw / 2 + .022) - .06, h / 2 - .06, 0), .019)   # upper hose neck
        cyl(bm, ((cw / 2 + .022), -h / 2 + .06, 0), ((cw / 2 + .022) + .06, -h / 2 + .06, 0), .021)   # lower
        cyl(bm, (-(cw / 2 + .022), h / 2 + .01, 0), (-(cw / 2 + .022), h / 2 + .05, 0), .016)          # filler neck
    def cap(bm):
        cyl(bm, (-(cw / 2 + .022), h / 2 + .05, 0), (-(cw / 2 + .022), h / 2 + .062, 0), .022, 24)
    def pegs(bm):
        for s in (-1, 1):
            cyl(bm, (s * (cw / 2 + .022), -h / 2 - .01, 0), (s * (cw / 2 + .022), -h / 2 - .035, 0), .009)
    part('rad_core', core, alu); part('rad_fins', fins, fin); part('rad_tanks', tanks, tank); part('rad_necks', necks, tank)
    part('rad_cap', cap, brass); part('rad_pegs', pegs, rub)
for ob in list(bpy.data.objects): bpy.data.objects.remove(ob)
radiator()
for ob in bpy.context.scene.collection.objects: ob.rotation_euler = (math.radians(90), 0, 0)
sc = bpy.context.scene; sc.render.engine = 'BLENDER_WORKBENCH'; sc.display.shading.light = 'STUDIO'; sc.display.shading.color_type = 'MATERIAL'; sc.display.shading.show_cavity = True; sc.display.shading.show_specular_highlight = True
sc.render.resolution_x, sc.render.resolution_y = 900, 600
cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); sc.collection.objects.link(cam); sc.camera = cam
cam.location = (.55, -.85, .30)
tt = cam.constraints.new('TRACK_TO'); e = bpy.data.objects.new('aim', None); sc.collection.objects.link(e); tt.target = e; tt.track_axis = 'TRACK_NEGATIVE_Z'; tt.up_axis = 'UP_Y'
import sys; sc.render.filepath = sys.argv[-1]; bpy.ops.render.render(write_still=True)
