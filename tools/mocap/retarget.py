"""Retargets CMU motion capture (BVH, Bruce Hahne's 2010 MotionBuilder-friendly
conversion) onto Redline's 14-bone humanoid and writes .rmc clips.

    python tools/mocap/retarget.py <cmu-bvh-root> assets/motion

<cmu-bvh-root> holds data/NNN/NN_MM.bvh (e.g. a clone of
github.com/meshula/cmu-mocap). The clip list is clips.py. The data is from
mocap.cs.cmu.edu (free for research and commercial use; the database was
created with funding from NSF EIA-0196217).

How: every frame, each of our bones takes the rotation its CMU joint made
away from the CMU T-pose (frame 0), corrected by the fixed rotation between
our rest pose (arms down) and the T-pose (arms out). The root becomes a
smooth trajectory (ground position + heading) plus the pelvis's offset and
rotation relative to it. Walk and run cycles are cut at two left-foot
strikes and blended to loop seamlessly.

.rmc layout (little endian):
  char[4] "RMC1"; u16 bones(14); u16 flags (1 loop, 2 cycle); f32 fps;
  u32 frames; f32 speed (m/s along the heading); f32 distance (m per clip)
  per frame: f32 rootX, rootZ, rootYaw (relative to frame 0, metres/radians);
             i16 pelvis offset x,y,z (mm, heading frame, from the rest pelvis);
             i16 quat w,x,y,z * 32767 per bone (local, parent-relative).
"""
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bvh import BVH  # noqa: E402
import clips  # noqa: E402

# Our skeleton (engine/src/physics/Humanoid.cpp, 1.78 m reference).
BONES = ['pelvis', 'spine', 'chest', 'head', 'upperarm_l', 'forearm_l', 'upperarm_r', 'forearm_r',
         'thigh_l', 'shin_l', 'foot_l', 'thigh_r', 'shin_r', 'foot_r']
PARENT = [-1, 0, 1, 2, 2, 4, 2, 6, 0, 8, 9, 0, 11, 12]
OFFSET = np.array([[0, 0.955, 0], [0, 0.089, -0.033], [0, 0.274, -0.021], [0, 0.212, 0.062],
                   [0.192, 0.105, 0.069], [0, -0.259, 0], [-0.192, 0.105, 0.069], [0, -0.259, 0],
                   [0.112, -0.006, -0.011], [0, -0.438, 0], [0, -0.443, 0],
                   [-0.112, -0.006, -0.011], [0, -0.438, 0], [0, -0.443, 0]], dtype=float)
REST_DIR = [None, None, None, None, (0, -1, 0), (0, -1, 0), (0, -1, 0), (0, -1, 0),
            (0, -1, 0), (0, -1, 0), None, (0, -1, 0), (0, -1, 0), None]
# CMU joint whose rotation drives each bone, and the joint at the end of that segment.
SOURCE = [('Hips', None), ('LowerBack', 'Spine1'), ('Spine1', 'Neck'), ('Head', None),
          ('LeftArm', 'LeftForeArm'), ('LeftForeArm', 'LeftHand'),
          ('RightArm', 'RightForeArm'), ('RightForeArm', 'RightHand'),
          ('LeftUpLeg', 'LeftLeg'), ('LeftLeg', 'LeftFoot'), ('LeftFoot', None),
          ('RightUpLeg', 'RightLeg'), ('RightLeg', 'RightFoot'), ('RightFoot', None)]
PELVIS_REST_Y = 0.955
ANKLE_REST_Y = 0.955 - 0.006 - 0.438 - 0.443
OUT_FPS = 30.0


def rotation_between(a, b):
    a = np.asarray(a, float) / np.linalg.norm(a)
    b = np.asarray(b, float) / np.linalg.norm(b)
    v = np.cross(a, b)
    c = float(np.dot(a, b))
    if np.linalg.norm(v) < 1e-8:
        return np.eye(3)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k * (1.0 / (1.0 + c))


