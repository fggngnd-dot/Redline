"""Animal bodies sculpted from anatomy as signed distance fields (wildlife W2).

Each species is a list of soft primitives (bones under the skin, muscle masses, fat
pads) placed on the game's skeleton, blended with smooth unions so muscles flow into
each other the way they do under a hide, and meshed with marching cubes. Every
primitive names the body part it belongs to, so the mesh can be cut back into the
game's parts (body, neck, head, each leg) afterwards.

Coordinates: the game's model space (+x the animal's left, +y up, +z forward), metres,
for an animal of skeleton size 1; the builder scales by the guide's size.
"""

import numpy as np

# Labels: which game part a primitive belongs to.
BODY, NECK, HEAD = "body", "neck", "head"
LEG_FL, LEG_FR, LEG_HL, LEG_HR = "leg_fl", "leg_fr", "leg_hl", "leg_hr"


class Prim:
    """One soft shape. kind: 'ell' (ellipsoid), 'cone' (round cone between two points
    with two radii, its cross-section squashed by `squash` = width / depth), 'sub'
    (a sphere carved away). `blend`: how softly it melts into the rest (metres)."""

    def __init__(self, kind, label, a, b=None, ra=0.0, rb=0.0, radii=None, axes=None, blend=0.03, squash=1.0):
        self.kind, self.label = kind, label
        self.a = np.asarray(a, float)
        self.b = None if b is None else np.asarray(b, float)
        self.ra, self.rb = ra, rb
        self.radii = None if radii is None else np.asarray(radii, float)
        self.axes = None if axes is None else np.asarray(axes, float)
        self.blend, self.squash = blend, squash

    def scaled(self, k, origin=np.zeros(3)):
        p = Prim(self.kind, self.label, (self.a - origin) * k + origin,
                 None if self.b is None else (self.b - origin) * k + origin, self.ra * k, self.rb * k,
                 None if self.radii is None else self.radii * k, self.axes, self.blend * k, self.squash)
        return p

    def bounds(self):
        m = self.blend * 1.5
        if self.kind in ("ell",):
            r = float(self.radii.max()) + m
            return self.a - r, self.a + r
        if self.kind == "sub":
            r = self.ra + m
            return self.a - r, self.a + r
        r = max(self.ra, self.rb) + m
        return np.minimum(self.a, self.b) - r, np.maximum(self.a, self.b) + r

    def sdf(self, p):
        """p: (..., 3). Distance (approximate outside ellipsoids, good enough to blend)."""
        if self.kind == "ell":
            q = p - self.a
            if self.axes is not None:
                q = q @ self.axes.T  # rows: the ellipsoid's own axes
            r = self.radii
            k0 = np.linalg.norm(q / r, axis=-1)
            k1 = np.linalg.norm(q / (r * r), axis=-1)
            return k0 * (k0 - 1.0) / np.maximum(k1, 1e-9)
        if self.kind == "sub":
            return np.linalg.norm(p - self.a, axis=-1) - self.ra
        # Round cone (iq's), with the cross-section squashed sideways round its axis.
        a, b = self.a, self.b
        ba = b - a
        L = np.linalg.norm(ba)
        d = ba / L
        q = p - a
        t = q @ d
        radial = q - t[..., None] * d
        if self.squash != 1.0:
            side = np.cross([0.0, 1.0, 0.0], d)
            n = np.linalg.norm(side)
            side = side / n if n > 1e-6 else np.array([1.0, 0.0, 0.0])
            s = radial @ side
            radial = radial + (s / self.squash - s)[..., None] * side
        y = np.linalg.norm(radial, axis=-1)
        # Radius interpolated along the clamped segment: smooth and close enough to blend.
        h = np.clip(t / L, 0.0, 1.0)
        rr = self.ra + (self.rb - self.ra) * h
        return np.sqrt((t - h * L) ** 2 + y * y) - rr


def smin(a, b, k):
    h = np.clip(0.5 + 0.5 * (b - a) / k, 0.0, 1.0)
    return b + (a - b) * h - k * h * (1.0 - h)


