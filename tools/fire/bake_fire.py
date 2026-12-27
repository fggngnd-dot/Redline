# Bakes one of the car fire's flame simulations in Blender (Mantaflow gas +
# fire) into a .uni cache:
# render_flipbook.py then ray-marches it from the side into the game's
# looping flipbook. Run both with tools/fire/bake.sh (README.md).
#
#   blender -b --factory-startup --python tools/fire/bake_fire.py -- NAME OUT_DIR [--preview]
#
# NAME is one of SIMS below. --preview: half the resolution, for trying
# settings. Blender 4.x.
import bpy, sys, os, math

SIMS = {
    # A big rolling fire out of an engine bay or a cabin: a wide, broken-up
    # source, lots of fuel, curling as it climbs, soot at the top.
    'engine': dict(width=1.8, res=224, emitter=('box', (1.0, 0.8, 0.16), 0.2), fuel=3.0, temp=2.4,
                   burn=0.22, smoke=2.6, vort=0.32, flame_vort=0.9, warm=70),
    # Licks out of a window or a wheel arch: a slot-shaped source, a tall
    # tongue that sways and tears at its tip.
    'licks': dict(width=1.5, res=136, emitter=('box', (0.7, 0.22, 0.08), 0.14), fuel=2.6, temp=2.3,
                  burn=0.24, smoke=1.1, vort=0.38, flame_vort=1.2, warm=56),
    # Small flames on the ground or round a melting tyre.
    'small': dict(width=0.9, res=104, emitter=('box', (0.42, 0.34, 0.07), 0.08), fuel=2.0, temp=1.9,
                  burn=0.34, smoke=0.8, vort=0.3, flame_vort=1.0, warm=44),
    # Wisps torn off the top: a source that pulses, so flames break away.
    'wisps': dict(width=1.3, res=120, emitter=('box', (0.55, 0.4, 0.1), 0.12), fuel=2.6, temp=2.2,
                  burn=0.28, smoke=1.0, vort=0.45, flame_vort=1.4, warm=56, pulse=(9, 6)),
    # The smoke column over a burning car, a fuel fire or a building (render_flipbook.py --smoke):
    # thick soot only, no flame, rising hot off a wide, broken source and rolling over itself as it
    # climbs. It doesn't thin out in the frame: the game stacks these up the column and fades them.
    'plume': dict(width=6.0, res=168, emitter=('box', (0.9, 0.7, 0.3), 0.25), fuel=0.8, temp=2.8,
                  burn=0.3, smoke=4.0, vort=0.6, flame_vort=0.5, warm=58, density=1.0, time_scale=2.4, lift=2.6,
                  alpha=0.1, beta=2.6, dissolve=0),
}
LOOP = 32   # frames in the loop
FADE = 12   # frames crossfaded at its end (render_flipbook.py)

