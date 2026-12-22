"""Pattern pieces as grids of points. Each grid keeps its size in metres (s across,
t down the cloth), so weave, seams and stitches are painted true to scale."""

import numpy as np

from dk_form import blur, sm


class Piece:
    """rows x cols of points. ok: which quads exist. Faces look along
    d(row) x d(col); flip turns them round."""

    def __init__(self, name, P, s=None, t=None, paint="cloth", ok=None, flip=False, **info):
        self.name, self.P = name, np.asarray(P, float)
        r, c = self.P.shape[:2]
        if s is None:
            d = np.linalg.norm(np.diff(self.P, axis=1), axis=2).mean(0); s = np.concatenate([[0], np.cumsum(d)])
        if t is None:
            d = np.linalg.norm(np.diff(self.P, axis=0), axis=2).mean(1); t = np.concatenate([[0], np.cumsum(d)])
        self.s, self.t = np.asarray(s, float), np.asarray(t, float)
        self.ok = np.ones((r - 1, c - 1), bool) if ok is None else ok
        self.paint, self.flip, self.info = paint, flip, info
        self.lining = info.pop("lining", 0)  # rings of quads of facing turned in along open edges
        self.thick = info.pop("thick", 0.0015)

    def mirror(self, name):
        q = Piece(name, self.P * [-1, 1, 1], self.s, self.t, self.paint, self.ok.copy(), not self.flip, lining=self.lining,
                  thick=self.thick, **dict(self.info))
        q.info["mirror"] = not self.info.get("mirror", False)
        return q


def resample(curve, n=None, at=None, f=None):
    """Points of a polyline at even arc length (n), at distances, or at fractions."""
    d = np.linalg.norm(np.diff(curve, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(d)])
    if n is not None: at = np.linspace(0, s[-1], n)
    if f is not None: at = np.asarray(f) * s[-1]
    return np.stack([np.interp(at, s, curve[:, k]) for k in range(curve.shape[1])], -1)


