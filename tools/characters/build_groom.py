"""Builds a character's hair groom: strand cards on the scalp and the brows.

    python3 tools/characters/build_groom.py --spec tools/characters/teo.json \
        --mpfb /tmp/mpfb2/src/mpfb/data --weights out/build/unix-release/bin/assets/human/default_weights.mhw \
        --out assets/characters/teo [--preview /tmp/groom.png]

Run build_character.py first: this reads the pack's <name>.target for the
head's shape. No Blender needed (numpy + scipy + Pillow, about a minute;
--preview renders a check image with Blender's Cycles if bpy is installed).

How the groom is made (the way games groom hair cards: layered, clumped,
cards lying along the scalp rather than sticking out of it):
  1. The scalp: the head's skin above the hairline. The hairline has the
     shape of a real one: a slight widow's-peak-free front edge, recession at
     the temples, sideburns down to mid-ear, a tapered nape. Every point on
     it gets a hair length and a combing direction from the spec's cut
     (for Teo: a textured crop, 6-7 cm on top pushed forward and up, a taper
     fade down the sides and back to a few millimetres).
  2. Clumps: strands gather in clumps (real hair does, from its oils and how
     it was styled). Each clump grows as a curve from the scalp: it rises by
     the cut's lift, bends toward its combing direction, sags with gravity,
     never goes into the head, and wanders a little. Each strand card follows
     its clump, its tip drawn in toward the clump's (the pointed "pieces" of
     a textured cut).
  3. Layers, from the scalp out: a dense base layer of short wide cards that
     hides the scalp, the mid layer, the clumped top layer, and a few thin
     flyaways that break the outline. Inner layers sit in darker atlas cells
     (less light gets in), which is most of what makes hair look deep.
  4. Brows: a few hundred short cards along each brow, lying on the skin:
     the hairs at the inner end point up, the rest out along the brow.
  5. The atlas (2048 x 2048, eight cells of strand clumps drawn hair by
     hair): albedo (grey, tinted by the character's hair colour in the game;
     each hair its own shade, darker at the root), normal (each hair a
     cylinder), ARM (R = coverage, which the game dithers for soft edges,
     G = roughness).
  6. Writes <name>.hair: cards as "v px py pz nx ny nz u v kind anchor"
     (base-mesh units; kind 0 scalp, 1 brow; anchor = the base.obj vertex a
     brow hair rides on, so it moves with the face's expressions) and
     triangles, plus a "hair" line and the atlas's "hairtex" line in <name>.char.

Licence: MakeHuman / MPFB assets are CC0; the rest is ours.
"""

import argparse
import json
import math
import os
import sys
import time

import numpy as np
from PIL import Image
from scipy.spatial import cKDTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from build_character import load_obj, read_target, log  # noqa: E402

CELLS = 8
ATLAS = 2048

# Atlas cells: (name, strands, spread across the cell, tip pull together, wave, thickness px, shade, core)
CELL_KINDS = [
    ("base_dense", 900, 0.95, 0.15, 0.0, 2.6, 0.62, 0.55),
    ("base_soft", 700, 0.9, 0.25, 0.4, 2.3, 0.7, 0.35),
    ("mid_a", 520, 0.8, 0.45, 0.6, 2.0, 0.82, 0.22),
    ("mid_b", 480, 0.75, 0.5, 1.2, 1.9, 0.85, 0.18),
    ("piece_a", 360, 0.7, 0.8, 0.8, 1.8, 0.95, 0.1),
    ("piece_b", 300, 0.6, 0.9, 1.6, 1.7, 1.0, 0.06),
    ("wisp", 26, 0.55, 0.3, 2.5, 1.4, 1.0, 0.0),
    ("brow", 34, 0.6, 0.55, 0.3, 1.6, 0.85, 0.0),
]
CELL = {k[0]: i for i, k in enumerate(CELL_KINDS)}


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# ---------------------------------------------------------------- the atlas