def smax(a, b, k):
    return -smin(-a, -b, k)


def field(prims, lo, hi, voxel):
    """The blended distance field on a grid, and each voxel's label (the nearest shape)."""
    shape = np.ceil((hi - lo) / voxel).astype(int) + 1
    f = np.full(shape, 1.0, dtype=np.float32)
    lab = np.full(shape, -1, dtype=np.int16)
    best = np.full(shape, 1.0, dtype=np.float32)
    labels = sorted({p.label for p in prims})
    for p in prims:
        b0, b1 = p.bounds()
        i0 = np.clip(np.floor((b0 - lo) / voxel).astype(int), 0, shape - 1)
        i1 = np.clip(np.ceil((b1 - lo) / voxel).astype(int) + 1, 0, shape)
        xs = lo[0] + np.arange(i0[0], i1[0]) * voxel
        ys = lo[1] + np.arange(i0[1], i1[1]) * voxel
        zs = lo[2] + np.arange(i0[2], i1[2]) * voxel
        P = np.stack(np.meshgrid(xs, ys, zs, indexing="ij"), axis=-1)
        d = p.sdf(P).astype(np.float32)
        sl = (slice(i0[0], i1[0]), slice(i0[1], i1[1]), slice(i0[2], i1[2]))
        if p.kind == "sub":
            f[sl] = smax(f[sl], -d, p.blend)
            continue
        f[sl] = smin(f[sl], d, p.blend)
        closer = d < best[sl]
        best[sl] = np.where(closer, d, best[sl])
        lab[sl] = np.where(closer, labels.index(p.label), lab[sl])
    return f, lab, labels


def frame(d):
    """Unit axes for a direction: rows (side, up, along)."""
    d = np.asarray(d, float)
    d = d / np.linalg.norm(d)
    side = np.cross([0.0, 1.0, 0.0], d)
    n = np.linalg.norm(side)
    side = side / n if n > 1e-6 else np.array([1.0, 0.0, 0.0])
    up = np.cross(d, side)
    if up[1] < 0:
        side, up = -side, -up
    return np.stack([side, up, d])


def along(d):
    """Ellipsoid axes with its second (`up`) radius along d: rows (side, d, third)."""
    d = np.asarray(d, float)
    d = d / np.linalg.norm(d)
    side = np.array([1.0, 0.0, 0.0]) - d * d[0]
    side /= np.linalg.norm(side)
    return np.stack([side, d, np.cross(side, d)])


