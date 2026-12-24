"""The hover change-over: how each part moves, from 0 (road) to 1 (hover), and the clearance test."""
from kit import *
from lower import PIV, SLIDE, PLATE_H, BOO_IN

SWING, PLATE_DEG = 90.0, 172.0
ease = lambda a, b, t: float(sstep(a, b, np.float64(t)))


def about(part, piv, axis, deg):
    R = rot(axis, deg); piv = np.asarray(piv, float); return part.moved(R, piv - R @ piv)


def pose(part, kind, front, t):
    if kind == "slide":
        return part.moved(t=(SLIDE[front] * ease(0, .25, t), 0, 0))
    if kind == "wheel":
        return about(part, PIV[front], (0, 0, -1), SWING * ease(.20, .85, t)).moved(t=(SLIDE[front] * ease(0, .25, t), 0, 0))
    if kind == "plate":
        return about(part, PLATE_H, (-1, 0, 0), PLATE_DEG * ease(0, .45, t))
    return part.moved(t=BOO_IN * (1 - ease(.40, 1.0, t)))
