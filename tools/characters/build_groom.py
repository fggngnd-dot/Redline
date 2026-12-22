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


def cell_u(cell, rng, inset=0.06):
    lo = (cell + inset) / CELLS
    hi = (cell + 1 - inset) / CELLS
    if rng.random() < 0.5:
        return lo, hi
    return hi, lo  # mirrored for variety


# ------------------------------------------------------- barber families (LB2)
#
# The game draws a haircut by trimming a groom (looks/GroomCut.h): it can only
# take length off. So each way hair can lie gets its own groom, built at the
# longest the game's styles of that family need (body/Style.cpp), and the
# barber trims it region by region. `--family NAME` builds one of them into
# <name>_<family>.groom (binary, below) and a "groom" line in <name>.char; the
# default run (teo.hair, the crop with brows) is unchanged.
#
# Lengths in metres per region (body::HairRegion order: top, front, crown,
# side_top, side_low, nape); comb: how it lies; curl: turns per card; gravity:
# how much it falls; body: collide with the neck, shoulders and back too.
FAMILIES = {
    "sweptback": dict(top=0.14, front=0.15, crown=0.11, side_top=0.045, side_low=0.012, nape=0.016, lift=0.2, messy=0.09,
                      comb="back", curl=0.0, gravity=0.25, cards=3400),
    "sidepart": dict(top=0.12, front=0.14, crown=0.10, side_top=0.08, side_low=0.06, nape=0.06, lift=0.12, messy=0.12,
                     comb="part", curl=0.0, gravity=0.5, cards=3600, body=True),
    "curls": dict(top=0.08, front=0.07, crown=0.07, side_top=0.05, side_low=0.02, nape=0.03, lift=0.4, messy=0.28,
                  comb="crop", curl=1.4, gravity=0.12, cards=3600, hug=0.5, slack=0.012, front_up=True),
    "coils": dict(top=0.09, front=0.09, crown=0.09, side_top=0.08, side_low=0.07, nape=0.07, lift=0.85, messy=0.4,
                  comb="radial", curl=2.4, gravity=0.04, cards=4400, hug=0.0),
    "long": dict(top=0.36, front=0.30, crown=0.36, side_top=0.34, side_low=0.32, nape=0.34, lift=0.06, messy=0.1,
                 comb="down", curl=0.0, gravity=1.0, cards=4600, body=True, hug=0.45, slack=0.012, flyaways=24),
    "cornrows": dict(top=0.10, front=0.10, crown=0.10, side_top=0.08, side_low=0.06, nape=0.06, kind="cornrows"),
    "braids": dict(top=0.30, front=0.30, crown=0.30, side_top=0.25, side_low=0.20, nape=0.20, kind="locs", comb="down",
                   lift=0.3, plait=0.22, radius=0.0036, count=230, body=True),
    "locs": dict(top=0.25, front=0.25, crown=0.25, side_top=0.22, side_low=0.20, nape=0.20, kind="locs", comb="down",
                 lift=0.35, plait=0.06, radius=0.0052, count=170, body=True),
    # Beard (four regions: chops, chin, mustache, neck), in metres: the longest of the beard styles.
    "beard": dict(chops=0.03, chin=0.04, mustache=0.022, neck=0.015, kind="beard"),
}
REGIONS = ("top", "front", "crown", "side_top", "side_low", "nape")
BEARD_REGIONS = ("chops", "chin", "mustache", "neck")