def roty(a):
    c, s = np.cos(a), np.sin(a)
    m = np.zeros(a.shape + (3, 3))
    m[..., 0, 0] = c; m[..., 0, 2] = s; m[..., 1, 1] = 1; m[..., 2, 0] = -s; m[..., 2, 2] = c
    return m


def mat_to_quat(m):
    """(N,3,3) -> (N,4) w,x,y,z with w >= 0."""
    q = np.zeros(m.shape[:-2] + (4,))
    t = m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2]
    for idx in np.ndindex(m.shape[:-2]):
        r = m[idx]
        tr = t[idx]
        if tr > 0:
            s = np.sqrt(tr + 1.0) * 2
            w, x, y, z = 0.25 * s, (r[2, 1] - r[1, 2]) / s, (r[0, 2] - r[2, 0]) / s, (r[1, 0] - r[0, 1]) / s
        elif r[0, 0] > r[1, 1] and r[0, 0] > r[2, 2]:
            s = np.sqrt(1.0 + r[0, 0] - r[1, 1] - r[2, 2]) * 2
            w, x, y, z = (r[2, 1] - r[1, 2]) / s, 0.25 * s, (r[0, 1] + r[1, 0]) / s, (r[0, 2] + r[2, 0]) / s
        elif r[1, 1] > r[2, 2]:
            s = np.sqrt(1.0 + r[1, 1] - r[0, 0] - r[2, 2]) * 2
            w, x, y, z = (r[0, 2] - r[2, 0]) / s, (r[0, 1] + r[1, 0]) / s, 0.25 * s, (r[1, 2] + r[2, 1]) / s
        else:
            s = np.sqrt(1.0 + r[2, 2] - r[0, 0] - r[1, 1]) * 2
            w, x, y, z = (r[1, 0] - r[0, 1]) / s, (r[0, 2] + r[2, 0]) / s, (r[1, 2] + r[2, 1]) / s, 0.25 * s
        v = np.array([w, x, y, z])
        v /= np.linalg.norm(v)
        q[idx] = v if v[0] >= 0 else -v
    return q


def quat_to_mat(q):
    w, x, y, z = q[..., 0], q[..., 1], q[..., 2], q[..., 3]
    m = np.zeros(q.shape[:-1] + (3, 3))
    m[..., 0, 0] = 1 - 2 * (y * y + z * z); m[..., 0, 1] = 2 * (x * y - w * z); m[..., 0, 2] = 2 * (x * z + w * y)
    m[..., 1, 0] = 2 * (x * y + w * z); m[..., 1, 1] = 1 - 2 * (x * x + z * z); m[..., 1, 2] = 2 * (y * z - w * x)
    m[..., 2, 0] = 2 * (x * z - w * y); m[..., 2, 1] = 2 * (y * z + w * x); m[..., 2, 2] = 1 - 2 * (x * x + y * y)
    return m


def slerp(a, b, t):
    d = np.sum(a * b, axis=-1, keepdims=True)
    b = np.where(d < 0, -b, b)
    d = np.abs(d)
    out = np.where(d > 0.9995, a + (b - a) * t, 0)
    th = np.arccos(np.clip(d, -1, 1))
    s = np.sin(th)
    with np.errstate(invalid='ignore', divide='ignore'):
        sl = (np.sin((1 - t) * th) * a + np.sin(t * th) * b) / np.where(s < 1e-6, 1, s)
    out = np.where(d > 0.9995, out, sl)
    return out / np.linalg.norm(out, axis=-1, keepdims=True)


def smooth(x, window):
    if window < 2:
        return x
    k = np.ones(window) / window
    pad = window // 2
    xp = np.concatenate([np.repeat(x[:1], pad, 0), x, np.repeat(x[-1:], window - 1 - pad, 0)])
    return np.stack([np.convolve(xp[:, i], k, mode='valid') for i in range(x.shape[1])], 1) if x.ndim > 1 \
        else np.convolve(xp, k, mode='valid')