def whitetail(sk, eyes, male, extra=None):
    """A whitetail deer on the game's skeleton `sk` (joints/ends per bone, size 1).

    Proportions from whitetail anatomy plates, taxidermy form charts (doe ~36 cm neck
    at the throat latch, buck in rut 50+ cm), and side-on photos: chest depth ~45% of
    shoulder height, the brisket in front of the forelegs, a tucked flank, a sloping
    croup, lean bony lower legs with the tendons standing behind the cannons."""
    J, E = sk["joints"], sk["ends"]
    P = []
    ell = lambda label, c, r, axes=None, blend=0.04: P.append(Prim("ell", label, c, radii=r, axes=axes, blend=blend))
    cone = lambda label, a, b, ra, rb, blend=0.03, squash=1.0: P.append(
        Prim("cone", label, a, b, ra, rb, blend=blend, squash=squash))

    pel0, pel1 = J[0], E[0]
    ch0, ch1 = J[1], E[1]
    withers_y = ch1[1] + 0.12
    # Ribcage barrel: deep, narrower at the top, leaning down toward the brisket.
    rib_axes = frame([0.0, -0.12, 1.0])
    ell(BODY, [0.0, 0.745, 0.17], [0.112, 0.20, 0.30], rib_axes, 0.08)
    # Belly and flank: tucked up toward the hind legs.
    ell(BODY, [0.0, 0.745, -0.10], [0.108, 0.16, 0.25], frame([0.0, 0.18, 1.0]), 0.09)
    # The back: withers down to a level loin, the croup sloping off to the tail.
    cone(BODY, [0.0, withers_y - 0.06, 0.36], [0.0, 0.875, 0.02], 0.065, 0.07, 0.08, squash=1.4)
    cone(BODY, [0.0, 0.875, 0.02], [0.0, 0.86, -0.36], 0.07, 0.075, 0.08, squash=1.5)
    # Rump and the pelvis under it.
    ell(BODY, [0.0, 0.80, -0.42], [0.10, 0.115, 0.16], frame([0.0, -0.25, 1.0]), 0.08)
    # Brisket: the chest juts forward of the forelegs, low.
    ell(BODY, [0.0, 0.64, 0.42], [0.08, 0.10, 0.08], None, 0.07)
    # Withers / dorsal spines.
    ell(BODY, [0.0, withers_y - 0.06, 0.31], [0.035, 0.04, 0.11], frame([0.0, -0.3, 1.0]), 0.07)

    for side, leg_f, leg_h, fu, hu in ((1, LEG_FL, LEG_HL, 5, 11), (-1, LEG_FR, LEG_HR, 8, 14)):
        s = float(side)
        # ---- foreleg ----
        sh, el, kn, ft = J[fu], J[fu + 1], J[fu + 2], E[fu + 2]
        # Scapula: a flat blade from the withers down to the point of the shoulder.
        top = np.array([s * 0.075, withers_y - 0.06, 0.27])
        ell(BODY, (top + sh) / 2 + [s * 0.012, 0, 0], [0.04, 0.14, 0.08], along(sh - top), 0.07)
        # Upper arm (humerus with the triceps behind it).
        cone(leg_f, sh + [s * 0.005, 0.0, 0.0], el, 0.062, 0.046, 0.04, squash=0.8)
        ell(leg_f, el + [0.0, 0.07, -0.035], [0.042, 0.085, 0.055], along(sh - el), 0.04)
        # Forearm: muscle up top, slim and bony down to the knee.
        cone(leg_f, el, kn + [0.0, 0.02, 0.0], 0.040, 0.021, 0.03, squash=0.85)
        ell(leg_f, el + (kn - el) * 0.28 + [0.0, 0.0, 0.004], [0.034, 0.075, 0.036], None, 0.03)
        # Knee (carpus) and the cannon with its tendon.
        ell(leg_f, kn + [0.0, 0.0, 0.003], [0.022, 0.026, 0.025], None, 0.012)
        fet = ft + [0.0, 0.058, -0.012]
        cone(leg_f, kn, fet, 0.0165, 0.0155, 0.012, squash=0.8)
        cone(leg_f, kn + [0.0, -0.01, -0.013], fet + [0.0, 0.01, -0.012], 0.0085, 0.0085, 0.008)
        # Fetlock and pastern into the hoof (the game keeps its own hooves and dewclaws).
        ell(leg_f, fet + [0.0, 0.0, -0.004], [0.019, 0.022, 0.022], None, 0.01)
        cone(leg_f, fet, ft + [0.0, 0.034, 0.012], 0.016, 0.017, 0.01)

        # ---- hind leg ----
        hp, st, hk, hf = J[hu], J[hu + 1], J[hu + 2], E[hu + 2]
        # Thigh: femur under the quadriceps (front) and the hamstrings (back, the ham).
        cone(leg_h, hp + [-s * 0.035, 0.0, 0.0], st + [-s * 0.01, 0.0, 0.0], 0.07, 0.046, 0.06, squash=0.75)
        ham_axes = along(st - hp)
        ell(leg_h, hp + (st - hp) * 0.4 + [s * -0.04, 0.03, -0.07], [0.05, 0.14, 0.07], ham_axes, 0.08)
        ell(leg_h, hp + (st - hp) * 0.5 + [s * -0.025, 0.0, 0.05], [0.04, 0.10, 0.046], ham_axes, 0.07)
        # Stifle, then the gaskin (the hind "calf") down to the hock.
        ell(leg_h, st + [0.0, 0.0, 0.02], [0.034, 0.04, 0.034], None, 0.025)
        cone(leg_h, st, hk + [0.0, 0.02, 0.0], 0.046, 0.022, 0.03, squash=0.7)
        ell(leg_h, st + (hk - st) * 0.35 + [0.0, 0.0, -0.022], [0.03, 0.085, 0.045], None, 0.03)
        # Hock with the point of the heel (calcaneus) sticking out behind.
        ell(leg_h, hk + [0.0, 0.005, 0.0], [0.023, 0.03, 0.03], None, 0.012)
        ell(leg_h, hk + [0.0, 0.03, -0.035], [0.012, 0.018, 0.014], None, 0.012)
        hfet = hf + [0.0, 0.06, -0.012]
        cone(leg_h, hk, hfet, 0.0175, 0.0155, 0.012, squash=0.78)
        cone(leg_h, hk + [0.0, 0.01, -0.03], hfet + [0.0, 0.012, -0.013], 0.009, 0.0085, 0.008)
        ell(leg_h, hfet + [0.0, 0.0, -0.004], [0.019, 0.022, 0.022], None, 0.01)
        cone(leg_h, hfet, hf + [0.0, 0.034, 0.012], 0.016, 0.017, 0.01)

    # ---- neck ----
    n0, n1 = J[2], J[3]
    swell = 1.22 if male else 1.0
    nd = (n1 - n0) / np.linalg.norm(n1 - n0)
    base = n0 - nd * 0.06 + [0.0, -0.03, 0.0]
    mid = n0 + (n1 - n0) * 0.5 + [0.0, -0.01, 0.0]
    latch = n1 - nd * 0.02 + [0.0, -0.025, 0.0]
    cone(NECK, base, mid, 0.13 * swell, 0.08 * (1.0 + (swell - 1.0) * 0.8), 0.07, squash=0.62)
    cone(NECK, mid, latch, 0.078 * (1.0 + (swell - 1.0) * 0.8), 0.062, 0.05, squash=0.72)
    # Throat: the windpipe line under the neck, the larynx under the jaw.
    cone(NECK, base + [0.0, -0.06, 0.03], latch + [0.0, -0.03, 0.0], 0.03, 0.024, 0.04)
    # The crest along the top (swollen in a rutting buck).
    cone(NECK, base + [0.0, 0.07 * swell, -0.04], latch + [0.0, 0.035, -0.02], 0.035 * swell, 0.025, 0.05, squash=1.6)

    # ---- head ----
    h0, h1 = J[3], E[3]
    hf = frame(h1 - h0)  # rows: side, up, along (nose)
    hs, hu_, hd = hf
    L = np.linalg.norm(h1 - h0)
    at = lambda t, up=0.0, side=0.0: h0 + hd * (t * L) + hu_ * up + hs * side
    # Cranium (braincase behind the eyes) and the poll.
    ell(HEAD, at(0.15, 0.005), [0.054, 0.058, 0.075], hf, 0.03)
    # Cheekbones and the masseters on the jaw.
    for s in (1.0, -1.0):
        ell(HEAD, at(0.34, -0.022, s * 0.034), [0.022, 0.032, 0.055], hf, 0.025)
    # Face: tapering from the eyes to the muzzle, a straight bridge of the nose.
    cone(HEAD, at(0.28, 0.008), at(0.86, -0.004), 0.046, 0.025, 0.03, squash=0.9)
    # Muzzle: the upper lip and nostrils, slightly bulbous.
    ell(HEAD, at(0.90, -0.01), [0.023, 0.026, 0.035], hf, 0.02)
    # Lower jaw and chin.
    cone(HEAD, at(0.12, -0.045), at(0.84, -0.035), 0.026, 0.017, 0.03, squash=1.1)
    ell(HEAD, at(0.88, -0.042), [0.016, 0.014, 0.02], hf, 0.015)
    # Brows over the eyes, and the eye sockets themselves (the game's eyeballs sit in them).
    for c, r in eyes:
        c = np.asarray(c, float)
        # The bony orbit: the skull bulges out round each eye (deer eyes sit out on the sides).
        inward = -np.sign(c[0]) * hs * np.sign(hs[0]) if hs[0] != 0 else 0.0
        ell(HEAD, c + inward * (r * 0.7) + hu_ * (r * 0.25), [r * 1.7, r * 1.7, r * 2.1], hf, 0.025)
        P.append(Prim("sub", HEAD, c, ra=r * 1.04, blend=0.006))
    if extra:
        extra(P, sk, male, dict(base=base, mid=mid, latch=latch, swell=swell))
    return P