def write_groom(path, cards, built, origin, family):
    """<name>_<family>.groom: little-endian binary.
        "RLG1", u32 cards, u32 vertices, f32 built[6] (metres per region), f32 origin[3] (base-mesh units), f32 step
        per card: u16 rows, u8 across, u8 flags (1 seen from both sides, 2 a closed tube), u8 kind, u8 region, u16 0, i32 anchor
        per vertex (rows x across, row by row, root first): i16 position[3] ((p - origin) / step), i8 normal[3], u8 0, u16 u, u16 v
    Triangles are implied: quads between neighbouring rows and columns (round the tube when closed)."""
    import struct
    nv = sum(c["pts"].shape[0] * c["pts"].shape[1] for c in cards)
    allp = np.concatenate([c["pts"].reshape(-1, 3) for c in cards])
    step = float(np.abs(allp - origin).max()) / 32000.0
    with open(path, "wb") as f:
        f.write(b"RLG1")
        f.write(struct.pack("<II", len(cards), nv))
        f.write(struct.pack("<6f", *built))
        f.write(struct.pack("<3f", *origin))
        f.write(struct.pack("<f", step))
        for c in cards:
            rows, across = c["pts"].shape[:2]
            f.write(struct.pack("<HBBBBHi", rows, across, c["flags"], c["kind"], c["region"], 0, c["anchor"]))
        for c in cards:
            q = np.round((c["pts"].reshape(-1, 3) - origin) / step).astype("<i2")
            n = np.clip(np.round(c["nrm"].reshape(-1, 3) * 127), -127, 127).astype("<i1")
            uv = np.clip(np.round(c["uv"].reshape(-1, 2) * 65535), 0, 65535).astype("<u2")
            rec = np.zeros(len(q), dtype=[("p", "<i2", 3), ("n", "i1", 3), ("pad", "u1"), ("uv", "<u2", 2)])
            rec["p"], rec["n"], rec["uv"] = q, n, uv
            f.write(rec.tobytes())
    log("wrote %s: %d cards, %d vertices, %.0f KB" % (os.path.basename(path), len(cards), nv, os.path.getsize(path) / 1024))