def pin_drift(hips, seconds=2.0):
    """Takes the slow wander out of a standing take (people shuffling about
    the capture floor) so a looping activity stays on its spot: the hips keep
    their sway, minus the drift of a moving average."""
    win = max(3, int(OUT_FPS * seconds) | 1)
    flat = hips * np.array([1, 0, 1])
    drift = smooth(flat, win)
    return hips - drift + drift.mean(0)


def retarget(bvh_path, start, end, mirror=False, feet_from_toes=False):
    b = BVH(bvh_path)
    R, P = b.fk()
    I = b.index
    j = b.joints
    # Scale: our hip-to-ankle length over theirs.
    def seglen(name):
        return np.linalg.norm(j[I[name]].offset)
    src_leg = seglen('LeftLeg') + seglen('LeftFoot')
    scale = (0.438 + 0.443) / src_leg
    P = P * scale
    # Frame 0 is the T-pose.
    RT = R[0]
    PT = P[0]
    fps = 1.0 / b.frame_time
    f0 = max(1, int(round(start * fps)))
    f1 = b.frames if end is None or end <= 0 else min(b.frames, int(round(end * fps)) + 1)
    R = R[f0:f1]
    P = P[f0:f1]
    # Resample to 30 fps.
    n_out = int(np.floor((f1 - f0 - 1) / fps * OUT_FPS)) + 1
    src_t = np.arange(n_out) / OUT_FPS * fps
    lo = np.clip(np.floor(src_t).astype(int), 0, len(R) - 1)
    hi = np.clip(lo + 1, 0, len(R) - 1)
    a = (src_t - lo)[:, None]

    corr = []
    for bi, (src, end_j) in enumerate(SOURCE):
        if REST_DIR[bi] is not None and end_j is not None:
            tdir = PT[I[end_j]] - PT[I[src]]
            corr.append(rotation_between(REST_DIR[bi], tdir))
        else:
            corr.append(np.eye(3))

    world = np.zeros((n_out, 14, 3, 3))
    for bi, (src, _) in enumerate(SOURCE):
        d_lo = R[lo, I[src]] @ RT[I[src]].T
        d_hi = R[hi, I[src]] @ RT[I[src]].T
        q = slerp(mat_to_quat(d_lo), mat_to_quat(d_hi), a)
        world[:, bi] = quat_to_mat(q) @ corr[bi]
    if feet_from_toes:
        # Feet from where the toes point (swing only): some takes' foot joints
        # roll half round for a few frames (marker swaps); the toes don't.
        for bi, foot, toe in ((10, 'LeftFoot', 'LeftToeBase'), (13, 'RightFoot', 'RightToeBase')):
            rest = PT[I[toe]] - PT[I[foot]]
            now = (P[lo, I[toe]] - P[lo, I[foot]]) * (1 - a) + (P[hi, I[toe]] - P[hi, I[foot]]) * a
            for k in range(n_out):
                world[k, bi] = rotation_between(rest, now[k])
    hips = P[lo, I['Hips']] * (1 - a) + P[hi, I['Hips']] * a
    ankles = np.minimum(P[lo, I['LeftFoot'], 1], P[lo, I['RightFoot'], 1])
    ground = np.percentile(ankles, 3) - ANKLE_REST_Y

    if mirror:
        # Swap sides and reflect across the YZ plane (x -> -x).
        S = np.diag([-1.0, 1.0, 1.0])
        world = S @ world @ S
        world = world[:, [0, 1, 2, 3, 6, 7, 4, 5, 11, 12, 13, 8, 9, 10]]
        hips = hips * np.array([-1, 1, 1])
    hips[:, 1] -= ground
    return world, hips


def heading(world):
    """Smoothed facing (radians) of every frame of a take."""
    fwd = world[:, 0] @ np.array([0, 0, 1.0])
    return smooth(np.unwrap(np.arctan2(fwd[:, 0], fwd[:, 2])), int(OUT_FPS * 0.9) | 1)