def paint_atlas(out_dir, rng):
    """Draws every cell hair by hair. Rows run root (0) to tip (ATLAS-1)."""
    W = ATLAS
    cw = W // CELLS
    cover = np.zeros((W, W), np.float32)
    lum = np.zeros((W, W), np.float32)
    nx = np.zeros((W, W), np.float32)
    rough = np.full((W, W), 0.45, np.float32)
    rows = np.arange(W, dtype=np.float32)
    v = rows / (W - 1)
    for ci, (name, count, spread, pull, wave, thick0, shade, core) in enumerate(CELL_KINDS):
        x0 = ci * cw
        centre = x0 + cw * 0.5
        for s in range(count):
            g = (rng.random() + rng.random() + rng.random()) / 3.0 - 0.5  # peaked toward the middle
            start = centre + g * cw * spread
            # Where it ends: inner layers run the full height, pieces and wisps vary.
            y_end = W * rng.uniform(0.55 if name.startswith(("piece", "wisp", "brow")) else 0.8, 1.0)
            y_start = rng.uniform(0.0, 0.04 * W)
            t = np.clip((rows - y_start) / max(1.0, y_end - y_start), 0.0, 1.0)
            alive = (rows >= y_start) & (rows <= y_end)
            amp = wave * rng.uniform(2.0, 6.0)
            freq = rng.uniform(0.004, 0.012) * (1.0 + wave)
            ph = rng.uniform(0, 6.283)
            x = start + (centre - start) * pull * t ** 1.4 + amp * np.sin(rows * freq + ph) * t + rng.uniform(-1, 1) * 6 * t
            thick = thick0 * rng.uniform(0.75, 1.25) * (1.0 - 0.75 * t ** 2)  # tapered tips
            l = shade * rng.uniform(0.68, 1.0) * (0.72 + 0.28 * smooth(0.0, 0.25, t)) * (1.0 + 0.08 * t)
            ro = rng.uniform(0.36, 0.5)
            for k in range(-3, 4):
                cols = np.floor(x).astype(np.int64) + k
                d = np.abs(cols + 0.5 - x)
                a = np.clip(thick * 0.5 + 0.5 - d, 0.0, 1.0) * alive
                ok = (cols > x0) & (cols < x0 + cw - 1) & (a > 0.0)
                if not ok.any():
                    continue
                r, c, a = rows[ok].astype(np.int64), cols[ok], a[ok]
                old = cover[r, c]
                lum[r, c] = lum[r, c] * (1.0 - a) + l[ok] * a
                nx[r, c] = nx[r, c] * (1.0 - a) + np.clip((c + 0.5 - x[ok]) / np.maximum(thick[ok] * 0.5, 0.5), -1, 1) * 0.7 * a
                rough[r, c] = rough[r, c] * (1.0 - a) + ro * a
                cover[r, c] = np.maximum(old, a)
        if core > 0.0:
            # A soft solid core down the middle so the card holds together in
            # the distance, where single hairs blur away in the small mipmaps.
            cols = np.arange(x0, x0 + cw)
            half = cw * 0.5 * core * (1.0 - 0.75 * v)[:, None]
            d = np.abs(cols[None, :] + 0.5 - centre)
            a = np.clip((half - d) / 6.0, 0.0, 1.0) * 0.85
            add = a > cover[:, x0:x0 + cw]
            sub = lum[:, x0:x0 + cw]
            sub[add] = np.where(sub[add] > 0, sub[add], shade * 0.7)
            cover[:, x0:x0 + cw] = np.maximum(cover[:, x0:x0 + cw], a)
    # Bleed colour into the gaps so mipmaps don't pull dark fringes in.
    fill = lum.copy()
    has = cover > 0.02
    for _ in range(6):
        sh = [np.roll(fill, 1, 1), np.roll(fill, -1, 1), np.roll(fill, 1, 0), np.roll(fill, -1, 0)]
        hs = [np.roll(has, 1, 1), np.roll(has, -1, 1), np.roll(has, 1, 0), np.roll(has, -1, 0)]
        num = sum(s * h for s, h in zip(sh, hs))
        den = sum(h.astype(np.float32) for h in hs)
        grow = (~has) & (den > 0)
        fill[grow] = num[grow] / den[grow]
        has = has | grow
    fill[~has] = 0.6
    lum = np.where(cover > 0.02, lum / np.maximum(cover, 1e-3) * np.minimum(cover, 1.0), fill)
    lum = np.where(cover > 0.02, lum, fill)
    alb = np.clip(lum * 0.92, 0, 1)
    albedo = np.stack([alb, alb * 0.985, alb * 0.97], -1)
    normal = np.stack([nx * 0.5 + 0.5, np.full_like(nx, 0.5), np.sqrt(np.clip(1 - nx * nx, 0, 1)) * 0.5 + 0.5], -1)
    arm = np.stack([cover, rough, np.zeros_like(cover)], -1)

    def save(img, fname, srgb):
        a = np.clip(img, 0, 1)
        if srgb:
            a = np.where(a <= 0.0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4) - 0.055)
        Image.fromarray((a * 255 + 0.5).astype(np.uint8)).save(os.path.join(out_dir, fname), quality=94)

    save(albedo, "hair_albedo.jpg", True)
    save(normal, "hair_normal.jpg", False)
    save(arm, "hair_arm.jpg", False)
    return cover