WHITETAIL_PELVIS_Y = 0.7451  # the whitetail's hip height at size 1: the base all cervids are scaled from


def cervid(extra=None):
    """Any deer on the whitetail's anatomy: the skeleton is brought to a whitetail's size
    (by hip height), sculpted, and the shapes grown back to the species' size."""
    def build(sk, eyes, male):
        q = float(sk["joints"][0][1]) / WHITETAIL_PELVIS_Y
        skn = {"joints": [np.asarray(j) / q for j in sk["joints"]], "ends": [np.asarray(e) / q for e in sk["ends"]]}
        eyn = [(np.asarray(c) / q, r / q) for c, r in eyes]
        return [p.scaled(q) for p in whitetail(skn, eyn, male, extra)]
    return build


def elk_extra(P, sk, male, n):
    """Elk: the dark shaggy mane hanging under the neck (long on bulls), a heavier
    brisket and a thicker neck all round."""
    base, mid, latch = n["base"], n["mid"], n["latch"]
    hang = 0.05 if male else 0.03
    P.append(Prim("cone", NECK, base + [0.0, -0.07, 0.02], latch + [0.0, -0.04, -0.01], hang * 1.2, hang * 0.8,
                  blend=0.05, squash=0.7))
    P.append(Prim("cone", NECK, base + [0.0, 0.0, -0.02], mid, 0.09, 0.07, blend=0.06, squash=0.75))
    P.append(Prim("ell", BODY, [0.0, 0.62, 0.40], radii=[0.08, 0.09, 0.08], blend=0.07))


