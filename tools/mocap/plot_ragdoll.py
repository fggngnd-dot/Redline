"""Filmstrip of an active-ragdoll run dumped by RedlineMotionChecks --dump DIR.

    python tools/mocap/plot_ragdoll.py DIR/shove.csv out.png [panels] [view]
view: side (default: looking along -X) or front (looking along +Z).
"""
import sys

import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt  # noqa: E402

PARENT = [-1, 0, 1, 2, 2, 4, 2, 6, 0, 8, 9, 0, 11, 12]
ENDS = {3: (0, 0.25, 0), 5: (0, -0.26, 0), 7: (0, -0.26, 0), 10: (0, -0.05, 0.2), 13: (0, -0.05, 0.2)}


def qrot(q, v):
    w, x, y, z = q
    u = np.array([x, y, z])
    v = np.array(v, float)
    return v + 2 * np.cross(u, np.cross(u, v) + w * v)


def main():
    rows = [l.strip().split(',') for l in open(sys.argv[1]) if l.strip()]
    k = int(sys.argv[3]) if len(sys.argv) > 3 else 10
    view = sys.argv[4] if len(sys.argv) > 4 else 'side'
    idx = np.linspace(0, len(rows) - 1, k).astype(int)
    fig, axs = plt.subplots(1, k, figsize=(1.9 * k, 3.4))
    ax_h = 2 if view == 'side' else 0
    for c, i in enumerate(idx):
        r = rows[i]
        t, mode = float(r[0]), r[1]
        vals = np.array([float(x) for x in r[2:]]).reshape(14, 7)
        P = vals[:, :3]
        Q = vals[:, 3:]
        ax = axs[c]
        centre = P[0, ax_h]
        for b in range(1, 14):
            p = 2 if b in (4, 6) else PARENT[b]
            ax.plot([P[p, ax_h] - centre, P[b, ax_h] - centre], [P[p, 1], P[b, 1]], 'k-', lw=2)
        for b, e in ENDS.items():
            E = P[b] + qrot(Q[b], e)
            ax.plot([P[b, ax_h] - centre, E[ax_h] - centre], [P[b, 1], E[1]], 'k-', lw=2)
        ax.axhline(0, color='g')
        ax.set_xlim(-1.1, 1.1)
        ax.set_ylim(-0.05, 2.0)
        ax.set_aspect('equal')
        ax.set_xticks([]); ax.set_yticks([])
        ax.set_title('%.2fs %s' % (t, mode), fontsize=7)
    fig.tight_layout()
    fig.savefig(sys.argv[2], dpi=70)


if __name__ == '__main__':
    main()
