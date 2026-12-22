"""The painted upper skin: one smooth surface from nose to tail, then cut into panels.

The lines were measured from side, front and rear photos of the car the player gave as the
reference (4.669 m long, 2.178 m wide, 1.033 m tall), then redrawn as the curves below.
"""
from kit import *
from scipy.ndimage import gaussian_filter, map_coordinates

FZ, RZ = 1.485, -1.275          # axles
FR, RR = 0.350, 0.378           # tyre radii
FA, RA = 0.392, 0.418           # wheel arch radii
XV = 0.60                       # the bonnet's seam, where the wings rise
SP = 0.055                      # half width of the central spine
ZB = -0.30                      # back edge of the doors at the roof
GAP = 0.0019

zf_u = pch([0, .25, .72, 1.0, 1.35, 2.0], [2.285, 2.255, 2.175, 2.14, 2.06, 1.965])
zr_u = pch([0, .4, .8, 1.0, 1.4, 2.0], [-2.165, -2.150, -2.105, -2.07, -1.99, -1.93])

xc = smooth_spline([2.25, 1.9, 1.489, 1.1, .7, 0, -.5, -1.0, -1.35, -1.8, -2.17], [.79, .82, .84, .84, .81, .79, .785, .79, .80, .775, .73])
yc = smooth_spline([2.29, 2.15, 2.0, 1.75, 1.485, 1.25, 1.0, .8, .55, .2, 0, -.3, -.6, -.95, -1.3, -1.7, -2.17],
                   [.405, .463, .553, .700, .782, .775, .727, .697, .690, .697, .703, .717, .752, .825, .868, .805, .665])
yh = smooth_spline([2.29, 2.1, 1.8, 1.5, 1.2, .9, .5, 0, -.5, -.9, -1.3, -1.7, -2.17],
                   [.398, .468, .562, .632, .688, .725, .74, .74, .775, .81, .795, .745, .668])
yv = smooth_spline([2.29, 2.1, 1.8, 1.489, 1.2, .9, .5, 0, -.5, -.9, -1.3, -1.7, -2.17],
                   [.415, .482, .572, .648, .690, .700, .705, .712, .74, .780, .788, .748, .668])
wd = smooth_spline([2.29, 2.05, 1.9, 1.489, 1.1, .85, .6, .3, 0, -.3, -.7, -1.27, -1.8, -2.17],
                   [.975, 1.025, 1.05, 1.078, 1.062, 1.02, .962, .932, .930, .945, .995, 1.085, 1.062, .99])
yb = pch([2.29, 1.9, 1.489, 1.0, .8, .5, 0, -.6, -1.27, -1.8, -2.17], [.36, .38, .44, .46, .48, .52, .54, .56, .58, .575, .555])

cy = smooth_spline([2.4, 1.9, 1.35, 1.12, .9, .7, .5, .3, .1, -.05, -.25, -.45, -.7, -.95, -1.3, -1.8, -2.17],
                   [-.30, .12, .545, .690, .800, .884, .948, .995, 1.024, 1.033, 1.026, 1.003, .955, .895, .80, .65, .54])
chw = smooth_spline([1.35, 1.1, .8, .4, 0, -.3, -.8, -1.3, -2.17], [.60, .64, .705, .738, .742, .735, .68, .57, .45])
cdr = pch([1.2, .8, .3, 0, -.4, -1.0, -2.17], [.24, .255, .30, .325, .30, .24, .2])
kbl = pch([.25, 0, -.12, -.3, -.6, -1.0, -2.17], [.003, .008, .030, .070, .13, .16, .16])


def canopy(x, z):
    a = np.abs(x)
    return cy(z) - cdr(z) * (a / chw(z)) ** 2.75 + .004 * np.exp(-(a / .045) ** 2)


def smax(a, b, k):
    return .5 * (a + b + np.sqrt((a - b) ** 2 + k * k)) - .12 * k


