"""A tailor's form: the smooth, slightly convex shape cloth hangs from, measured
off the reference body in the drape pose. Left half only (+X); clothes mirror it."""

import json
import os

import numpy as np

import dk_body as B


def hull(p):
    p = p[np.lexsort((p[:, 1], p[:, 0]))]
    def half(q):
        out = []
        for c in q:
            while len(out) >= 2 and ((out[-1][0] - out[-2][0]) * (c[1] - out[-2][1]) - (out[-1][1] - out[-2][1]) * (c[0] - out[-2][0])) <= 0:
                out.pop()
            out.append(c)
        return out
    a, b = half(p), half(p[::-1])
    return np.array(a[:-1] + b[:-1])


def polar(h, c, ang):
    """Distance from c to the convex outline h along each angle (0 = +second axis, 90 deg = +first)."""
    d = np.stack([np.sin(ang), np.cos(ang)], -1)
    a = h - c
    b = np.roll(h, -1, 0) - c
    e = b - a
    den = d[:, None, 0] * e[None, :, 1] - d[:, None, 1] * e[None, :, 0]
    den = np.where(np.abs(den) < 1e-12, 1e-12, den)
    t = (a[None, :, 0] * e[None, :, 1] - a[None, :, 1] * e[None, :, 0]) / den
    u = (a[None, :, 0] * d[:, None, 1] - a[None, :, 1] * d[:, None, 0]) / den
    ok = (t > 0) & (u >= -1e-6) & (u <= 1 + 1e-6)
    return np.where(ok, t, 0).max(1)


def blur(a, sigma, axis=0, wrap=False):
    if sigma <= 0:
        return a
    n = int(np.ceil(sigma * 3))
    k = np.exp(-0.5 * (np.arange(-n, n + 1) / sigma) ** 2); k /= k.sum()
    a = np.moveaxis(np.asarray(a, float), axis, 0)
    idx = np.arange(len(a))[:, None] + np.arange(-n, n + 1)[None]
    idx = idx % len(a) if wrap else np.clip(idx, 0, len(a) - 1)
    return np.moveaxis(np.tensordot(k, np.moveaxis(a[idx], 1, 0), (0, 0)), 0, axis)