def build_family(args, name, rng, L):
    """Builds one family's groom. L: main()'s locals (the head, its surface, the scalp field...)."""
    fam = args.family
    if fam not in FAMILIES:
        raise SystemExit("unknown family %s (one of %s)" % (fam, ", ".join(FAMILIES)))
    F = dict(FAMILIES[fam])
    Pm, tris, vn, minY = L["Pm"], L["tris"], L["vn"], L["minY"]
    crown, frontZ, backZ, eyeL, eyeR, eyeY = L["crown"], L["frontZ"], L["backZ"], L["eyeL"], L["eyeR"], L["eyeY"]
    scalp_field, sample_roots, headTris = L["scalp_field"], L["sample_roots"], L["headTris"]
    S, SN = L["S"], L["SN"]
    hc = L["hc"]
    if F.get("body"):
        # Long hair lies on the neck, shoulders and back: collide with them too.
        up = tris[(Pm[tris][:, :, 1] > crown - 0.62).all(axis=1)]
        bary = rng.dirichlet((1, 1, 1), size=(len(up), 3))
        S2 = np.einsum("tkc,tcd->tkd", bary, Pm[up]).reshape(-1, 3)
        N2 = np.einsum("tkc,tcd->tkd", bary, vn[up]).reshape(-1, 3)
        N2 /= np.linalg.norm(N2, axis=1, keepdims=True)
        S, SN = np.concatenate([S, S2]), np.concatenate([SN, N2])
    tree = cKDTree(S)

    def push_out(p, minOff):
        d, i = tree.query(p)
        q, nq = S[i], SN[i]
        off = np.sum((p - q) * nq, axis=1)
        under = off < minOff
        p[under] += nq[under] * (minOff[under] - off[under])[:, None]
        # Keep the face clear: below the brows and in front of the ears, hair is
        # tucked out to the side (behind the ears) instead of hanging over the eyes.
        depth = (p[:, 2] - backZ) / (frontZ - backZ)
        face = (p[:, 1] < eyeY + 0.035) & (p[:, 1] > eyeY - 0.16) & (depth > 0.62)
        half = 0.5 * abs(eyeL[0] - eyeR[0]) + 0.045
        inside = face & (np.abs(p[:, 0]) < half)
        sx = np.where(p[:, 0] >= 0, 1.0, -1.0)
        p[inside, 0] = sx[inside] * half
        return p

    def region_of(p):
        """Which of the six barber regions (as the game splits them, looks/GroomCut.h)."""
        h = crown - p[:, 1]
        depth = (p[:, 2] - backZ) / (frontZ - backZ)
        top = smooth(0.095, 0.03, h) > 0.5
        r = np.where(top, np.where(depth > 0.76, 1, np.where(depth < 0.38, 2, 0)),
                     np.where(depth < 0.35, 5, np.where(h < 0.095, 3, 4)))
        return r.astype(int)

    def lengths(p):
        r = region_of(p)
        return np.array([F[REGIONS[k]] for k in r]), r

    down = np.array([0.0, -1.0, 0.0])
    fwd = np.array([0.0, 0.0, 1.0])

    def comb_at(p, n):
        h = crown - p[:, 1]
        depth = (p[:, 2] - backZ) / (frontZ - backZ)
        topness = smooth(0.095, 0.03, h)[:, None]
        sideComb = down[None, :] * 0.8 - fwd[None, :] * 0.35
        mode = F["comb"]
        if mode == "back":
            top = -fwd[None, :] * 1.0 + down[None, :] * 0.1 + np.zeros_like(p)
        elif mode == "part":
            part = 0.028  # a side part on his left
            away = np.sign(p[:, 0] - part)[:, None] * np.array([1.0, 0.0, 0.0])[None, :]
            top = away * 0.9 - fwd[None, :] * 0.25 * (1 - smooth(0.6, 0.9, depth))[:, None] + down[None, :] * 0.15
        elif mode == "radial":
            top = n.copy()
            sideComb = n * 0.7 + down[None, :] * 0.3
        elif mode == "down":
            away = np.sign(p[:, 0] + 1e-4)[:, None] * np.array([1.0, 0.0, 0.0])[None, :]  # parted in the middle
            # Off the face: the front swept out to the sides and back, behind the ears.
            front = smooth(0.62, 0.85, depth)[:, None]
            top = away * (0.7 + 0.5 * front) - fwd[None, :] * (0.5 + 0.6 * front) + down[None, :] * 0.2
            sideComb = down[None, :] * 0.9 - fwd[None, :] * 0.2
        else:  # crop: forward in front of the crown whorl, back behind it
            fore = smooth(0.3, 0.46, depth)[:, None]
            rise = 0.6 if F.get("front_up") else -0.15  # curls pushed up off the forehead
            top = (fwd[None, :] + np.array([0, rise, 0])[None, :]) * fore + (-fwd[None, :] * 0.7 + down[None, :] * 0.5) * (1 - fore)
        comb = top * topness + sideComb * (1 - topness)
        comb = comb - n * np.sum(comb * n, axis=1, keepdims=True)
        return comb / np.maximum(np.linalg.norm(comb, axis=1, keepdims=True), 1e-9), topness[:, 0]

    hug = F.get("hug", 0.85)
    hug_slack = F.get("slack", 0.004)

    def grow(root, n, length, comb, lift, segs, messy, offBase, offTip, curl, gravity):
        N = len(root)
        pts = np.zeros((N, segs + 1, 3))
        pts[:, 0] = root + n * offBase[:, None]
        d = n * lift[:, None] + comb * (1 - lift[:, None])
        d /= np.linalg.norm(d, axis=1, keepdims=True)
        b1 = np.cross(comb, n)
        b1 /= np.maximum(np.linalg.norm(b1, axis=1, keepdims=True), 1e-9)
        ph = rng.uniform(0, 6.283, N)
        wob = rng.normal(0, 1, (N, 3))
        ds = length / segs
        for s in range(1, segs + 1):
            t = s / segs
            noise = (wob + rng.normal(0, 0.6, (N, 3))) * messy * 0.35
            spin = (np.cos(ph + s * curl * 6.283 / segs * 2.0)[:, None] * b1 +
                    np.sin(ph + s * curl * 6.283 / segs * 2.0)[:, None] * n) * curl * 0.45
            d = d + comb * 0.9 + down[None, :] * (0.18 + gravity * 1.6) * t + noise + spin
            d /= np.linalg.norm(d, axis=1, keepdims=True)
            p = pts[:, s - 1] + d * ds[:, None]
            # Hair lies on the head (combed, weighed down, held by product): near the
            # scalp it follows the surface instead of carrying on along a tangent.
            dist, k = tree.query(p)
            q, nq = S[k], SN[k]
            off = np.sum((p - q) * nq, axis=1)
            lo = offBase + (offTip - offBase) * t
            hi = lo + hug_slack
            near = (dist < 0.04) & (p[:, 1] > eyeY - 0.06)  # below the head it hangs free
            over = near & (off > hi)
            p[over] -= nq[over] * (off[over] - hi[over])[:, None] * hug
            p = push_out(p, lo)
            d = (p - pts[:, s - 1])
            d /= np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
            pts[:, s] = p
        return pts

    cards = []

    def strip_card(curve, width, cell, nHint, kind, both, region, anchor=-1):
        segs_ = len(curve) - 1
        u0, u1 = cell_u(cell, rng)
        pts = np.zeros((segs_ + 1, 2, 3))
        nrm = np.zeros((segs_ + 1, 2, 3))
        uv = np.zeros((segs_ + 1, 2, 2))
        for s in range(segs_ + 1):
            tng = curve[min(s + 1, segs_)] - curve[max(s - 1, 0)]
            tng /= max(np.linalg.norm(tng), 1e-9)
            _, k = tree.query(curve[s])
            sn = SN[k] * 0.7 + nHint * 0.3
            wv = np.cross(tng, sn)
            wv /= max(np.linalg.norm(wv), 1e-9)
            nr = np.cross(wv, tng)
            if np.dot(nr, sn) < 0:
                nr = -nr
            t = s / segs_
            hw = width * 0.5 * (1.0 - 0.55 * t * t)
            for side, u in ((0, u0), (1, u1)):
                pts[s, side] = curve[s] + wv * hw * (-1 if side == 0 else 1)
                nrm[s, side] = nr
                uv[s, side] = (u, t)
        cards.append(dict(pts=(pts + np.array([0, minY, 0])) * 10.0, nrm=nrm, uv=uv, flags=1 if both else 0, kind=kind,
                          region=int(region), anchor=anchor))

    def tube_card(curve, radius, cell, kind, region, sides=6, bumps=0.0):
        segs_ = len(curve) - 1
        u0, u1 = cell_u(cell, rng)
        pts = np.zeros((segs_ + 1, sides, 3))
        nrm = np.zeros((segs_ + 1, sides, 3))
        uv = np.zeros((segs_ + 1, sides, 2))
        ref = np.array([0.0, 0.0, 1.0])
        prev = np.array([0.0, -1.0, 0.0])
        for s in range(segs_ + 1):
            tng = curve[min(s + 1, segs_)] - curve[max(s - 1, 0)]
            if np.linalg.norm(tng) < 1e-6:
                tng = prev
            tng = tng / max(np.linalg.norm(tng), 1e-9)
            prev = tng
            a = np.cross(tng, ref)
            if np.linalg.norm(a) < 1e-3:
                a = np.cross(tng, np.array([1.0, 0, 0]))
            a /= np.linalg.norm(a)
            b = np.cross(tng, a)
            t = s / segs_
            for k in range(sides):
                ang = 6.283 * k / sides
                # Plaits: the radius swells and pinches along a braid, offset round it (a three-strand twist).
                r = radius * (1.0 - 0.25 * t * t) * (1.0 + bumps * np.sin(s * 2.4 + ang * 1.5))
                o = np.cos(ang) * a + np.sin(ang) * b
                pts[s, k] = curve[s] + o * r
                nrm[s, k] = o
                uv[s, k] = (u0 + (u1 - u0) * (0.5 + 0.5 * np.cos(ang)), t)
        cards.append(dict(pts=(pts + np.array([0, minY, 0])) * 10.0, nrm=nrm, uv=uv, flags=2, kind=kind, region=int(region),
                          anchor=-1))

    built = [F.get(r, 0.0) for r in REGIONS]
    kind = F.get("kind", "cards")
    if kind == "cards":
        nCards = int(F["cards"])
        roots, rn, rf = sample_roots(int(nCards * 1.3))
        roots, rn, rf = roots[:nCards], rn[:nCards], rf[:nCards]
        Ls, reg = lengths(roots)
        comb, topness = comb_at(roots, rn)
        lift = F["lift"] * topness + 0.1 * (1 - topness)
        Ls = Ls * rng.uniform(0.85, 1.1, len(Ls)) * (0.55 + 0.45 * rf)
        longHair = max(built) > 0.2
        segs = 14 if longHair else 10 if max(built) > 0.1 else 7
        layer = np.where(np.arange(len(roots)) < 0.3 * len(roots), 0, np.where(np.arange(len(roots)) < 0.65 * len(roots), 1, 2))
        for lay, (offB, offT, width, cellNames) in enumerate([
                (0.0006, 0.002 + 0.004 * longHair, 0.013, ("base_dense", "base_soft")),
                (0.0012, 0.0045 + 0.006 * longHair, 0.012, ("mid_a", "mid_b")),
                (0.0018, 0.007 + 0.008 * longHair, 0.011, ("piece_a", "piece_b"))]):
            m = layer == lay
            Lm = Ls[m] * (0.7 if lay == 0 else 0.9 if lay == 1 else 1.0)
            curve = grow(roots[m], rn[m], Lm, comb[m], lift[m] * (0.5 + 0.25 * lay), segs, F["messy"] * (0.5 + 0.4 * lay),
                         np.full(m.sum(), offB), np.full(m.sum(), offT), F["curl"], F["gravity"])
            for i in range(len(curve)):
                wdt = min(width * rng.uniform(0.8, 1.25) * (1.4 if longHair else 1.0), 0.45 * Lm[i]) * (0.45 + 0.55 * rf[m][i])
                cell = CELL[cellNames[rng.integers(2)]]
                strip_card(curve[i], wdt, cell, rn[m][i], lay, lay == 2, reg[m][i])
        # Flyaways.
        nf = int(F.get("flyaways", 120))
        fr, fn_, _ = sample_roots(nf * 2)
        fr, fn_ = fr[:nf], fn_[:nf]
        fL, freg = lengths(fr)
        fcomb, ftop = comb_at(fr, fn_)
        fcurve = grow(fr, fn_, fL * rng.uniform(0.9, 1.2, len(fL)), fcomb, np.full(len(fr), 0.3), segs, F["messy"] * 1.6,
                      np.full(len(fr), 0.003), np.full(len(fr), 0.012), F["curl"], F["gravity"])
        for i in range(len(fcurve)):
            strip_card(fcurve[i], 0.0022 * rng.uniform(0.8, 1.3), CELL["wisp"], fn_[i], 3, True, freg[i])
    elif kind == "cornrows":
        # Cornrows front to back, plaited flat to the scalp, ending in short tails at the nape.
        rows = 13
        for ri in range(rows):
            x = -0.066 + 0.132 * ri / (rows - 1)
            path = []
            for a in np.linspace(1.35, -1.75, 60):  # radians from straight up: front (+) over the top to the nape
                p = hc + np.array([x, np.cos(a) * 0.115, np.sin(a) * 0.105 + 0.004])
                d, k = tree.query(p)
                q, nq = S[k], SN[k]
                if scalp_field(q[None, :])[0] < 0.5:
                    if path:
                        break
                    continue
                path.append(q + nq * 0.0045)
            if len(path) < 8:
                continue
            path = np.array(path)
            reg = region_of(path[:1])[0]
            # A short tail past the nape.
            tail = path[-1] + np.array([0.0, -0.012, -0.004]) * np.arange(1, 4)[:, None]
            curve = np.concatenate([path, tail])
            keepPts = np.concatenate([[True], np.linalg.norm(np.diff(curve, axis=0), axis=1) > 1e-4])
            tube_card(curve[keepPts], 0.0042, CELL["base_dense"], 1, reg, sides=6, bumps=0.22)
    elif kind == "locs":
        cnt = int(F["count"])
        roots, rn, rf = sample_roots(cnt * 2)
        roots, rn = roots[:cnt], rn[:cnt]
        Ls, reg = lengths(roots)
        comb, topness = comb_at(roots, rn)
        curve = grow(roots, rn, Ls * rng.uniform(0.85, 1.1, len(Ls)), comb, F["lift"] * topness + 0.05, 16, 0.06,
                     np.full(len(roots), 0.004), np.full(len(roots), 0.012), 0.0, 1.0)
        for i in range(len(curve)):
            tube_card(curve[i], F["radius"] * rng.uniform(0.85, 1.15), CELL["base_dense"], 1, reg[i], sides=6, bumps=F["plait"])
    elif kind == "beard":
        built = [F[r] for r in BEARD_REGIONS] + [0.0, 0.0]
        build_beard(L, F, rng, strip_card, cards, tree, S, SN)
    out = args.out
    path = os.path.join(out, "%s_%s.groom" % (name, fam))
    origin = np.array([0.0, (eyeY + minY) * 10.0, 0.0])
    write_groom(path, cards, built, origin, fam)
    charPath = os.path.join(out, name + ".char")
    lines = [l for l in open(charPath).read().splitlines() if not l.startswith("groom %s " % fam)]
    lines.append("groom %s %s_%s.groom" % (fam, name, fam))
    open(charPath, "w").write("\n".join(lines) + "\n")
    if args.preview_png:
        preview_family(args.preview_png, cards, Pm, tris, minY)