class Skin:
    def __init__(self, dz=.0135, nu=78, nw=30):
        s = np.linspace(0, 1, int(4.45 / dz) + 1)
        u = np.r_[np.linspace(0, 1, nu + 1), 1 + np.linspace(0, 1, nw + 1)[1:]]
        U, S = np.meshgrid(u, s)
        Z = zr_u(U) + S * (zf_u(U) - zr_u(U))
        X, Y = np.zeros_like(U), np.zeros_like(U)
        i = U <= 1
        c = xc(Z)
        x = U * c
        h, v, k = yh(Z), yv(Z), yc(Z)
        a = np.clip(x / XV, 0, 1); t = np.clip((x - XV) / (c - XV), 0, 1)
        lo = h + (v - h) * a ** 2
        hi = v + (k - v) * t * t * (3 - 2 * t) + 2 * (v - h) / XV * (x - XV) * (1 - t) ** 2
        X[i] = x[i]; Y[i] = np.where(x < XV, lo, hi)[i]
        th = (U - 1) * np.pi / 2
        X[~i] = (c + (wd(Z) - c) * np.sin(np.clip(th, 0, None)) ** .96)[~i]
        Y[~i] = (yb(Z) + (k - yb(Z)) * np.cos(np.clip(th, 0, None)) ** .92)[~i]
        # Fair it: a blur along the skin takes out the curvature steps between the pieces.
        sg = (.030 / dz, .030 * nu / .8)
        Xm, Ym = [np.concatenate([g * q[:, 25:0:-1], q], 1) for q, g in ((X, -1), (Y, 1))]
        Xb = gaussian_filter(Xm, sg, mode="nearest")[:, 25:]; Yb = gaussian_filter(Ym, sg, mode="nearest")[:, 25:]
        wgt = 1 - sstep(1.72, 1.95, U)
        X, Y = X + (Xb - X) * wgt, Y + (Yb - Y) * wgt
        X[:, 0] = 0
        # A faint keel line down the middle of the bonnet and the tail.
        Y += .0055 * np.exp(-np.abs(X) / .035) * (i)
        self.X, self.YB, self.Z, self.U = X, Y, Z, U
        inn = U <= 1.0001
        F = np.where(inn, smax(Y, canopy(X, Z), kbl(Z)), Y)
        far = sstep(.82, .98, U)  # nothing of the canopy out at the crest
        F = F + (Y - F) * np.where(inn, far, 1)
        self.grid = np.stack([X, F, Z], -1); self.s = s; self.u = u
        self.surf = Surf.grid(self.grid, flip=True)
        self.front_rim, self.rear_rim = self.grid[-1], self.grid[0]
        # B looked up by (x, z), for the glass
        self.nin = nu + 1

    def body_y(self, x, z):
        """Height of the skin without the canopy at (|x|, z), inside the crest."""
        return self._look(self.YB, x, z)

    def top_y(self, x, z):
        return self._look(self.grid[..., 1], x, z)

    def _look(self, A, x, z):
        x = np.abs(np.asarray(x, float)).ravel(); z = np.asarray(z, float).ravel()
        x, z = np.broadcast_arrays(x, z)
        n = self.nin; u = np.clip(x / .8, 0, 1)
        for _ in range(6):
            r = np.clip((z - zr_u(u)) / (zf_u(u) - zr_u(u)), 0, 1) * (len(self.s) - 1); c = u * (n - 1)
            X = map_coordinates(self.X[:, :n], [r, c], order=1, mode="nearest")
            u = np.clip(u + (x - X) / .8, 0, 1)
        r = np.clip((z - zr_u(u)) / (zf_u(u) - zr_u(u)), 0, 1) * (len(self.s) - 1); c = u * (n - 1)
        return map_coordinates(A[:, :n], [r, c], order=1, mode="nearest")

    def rim(self, x, front=True):
        r = self.front_rim if front else self.rear_rim
        return np.stack([x, np.interp(x, r[:, 0], r[:, 1]), np.interp(x, r[:, 0], r[:, 2])], -1)

    def wall_x(self, y, z):
        """Where the outer wall is at height y (half width)."""
        y, z = np.broadcast_arrays(np.atleast_1d(np.asarray(y, float)), np.atleast_1d(np.asarray(z, float)))
        n = self.nin - 1; out = np.zeros(y.shape)
        for k in range(len(out)):
            r = np.argmin(np.abs(self.Z[:, -12] - z.flat[k])); Yw, Xw = self.grid[r, n:, 1], self.grid[r, n:, 0]
            out.flat[k] = np.interp(-y.flat[k], -Yw, Xw)
        return out

    def on(self, x, z, d=0.0):
        """Points on the skin (inside the crest), lifted by d along the normal; and the normals."""
        x = np.atleast_1d(np.asarray(x, float)); z = np.atleast_1d(np.asarray(z, float)); x, z = np.broadcast_arrays(x, z)
        e = .008; y = self.top_y(x, z)
        dx = (self.top_y(np.abs(x) + e, z) - self.top_y(np.abs(np.abs(x) - e), z)) / (2 * e) * np.where(x < 0, -1, 1)
        dz = (self.top_y(x, z + e) - self.top_y(x, z - e)) / (2 * e)
        n = unit(np.stack([-dx, np.ones_like(dx), -dz], -1))
        return np.stack([x, y, z], -1) + n * d, n