def top(form, o):
    """A garment for the trunk, left half: body (front edge round to the centre back),
    front and back yokes meeting at the shoulder seam, and a sleeve.

    o: hem (y), ease(y) -> metres, hang, arm_drop (armhole below the shoulder joint),
    shoulder (how far past the joint), pad, neck_w, neck_front, neck_back (offsets),
    edge(y) -> x of the front edge (None: closed at the centre front), overlap lift,
    sleeve: None or dict(end 0..1 past the wrist, ease_top, ease_end, slack), step."""
    st = o.get("step", 0.016)
    sh = form.sh
    ya = sh[1] - o.get("arm_drop", 0.125)
    ease, hang = o["ease"], o.get("hang", 0.5)
    edge = o.get("edge")
    lift = o.get("lift", 0.0)
    nw = o.get("neck_w", 0.068)                       # half width of the neck hole at the shoulder seam
    # --- body, hem to armhole ---
    base = form.trunk(ya, ease(ya), hang)
    xarm = o.get("chest", base[:, 0].max() - 0.012)    # where the armhole starts at this level
    def split(c):
        """Arc positions of the front and back armhole ends on an outline."""
        k = np.argmax(c[:, 0])
        d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(c, axis=0), axis=1))])
        return np.interp(xarm, c[:k + 1, 0], d[:k + 1]), d[k] + np.interp(-xarm, -c[k:, 0], d[k:] - d[k]), d
    fa, fb, d = split(base)
    fa, fb = fa / d[-1], fb / d[-1]
    nk = 0 if edge else max(2, int(round(nw * 0.95 / st)))   # columns that end at the neckline
    K = max(6, int(round((xarm + (0.02 if edge else -nw)) / st)))
    Kf, Kb = nk + K, max(4, int(round(nw * 1.4 / st))) + K
    L = max(4, int(round((fb - fa) * d[-1] / st)))
    rows = max(4, int(round((ya - o["hem"]) / st)))
    ys = np.linspace(o["hem"], ya, rows + 1)
    dip = o.get("hem_dip", lambda f: 0 * f)            # shapes the hem: height added by place round the body
    body = np.zeros((rows + 1, Kf + L + Kb + 1, 3))
    fcol = np.concatenate([np.linspace(0, fa, Kf + 1), np.linspace(fa, fb, L + 1)[1:], np.linspace(fb, 1, Kb + 1)[1:]])
    for i, y in enumerate(ys):
        w = (1 - (y - o["hem"]) / (ya - o["hem"])) ** 1.5
        for j in range(body.shape[1]):
            pass
        # Every column has its own height near a shaped hem.
        yy = y + dip(fcol) * w
        lo = form.trunk(y, ease(y), hang)
        f = fcol.copy()
        dd = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(lo, axis=0), axis=1))])
        if edge:
            xe = edge(y)
            fe = np.sign(xe) * np.interp(abs(xe), lo[:46, 0], dd[:46]) / dd[-1]
            f[:Kf + 1] = np.linspace(fe, fa, Kf + 1)
        p = resample(lo, f=np.abs(f))
        p[f < 0, 0] *= -1
        body[i] = np.stack([p[:, 0], yy, p[:, 1]], -1)
        if lift:
            body[i, :, 2] += lift * (1 - sm(0.0, 0.035, p[:, 0])) * (fcol < fa)
    # --- yokes: over the shoulder in sections at constant x ---
    xs = sh[0] + o.get("shoulder", 0.012)
    pad, eu = o.get("pad", 0.0), o.get("ease_top", ease(ya))
    zc = float(np.interp(ya, form.ys, form.zc))
    X = np.linspace(0.0, xs + 0.01, 24)
    prof = np.array([form.over(x, ya, 0.0)[0] for x in X])
    prof = blur(prof, 1.2, 0)
    TH = form.TH
    seam_back = o.get("seam", 0.0)
    def pt(x, phi):
        """On the form over the shoulder: sideways x, angle phi (0 front, pi back)."""
        x = np.asarray(x, float); ax = np.abs(x)
        i = np.clip(np.searchsorted(X, ax) - 1, 0, len(X) - 2)
        t = np.clip((ax - X[i]) / (X[1] - X[0]), 0, 1)
        phi = np.broadcast_to(phi, x.shape)
        r = np.array([np.interp(p, TH, prof[a] * (1 - u) + prof[a + 1] * u) for p, a, u in zip(phi.ravel(), i.ravel(), t.ravel())]).reshape(x.shape)
        r = r + eu + pad * sm(nw + 0.02, xs, ax) * np.sin(phi) ** 3
        return np.stack([x, ya + r * np.sin(phi), zc + r * np.cos(phi)], -1)
    ru = max(6, int(round(o.get("yoke_rows", 0.24 / st))))
    def armhole(u):
        """x of the armhole edge, u 0 at the bottom .. 1 at the shoulder seam."""
        return xarm + (xs - xarm) * sm(0.15, 1.0, u) - o.get("scoop", 0.012) * np.sin(np.pi * np.clip(u * 1.25, 0, 1))
    def yoke(back):
        n = Kb if back else Kf
        kn = n - K
        out = np.zeros((ru + 1, n + 1, 3))
        phi_s = np.pi / 2 + seam_back
        level = body[-1, Kf + L:][::-1] if back else body[-1, :Kf + 1]   # from the centre outwards
        for j in range(n + 1):
            if kn and j < kn:       # these columns stop at the neckline
                a = j / kn
                xn = nw * np.sin(a * np.pi / 2)
                deep = o["neck_back" if back else "neck_front"]
                # Neckline: a rounded curve from the centre up to the shoulder point.
                ynl = np.interp(nw, X, [pt(np.array(q), np.array(phi_s))[1] for q in X]) - deep * np.cos(a * np.pi / 2) ** o.get("neck_pow", 1.0)
                ph = np.linspace(0.02, np.pi / 2, 90)
                cand = pt(np.full(90, xn), np.pi - ph if back else ph)
                e = ph[np.argmin(np.abs(cand[:, 1] - ynl))]
                end = np.pi - e if back else e
                if back:                              # even steps round the back of the neck, not a square hole
                    if j == 0: e0 = end
                    end = phi_s + (e0 - phi_s) * np.cos(a * np.pi / 2)
                xe = xn
            else:
                xe = nw + (xs - nw) * (j - kn) / K
                end = phi_s
            u = np.linspace(0, 1, ru + 1)
            start = np.arctan2(level[j, 1] - ya, level[j, 2] - zc) if not back else np.pi
            ph = (np.pi if back else 0.0) + (end - (np.pi if back else 0.0)) * u
            x0 = level[j, 0]
            if j >= kn:
                g = (j - kn) / K
                inner = x0 + (xe - x0) * u ** 1.3
                if edge and not back:
                    lx = np.array([edge(v) for v in ya + (pt(np.array([nw]), np.array([phi_s]))[0, 1] - ya) * np.sin(ph)])
                    lx = lx + (nw - lx[-1]) * u ** 4
                    ah = armhole(u)
                    inner = lx + (ah - lx) * g
                else:
                    ah = armhole(u)
                    inner = inner + (ah - (level[n, 0] + (xs - level[n, 0]) * u ** 1.3)) * g ** 2
            else:
                inner = x0 + (xe - x0) * u
            q = pt(inner, ph)
            # Ease from the body's top row into the over-the-shoulder form.
            q += (level[j] - q[0]) * ((1 - sm(0, 0.45, u))[:, None])
            out[:, j] = q
        return out
    fr, bk = yoke(False), yoke(True)
    seam = 0.5 * (fr[-1, Kf - K:] + bk[-1, Kb - K:])
    fr[-1, Kf - K:] = seam; bk[-1, Kb - K:] = seam
    if lift:
        fr[:, :, 2] += lift * (1 - sm(0.0, 0.035, fr[:, :, 0])) * (1 - np.linspace(0, 1, ru + 1)[:, None])
        fr[0] = body[-1, :Kf + 1]
    P = {"body": Piece("body", body[::-1], t=np.linspace(0, ya - o["hem"], rows + 1), cols=(Kf, L)),
         "front": Piece("front", fr[::-1]), "back": Piece("back", bk[::-1], flip=True)}
    out = dict(P=P, ya=ya, kf=nk, kb=Kb - K, xarm=xarm, K=K, Kf=Kf, Kb=Kb, L=L, ru=ru, rows=rows, seam=seam, xs=xs)
    # --- the armhole, as a loop from the bottom (under the arm) forwards and over ---
    side = body[-1, Kf:Kf + L + 1]                    # front to back under the arm
    h = L // 2
    loop = np.vstack([side[:h + 1][::-1], fr[1:, -1], bk[::-1][1:, -1], side[h + 1:-1][::-1], side[h:h + 1]])
    out["loop"] = loop
    if o.get("sleeve"):
        out["P"]["sleeve"] = sleeve(form, o["sleeve"], loop, h, L, ru, st)
    return out