def sm(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


class Form:
    TH = np.linspace(0, np.pi, 91)

    def __init__(self, world, body, pose="drape"):
        self.world, self.body = world, body
        self.bind = world.shape(body)
        self.W = B.top4(world.W)
        self.M = world.bodies[body]["poses"][pose]
        self.Q = B.skin(self.bind, self.W, self.M)
        sk = json.load(open(os.path.join(world.human, "default.mhskel")))["joints"]

        def J(name, bone):
            j = self.bind[sk[name + "____head"]].mean(0)
            return self.M[bone][:, :3] @ j + self.M[bone][:, 3]
        self.sh, self.el, self.wr = J("upperarm01.L", 4), J("lowerarm01.L", 5), J("wrist.L", 5)
        self.hip, self.kn, self.an = J("upperleg01.L", 8), J("lowerleg01.L", 9), J("foot.L", 9)
        self.nk, self.hd = J("neck01", 3), J("head", 3)
        self.height = world.bodies[body]["height"]
        # Points all over the skin (every triangle sampled), by part of the body.
        T = world.tris
        w = self.W
        arm = w[:, [4, 5]].sum(1) + w[:, 18:34].sum(1)
        armr = w[:, [6, 7]].sum(1) + w[:, 34:50].sum(1)
        leg = w[:, [8, 9, 10, 50]].sum(1)
        head = w[:, [3, 15]].sum(1)
        bc = np.array([(a, b, 4 - a - b) for a in range(5) for b in range(5 - a)]) / 4.0
        S = np.einsum("kc,tcd->tkd", bc, self.Q[T]).reshape(-1, 3)
        def on(v): return np.einsum("kc,tc->tk", bc, v[T]).ravel()
        self.S, a, ar, l, h = S, on(arm), on(armr), on(leg), on(head)
        hand = on(w[:, 18:34].sum(1))
        body_ = (a < 0.5) & (ar < 0.5)
        mir = S * [-1, 1, 1]
        self.torso = np.vstack([S[body_], mir[body_]])
        self.shoulders = np.vstack([S[(h < 0.6)], mir[(h < 0.6)]])
        self.arm = S[(a > 0.35) & (hand < 0.5)]
        self.leg = S[(l > 0.3) & (S[:, 0] > -0.005)]
        up = body_ & (S[:, 1] > self.sh[1] - 0.2)
        self.neck = np.vstack([S[up], mir[up]])
        self.crotch = S[(np.abs(S[:, 0]) < 0.012) & (S[:, 1] > self.kn[1]) & (S[:, 1] < self.hip[1] + 0.05)][:, 1].min()
        # Waist: the narrowest point between hip and chest.
        self.ys = np.arange(0.0, self.height, 0.01)
        self.R = np.zeros((len(self.ys), len(self.TH)))
        self.zc = np.zeros(len(self.ys))
        full = self.torso
        for i, y in enumerate(self.ys):
            p = full[np.abs(full[:, 1] - y) < 0.009][:, [0, 2]]
            if len(p) < 8:
                self.R[i] = self.R[i - 1] if i else 0.1
                self.zc[i] = self.zc[i - 1] if i else 0
                continue
            self.zc[i] = 0.5 * (p[:, 1].min() + p[:, 1].max())
        self.zc = blur(self.zc, 3)
        for i, y in enumerate(self.ys):
            p = full[np.abs(full[:, 1] - y) < 0.009][:, [0, 2]]
            if len(p) >= 8:
                self.R[i] = polar(hull(p), np.array([0, self.zc[i]]), self.TH)
        k0, k1 = int((self.hip[1] + 0.04) * 100), int((self.hip[1] + 0.16) * 100)
        self.waist = self.ys[k0 + np.argmin(self.R[k0:k1, 45] + 0.4 * self.R[k0:k1, 0])]
        if "female" in body:                             # women's clothes sit at the narrowest place
            k1 = int((self.hip[1] + 0.25) * 100)
            self.waist = self.ys[k0 + np.argmin(blur(self.R[k0:k1].mean(1), 1.5))] - 0.005
        self.R = blur(self.R, 1.5)

    # --- the trunk ---
    def trunk(self, y, ease, hang=0.0, square=0.0):
        """Half outline (x, z) of the trunk at height y, front to back, 91 points.
        ease: metres off the body (number or per angle). hang: how much the cloth
        falls straight from the fuller body above it instead of following it in."""
        f = np.clip(np.asarray(y) * 100, 0, len(self.ys) - 1.001)
        i = int(f); t = f - i
        r = self.R[i] * (1 - t) + self.R[i + 1] * t
        z = self.zc[i] * (1 - t) + self.zc[i + 1] * t
        if hang > 0:
            top = int(min(self.sh[1] - 0.14, 9) * 100)
            if i < top:
                above = np.stack([self.R[k] * np.exp(-(k - i) * 0.012) + (self.zc[k] - z) * np.cos(self.TH) for k in range(i, top, 2)]).max(0)
                r = np.maximum(r, r + (above - r) * hang)
        r = blur(r + ease, 2.0)
        x = r * np.sin(self.TH); zz = z + r * np.cos(self.TH)
        x[0] = x[-1] = 0
        return np.stack([x, zz], -1)

    def over(self, x, y0, ease):
        """The section over the shoulder at sideways distance x: a function giving the
        distance from (y0, zc) at angle phi (0 front .. pi back)."""
        s = self.shoulders if abs(x) > 0.07 else self.neck
        zc = float(np.interp(y0, self.ys, self.zc))
        p = s[(np.abs(np.abs(s[:, 0]) - abs(x)) < 0.012) & (s[:, 1] > y0 - 0.06) & (s[:, 1] < self.sh[1] + 0.12)][:, [1, 2]]
        r = polar(hull(p), np.array([y0, zc]), self.TH)
        return blur(r, 1.5) + ease, zc

    # --- limbs: rings round a bent axis ---
    def limb(self, pts, knots, a):
        """Centre and frame of a limb at distance a from its first joint."""
        k = np.array(knots)
        d = np.linalg.norm(np.diff(k, axis=0), axis=1)
        s = np.concatenate([[0], np.cumsum(d)])
        def at(x):
            if x <= 0: return k[0] + (k[1] - k[0]) / d[0] * x
            if x >= s[-1]: return k[-1] + (k[-1] - k[-2]) / d[-1] * (x - s[-1])
            i = np.searchsorted(s, x) - 1
            return k[i] + (k[i + 1] - k[i]) * (x - s[i]) / d[i]
        n = np.linspace(-1, 1, 9) * 0.05
        c = np.mean([at(a + q) for q in n], 0)
        t = at(a + 0.05) - at(a - 0.05)
        t /= np.linalg.norm(t)
        fwd = np.array([0, 0, 1.0]) - t * t[2]; fwd /= np.linalg.norm(fwd)
        out = np.cross(t, fwd)          # sideways: +X for a limb hanging on the left
        if out[0] < 0: out = -out
        return c, t, fwd, out

    def ring_radii(self, pts, c, t, fwd, out, ang, thick=0.008):
        r = pts - c
        m = np.abs(r @ t) < thick
        q = np.stack([r[m] @ out, r[m] @ fwd], -1)
        if len(q) < 6:
            return None
        return polar(hull(q), np.zeros(2), ang)

    def tube(self, pts, knots, a_vals, ang):
        """Radii (rows, angles) of a limb's convex sections, smoothed; ang 0 = front, 90 deg = outside."""
        C = [self.limb(pts, knots, a) for a in a_vals]
        R, last = [], None
        for c, t, f, o in C:
            r = self.ring_radii(pts, c, t, f, o, ang)
            if r is None or r.min() <= 0:
                r = last if last is not None else np.full(len(ang), 0.05)
            R.append(r); last = r
        return C, blur(np.array(R), 1.2)