# --- outlines. Side ones are (z, y), plan ones (x, z) ---

LOW = np.array([(2.5, .405), (2.12, .437), (1.95, .452), (1.80, .462), (1.16, .535), (.99, .551), (.845, .574), (.812, .590), (.85, .604),
                (.955, .641), (.865, .643), (.72, .612), (.585, .592), (.40, .590), (0, .598), (-.30, .610), (-.60, .626), (-.86, .645),
                (-1.70, .640), (-1.80, .634), (-2.5, .608)])
SIDE_POLY = fillet(np.r_[LOW, [(-2.5, 1.3), (2.5, 1.3)]],
                   [0, .05, .05, .05, .05, .1, .05, .006, .02, .012, .02, .05, .05, .2, .2, .2, .2, .1, .05, .05, 0, 0, 0], 5)


def arch_f(P):
    """> 0 outside both wheel arches."""
    y, z = P[:, 1], P[:, 2]
    r = np.minimum(np.hypot(y - FR, z - FZ) - FA, np.hypot(y - RR, z - RZ) - RA)
    return np.maximum(r, .83 - np.abs(P[:, 0]))


HOOD = fillet([(-XV, 2.6), (-XV, 1.175), (-.40, 1.225), (0, 1.262), (.40, 1.225), (XV, 1.175), (XV, 2.6)], [0, .03, .2, .3, .2, .03, 0], 8)
VENT = fillet([(.592, 1.165), (.600, .915), (.612, .885), (.640, .905), (.632, 1.13), (.612, 1.180)], [.012] * 6, 5)
ROOF = fillet([(0, .492), (.20, .470), (.36, .385), (.455, .20), (.492, 0), (.488, -.17), (.44, -.45), (0, -.45)], [0, .15, .12, .15, .15, .1, 0, 0], 8)
HATCH = fillet([(-.41, -.435), (0, -.412), (.41, -.435), (.285, -1.075), (-.285, -1.075)], [.03, .1, .03, .035, .035], 6)
SLOT = fillet([(.040, -.478), (.355, -.495), (.247, -1.018), (.040, -1.030)], [.012, .02, .02, .012], 5)
TRENCH = fillet([(-.205, -1.125), (.205, -1.125), (.150, -1.735), (.115, -1.775), (-.115, -1.775), (-.150, -1.735)], [.03, .03, .03, .03, .03, .03], 5)
LOUVRE = fillet([(.672, 1.360), (.812, 1.372), (.812, 1.590), (.672, 1.602)], [.02, .02, .02, .02], 5)