def paste_import(out_dir, cut, folder):
    """An imported groom's maps into the left of the atlas (left of the wisp and
    brow cells): albedo as grey (the game tints it by the hair colour),
    coverage from its alpha, its normal map with green turned (v runs the other way here)."""
    u0 = float(cut.get("import_u0", 0.04))
    u1 = float(cut.get("import_u1", 0.64))
    w = int(round((u1 - u0) * ATLAS))
    if w > ATLAS * 6 // CELLS:
        raise SystemExit("groom import: its texture is wider than the free part of the atlas")
    src = Image.open(os.path.join(folder, cut["albedo"])).convert("RGBA")
    S = src.size[0]
    box = (int(u0 * S), 0, int(u1 * S), src.size[1])
    rgba = np.asarray(src.crop(box).resize((w, ATLAS), Image.LANCZOS), np.float32) / 255.0
    lin = np.where(rgba[..., :3] <= 0.04045, rgba[..., :3] / 12.92, ((rgba[..., :3] + 0.055) / 1.055) ** 2.4)
    lum = lin @ np.array([0.2126, 0.7152, 0.0722])
    cover = rgba[..., 3]
    med = np.median(lum[cover > 0.5]) if (cover > 0.5).any() else 0.1
    g = np.clip(lum / max(med, 1e-4) * 0.62, 0, 1)
    g = np.where(cover > 0.02, g, 0.6)
    srgb = lambda a: np.where(a <= 0.0031308, a * 12.92, 1.055 * np.power(a, 1 / 2.4) - 0.055)
    alb = np.asarray(Image.open(os.path.join(out_dir, "hair_albedo.jpg")).convert("RGB")).copy()
    alb[:, :w] = (np.clip(srgb(np.stack([g, g * 0.985, g * 0.97], -1)), 0, 1) * 255 + 0.5).astype(np.uint8)
    Image.fromarray(alb).save(os.path.join(out_dir, "hair_albedo.jpg"), quality=94)
    arm = np.asarray(Image.open(os.path.join(out_dir, "hair_arm.jpg")).convert("RGB")).copy()
    arm[:, :w, 0] = (cover * 255 + 0.5).astype(np.uint8)
    arm[:, :w, 1] = int(0.5 * 255)
    arm[:, :w, 2] = 0
    Image.fromarray(arm).save(os.path.join(out_dir, "hair_arm.jpg"), quality=94)
    nrm = np.asarray(Image.open(os.path.join(out_dir, "hair_normal.jpg")).convert("RGB")).copy()
    if cut.get("normal"):
        n = Image.open(os.path.join(folder, cut["normal"])).convert("RGB")
        N = n.size[0]
        n = np.asarray(n.crop((int(u0 * N), 0, int(u1 * N), n.size[1])).resize((w, ATLAS), Image.LANCZOS)).copy()
        n[..., 1] = 255 - n[..., 1]
        nrm[:, :w] = n
    else:
        nrm[:, :w] = (128, 128, 255)
    Image.fromarray(nrm).save(os.path.join(out_dir, "hair_normal.jpg"), quality=94)


def cell_u(cell, rng, inset=0.06):
    lo = (cell + inset) / CELLS
    hi = (cell + 1 - inset) / CELLS
    if rng.random() < 0.5:
        return lo, hi
    return hi, lo  # mirrored for variety