def sleeve(form, s, loop, h, L, ru, st):
    """A tube from the armhole loop to the wrist: a rounded sleeve head, then the arm."""
    n = len(loop) - 1
    ax = [form.sh, form.el, form.wr]
    la, lb = np.linalg.norm(form.el - form.sh), np.linalg.norm(form.wr - form.el)
    a0 = s.get("start", 0.15)
    a1 = (la + lb) + s.get("end", 0.0)
    slack = s.get("slack", 1.0)
    rows = max(6, int(round((a1 - a0) / s.get("step", st))))
    A = np.linspace(a0, a1, rows + 1)
    # Angles: 0 = front, 90 deg = outside. The loop starts underneath and goes to the front.
    # Even steps measured on the loop, eased to even steps on the ring.
    d = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(loop, axis=0), axis=1))]); d /= d[-1]
    itop = h + ru
    even = np.linspace(0, 1, n + 1)
    a = np.where(np.arange(n + 1) <= itop, d / d[itop] * 0.5, 0.5 + (d - d[itop]) / (1 - d[itop]) * 0.5)
    a = 0.5 * a + 0.5 * even
    ang = -np.pi / 2 + 2 * np.pi * a                  # -90 inside, 0 front, 90 outside, 180 back
    full = np.linspace(-np.pi, np.pi, 73)
    C, R = form.tube(form.arm, ax, A, full)
    ph = (ang + np.pi) % (2 * np.pi) - np.pi
    v = (A - a0) / (a1 - a0)
    e = s["ease_top"] + (s["ease_end"] - s["ease_top"]) * sm(0.0, 1.0, v) ** s.get("taper", 0.8)
    rings = np.zeros((rows + 1, n + 1, 3))
    for i, (c, t, f, o) in enumerate(C):
        r = np.interp(ph, full, R[i]) + e[i]
        lo = s.get("round", 0.6)
        r = r * (1 - lo) + lo * r.mean()
        r = np.maximum(r, np.interp(ph, full, R[i]) + min(e[i], s.get("min", 0.006)))
        rings[i] = c + np.outer(r * np.sin(ph), o) + np.outer(r * np.cos(ph), f)
    # The sleeve head: from each armhole point out and down into the first ring.
    nc = max(4, int(round(0.13 / st)))
    u = np.linspace(0, 1, nc + 1)[:, None]
    cap = np.zeros((nc + 1, n + 1, 3))
    tdir = C[0][1]
    up = np.clip(np.sin(np.pi * a), 0, 1)              # 0 under the arm .. 1 on top
    for j in range(n + 1):
        p0, p3 = loop[j], rings[0, j]
        L_ = np.linalg.norm(p3 - p0)
        out = np.array([1.0, -0.1 - 0.5 * (1 - up[j]), 0.0]); out /= np.linalg.norm(out)
        p1 = p0 + out * L_ * (0.18 + 0.27 * up[j]); p2 = p3 - tdir * L_ * 0.42
        cap[:, j] = (1 - u) ** 3 * p0 + 3 * (1 - u) ** 2 * u * p1 + 3 * (1 - u) * u ** 2 * p2 + u ** 3 * p3
    G = np.vstack([cap[:-1], rings])
    G[:, -1] = G[:, 0]
    circ = np.linalg.norm(np.diff(rings[len(rings) // 3], axis=0), axis=1).sum()
    p = Piece("sleeve", G, s=np.linspace(0, circ, n + 1))
    p.info.update(cap_rows=nc, limb_a=np.concatenate([np.linspace(0, a0, nc + 1)[:-1], A]), top=itop)
    return p


def trousers(form, o):
    """Left half: hip (waist to crotch) and a leg. Columns run front crease .. side .. back .. inside."""
    st = o.get("step", 0.017)
    yw, yc, yh = o["waist"], form.crotch - o.get("drop", 0.015), o["hem"]
    nh = int(round((yw - yc) / st)); N = o.get("half", 26); ni = o.get("inner", 9)
    hip = np.zeros((nh + 1, N + 1, 3))
    fr = np.linspace(0, 1, N + 1)
    for i, y in enumerate(np.linspace(yw, yc, nh + 1)):
        c = form.trunk(y, o["ease"](y), o.get("hang", 0.6))
        p = resample(c, f=fr)
        hip[i] = np.stack([p[:, 0], np.full(N + 1, y), p[:, 1]], -1)
    # The seat seam: near the crotch the centre front and back draw in toward the fork.
    g = sm(0.55, 1.0, np.linspace(0, 1, nh + 1))[:, None]
    zf, zb = hip[-1, 0, 2], hip[-1, -1, 2]
    hip[:, :, 1] -= 0  # (heights stay level)
    fork = np.stack([np.zeros(ni + 1), yc - o.get("fork", 0.02) * np.sin(np.linspace(0, np.pi, ni + 1)), np.linspace(zb, zf, ni + 1)], -1)
    ring0 = np.vstack([hip[-1], fork[1:]])            # closed: starts and ends at the centre front
    n = len(ring0) - 1
    nl = int(round((yc - yh) / st))
    ys = np.linspace(yc, yh, nl + 1)
    ax = [form.hip, form.kn, form.an]
    full = np.linspace(-np.pi, np.pi, 73)
    ln = form.hip[1] - ys
    C, R = form.tube(form.leg, ax, ln, full)
    # Angle of each column on the leg: the centre front point leans inward.
    c0 = np.array([ring0[:, 0].max() * 0.5, 0, 0.5 * (zf + zb)])
    th0 = np.unwrap(np.arctan2(ring0[:, 0] - c0[0], ring0[:, 2] - c0[2]))
    d = np.linalg.norm(np.diff(ring0, axis=0), axis=1); d = np.concatenate([[0], np.cumsum(d)]) / d.sum()
    th1 = th0[0] + 2 * np.pi * d
    G = np.zeros((nl + 1, n + 1, 3))
    v = (yc - ys) / (yc - yh)
    for i, (c, t, f, oo) in enumerate(C):
        w = sm(0, 0.35, v[i])
        th = th0 * (1 - w) + th1 * w
        ph = (th + np.pi) % (2 * np.pi) - np.pi
        body = np.interp(ph, full, R[i])
        want = o["width"](v[i]) / (2 * np.pi)          # the cut: how wide the leg is here
        r = np.maximum(want, body + o.get("min", 0.006))
        r = blur(r[:-1], 1.5, wrap=True); r = np.append(r, r[0])
        cr = o.get("crease", 0.0) * sm(0.05, 0.3, v[i])
        r = r * (1 + cr * (np.abs(np.cos(ph)) ** 14 - 0.12))
        cx = c + np.array([0, 0, o.get("back", 0.0) * v[i]])
        ringp = np.stack([cx[0] + r * np.sin(ph), np.full(n + 1, ys[i]), cx[2] + r * np.cos(ph)], -1)
        ringp[:, 0] = np.maximum(ringp[:, 0], 0.004)   # the legs stay apart
        k = sm(0, 0.22, v[i])
        q = ring0.copy(); q[:, 1] += ys[i] - yc
        G[i] = q * (1 - k) + ringp * k
        G[i][:, 1] = ys[i] + (ring0[:, 1] - yc) * (1 - sm(0, 0.12, v[i]))
    G[0] = ring0
    br = o.get("break_", None)
    if br is not None:                                  # the hem rides up over the shoe in front
        G[-6:, :, 1] += (br * np.clip(np.cos(np.arctan2(G[-1, :, 0] - C[-1][0][0], G[-1, :, 2] - C[-1][0][2])), 0, 1))[None] * np.linspace(0, 1, 6)[:, None]
    return dict(P={"hip": Piece("hip", hip), "leg": Piece("leg", G)}, N=N, ni=ni, nh=nh, nl=nl)


def skirt(form, o):
    """A tube from the waist, left half: columns front to back."""
    st = o.get("step", 0.016)
    yw, yh = o["waist"], o["hem"]
    n = max(4, int(round((yw - yh) / st))); N = o.get("half", 30)
    P = np.zeros((n + 1, N + 1, 3))
    for i, y in enumerate(np.linspace(yw, yh, n + 1)):
        c = o["outline"](y)
        q = resample(c, n=N + 1)
        P[i] = np.stack([q[:, 0], np.full(N + 1, y), q[:, 1]], -1)
    return Piece("skirt", P)
