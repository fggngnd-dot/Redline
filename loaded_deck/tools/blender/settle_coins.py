"""Drops the kit's loose coins with real rigid-body physics and writes down where they
come to rest, so that no coin in a jar, cup or tray passes through another.

    blender -b -P settle_coins.py

Writes coins_at_rest.json next to this file; fk_machines reads it. Run it again only
when a container's shape changes. The world is simulated 40 times life size, because
the solver is not happy with things 2 mm thick.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

from fk_geo import R, T, flat, to_blender  # noqa: E402
from fk_machines import COIN_E, COIN_R, JAR, jar_walls, payout_cup, scoop_sheet  # noqa: E402

K = 40.0
SLACK = 0.00012  # coins are simulated this much bigger all round, so the drawn ones never quite touch
G2B = np.array([[1, 0, 0, 0], [0, 0, -1, 0], [0, 1, 0, 0], [0, 0, 0, 1.0]])


def body(name, v, f, kind, shape, friction):
    me = bpy.data.meshes.new(name)
    me.from_pydata((to_blender(v) * K).tolist(), [], [tuple(int(a) for a in q) for q in f])
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.rigidbody.object_add(type=kind)
    o.select_set(False)
    rb = o.rigid_body
    rb.collision_shape = shape
    rb.friction, rb.restitution = friction, 0.15
    rb.use_margin, rb.collision_margin = True, 0.0 if shape == "MESH" else 0.004
    return o


def settle(walls, starts, frames=420):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    bpy.ops.rigidbody.world_add()
    w = sc.rigidbody_world
    w.substeps_per_frame, w.solver_iterations = 60, 80
    w.point_cache.frame_end = frames
    sc.frame_end = frames
    for i, p in enumerate(flat(walls)):
        body(f"wall{i}", p.v, p.f, "PASSIVE", "MESH", 0.35)
    n, r, e = 40, COIN_R + SLACK, COIN_E + SLACK
    v = [(r * math.cos(2 * math.pi * i / n), s * e, r * math.sin(2 * math.pi * i / n)) for s in (-1, 1) for i in range(n)]
    f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, n + i, n + (i + 1) % n, (i + 1) % n) for i in range(n)]
    coins = []
    for i, m in enumerate(starts):
        o = body(f"coin{i}", np.array(v), f, "ACTIVE", "CONVEX_HULL", 0.30)
        o.rigid_body.mass = 1.0
        o.rigid_body.linear_damping, o.rigid_body.angular_damping = 0.08, 0.25
        q = G2B @ m @ G2B.T
        q[:3, 3] *= K
        o.matrix_world = Matrix(q.tolist())
        coins.append(o)
    out = []
    for k in range(1, frames + 1):
        sc.frame_set(k)
        if k in (frames - 10, frames):
            dg = bpy.context.evaluated_depsgraph_get()
            pose = []
            for o in coins:
                q = np.array(o.evaluated_get(dg).matrix_world)
                q[:3, 3] /= K
                pose.append(G2B.T @ q @ G2B)
            out.append(pose)
    return out[-1], [float(np.linalg.norm(a[:3, 3] - b[:3, 3])) for a, b in zip(*out)]


def depth(a, b):
    """How far coin a's rims reach inside coin b, in metres (0 = clear)."""
    t = np.arange(96) * 2 * math.pi / 96
    worst = 0.0
    for r in (COIN_R, COIN_R * 0.7, COIN_R * 0.35):
        for s in (-1, 1):
            p = np.stack([r * np.cos(t), np.full(96, s * COIN_E), r * np.sin(t), np.ones(96)])
            q = np.linalg.inv(b) @ a @ p
            d = np.minimum(COIN_R - np.hypot(q[0], q[2]), COIN_E - np.abs(q[1]))
            worst = max(worst, float(d.max()))
    return worst


def clash(ms):
    w = 0.0
    for i, a in enumerate(ms):
        for j, b in enumerate(ms):
            if i != j and np.linalg.norm(a[:3, 3] - b[:3, 3]) < 2.1 * COIN_R:
                w = max(w, depth(a, b))
    return w


def tumble(rng, x, y, z, lie=90.0):
    return T(x, y, z) @ R("y", rng.uniform(0, 360)) @ R("x", rng.uniform(-lie, lie)) @ R("y", rng.uniform(0, 360))


def main():
    rng = np.random.default_rng(64)
    done = {}
    jobs = {
        "jar": (jar_walls(tall=1.2), [T(rng.uniform(-0.066, 0.066), 1.03 + 0.0135 * i, 0.107) @ R("z", rng.uniform(0, 360)) @ R("x", 90 + rng.uniform(-10, 10)) @ R("y", rng.uniform(0, 360)) for i in range(JAR["coins"])]),
        "cup": ([payout_cup()], [tumble(rng, rng.uniform(-0.035, 0.035), 0.85 + 0.03 * i, 0.165 + rng.uniform(-0.01, 0.02), 60) for i in range(5)]),
        "tray": (scoop_sheet(0.012), [tumble(rng, x, 0.60 + 0.012 * i, 0.285 + rng.uniform(-0.03, 0.03), 40) for i, x in enumerate((-0.11, -0.085, -0.06, 0.02, 0.055, 0.075, 0.10, 0.12, -0.09))]),
    }
    for name, (walls, starts) in jobs.items():
        ms, moved = settle(walls, starts)
        low = {"jar": 0.905, "cup": 0.76, "tray": 0.52}[name]
        kept = [m for m in ms if m[1, 3] > low]
        drift = max(d for m, d in zip(ms, moved) if m[1, 3] > low)
        print(f"{name}: {len(kept)} of {len(ms)} coins at rest, still moving {drift * 1000:.3f} mm, deepest overlap {clash(kept) * 1000:.3f} mm, "
              f"top {max(m[1, 3] for m in kept):.3f}", flush=True)
        done[name] = [[round(float(q), 6) for q in m[:3].ravel()] for m in kept]
    with open(os.path.join(HERE, "coins_at_rest.json"), "w", encoding="utf-8", newline="\n") as fh:
        json.dump(done, fh, separators=(",", ":"))
        fh.write("\n")


main()
