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


def whitetail(sk, eyes, male):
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
    return P


SPECIES = {"whitetail_deer": whitetail}