# ------------------------------------------------------------------- the groom

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", required=True)
    ap.add_argument("--mpfb", required=True)
    ap.add_argument("--weights", required=True, help="MakeHuman default_weights.mhw")
    ap.add_argument("--out", required=True)
    ap.add_argument("--source", help="groom import: the .npz from tools/characters/import_fbx.py")
    ap.add_argument("--source-textures", help="groom import: the folder with its textures")
    ap.add_argument("--seed", type=int, default=1871)
    ap.add_argument("--preview", help="render a check image (Blender Cycles) to this PNG")
    args = ap.parse_args()
    t0 = time.time()
    spec = json.load(open(args.spec))
    name = spec["name"]
    cut = dict(top=0.065, front=0.07, crown=0.045, side_top=0.03, side_low=0.006, nape=0.008, lift=0.22, messy=0.2,
               cards=2800, brow_cards=230, flyaways=120)
    cut.update(spec.get("groom", {}))
    rng = np.random.default_rng(args.seed)

    V, VT, faces = load_obj(os.path.join(args.mpfb, "3dobjs", "base.obj"))
    delta = np.zeros_like(V)
    for i, dx, dy, dz in read_target(os.path.join(args.out, name + ".target")):
        delta[i] = (dx, dy, dz)
    P = (V + delta) * 0.1
    body = [f for f in faces if f[0] == "body"]
    minY = P[[v for f in body for v, _t in f[1]], 1].min()
    Pm = P - np.array([0, minY, 0])

    # Head-bone vertices of the body, and vertex normals.
    wj = json.load(open(args.weights))["weights"]
    headW = np.zeros(len(P))
    allW = np.zeros(len(P))
    for bname, lst in wj.items():
        for vi, w in lst:
            allW[vi] += w
            if bname.startswith(("head", "jaw", "eye", "brow", "levator", "oris", "cheek", "nose", "temporalis", "special",
                                 "risorius", "tongue", "ear", "lid", "orbicularis", "mouth")):
                headW[vi] += w
    tris = []
    for f in body:
        vs = [v for v, _t in f[1]]
        for k in range(1, len(vs) - 1):
            tris.append((vs[0], vs[k], vs[k + 1]))
    tris = np.array(tris)
    fn = np.cross(Pm[tris[:, 1]] - Pm[tris[:, 0]], Pm[tris[:, 2]] - Pm[tris[:, 0]])
    vn = np.zeros_like(Pm)
    for k in range(3):
        np.add.at(vn, tris[:, k], fn)
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)

    onBody = np.zeros(len(P), bool)
    onBody[tris.reshape(-1)] = True
    isHead = (headW > 0.5 * np.maximum(allW, 1e-9)) & (Pm[:, 1] > 1.4) & onBody
    headTris = tris[isHead[tris].all(axis=1)]
    log("head: %d vertices, %d triangles" % (isHead.sum(), len(headTris)))
    # A dense sample of the head's surface for nearest-point queries.
    bary = rng.dirichlet((1, 1, 1), size=(len(headTris), 6))
    S = np.einsum("tkc,tcd->tkd", bary, Pm[headTris]).reshape(-1, 3)
    SN = np.einsum("tkc,tcd->tkd", bary, vn[headTris]).reshape(-1, 3)
    SN /= np.linalg.norm(SN, axis=1, keepdims=True)
    S = np.concatenate([S, Pm[isHead]])
    SN = np.concatenate([SN, vn[isHead]])
    tree = cKDTree(S)

    crown = Pm[isHead, 1].max()
    groups = {}
    for g, corners, _gi in faces:
        groups.setdefault(g, set()).update(v for v, _t in corners)
    eyeL = Pm[list(groups["helper-l-eye"])].mean(axis=0)
    eyeR = Pm[list(groups["helper-r-eye"])].mean(axis=0)
    eyeY = 0.5 * (eyeL[1] + eyeR[1])
    top = Pm[isHead & (Pm[:, 1] > crown - 0.1)]
    frontZ, backZ = top[:, 2].max(), top[:, 2].min()
    hc = np.array([0.0, eyeY, 0.5 * (frontZ + backZ)])
    log("crown %.3f m, eyes %.3f m, head %.3f deep" % (crown, eyeY, frontZ - backZ))

    # ------------------------------------------------------ the scalp field
    def scalp_field(p):
        """1 inside the hairline, 0 outside, soft edge between."""
        h = crown - p[:, 1]
        depth = (p[:, 2] - backZ) / (frontZ - backZ)  # 0 back .. 1 front
        side = np.abs(p[:, 0]) / 0.075
        # Front hairline: ~5.5 cm above the brows in the middle, receding a little at the temples.
        front_edge = 0.9 - 0.07 * smooth(0.25, 0.8, side) - 0.02 * np.cos(side * 3.0)
        f = smooth(front_edge + 0.03, front_edge - 0.02, depth) * smooth(0.125, 0.09, h)
        # The sides, above and in front of the ear, with sideburns to mid-ear.
        ear_front = 0.6 + 0.06 * smooth(0.10, 0.15, h)
        sides = smooth(0.17, 0.15, h) * smooth(ear_front + 0.04, ear_front - 0.02, depth) * smooth(0.6, 0.85, side)
        # Behind the ear, down the back to a tapered nape.
        back = smooth(0.19, 0.17, h + 0.015 * np.abs(p[:, 0]) / 0.05) * smooth(0.5, 0.42, depth)
        # Above the ear (the ear itself stays clear).
        over_ear = smooth(0.125, 0.105, h)
        f = np.maximum(f, np.maximum(sides, np.maximum(back, over_ear * smooth(0.62, 0.55, depth))))
        # The ear itself (it sticks out past the skull) stays clear, rim included.
        ear = smooth(0.074, 0.078, np.abs(p[:, 0])) * smooth(0.085, 0.095, h) * smooth(0.185, 0.175, h) * \
            smooth(0.3, 0.36, depth) * smooth(0.68, 0.62, depth)
        return np.clip(f * (1.0 - ear), 0.0, 1.0)

    def style_at(p, n):
        """Length (m), combing direction and lift for roots at p (normals n)."""
        h = crown - p[:, 1]
        depth = (p[:, 2] - backZ) / (frontZ - backZ)
        down = np.array([0.0, -1.0, 0.0])
        fwd = np.array([0.0, 0.0, 1.0])
        # Top: longer at the front, pushed forward and up; the crown goes back.
        topness = smooth(0.095, 0.03, h)
        length = cut["side_low"] + (cut["side_top"] - cut["side_low"]) * smooth(0.12, 0.06, h)  # the taper
        length = np.where(depth < 0.35, cut["nape"] + (cut["side_top"] - cut["nape"]) * smooth(0.19, 0.08, h), length)
        topLen = cut["crown"] + (cut["front"] - cut["crown"]) * smooth(0.3, 0.8, depth)
        length = length * (1 - topness) + topLen * topness
        fore = smooth(0.3, 0.46, depth)[:, None]  # the crown whorl: forward in front of it, back behind
        comb = (fwd[None, :] * 1.0 + np.array([0, -0.15, 0])[None, :]) * fore + (-fwd[None, :] * 0.7 + down[None, :] * 0.5) * (1 - fore)
        # Sides and back comb down and back.
        sideComb = down[None, :] * 0.8 - fwd[None, :] * 0.35 + fwd[None, :] * 0.5 * smooth(0.55, 0.8, depth)[:, None]
        comb = comb * topness[:, None] + sideComb * (1 - topness[:, None])
        comb -= n * np.sum(comb * n, axis=1, keepdims=True)  # along the scalp
        comb /= np.maximum(np.linalg.norm(comb, axis=1, keepdims=True), 1e-9)
        lift = cut["lift"] * topness + 0.12 * (1 - topness)
        return length, comb, lift

    # ------------------------------------------------------ roots, by area
    hp = Pm[headTris]
    area = 0.5 * np.linalg.norm(np.cross(hp[:, 1] - hp[:, 0], hp[:, 2] - hp[:, 0]), axis=1)
    cent = hp.mean(axis=1)
    wArea = area * scalp_field(cent)
    scalpArea = wArea.sum()
    log("scalp %.0f cm2" % (scalpArea * 1e4))

    def sample_roots(n):
        ti = rng.choice(len(headTris), size=n, p=wArea / wArea.sum())
        b = rng.dirichlet((1, 1, 1), size=n)
        p = np.einsum("nc,ncd->nd", b, Pm[headTris[ti]])
        nn = np.einsum("nc,ncd->nd", b, vn[headTris[ti]])
        nn /= np.linalg.norm(nn, axis=1, keepdims=True)
        f = scalp_field(p)
        keep = rng.random(n) < f  # thinning at the hairline
        return p[keep], nn[keep], f[keep]

    def push_out(p, minOff):
        d, i = tree.query(p)
        q, nq = S[i], SN[i]
        off = np.sum((p - q) * nq, axis=1)
        under = off < minOff
        p[under] += nq[under] * (minOff[under] - off[under])[:, None]
        return p

    def grow(root, n, length, comb, lift, segs, messy, offBase, offTip):
        """Curves (N, segs+1, 3) from the roots."""
        N = len(root)
        pts = np.zeros((N, segs + 1, 3))
        pts[:, 0] = root + n * offBase[:, None]
        d = n * lift[:, None] + comb * (1 - lift[:, None])
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        ds = length / segs
        wob = rng.normal(0, 1, (N, 3))
        for s in range(1, segs + 1):
            t = s / segs
            noise = (wob + rng.normal(0, 0.6, (N, 3))) * messy * 0.35
            d = d + comb * 0.9 + np.array([0, -1, 0]) * 0.18 * t + noise
            d /= np.linalg.norm(d, axis=1, keepdims=True)
            p = pts[:, s - 1] + d * ds[:, None]
            p = push_out(p, offBase + (offTip - offBase) * t)
            pts[:, s] = p
        return pts

    cards = []  # (curve points, widths, cell, normals-hint)

    # An imported groom (a hair mesh made in MakeHuman/MPFB, "groom": {"import":
    # <mesh>} with --source): its own mesh and maps replace the grown cards;
    # the brows are still grown here.
    imported = cut.get("import")
    if not imported:
        # Clumps, then strands that follow them.
        nCards = int(cut["cards"])
        roots, rn, rf = sample_roots(int(nCards * 1.3))
        roots, rn, rf = roots[:nCards], rn[:nCards], rf[:nCards]
        L, comb, lift = style_at(roots, rn)
        L *= rng.uniform(0.85, 1.12, len(L)) * (0.55 + 0.45 * rf)  # shorter, finer at the hairline
        # Layers by order: 30% base, 35% mid, 35% top pieces.
        layer = np.where(np.arange(len(roots)) < 0.3 * len(roots), 0, np.where(np.arange(len(roots)) < 0.65 * len(roots), 1, 2))
        nClumps = max(40, len(roots) // 14)
        cidx = rng.choice(len(roots), size=nClumps, replace=False)
        ctree = cKDTree(roots[cidx])
        _, owner = ctree.query(roots)
        segs = 5 if cut["front"] < 0.1 else 8
        clumpCurves = grow(roots[cidx], rn[cidx], L[cidx], comb[cidx], lift[cidx], segs, cut["messy"], np.full(nClumps, 0.003),
                           np.full(nClumps, 0.012))
        for lay, (offB, offT, pull, width, cellNames) in enumerate([
                (0.0006, 0.0018, 0.2, 0.013, ("base_dense", "base_soft")),
                (0.0012, 0.0042, 0.45, 0.011, ("mid_a", "mid_b")),
                (0.0018, 0.0068, 0.7, 0.009, ("piece_a", "piece_b"))]):
            m = layer == lay
            Lm = L[m] * (0.6 if lay == 0 else 0.85 if lay == 1 else 1.0)
            own = grow(roots[m], rn[m], Lm, comb[m], lift[m] * (0.4 if lay == 0 else 0.8 if lay == 1 else 1.0), segs,
                       cut["messy"] * (0.5 + 0.4 * lay), np.full(m.sum(), offB), np.full(m.sum(), offT))
            cc = clumpCurves[owner[m]]
            t = np.linspace(0, 1, segs + 1)[None, :, None]
            follow = cc - cc[:, :1] + own[:, :1]  # the clump's shape, from this root
            scaleL = (Lm / np.maximum(L[cidx][owner[m]], 1e-4))[:, None, None]
            follow = own[:, :1] + (follow - own[:, :1]) * scaleL
            curve = own * (1 - pull * 0.6) + follow * pull * 0.6
            curve = curve + (cc - curve) * (pull * t ** 1.6) * 0.55  # tips draw into the clump's
            flat = curve.reshape(-1, 3)
            flat = push_out(flat, np.repeat(offB + (offT - offB) * np.linspace(0, 1, segs + 1)[None, :], m.sum(), 0).reshape(-1))
            curve = flat.reshape(-1, segs + 1, 3)
            edge = rf[m]
            for i in range(len(curve)):
                # Short hair and the hairline: narrow cards of fine strands, never plates.
                wdt = min(width * rng.uniform(0.8, 1.2), 0.45 * Lm[i]) * (0.45 + 0.55 * edge[i])
                cell = CELL[cellNames[rng.integers(2)]] if edge[i] > 0.8 else CELL[("mid_b", "piece_b")[rng.integers(2)]]
                cards.append((curve[i], wdt, cell, rn[m][i], lay, -1))

        # Flyaways: thin single wisps lifting off the top and sides.
        fr, fn_, _ = sample_roots(int(cut["flyaways"] * 2))
        fr, fn_ = fr[:int(cut["flyaways"])], fn_[:int(cut["flyaways"])]
        fL, fcomb, flift = style_at(fr, fn_)
        fcurve = grow(fr, fn_, fL * rng.uniform(0.9, 1.25, len(fL)), fcomb, np.minimum(flift + 0.15, 0.6), segs, cut["messy"] * 1.6,
                      np.full(len(fr), 0.003), np.full(len(fr), 0.011))
        for i in range(len(fcurve)):
            cards.append((fcurve[i], 0.0022 * rng.uniform(0.8, 1.3), CELL["wisp"], fn_[i], 3, -1))

    # ------------------------------------------------------ the brows
    lsign = 1.0 if eyeL[0] > 0 else -1.0
    brow = []
    surfIdx = np.where(isHead)[0]
    vtree = cKDTree(Pm[surfIdx])
    # Each brow hair rides on a skin vertex that the brow's expression units
    # move (build_face.py's <name>.expr), so raising a brow lifts its hairs.
    browVerts = {"left": set(), "right": set()}
    exprPath = os.path.join(args.out, name + ".expr")
    if os.path.exists(exprPath):
        cur = None
        for line in open(exprPath):
            q = line.split()
            if not q or q[0].startswith("#"):
                continue
            if q[0] == "unit":
                cur = q[1]
            elif cur and cur.startswith("eyebrows-"):
                browVerts["left" if "-left-" in cur else "right"].add(int(q[0]))
    # The brows lie where build_character.py paints them: in the head frame (origin between
    # the eyes, units of the eye-to-eye distance E) each brow runs from bx 0.14 over the inner
    # corner to a tail at 1.02, about 0.4 E (2.5 cm) above the eyes, arching past the pupil.
    # Each point is dropped onto the FRONT of the face along the view axis: the nearest skin
    # point to a spot above the eyeball's centre is the upper lid, which put the cards there.
    E = float(np.linalg.norm(eyeL - eyeR))
    mid = 0.5 * (eyeL + eyeR)
    xax = (eyeL - eyeR) / E
    front = SN[:, 2] > 0.25
    fIdx = np.where(front)[0]
    ftree = cKDTree(S[fIdx][:, :2])

    def on_face(x, y):
        _, ks = ftree.query([x, y], k=12)
        cand = fIdx[np.atleast_1d(ks)]
        return int(cand[np.argmax(S[cand, 2])])

    def brow_y(bx):
        return spec["brows"].get("height", 0.35) + 0.08 * math.exp(-((bx - 0.68) / 0.3) ** 2) - 0.14 * max(bx - 0.88, 0.0)

    for eye, sgn in ((eyeL, 1.0), (eyeR, -1.0)):
        side = "left" if eye is eyeL else "right"
        bv = np.array(sorted(browVerts[side])) if browVerts[side] else surfIdx
        btree = cKDTree(Pm[bv])
        for _ in range(int(cut["brow_cards"])):
            a = rng.random() ** 0.85  # 0 inner .. 1 outer
            bx = 0.14 + 0.88 * a
            thick = 0.075 - 0.04 * min(max((bx - 0.25) / 0.75, 0.0), 1.0)
            hy = brow_y(bx) + rng.normal(0, thick * 0.45)
            tgt = mid + xax * (sgn * bx * E) + np.array([0, hy * E, 0])
            k = on_face(tgt[0], tgt[1])
            q, nq = S[k], SN[k] / np.linalg.norm(SN[k])
            p = q + nq * 0.0006
            inner = mid + xax * (sgn * 0.14 * E) + np.array([0, brow_y(0.14) * E, 0])
            outer = mid + xax * (sgn * 1.02 * E) + np.array([0, brow_y(1.02) * E, 0])
            # Inner hairs point up (and a little out); the rest point out along the brow, then down at the tail.
            along = outer - inner
            along -= nq * np.dot(along, nq)
            along /= np.linalg.norm(along)
            up = np.array([0, 1.0, 0]) - nq * nq[1]
            up /= np.linalg.norm(up)
            w = smooth(0.08, 0.3, np.array(a))
            d = up * (1 - w) * 0.9 + along * (0.4 + w) - up * 0.25 * smooth(0.75, 1.0, np.array(a))
            d += rng.normal(0, 0.18, 3)
            d -= nq * np.dot(d, nq)
            d /= np.linalg.norm(d)
            ln = (0.0075 if a < 0.2 else 0.0095) * rng.uniform(0.75, 1.2)
            pts = np.array([p + d * ln * s / 3 + nq * (0.0004 + 0.0008 * (s / 3) ** 2) for s in range(4)])
            dist, kb = btree.query(p)
            # (A brow unit's vertex set reaches down onto the lid: past ~8 mm, ride the nearest skin.)
            anchor = int(bv[kb]) if dist < 0.008 else int(surfIdx[vtree.query(p)[1]])
            brow.append((pts, 0.0017 * rng.uniform(0.8, 1.2), CELL["brow"], nq, 4, anchor))
    cards += brow
    if brow:
        bp = np.array([c[0][0] for c in brow])
        log("brow roots: y %.3f..%.3f m (eyes at %.3f), z %.3f..%.3f" % (bp[:, 1].min(), bp[:, 1].max(), eyeY, bp[:, 2].min(), bp[:, 2].max()))
    log("%d cards (%d brow)" % (len(cards), len(brow)))

    # ------------------------------------------------------ card meshes
    verts, tris_out = [], []
    for pts, width, cell, nHint, kind, anchor in cards:
        segs_ = len(pts) - 1
        u0, u1 = cell_u(cell, rng)
        base = len(verts)
        for s in range(segs_ + 1):
            tng = pts[min(s + 1, segs_)] - pts[max(s - 1, 0)]
            tng /= max(np.linalg.norm(tng), 1e-9)
            _, k = tree.query(pts[s])
            sn = SN[k] * 0.7 + nHint * 0.3
            wv = np.cross(tng, sn)
            wv /= max(np.linalg.norm(wv), 1e-9)
            nrm = np.cross(wv, tng)
            if np.dot(nrm, sn) < 0:
                nrm = -nrm
            t = s / segs_
            hw = width * 0.5 * (1.0 - 0.55 * t * t)
            for side, u in ((-1, u0), (1, u1)):
                p = pts[s] + wv * hw * side
                pb = (p + np.array([0, minY, 0])) * 10.0
                verts.append((pb, nrm, (u, t), kind, anchor))
        for s in range(segs_):
            a0, a1, b0, b1 = base + 2 * s, base + 2 * s + 1, base + 2 * s + 2, base + 2 * s + 3
            tris_out.append((a0, b0, a1))
            tris_out.append((a1, b0, b1))
            if kind in (2, 3):  # the outer pieces and wisps are seen from both sides
                tris_out.append((a0, a1, b0))
                tris_out.append((a1, b1, b0))
    log("%d vertices, %d triangles" % (len(verts), len(tris_out)))

    shell = False
    if imported:
        if not args.source:
            raise SystemExit("groom import needs --source (tools/characters/import_fbx.py)")
        src = np.load(args.source)
        co, tris_i, tl, uv = (src[imported + k] for k in ("_co", "_tris", "_tl", "_uv"))
        # Split vertices by UV (a seam has two), normals from the mesh.
        keys = {}
        sv, stris = [], []
        fnrm = np.cross(co[tris_i[:, 1]] - co[tris_i[:, 0]], co[tris_i[:, 2]] - co[tris_i[:, 0]])
        vn = np.zeros_like(co)
        for k in range(3):
            np.add.at(vn, tris_i[:, k], fnrm)
        vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
        u0 = float(cut.get("import_u0", 0.04))
        for t, loops in zip(tris_i, tl):
            ids = []
            for vi, li in zip(t, loops):
                key = (int(vi), round(float(uv[li, 0]), 5), round(float(uv[li, 1]), 5))
                if key not in keys:
                    keys[key] = len(verts) + len(sv)
                    pb = (co[vi].astype(float) + np.array([0, minY, 0])) * 10.0
                    # Atlas: the mesh's texture sits at the left of the atlas
                    # (u shifted by u0), v turned so 0 is the root (the crown).
                    sv.append((pb, vn[vi], (float(uv[li, 0]) - u0, 1.0 - float(uv[li, 1])), 2, -1))
                ids.append(keys[key])
            stris.append(tuple(ids))
            stris.append((ids[0], ids[2], ids[1]))  # both sides
        verts += sv
        tris_out += stris
        shell = True
        log("imported groom %s: %d vertices, %d triangles (both sides)" % (imported, len(sv), len(stris)))

    os.makedirs(args.out, exist_ok=True)
    paint_atlas(args.out, np.random.default_rng(args.seed + 1))
    if imported:
        paste_import(args.out, cut, args.source_textures or ".")
    with open(os.path.join(args.out, name + ".hair"), "w") as f:
        f.write("# Hair groom made by tools/characters/build_groom.py; do not edit by hand.\n")
        f.write("# v px py pz nx ny nz u v kind anchor  (base-mesh units; v: 0 root .. 1 tip;\n")
        f.write("#   kind 0 base layer, 1 mid, 2 top pieces, 3 flyaway, 4 brow; anchor: base.obj vertex, brows only)\n")
        if shell:
            # One hair mesh, not cards in root pairs: drawn whole at every distance.
            f.write("shell\n")
        for pb, nrm, (u, t), kind, anchor in verts:
            f.write("v %.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f %d %d\n" % (pb[0], pb[1], pb[2], nrm[0], nrm[1], nrm[2], u, t, kind, anchor))
        for a, b, c in tris_out:
            f.write("t %d %d %d\n" % (a, b, c))
    charPath = os.path.join(args.out, name + ".char")
    lines = [l for l in open(charPath).read().splitlines() if not l.startswith(("hair ", "hairtex ", "haircolour "))]
    lines += ["hair %s.hair" % name, "hairtex hair_albedo.jpg hair_normal.jpg hair_arm.jpg"]
    if "colour" in cut:  # the groom's own hair colour (the game's CharacterLook::hair)
        lines += ["haircolour %.4f %.4f %.4f" % tuple(cut["colour"])]
    open(charPath, "w").write("\n".join(lines) + "\n")
    log("wrote %s.hair and the hair atlas in %.1f s" % (name, time.time() - t0))

    if args.preview:
        render_preview(args.preview, verts, tris_out, Pm, tris, minY, args.out)


def render_preview(path, verts, tris_out, Pm, bodyTris, minY, out_dir):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.samples = 48
    sc.render.resolution_x, sc.render.resolution_y = 900, 900
    head = Pm[:, 1] > 1.45
    keep = head[bodyTris].all(axis=1)
    me = bpy.data.meshes.new("head")
    me.from_pydata([tuple((x, -z, y)) for x, y, z in Pm], [], [tuple(t) for t in bodyTris[keep]])
    ob = bpy.data.objects.new("head", me)
    sc.collection.objects.link(ob)
    mat = bpy.data.materials.new("skin")
    mat.use_nodes = True
    mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.55, 0.38, 0.28, 1)
    me.materials.append(mat)
    hv = [tuple(((pb[0] / 10.0), -(pb[2] / 10.0), (pb[1] / 10.0 - minY))) for pb, _n, _uv, _k, _a in verts]
    hm = bpy.data.meshes.new("hair")
    hm.from_pydata(hv, [], [tuple(t) for t in tris_out])
    uvl = hm.uv_layers.new()
    for poly in hm.polygons:
        for li in poly.loop_indices:
            u, t = verts[hm.loops[li].vertex_index][2]
            uvl.data[li].uv = (u, 1.0 - t)
    ho = bpy.data.objects.new("hair", hm)
    sc.collection.objects.link(ho)
    hmat = bpy.data.materials.new("hair")
    hmat.use_nodes = True
    nt = hmat.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    ta = nt.nodes.new("ShaderNodeTexImage")
    ta.image = bpy.data.images.load(os.path.join(out_dir, "hair_albedo.jpg"))
    tm = nt.nodes.new("ShaderNodeTexImage")
    tm.image = bpy.data.images.load(os.path.join(out_dir, "hair_arm.jpg"))
    tm.image.colorspace_settings.name = "Non-Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tm.outputs["Color"], sep.inputs["Color"])
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs["Factor"].default_value = 1.0
    nt.links.new(ta.outputs["Color"], mix.inputs[6])
    bsdf.inputs["Base Color"].default_value = (0.03, 0.022, 0.016, 1)
    nt.links.new(sep.outputs["Red"], bsdf.inputs["Alpha"])
    bsdf.inputs["Roughness"].default_value = 0.4
    hm.materials.append(hmat)
    cam = bpy.data.cameras.new("cam")
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    crown = Pm[:, 1].max()
    import mathutils
    tgt = mathutils.Vector((0, 0, crown - 0.1))
    eye = mathutils.Vector((0.28, -0.32, crown - 0.02))
    co.location = eye
    co.rotation_euler = (tgt - eye).to_track_quat("-Z", "Y").to_euler()
    cam.lens = 60
    for loc, e in (((1.5, -1.5, crown + 1.0), 800), ((-1.5, 1.0, crown + 0.5), 300)):
        l = bpy.data.lights.new("l", "AREA")
        l.energy = e
        l.size = 1.5
        lo = bpy.data.objects.new("l", l)
        lo.location = loc
        lo.rotation_euler = (mathutils.Vector((0, 0, crown)) - mathutils.Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        sc.collection.objects.link(lo)
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.3, 0.32, 0.35, 1)
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    log("preview: " + path)


if __name__ == "__main__":
    main()