def naca(xc=.27, z0=1.700, z1=1.435, w0=.012, w1=.052, n=12):
    """Outline of the flush duct in the bonnet: up one side, back down the other. Narrow end forward."""
    t = np.linspace(0, 1, n); w = w0 + (w1 - w0) * (3 * t ** 2 - 2 * t ** 3); z = z0 + (z1 - z0) * t
    return np.r_[np.c_[xc - w, z], np.c_[xc + w, z][::-1]]


NACA = naca()
DOOR_BACK = np.array([(ZB, 1.2), (ZB, .93), (-.262, .84), (-.215, .74), (-.198, .66), (-.198, .4)])
DOOR_FRONT = np.array([(.615, .3), (.615, .66), (.640, .80), (.70, 1.2)])


def xz(P):
    return np.c_[P[:, 0], P[:, 2]]


def zy(P):
    return np.c_[P[:, 2], P[:, 1]]


def glass_f(skin):
    """> 0 inside the wraparound glass."""
    def f(P):
        x, z = np.abs(P[:, 0]), P[:, 2]
        g = (canopy(x, z) - skin.body_y(x, z)) * .72
        g = np.where(x > chw(z) * 1.12, -.1, g)
        yy = P[:, 1]
        back = (z - (.055 - .335 * np.clip((yy - .74) / .20, -.4, 1.3))) * .52
        return np.minimum.reduce([g, x - SP, sd_poly(np.c_[x, z], ROOF), back])
    return f


def door_f(P):
    """> 0 inside the door's outline (without the glass cut)."""
    x = np.abs(P[:, 0])
    q = zy(P)
    b = sd_line(q, DOOR_BACK)    # + ahead of the back shut line
    f = -sd_line(q, DOOR_FRONT[::-1])
    return np.minimum.reduce([x - SP - .004, b, f])


def panels(skin):
    """Cuts the half skin (x >= 0) into the painted panels. Returns a dict of Surfs and the glass."""
    S = skin.surf
    g = glass_f(skin)
    ax = lambda P: np.c_[np.abs(P[:, 0]), P[:, 2]]
    # The lower edge only trims the outer wall; the nose and the tail end at their own rims.
    S = S.cut(lambda P: np.maximum(sd_poly(zy(P), SIDE_POLY) * -1, (.80 - np.abs(P[:, 0])) * np.where(np.abs(P[:, 2]) > 1.75, 1, 0) - .02))
    S = S.cut(arch_f)
    S = S.cut(lambda P: -g(P) - GAP)
    S = S.cut(lambda P: sd_poly(ax(P), VENT))
    S = S.cut(lambda P: sd_poly(ax(P), LOUVRE)); S = S.cut(lambda P: sd_poly(ax(P), NACA))
    d = door_f
    door = S.cut(lambda P: d(P) - GAP); rest = S.cut(lambda P: -d(P) - GAP)
    hood = rest.cut(lambda P: -sd_poly(ax(P), HOOD) - GAP); rest = rest.cut(lambda P: sd_poly(ax(P), HOOD) - GAP)
    hatch = rest.cut(lambda P: -sd_poly(ax(P), HATCH) - GAP); rest = rest.cut(lambda P: sd_poly(ax(P), HATCH) - GAP)
    hatch = hatch.cut(lambda P: sd_poly(ax(P), SLOT)); rest = rest.cut(lambda P: sd_poly(ax(P), TRENCH))
    return dict(door=door, hood=hood, hatch=hatch, body=rest)


def glass_surf(skin, n=.0125, lift=0.0):
    x = np.linspace(SP - .01, .80, int(.76 / n)); z = np.linspace(-.36, 1.22, int(1.58 / n))
    X, Z = np.meshgrid(x, z)
    Y = canopy(X, Z)
    B = skin.body_y(X.ravel(), Z.ravel()).reshape(X.shape)
    Y = smax(B, Y, kbl(Z)) - .0015
    s = Surf.grid(np.stack([X, Y, Z], -1), flip=True)
    f = glass_f(skin)
    return s.cut(lambda P: f(P) - .0012)