def build_beard(L, F, rng, strip_card, cards, tree, S, SN):
    """Beard cards on the jaw, chin, upper lip and upper neck (the build_character.py beard mask's area),
    each riding on the base.obj vertex under it (so the jaw and lips move it), at the longest beard
    style's length; the game trims them per region like the scalp."""
    Pm, faces, eyeL, eyeR = L["Pm"], L["faces"], L["eyeL"], L["eyeR"]
    isHead, headTris, vn = L["isHead"], L["headTris"], L["vn"]
    centre = 0.5 * (eyeL + eyeR)
    E = float(np.linalg.norm(eyeL - eyeR))
    xax = (eyeL - eyeR) / E
    yax = np.array([0.0, 1.0, 0.0])
    zax = np.cross(xax, yax)
    zax /= np.linalg.norm(zax)
    if zax[2] < 0:
        zax = -zax
    import gzip
    lips = {int(k) for k in json.load(gzip.open(os.path.join(L["args"].mpfb, "uv_layers", "lips_solid.json.gz"), "rt"))}
    lipV = sorted({v for g, c, gi in faces if gi in lips for v, _t in c})
    mouth = Pm[lipV].mean(axis=0)
    my = float((mouth - centre) @ yax / E)

    def gauss(x, s):
        return np.exp(-(x / s) ** 2)

    def field(p):
        rel = p - centre
        hx, hy, hz = rel @ xax / E, rel @ yax / E, rel @ zax / E
        ax = np.abs(hx)
        beard = np.clip((-hy - 1.0) * 2.2, 0, 1) * np.clip((hy + 3.1) * 2.5, 0, 1)
        beard *= np.clip((1.38 - ax) * 3.0, 0, 1)
        cheek_line = -0.95 - 0.35 * np.clip(ax - 0.45, 0, 1)
        beard *= np.clip((cheek_line - hy) * 4 + 1, 0, 1)
        upper = gauss(hy - (my + 0.22), 0.09) * np.clip((0.5 - ax) * 4, 0, 1)
        beard = np.maximum(beard, upper)
        lipband = (np.abs(hy - my) < 0.16) * (ax < 0.42)
        beard *= (1 - lipband) * np.clip((hz + 0.6) * 2, 0, 1)
        # Regions: mustache above the mouth, chin below it, neck under the jaw, chops the rest.
        reg = np.where((hy > my) & (ax < 0.55), 2, np.where(hy < -2.25, 3, np.where((ax < 0.5) & (hy < my), 1, 0)))
        return np.clip(beard, 0, 1), reg, hx, hy

    hp = Pm[headTris]
    area = 0.5 * np.linalg.norm(np.cross(hp[:, 1] - hp[:, 0], hp[:, 2] - hp[:, 0]), axis=1)
    f, _r, _x, _y = field(hp.mean(axis=1))
    w = area * f
    n = int(F.get("samples", 6400))
    ti = rng.choice(len(headTris), size=n, p=w / w.sum())
    b = rng.dirichlet((1, 1, 1), size=n)
    p = np.einsum("nc,ncd->nd", b, hp[ti])
    nn = np.einsum("nc,ncd->nd", b, vn[headTris[ti]])
    nn /= np.linalg.norm(nn, axis=1, keepdims=True)
    fv, reg, hx, hy = field(p)
    keep = rng.random(n) < fv
    p, nn, reg, hx, hy = p[keep], nn[keep], reg[keep], hx[keep], hy[keep]
    # The neck: under the jaw, where the skin faces down (whatever the face field called it).
    reg = np.where((reg != 2) & (nn[:, 1] < -0.4), 3, reg)
    lengthOf = np.array([F["chops"], F["chin"], F["mustache"], F["neck"]])
    headIdx = np.where(isHead)[0]
    vtree = cKDTree(Pm[headIdx])
    for i in range(len(p)):
        # Beard hair grows down (and out from the chin), the mustache down over the lip.
        dirn = np.array([0.0, -1.0, 0.0]) + nn[i] * (0.6 if reg[i] == 1 else 0.4)
        dirn -= nn[i] * np.dot(dirn, nn[i]) * 0.35
        dirn /= np.linalg.norm(dirn)
        Lb = lengthOf[reg[i]] * rng.uniform(0.75, 1.1)
        segs = 5
        curve = [p[i] + nn[i] * 0.0012]
        d = dirn.copy()
        for s in range(1, segs + 1):
            d = d + np.array([0.0, -0.25, 0.0]) * s / segs + rng.normal(0, 0.25, 3)
            d /= np.linalg.norm(d)
            q = curve[-1] + d * Lb / segs
            dd, k = tree.query(q)
            off = np.dot(q - S[k], SN[k])
            # A beard stands off the skin (more toward the tips: it has body), so it reads from any side.
            lift = 0.0015 + (0.006 if reg[i] != 2 else 0.003) * s / segs * min(1.0, Lb / 0.02)
            if off < lift:
                q = q + SN[k] * (lift - off)
            curve.append(q)
        anchor = int(headIdx[vtree.query(p[i])[1]])
        strip_card(np.array(curve), 0.0045 * rng.uniform(0.8, 1.2), CELL["mid_b" if rng.random() < 0.5 else "piece_b"], nn[i], 5,
                   True, reg[i], anchor)
    log("beard: %d cards" % len(cards))