def cycle_clip(world, hips, a, b, lead):
    """Frames [a - lead, b) of a walk or run as a cycle from strike a to strike b.
    The root runs in a straight line at an even pace from the hips at a to the
    hips at b (heading smoothed over the whole take, so the ends aren't bent by
    the edges of the cut): the pelvis keeps the stride's own surge and sway, and
    a foot on the ground stays where it is when the game moves the root evenly."""
    end = min(b, len(hips) - 1)
    smooth_yaw = heading(world)
    idx0 = np.arange(a - lead, b)
    yaw = smooth_yaw[a] + (idx0 - a) * (smooth_yaw[end] - smooth_yaw[a]) / max(end - a, 1)
    step = (hips[end] - hips[a]) * np.array([1, 0, 1]) / max(end - a, 1)
    idx = np.arange(a - lead, b)
    root = hips[a] * np.array([1, 0, 1]) + np.outer(idx - a, step)
    return to_clip(world[a - lead:b], hips[a - lead:b], 'move', yaw=yaw, root=root)


def to_clip(world, hips, mode, yaw=None, root=None):
    n = len(world)
    fwd = world[:, 0] @ np.array([0, 0, 1.0])
    if yaw is not None:
        pass
    elif mode in ('fixed', 'first'):
        # Heading and root from the last frame (getting up, sitting down...) or
        # the first (standing up from a seat: the seat stays where it was).
        k = -1 if mode == 'fixed' else 0
        last = fwd[k]
        yaw = np.full(n, np.arctan2(last[0], last[2]))
        root = np.tile(hips[k] * np.array([1, 0, 1]), (n, 1))
    else:
        yaw = np.unwrap(np.arctan2(fwd[:, 0], fwd[:, 2]))
        win = int(OUT_FPS * (0.4 if mode == 'mm' else 0.9)) | 1
        yaw = smooth(yaw, win)
        root = smooth(hips * np.array([1, 0, 1]), win)
        if mode == 'still':
            yaw = np.full(n, np.mean(yaw))
            root = np.tile(root.mean(0), (n, 1))
    H = roty(yaw)
    Hinv = np.transpose(H, (0, 2, 1))
    local = np.zeros_like(world)
    local[:, 0] = Hinv @ world[:, 0]
    for bi in range(1, 14):
        local[:, bi] = np.transpose(world[:, PARENT[bi]], (0, 2, 1)) @ world[:, bi]
    pelvis = np.einsum('nij,nj->ni', Hinv, hips - root) - np.array([0, PELVIS_REST_Y, 0])
    # Root relative to frame 0, in frame 0's heading.
    H0inv = Hinv[0]
    rel = (root - root[0]) @ H0inv.T
    ryaw = yaw - yaw[0]
    return {'q': mat_to_quat(local), 'pelvis': pelvis, 'root': np.stack([rel[:, 0], rel[:, 2], ryaw], 1)}


def fk_positions(world, hips):
    n = len(world)
    pos = np.zeros((n, 14, 3))
    pos[:, 0] = hips
    for bi in range(1, 14):
        pos[:, bi] = pos[:, PARENT[bi]] + np.einsum('nij,j->ni', world[:, PARENT[bi]], OFFSET[bi])
    return pos


def left_strikes(world, hips, foot=10):
    """Frames where the left (or `foot`) foot is furthest ahead of the hips (heel strike)."""
    pos = fk_positions(world, hips)
    fwd = world[:, 0] @ np.array([0, 0, 1.0])
    fwd[:, 1] = 0
    fwd /= np.linalg.norm(fwd, axis=1, keepdims=True) + 1e-9
    ahead = np.sum((pos[:, foot] - pos[:, 0]) * fwd, axis=1)
    ahead = smooth(ahead, 5)
    strikes = []
    w = int(OUT_FPS * 0.15)
    for i in range(2, len(ahead) - 2):
        if ahead[i] == ahead[max(0, i - w):i + w + 1].max() and ahead[i] > np.percentile(ahead, 60):
            if not strikes or i - strikes[-1] > OUT_FPS * 0.4:
                strikes.append(i)
    return strikes