SPECIES = {"whitetail_deer": whitetail, "elk": cervid(elk_extra), "mule_deer": cervid()}


WOLF_PELVIS_Y = 0.6248  # a she-wolf's hip height at size 1: the base canids are scaled from


def canid_body(sk, eyes, male, look):
    """A dog-family body (wolf, coyote, fox) in a she-wolf's proportions: a deep keel of a
    chest, the waist tucked right up, a level back, long lean legs on compact paws, a
    short thick neck, a broad skull with a clear stop and a long tapering muzzle.
    From wolf skeletal plates (Mech & Boitani), dog anatomy (Miller's) and photos."""
    J, E = sk["joints"], sk["ends"]
    P = []
    ell = lambda label, c, r, axes=None, blend=0.04: P.append(Prim("ell", label, c, radii=r, axes=axes, blend=blend))
    cone = lambda label, a, b, ra, rb, blend=0.03, squash=1.0: P.append(
        Prim("cone", label, a, b, ra, rb, blend=blend, squash=squash))
    lean = look.get("lean", 1.0)      # <1: slighter build (fox, coyote)
    legk = look.get("legs", 1.0)      # leg thickness
    ch0 = J[1]
    # Torso: the ribcage keel, the narrow loin, croup, brisket, the back line.
    ell(BODY, ch0 + [0.0, -0.02, 0.17], [0.105 * lean, 0.185, 0.24], frame([0.0, -0.15, 1.0]), 0.07)
    cone(BODY, ch0 + [0.0, 0.02, 0.02], ch0 + [0.0, 0.01, -0.32], 0.10, 0.088, 0.08, squash=1.0 * lean)
    ell(BODY, ch0 + [0.0, 0.0, -0.38], [0.08 * lean, 0.088, 0.12], frame([0.0, -0.2, 1.0]), 0.07)
    ell(BODY, ch0 + [0.0, -0.11, 0.38], [0.068 * lean, 0.085, 0.07], None, 0.06)
    cone(BODY, ch0 + [0.0, 0.145, 0.31], ch0 + [0.0, 0.075, -0.05], 0.05, 0.055, 0.07, squash=1.4)
    for side, leg_f, leg_h, fu, hu in ((1, LEG_FL, LEG_HL, 5, 11), (-1, LEG_FR, LEG_HR, 8, 14)):
        s = float(side)
        sh, el, kn, ft = J[fu], J[fu + 1], J[fu + 2], E[fu + 2]
        top = ch0 + [s * 0.06, 0.13, 0.22]
        ell(BODY, (top + sh) / 2 + [s * 0.01, 0, 0], [0.035, 0.12, 0.065], along(sh - top), 0.06)
        cone(leg_f, sh, el, 0.05 * legk, 0.037 * legk, 0.04, squash=0.8)
        ell(leg_f, el + [0.0, 0.06, -0.03], [0.034 * legk, 0.07, 0.045], along(sh - el), 0.04)
        cone(leg_f, el, kn + [0.0, 0.015, 0.0], 0.032 * legk, 0.018 * legk, 0.03, squash=0.85)
        ell(leg_f, el + (kn - el) * 0.25, [0.028 * legk, 0.06, 0.03], None, 0.03)
        ell(leg_f, kn, [0.019 * legk, 0.022, 0.02], None, 0.012)
        cone(leg_f, kn, ft + [0.0, 0.035, 0.005], 0.0165 * legk, 0.018 * legk, 0.015, squash=0.9)
        hp, st, hk, hf = J[hu], J[hu + 1], J[hu + 2], E[hu + 2]
        cone(leg_h, hp + [-s * 0.035, 0.0, 0.0], st + [-s * 0.008, 0.0, 0.0], 0.052 * legk, 0.036 * legk, 0.06, squash=0.75)
        ham = along(st - hp)
        ell(leg_h, hp + (st - hp) * 0.4 + [-s * 0.035, 0.02, -0.06], [0.034 * legk, 0.10, 0.05], ham, 0.07)
        ell(leg_h, hp + (st - hp) * 0.5 + [-s * 0.02, 0.0, 0.045], [0.03 * legk, 0.075, 0.035], ham, 0.06)
        ell(leg_h, st + [0.0, 0.0, 0.015], [0.028 * legk, 0.032, 0.028], None, 0.025)
        cone(leg_h, st, hk + [0.0, 0.015, 0.0], 0.038 * legk, 0.019 * legk, 0.03, squash=0.7)
        ell(leg_h, st + (hk - st) * 0.3 + [0.0, 0.0, -0.02], [0.025 * legk, 0.07, 0.038], None, 0.03)
        ell(leg_h, hk, [0.019 * legk, 0.024, 0.024], None, 0.012)
        ell(leg_h, hk + [0.0, 0.022, -0.028], [0.01 * legk, 0.015, 0.012], None, 0.012)
        cone(leg_h, hk, hf + [0.0, 0.035, 0.005], 0.017 * legk, 0.018 * legk, 0.015, squash=0.9)
    # Neck: short and thick, a ruff of winter fur round it (the fur adds the rest).
    n0, n1 = J[2], J[3]
    nd = (n1 - n0) / np.linalg.norm(n1 - n0)
    base = n0 - nd * 0.05 + [0.0, -0.02, 0.0]
    latch = n1 - nd * 0.015 + [0.0, -0.02, 0.0]
    ruff = look.get("ruff", 1.0) * (1.1 if male else 1.0)
    cone(NECK, base, latch, 0.10 * ruff, 0.068, 0.07, squash=0.8 * lean)
    cone(NECK, base + [0.0, 0.05, -0.03], latch + [0.0, 0.03, -0.02], 0.045 * ruff, 0.03, 0.06, squash=1.5)
    # Head: braincase, wide cheekbones, the stop, the long muzzle, the jaw.
    h0, h1 = J[3], E[3]
    hf = frame(h1 - h0)
    hs, hu_, hd = hf
    L = np.linalg.norm(h1 - h0)
    at = lambda t, up=0.0, side=0.0: h0 + hd * (t * L) + hu_ * up + hs * side
    mz = look.get("muzzle", 1.0)
    ell(HEAD, at(0.2, 0.006), [0.068 * lean, 0.056, 0.085], hf, 0.035)
    for sd in (1.0, -1.0):
        ell(HEAD, at(0.36, -0.014, sd * 0.05 * lean), [0.024, 0.03, 0.05], hf, 0.03)
    cone(HEAD, at(0.4, -0.01), at(0.92, -0.016), 0.036 * mz, 0.02 * mz, 0.03, squash=0.95)
    cone(HEAD, at(0.2, -0.042), at(0.9, -0.034), 0.024 * mz, 0.013 * mz, 0.025, squash=1.1)
    for c, r in eyes:
        c = np.asarray(c, float)
        inward = -np.sign(c[0]) * hs * np.sign(hs[0]) if hs[0] != 0 else 0.0
        ell(HEAD, c + inward * (r * 0.8) + hu_ * (r * 0.2), [r * 1.5, r * 1.5, r * 1.9], hf, 0.02)
        P.append(Prim("sub", HEAD, c, ra=r * 1.04, blend=0.005))
    return P