def preview_family(path, cards, Pm, tris, minY):
    """A quick check image without Blender: front, three-quarter, side and back. The head's
    triangles and the hair's quads painted back to front, lit from above-front."""
    from PIL import ImageDraw
    W, H = 1600, 520
    img = Image.new("RGB", (W, H), (200, 203, 207))
    dr = ImageDraw.Draw(img)
    top = Pm[:, 1].max()
    keep = (Pm[tris][:, :, 1] > top - 0.5).all(axis=1)
    head = Pm[tris[keep]]
    quads = []
    for c in cards:
        q = c["pts"] / 10.0 - np.array([0, minY, 0])
        rows, across = q.shape[:2]
        cols = range(across) if c["flags"] & 2 else range(across - 1)
        for r in range(rows - 1):
            for k in cols:
                k2 = (k + 1) % across
                quads.append((q[r, k], q[r, k2], q[r + 1, k2], q[r + 1, k]))
    quads = np.array(quads)
    light = np.array([0.3, 0.8, 0.5])
    light /= np.linalg.norm(light)
    for v, yaw in enumerate((0.0, 0.6, 1.5708, 3.1416)):
        c, s_ = np.cos(yaw), np.sin(yaw)
        rot = np.array([[c, 0, s_], [0, 1, 0], [-s_, 0, c]])
        ox = 200 + v * 400
        polys = []
        for kind, arr in (("h", head), ("q", quads)):
            r = arr @ rot.T
            depth = r[:, :, 2].mean(axis=1)
            nrm = np.cross(arr[:, 1] - arr[:, 0], arr[:, 2] - arr[:, 0])
            nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-12)
            lit = np.abs(nrm @ light)
            for i in range(len(arr)):
                polys.append((depth[i], kind, r[i], lit[i]))
        polys.sort(key=lambda t: t[0])
        for _d, kind, r, lit in polys:
            pts = [(ox + x * 900, 30 + (top + 0.02 - y) * 900) for x, y, _z in r]
            if kind == "h":
                g = int(90 + 120 * lit)
                dr.polygon(pts, fill=(g, int(g * 0.78), int(g * 0.66)))
            else:
                g = int(18 + 45 * lit)
                dr.polygon(pts, fill=(g, int(g * 0.85), int(g * 0.7)))
    img.save(path)
    log("preview: " + path)