def make_cycle(world, hips):
    s = left_strikes(world, hips)
    if len(s) < 2:
        raise RuntimeError('no cycle found (strikes %s)' % s)
    q = mat_to_quat(world.reshape(-1, 3, 3)).reshape(len(world), 14, 4)
    best = None
    for k in range(len(s) - 1):
        a, b = s[k], s[k + 1]
        fade = max(3, (b - a) // 6)
        if a - fade < 0:
            fade = a
        if fade < 2:
            continue
        # How well the end pose matches the start (local rotations, heading free).
        err = np.sum(1 - np.abs(np.sum(q[a, 1:] * q[b, 1:], axis=-1)))
        # Prefer the middle of the take (steady pace).
        err += 0.02 * abs((a + b) / 2 - len(world) / 2) / OUT_FPS
        if best is None or err < best[0]:
            best = (err, a, b, fade)
    if best is None:
        raise RuntimeError('no full cycle (strikes %s)' % s)
    return best[1], best[2], best[3]


MIRROR_BONES = [0, 1, 2, 3, 6, 7, 4, 5, 11, 12, 13, 8, 9, 10]


def mirror_clip(clip):
    """Left <-> right in a clip's local data (reflection x -> -x)."""
    q = clip['q'][:, MIRROR_BONES].copy()
    q[..., 2] *= -1
    q[..., 3] *= -1
    p = clip['pelvis'].copy()
    p[:, 0] *= -1
    r = clip['root'].copy()
    r[:, 0] *= -1
    r[:, 2] *= -1
    return {'q': q, 'pelvis': p, 'root': r}


def half_cycle(world, hips):
    """A run too short for two left strikes: one stride from a right strike to
    the next left strike, followed by its mirror image (a symmetric cycle that
    starts at a left strike). Returns the clip and the stride length."""
    ls = left_strikes(world, hips, 10)
    rs = left_strikes(world, hips, 13)
    pairs = [(r, l) for r in rs for l in ls if 0.15 * OUT_FPS < l - r < 0.6 * OUT_FPS]
    if not pairs:
        raise RuntimeError('no stride (left %s right %s)' % (ls, rs))
    r, l = pairs[0]
    half = cycle_clip(world, hips, r, l, 0)
    m = mirror_clip(half)
    clip = {k: np.concatenate([m[k], half[k]]) for k in half}
    # Soften the two seams.
    n = len(clip['q'])
    for seam in (len(half['q']), n):
        for k in (-1, 0):
            i = (seam + k) % n
            j0, j1 = (i - 1) % n, (i + 1) % n
            clip['q'][i] = slerp(slerp(clip['q'][j0], clip['q'][j1], 0.5), clip['q'][i], 0.5)
            clip['pelvis'][i] = (clip['pelvis'][j0] + clip['pelvis'][j1] + 2 * clip['pelvis'][i]) / 4
    stride = float(np.linalg.norm(hips[l, [0, 2]] - hips[r, [0, 2]]))
    return clip, 2 * stride


def untwist(q, loop=False):
    """Keeps every limb's roll about its own length continuous. Some CMU
    takes snap an upper arm, forearm or thigh round its own axis in one
    frame (the bone still points the same way, so the marker solver didn't
    care); on a skinned body that twists the elbow or knee out sideways (the
    "arms sticking out" in vvslov's 12-19 playtest). A limb that rolls about
    its own length faster than any arm or leg can in one frame has that roll
    taken out (from there on), carrying what hangs off it along. For a loop,
    whatever roll that leaves between the last frame and the first is spread
    evenly over the clip, so the seam stays smooth. Works on local
    quaternions (n, 14, 4) in place; returns frames changed."""
    n = q.shape[0]
    local = quat_to_mat(q.reshape(-1, 4)).reshape(n, 14, 3, 3)

    def fk():
        w = np.zeros_like(local)
        w[:, 0] = local[:, 0]
        for bi in range(1, 14):
            w[:, bi] = w[:, PARENT[bi]] @ local[:, bi]
        return w

    axis = np.array([0.0, -1.0, 0.0])  # every limb's rest direction
    changed = 0
    for bi in range(14):  # parents before children
        if REST_DIR[bi] is None:
            continue
        world = fk()
        for k in range(1, n):
            delta = mat_to_quat((world[k - 1, bi].T @ world[k, bi])[None])[0]
            if delta[0] < 0:
                delta = -delta
            twist = 2.0 * np.arctan2(float(np.dot(delta[1:], axis)), float(delta[0]))
            if abs(twist) > 0.5:  # ~860 deg/s of roll: no arm or leg turns that fast about itself
                fix = quat_to_mat(np.array([[np.cos(-twist / 2), *(np.sin(-twist / 2) * axis)]]))[0]
                # The limb (and what hangs off it) turns back; the snap is gone from here on.
                local[k:, bi] = local[k:, bi] @ fix
                world[k:, bi] = world[k:, bi] @ fix
                changed += 1
        if loop and changed and n > 2:
            delta = mat_to_quat((world[n - 1, bi].T @ world[0, bi])[None])[0]
            if delta[0] < 0:
                delta = -delta
            seam = 2.0 * np.arctan2(float(np.dot(delta[1:], axis)), float(delta[0]))
            if abs(seam) > 0.05:
                for k in range(n):
                    a = seam * k / (n - 1)
                    local[k, bi] = local[k, bi] @ quat_to_mat(np.array([[np.cos(a / 2), *(np.sin(a / 2) * axis)]]))[0]
    if changed:
        q[:] = mat_to_quat(local.reshape(-1, 3, 3)).reshape(n, 14, 4)
    return changed


def qangle(a, b):
    return 2.0 * np.arccos(min(1.0, abs(float(np.dot(a, b)))))


def despike(q, jump=0.8, back=0.6, span=16, reach=40):
    """Mends single-joint glitches in the capture (a foot flipping half round
    for a few frames when markers swapped): a bone that jumps more than
    `jump` radians in one frame and comes back within `span` frames is
    slerped across the gap. A glitch at either end takes the nearest good
    frame. Returns how many frames were mended."""
    n, bones = q.shape[0], q.shape[1]
    mended = 0
    for b in range(bones):
        i = 1
        while i < n:
            if qangle(q[i, b], q[i - 1, b]) <= jump:
                i += 1
                continue
            good = q[i - 1, b]
            j = next((k for k in range(i + 1, min(n, i + reach + 1)) if qangle(q[k, b], good) < back), None)
            if j is None:
                if i <= span:      # the take starts mid-glitch: the frames before i are the odd ones
                    for k in range(i):
                        q[k, b] = q[i, b]
                    mended += i
                elif n - i <= span:  # ends mid-glitch
                    for k in range(i, n):
                        q[k, b] = good
                    mended += n - i
                i += 1
                continue
            end = q[j, b] if np.dot(q[j, b], good) >= 0 else -q[j, b]
            for k in range(i, j):
                q[k, b] = slerp(good, end, (k - i + 1) / (j - i + 1))
            mended += j - i
            i = j + 1
    return mended


def write_rmc(path, clip, flags, fps, speed, distance):
    q = np.clip(np.round(clip['q'] * 32767), -32767, 32767).astype('<i2')
    pel = np.clip(np.round(clip['pelvis'] * 1000), -32767, 32767).astype('<i2')
    root = clip['root'].astype('<f4')
    n = len(q)
    with open(path, 'wb') as f:
        f.write(b'RMC1')
        f.write(struct.pack('<HHfIff', 14, flags, fps, n, speed, distance))
        for i in range(n):
            f.write(root[i].tobytes())
            f.write(pel[i].tobytes())
            f.write(q[i].tobytes())


def build(src_root, out_dir, only=None):
    os.makedirs(out_dir, exist_ok=True)
    for spec in clips.CLIPS:
        name, file, start, end, mode = spec[:5]
        opts = spec[5] if len(spec) > 5 else {}
        if only and name not in only:
            continue
        subject = file.split('_')[0]
        path = os.path.join(src_root, 'data', '%03d' % int(subject), file + '.bvh')
        world, hips = retarget(path, start, end, mirror=opts.get('mirror', False), feet_from_toes=False)
        if opts.get('pin'):
            hips = pin_drift(hips)
        flags = 0
        # (Every clip is mended of marker-swap flips: below for move/fixed/still
        # takes, and these whole-take rotations for cycles and loops.)
        if mode in ('cycle', 'loop'):
            if mode == 'cycle':
                try:
                    a, b, fade = make_cycle(world, hips)
                except RuntimeError:
                    try:
                        clip, dist = half_cycle(world, hips)
                    except RuntimeError as e:
                        print('%-18s %-7s SKIPPED: %s' % (name, file, e))
                        continue
                    speed = dist / (len(clip['q']) / OUT_FPS)
                    write_rmc(os.path.join(out_dir, name + '.rmc'), clip, 3, OUT_FPS, speed, dist)
                    print('%-18s %-7s %4d frames %5.2f s  %5.2f m/s cycle (mirrored stride)' % (
                        name, file, len(clip['q']), len(clip['q']) / OUT_FPS, speed))
                    continue
                clip = cycle_clip(world, hips, a, b, fade)
                untwist(clip['q'], loop=True)
                despike(clip['q'])
                dist = float(np.linalg.norm(hips[b, [0, 2]] - hips[a, [0, 2]])) if b < len(hips) else \
                    float(np.linalg.norm(hips[b - 1, [0, 2]] - hips[a, [0, 2]])) * (b - a) / (b - 1 - a)
                flags = 3
            else:
                fade = int(OUT_FPS * 0.6)
                clip = to_clip(world, hips, 'still')
                untwist(clip['q'], loop=True)
                despike(clip['q'])
                dist = 0.0
                flags = 1
            # Frames [0, fade) lead into the loop's first frame; blend the loop's
            # tail toward them so the last frame flows into the first.
            n = len(clip['q'])
            L = n - fade
            for k in range(fade):
                t = (k + 1) / (fade + 1)
                i = n - fade + k
                clip['q'][i] = slerp(clip['q'][i], clip['q'][k], t)
                clip['pelvis'][i] = clip['pelvis'][i] * (1 - t) + clip['pelvis'][k] * t
            for key in clip:
                clip[key] = clip[key][fade:]
            speed = dist / (L / OUT_FPS) if mode == 'cycle' else 0.0
        else:
            clip = to_clip(world, hips, mode)
            fixed = untwist(clip['q']) + despike(clip['q'])
            if fixed:
                print('%-18s mended %d glitched bone-frames' % (name, fixed))
            if mode == 'mm':
                q = clip['q']
                worst = max(qangle(q[k, bb], q[k - 1, bb]) for k in range(1, len(q)) for bb in range(q.shape[1]))
                if worst > 1.2:
                    # A glitch too long to mend: a matcher would jump straight into it.
                    print('%-18s %-7s SKIPPED: a bone still jumps %.2f rad in one frame' % (name, file, worst))
                    out = os.path.join(out_dir, name + '.rmc')
                    if os.path.exists(out):
                        os.remove(out)
                    continue
            r = clip['root']
            dist = float(np.linalg.norm(r[-1, :2]))
            speed = dist / max(len(r) / OUT_FPS, 1e-3)
        write_rmc(os.path.join(out_dir, name + '.rmc'), clip, flags, OUT_FPS, speed, dist)
        print('%-18s %-7s %4d frames %5.2f s  %5.2f m/s %s' % (name, file, len(clip['q']), len(clip['q']) / OUT_FPS,
                                                              speed, mode))


if __name__ == '__main__':
    build(sys.argv[1], sys.argv[2], set(sys.argv[3:]) or None)
