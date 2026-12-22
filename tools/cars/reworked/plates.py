"""Letters the blank licence plates on a vehicle: KASKAW over a number made up from its id, in raised blue.

Every flat face of the builders' `plate` material that is the size of a plate gets one, and so does a white
decal low on the tail with a plate's size and shape."""
import os
import random

import numpy as np

FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts", "Oswald-SemiBold.ttf")
BLUE = dict(name="plate_ink", colour=np.array([0.010, 0.020, 0.105]), metal=0.0, rough=0.5, emissive=np.zeros(3), textured=False)
LIFT = 0.0012  # above the face, so it never fights with it


def number(slug):
    """A digit, three letters, three digits (Cars.h plateOf's pattern). Same id, same plate."""
    r = random.Random(slug)
    return r.choice("123456789") + "".join(r.choice("ABCDEFGHJKLMNPRSTUVWXYZ") for _ in range(3)) + "%03d" % r.randrange(1000)


def outlines(text):
    """[(points, triangles), ...] for a line of text, 1 em high, starting at x = 0; and its width and capital height."""
    import mapbox_earcut as earcut
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    from fontTools.ttLib import TTFont
    from shapely.geometry import Polygon
    from shapely.geometry.polygon import orient
    font = TTFont(FONT); glyphs, cmap, em = font.getGlyphSet(), font.getBestCmap(), font["head"].unitsPerEm
    out, x = [], 0.0
    for ch in text:
        g = cmap[ord(ch)]; pen = DecomposingRecordingPen(glyphs); glyphs[g].draw(pen)
        rings, ring = [], []
        for op, a in pen.value:
            if op == "moveTo":
                ring = [a[0]]
            elif op == "lineTo":
                ring.append(a[0])
            elif op == "qCurveTo":
                p0, off, end = ring[-1], a[:-1], a[-1]
                for i, c in enumerate(off):
                    e = end if i == len(off) - 1 else ((c[0] + off[i + 1][0]) / 2, (c[1] + off[i + 1][1]) / 2)
                    ring += [tuple((1 - t) ** 2 * p0[k] + 2 * t * (1 - t) * c[k] + t * t * e[k] for k in (0, 1)) for t in (1 / 3, 2 / 3, 1)]
                    p0 = e
            elif op in ("closePath", "endPath") and len(ring) > 2:
                rings.append(ring)
        shape = Polygon()
        for r in rings:  # the counters cut themselves out of the letter
            shape = shape.symmetric_difference(Polygon(r).buffer(0))
        for poly in getattr(shape, "geoms", [shape]):
            if poly.is_empty:
                continue
            poly = orient(poly); loops = [np.array(q.coords[:-1]) for q in [poly.exterior, *poly.interiors]]
            P = np.concatenate(loops); T = np.asarray(earcut.triangulate_float64(P, np.cumsum([len(q) for q in loops]).astype(np.uint32))).reshape(-1, 3).astype(np.int64)
            out.append(((P + [x, 0]) / em, T))
        x += font["hmtx"][g][0]
    return out, x / em, font["OS/2"].sCapHeight / em


def islands(P, T):
    """The separate pieces of a mesh, as triangle index arrays (vertices at the same place count as one)."""
    from scipy.sparse import coo_matrix
    from scipy.sparse.csgraph import connected_components
    _, same = np.unique(np.round(P, 4), axis=0, return_inverse=True); t = same.reshape(-1)[T]
    n = int(same.max()) + 1
    _, label = connected_components(coo_matrix((np.ones(len(t) * 2), (np.r_[t[:, 0], t[:, 1]], np.r_[t[:, 1], t[:, 2]])), (n, n)), directed=False)
    who = label[t[:, 0]]
    return [T[who == k] for k in np.unique(who)]


def lettering(prims, slug):
    """Extra primitives, like the ones in prims, that letter every plate among them."""
    out = []
    for P, _, T, m in prims:
        if m["name"] not in ("plate", "decal_white"):  # the trailers' plates are among their white decals
            continue
        for tris in islands(P, T):
            cross = np.cross(P[tris[:, 1]] - P[tris[:, 0]], P[tris[:, 2]] - P[tris[:, 0]]); area = np.linalg.norm(cross, axis=1) / 2
            unit = cross / np.maximum(2 * area, 1e-12)[:, None]
            outward = np.sign(P[tris].mean((0, 1))[2]) or 1.0  # the nose's faces forward, the tail's back
            big = unit[np.argmax(area * (unit[:, 2] * outward > 0.5))]
            face = P[tris[(unit @ big) > 0.995]].reshape(-1, 3)
            if big[2] * outward < 0.5 or not len(face):
                continue
            up = np.array([0.0, 1.0, 0.0]) - big * big[1]; up /= np.linalg.norm(up)
            right = np.cross(up, big)  # as read from in front of it
            u, v, d = face @ right, face @ up, (face @ big).max()
            w, h = np.ptp(u), np.ptp(v)
            if not (0.24 < w < 0.56 and 0.09 < h < 0.20):
                continue
            if m["name"] == "decal_white" and not (1.6 < w / h < 2.7 and area[(unit @ big) > 0.995].sum() > 0.9 * w * h and v.mean() < 1.5):
                continue  # some other white mark
            middle = right * (u.min() + u.max()) / 2 + up * (v.min() + v.max()) / 2 + big * (d + LIFT)
            for text, tall, at in (("KASKAW", 0.13 * h, 0.33 * h), (number(slug), 0.46 * h, -0.08 * h)):
                shapes, wide, cap = outlines(text); size = min(tall / cap, 0.86 * w / wide)
                for q, t in shapes:
                    p = middle + right * ((q[:, :1] - wide / 2) * size) + up * ((q[:, 1:] - cap / 2) * size + at)
                    out.append((p, np.repeat(big[None], len(p), 0), t, BLUE))
    return out