# ------------------------------------------------------------------- the groom

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--spec", required=True)
    ap.add_argument("--mpfb", required=True)
    ap.add_argument("--weights", required=True, help="MakeHuman default_weights.mhw")
    ap.add_argument("--out", required=True)
    ap.add_argument("--seed", type=int, default=1871)
    ap.add_argument("--preview", help="render a check image (Blender Cycles) to this PNG")
    ap.add_argument("--family", help="build a barber family groom instead (looks LB2): " + ", ".join(FAMILIES))
    ap.add_argument("--preview-png", help="with --family: a quick check image (no Blender)")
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

    if args.family:
        build_family(args, name, rng, locals())
        return

    cards = []  # (curve points, widths, cell, normals-hint)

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
    for eye, sgn in ((eyeL, lsign), (eyeR, -lsign)):
        side = "left" if eye is eyeL else "right"
        bv = np.array(sorted(browVerts[side])) if browVerts[side] else surfIdx
        btree = cKDTree(Pm[bv])
        inner = eye + np.array([-sgn * 0.0125, 0.0115, 0.006])
        outer = eye + np.array([sgn * 0.03, 0.0105, -0.012])
        for _ in range(int(cut["brow_cards"])):
            a = rng.random() ** 0.85  # 0 inner .. 1 outer
            arch = 0.004 * math.sin(min(a / 0.7, 1.0) * math.pi * 0.5) - 0.006 * max(0.0, a - 0.7) / 0.3
            thick = 0.0062 * (1 - 0.6 * a)  # wider at the head of the brow
            p = inner + (outer - inner) * a + np.array([0, arch + rng.normal(0, thick * 0.32), 0])
            _, k = tree.query(p)
            q, nq = S[k], SN[k]
            p = q + nq * 0.0006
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
            anchor = int(bv[btree.query(p)[1]])
            brow.append((pts, 0.0017 * rng.uniform(0.8, 1.2), CELL["brow"], nq, 4, anchor))
    cards += brow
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

    os.makedirs(args.out, exist_ok=True)
    paint_atlas(args.out, np.random.default_rng(args.seed + 1))
    with open(os.path.join(args.out, name + ".hair"), "w") as f:
        f.write("# Hair groom made by tools/characters/build_groom.py; do not edit by hand.\n")
        f.write("# v px py pz nx ny nz u v kind anchor  (base-mesh units; v: 0 root .. 1 tip;\n")
        f.write("#   kind 0 base layer, 1 mid, 2 top pieces, 3 flyaway, 4 brow; anchor: base.obj vertex, brows only)\n")
        for pb, nrm, (u, t), kind, anchor in verts:
            f.write("v %.4f %.4f %.4f %.3f %.3f %.3f %.4f %.4f %d %d\n" % (pb[0], pb[1], pb[2], nrm[0], nrm[1], nrm[2], u, t, kind, anchor))
        for a, b, c in tris_out:
            f.write("t %d %d %d\n" % (a, b, c))
    charPath = os.path.join(args.out, name + ".char")
    lines = [l for l in open(charPath).read().splitlines() if not l.startswith(("hair ", "hairtex "))]
    lines += ["hair %s.hair" % name, "hairtex hair_albedo.jpg hair_normal.jpg hair_arm.jpg"]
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