def canid(look=None):
    look = look or {}

    def build(sk, eyes, male):
        q = float(sk["joints"][0][1]) / WOLF_PELVIS_Y
        skn = {"joints": [np.asarray(j) / q for j in sk["joints"]], "ends": [np.asarray(e) / q for e in sk["ends"]]}
        eyn = [(np.asarray(c) / q, r / q) for c, r in eyes]
        return [p.scaled(q) for p in canid_body(skn, eyn, male, look)]
    return build


SPECIES.update({
    "gray_wolf": canid({"lean": 0.86, "ruff": 1.15}),
    "coyote": canid({"lean": 0.8, "legs": 0.88, "muzzle": 0.9}),
    "red_fox": canid({"lean": 0.78, "legs": 0.8, "muzzle": 0.85, "ruff": 0.9}),
    "gray_fox": canid({"lean": 0.8, "legs": 0.82, "muzzle": 0.82, "ruff": 0.9}),
})


BEAR_PELVIS_Y = 0.648  # a black bear sow's hip height at size 1


def ursid_body(sk, eyes, male, look):
    """A bear: a great barrel on thick columnar legs, the rump as high as the shoulders,
    a heavy shoulder (a hump on grizzlies), a short thick neck, a broad round skull and a
    straight muzzle. From black bear and grizzly skeletons (Pasitschniak-Arts), field
    guides and photos."""
    J, E = sk["joints"], sk["ends"]
    P = []
    ell = lambda label, c, r, axes=None, blend=0.05: P.append(Prim("ell", label, c, radii=r, axes=axes, blend=blend))
    cone = lambda label, a, b, ra, rb, blend=0.05, squash=1.0: P.append(
        Prim("cone", label, a, b, ra, rb, blend=blend, squash=squash))
    hump = look.get("hump", 0.0)
    ch0 = J[1]
    ell(BODY, ch0 + [0.0, -0.01, 0.0], [0.185, 0.245, 0.44], frame([0.0, 0.05, 1.0]), 0.10)
    ell(BODY, ch0 + [0.0, 0.04, -0.42], [0.185, 0.21, 0.25], frame([0.0, -0.15, 1.0]), 0.10)
    ell(BODY, ch0 + [0.0, 0.05, 0.36], [0.185, 0.22, 0.24], None, 0.10)
    ell(BODY, ch0 + [0.0, -0.13, -0.05], [0.165, 0.12, 0.30], None, 0.10)
    if hump > 0.0:
        ell(BODY, ch0 + [0.0, 0.22, 0.30], [0.12, 0.10 * hump, 0.16], None, 0.10)
    for side, leg_f, leg_h, fu, hu in ((1, LEG_FL, LEG_HL, 5, 11), (-1, LEG_FR, LEG_HR, 8, 14)):
        s = float(side)
        sh, el, kn, ft = J[fu], J[fu + 1], J[fu + 2], E[fu + 2]
        ell(BODY, sh + [s * 0.01, 0.09, -0.02], [0.075, 0.16, 0.12], None, 0.08)
        cone(leg_f, sh + [-s * 0.02, 0.0, 0.0], el, 0.10, 0.078, 0.07, squash=0.85)
        cone(leg_f, el, kn + [0.0, 0.02, 0.0], 0.078, 0.056, 0.05, squash=0.85)
        ell(leg_f, el + (kn - el) * 0.3 + [0.0, 0.0, 0.01], [0.06, 0.1, 0.065], None, 0.05)
        cone(leg_f, kn, ft + [0.0, 0.06, -0.02], 0.056, 0.06, 0.04, squash=1.1)
        hp, st, hk, hf = J[hu], J[hu + 1], J[hu + 2], E[hu + 2]
        cone(leg_h, hp + [-s * 0.05, 0.0, 0.0], st + [-s * 0.02, 0.0, 0.0], 0.11, 0.075, 0.08, squash=0.85)
        ell(leg_h, hp + (st - hp) * 0.45 + [-s * 0.04, 0.0, -0.06], [0.085, 0.16, 0.10], along(st - hp), 0.08)
        cone(leg_h, st, hk + [0.0, 0.02, 0.0], 0.075, 0.05, 0.05, squash=0.85)
        ell(leg_h, st + (hk - st) * 0.35 + [0.0, 0.0, -0.025], [0.055, 0.09, 0.06], None, 0.05)
        cone(leg_h, hk, hf + [0.0, 0.04, 0.0], 0.05, 0.045, 0.04, squash=1.1)
    n0, n1 = J[2], J[3]
    nd = (n1 - n0) / np.linalg.norm(n1 - n0)
    base = n0 - nd * 0.08
    latch = n1 - nd * 0.02 + [0.0, -0.02, 0.0]
    cone(NECK, base, latch, 0.19, 0.125, 0.10, squash=0.95)
    h0, h1 = J[3], E[3]
    hf = frame(h1 - h0)
    hs, hu_, hd = hf
    L = np.linalg.norm(h1 - h0)
    at = lambda t, up=0.0, side=0.0: h0 + hd * (t * L) + hu_ * up + hs * side
    ell(HEAD, at(0.22, 0.01), [0.10, 0.085, 0.11], hf, 0.05)
    for sd in (1.0, -1.0):
        ell(HEAD, at(0.36, -0.02, sd * 0.07), [0.04, 0.05, 0.07], hf, 0.04)
    cone(HEAD, at(0.42, -0.01), at(0.94, -0.02), 0.056, 0.036, 0.04, squash=1.0)
    cone(HEAD, at(0.25, -0.06), at(0.88, -0.05), 0.04, 0.025, 0.04, squash=1.15)
    for c, r in eyes:
        c = np.asarray(c, float)
        inward = -np.sign(c[0]) * hs * np.sign(hs[0]) if hs[0] != 0 else 0.0
        ell(HEAD, c + inward * (r * 0.8) + hu_ * (r * 0.2), [r * 1.5, r * 1.5, r * 1.8], hf, 0.025)
        P.append(Prim("sub", HEAD, c, ra=r * 1.04, blend=0.006))
    return P


def ursid(look=None):
    look = look or {}

    def build(sk, eyes, male):
        q = float(sk["joints"][0][1]) / BEAR_PELVIS_Y
        skn = {"joints": [np.asarray(j) / q for j in sk["joints"]], "ends": [np.asarray(e) / q for e in sk["ends"]]}
        eyn = [(np.asarray(c) / q, r / q) for c, r in eyes]
        return [p.scaled(q) for p in ursid_body(skn, eyn, male, look)]
    return build


SPECIES.update({"black_bear": ursid(), "grizzly_bear": ursid({"hump": 1.0})})