argv = sys.argv[sys.argv.index('--') + 1:]
name, out = argv[0], argv[1]
preview = '--preview' in argv
S = SIMS[name]
os.makedirs(out, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.fps = 24
W = S['width']
H = 2.0 * W
first = 1
last = S['warm'] + LOOP + 2
scene.frame_start, scene.frame_end = first, last

# The domain: W x W x 2W, standing on the ground.
bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0, 0, H / 2))
dom = bpy.context.object
dom.scale = (W, W, H)
bpy.ops.object.transform_apply(scale=True)
fm = dom.modifiers.new('Fire', 'FLUID')
fm.fluid_type = 'DOMAIN'
d = fm.domain_settings
d.domain_type = 'GAS'
d.resolution_max = max(24, S['res'] // (2 if preview else 1))
d.use_adaptive_domain = False
d.vorticity = S['vort']
if 'time_scale' in S:
    # (Blender 4.0's solver here starts over at about frame 90, emptying a slow column: the
    # plume runs faster so it fills its domain and loops well before that.)
    d.time_scale = S['time_scale']
d.alpha = S.get('alpha', 0.6)  # smoke weighs the plume down a little
d.beta = S.get('beta', 1.6)    # heat lifts it
d.burning_rate = S['burn']
d.flame_smoke = S['smoke']
d.flame_vorticity = S['flame_vort']
d.flame_ignition = 1.1
d.flame_max_temp = 2.6
d.flame_smoke_color = (0.06, 0.055, 0.05)
d.use_dissolve_smoke = S.get('dissolve', 1) != 0
d.dissolve_speed = 24 if name != 'engine' else 40  # frames: the soot thins fast, the game's own smoke column takes over above
d.use_noise = False  # (Blender 4.0's noise pass wrote empty grids here; the base grids are rendered with a light blur instead)
d.noise_scale = 2
d.noise_strength = 1.4
# Changing a domain setting frees its cache, and the default folder of an unsaved
# file is the temp folder itself: bake.sh points TMPDIR at a scratch folder of
# its own (once, run without it, this emptied all of /tmp). Set the real
# folder only after the settings (set first, the bake fails).
assert os.environ.get('TMPDIR', '/tmp').rstrip('/') != '/tmp', 'run through bake.sh (TMPDIR)'
d.cache_directory = os.path.join(out, 'cache')
for sub in ('config', 'data', 'noise'):
    os.makedirs(os.path.join(d.cache_directory, sub), exist_ok=True)  # (the bake fails on a first run otherwise)
d.cache_type = 'MODULAR'
d.cache_data_format = 'UNI'  # read by render_flipbook.py
d.cache_noise_format = 'UNI'
d.cache_frame_start, d.cache_frame_end = first, last
for side in ('use_collision_border_front', 'use_collision_border_back', 'use_collision_border_right',
             'use_collision_border_left', 'use_collision_border_top'):
    if hasattr(d, side):
        setattr(d, side, False)
if hasattr(d, 'use_collision_border_bottom'):
    d.use_collision_border_bottom = True

# The source, near the floor.
kind = S['emitter']
if kind[0] == 'box':
    # Not one block but a scatter of lumps inside it (seeded): fuel burning
    # in patches, so the flames come up in separate tongues.
    import random
    rnd = random.Random(sum(map(ord, name)))
    sx, sy, sz = kind[1]
    parts = []
    for i in range(9):
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(rnd.uniform(-0.38, 0.38) * sx, rnd.uniform(-0.38, 0.38) * sy,
                                                            kind[2] + rnd.uniform(-0.3, 0.6) * sz))
        o = bpy.context.object
        o.scale = (sx * rnd.uniform(0.18, 0.34), sy * rnd.uniform(0.25, 0.45), sz * rnd.uniform(0.6, 1.2))
        parts.append(o)
    bpy.ops.object.select_all(action='DESELECT')
    for o in parts:
        o.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    src = bpy.context.object
else:
    bpy.ops.mesh.primitive_cylinder_add(radius=kind[1], depth=0.06, location=(0, 0, kind[2]))
    src = bpy.context.object
bpy.ops.object.transform_apply(scale=True)
src.hide_render = True
sm = src.modifiers.new('Flow', 'FLUID')
sm.fluid_type = 'FLOW'
f = sm.flow_settings
f.flow_type = S.get('flow', 'BOTH')
f.flow_behavior = 'INFLOW'
f.flow_source = 'MESH'
f.fuel_amount = S['fuel']
f.temperature = S['temp']
f.density = S.get('density', 0.6)
f.smoke_color = (0.05, 0.045, 0.04)
f.surface_distance = 0.04
f.subframes = 1
if 'lift' in S:  # the plume leaves its source already rising (m/s)
    f.use_initial_velocity = True
    f.velocity_coord = (0.0, 0.0, S['lift'])
if 'pulse' in S:
    on, off = S['pulse']
    t = first
    # A fire pulses its fuel; a smoke column (flow SMOKE) its soot, so the column comes in puffs.
    prop = 'density' if S.get('flow') == 'SMOKE' else 'fuel_amount'
    high = S['density'] if prop == 'density' else S['fuel']
    low = high * S['pulse_low'] if 'pulse_low' in S else 0.05
    while t <= last:
        setattr(f, prop, high)
        f.keyframe_insert(prop, frame=t)
        f.keyframe_insert(prop, frame=t + on - 1)
        setattr(f, prop, low)
        f.keyframe_insert(prop, frame=t + on + 1)
        f.keyframe_insert(prop, frame=t + on + off - 1)
        t += on + off
for fc in (f.id_data.animation_data.action.fcurves if f.id_data.animation_data else []):
    for k in fc.keyframe_points:
        k.interpolation = 'LINEAR'

bpy.context.view_layer.objects.active = dom
with bpy.context.temp_override(object=dom, active_object=dom):
    print('[fire] baking', name, flush=True)
    for _ in range(3):  # the first evaluation of a fresh domain sometimes trips over a grid not made yet
        try:
            bpy.context.view_layer.update()
            break
        except SystemError as e:
            print('[fire] (evaluating again:', e, ')', flush=True)
    bpy.ops.fluid.bake_data()

print('[fire] baked', name, 'frames', first, last, 'loop starts at', S['warm'], flush=True)
