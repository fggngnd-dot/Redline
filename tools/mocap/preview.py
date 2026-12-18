"""Draws an .rmc clip as stick figures (side and front views) to a PNG.

    python tools/mocap/preview.py assets/motion/walk.rmc out.png [frames]
"""
import struct
import sys

import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402

from retarget import OFFSET, PARENT, quat_to_mat, roty  # noqa: E402


def load(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'RMC1'
    bones, flags, fps, n, speed, dist = struct.unpack_from('<HHfIff', d, 4)
    off = 24
    root, pel, q = [], [], []
    for _ in range(n):
        root.append(struct.unpack_from('<3f', d, off)); off += 12
        pel.append(struct.unpack_from('<3h', d, off)); off += 6
        q.append(struct.unpack_from('<%dh' % (bones * 4), d, off)); off += bones * 8
    return dict(flags=flags, fps=fps, speed=speed, dist=dist, root=np.array(root),
                pelvis=np.array(pel) / 1000.0, q=np.array(q).reshape(n, bones, 4) / 32767.0)


def positions(clip, i, with_root=True):
    q = clip['q'][i]
    q = q / np.linalg.norm(q, axis=1, keepdims=True)
    m = quat_to_mat(q)
    r = clip['root'][i] if with_root else np.zeros(3)
    H = roty(np.array(r[2]))
    W = [None] * 14
    P = np.zeros((14, 3))
    P[0] = np.array([r[0], 0, r[1]]) + H @ (OFFSET[0] + clip['pelvis'][i])
    W[0] = H @ m[0]
    for b in range(1, 14):
        W[b] = W[PARENT[b]] @ m[b]
        P[b] = P[PARENT[b]] + W[PARENT[b]] @ OFFSET[b]
    ends = {3: [0, 0.25, 0], 5: [0, -0.26, 0], 7: [0, -0.26, 0], 10: [0, -0.05, 0.2], 13: [0, -0.05, 0.2]}
    E = {b: P[b] + W[b] @ np.array(v) for b, v in ends.items()}
    return P, E


def draw(ax, P, E, axes, color):
    for b in range(1, 14):
        p = PARENT[b]
        if b in (4, 6):
            p = 2
        ax.plot([P[p][axes[0]], P[b][axes[0]]], [P[p][axes[1]], P[b][axes[1]]], color=color, lw=2)
    for b, e in E.items():
        ax.plot([P[b][axes[0]], e[axes[0]]], [P[b][axes[1]], e[axes[1]]], color=color, lw=2)
    ax.add_patch(plt.Circle((E[3][axes[0]] * 0.5 + P[3][axes[0]] * 0.5, E[3][axes[1]] * 0.5 + P[3][axes[1]] * 0.5),
                            0.1, fill=False, color=color))


def main():
    clip = load(sys.argv[1])
    n = len(clip['q'])
    k = int(sys.argv[3]) if len(sys.argv) > 3 else 8
    idx = np.linspace(0, n - 1, k).astype(int)
    fig, axs = plt.subplots(2, k, figsize=(2.0 * k, 6.5))
    for c, i in enumerate(idx):
        P, E = positions(clip, i, with_root=False)
        for row, axes in enumerate([(2, 1), (0, 1)]):
            ax = axs[row][c]
            draw(ax, P, E, axes, 'k')
            ax.axhline(0, color='g', lw=1)
            ax.set_xlim(-1.0, 1.0); ax.set_ylim(-0.1, 1.95)
            ax.set_aspect('equal'); ax.set_xticks([]); ax.set_yticks([])
            if row == 0:
                ax.set_title('%.2fs' % (i / clip['fps']), fontsize=8)
    fig.suptitle('%s  speed %.2f m/s  flags %d' % (sys.argv[1].split('/')[-1], clip['speed'], clip['flags']))
    fig.tight_layout()
    fig.savefig(sys.argv[2], dpi=70)


if __name__ == '__main__':
    main()
