"""The bodywork of a period car: the lower body, separate fenders, the greenhouse and roof.

Distances along a car are measured as `s`, metres back from the front bumper's face, the way
a drawing does it; `Car.z(s)` turns them into the game's frame.
"""

import math

import numpy as np

from shapes import (BODY, CHROME, DARK, GAP, PANE, RUBBER, STAINLESS, UNDER, Mesh, Skin, curve, grid_normals, half_round, look,
                    quads, smooth_path, smoothstep, sweep, unit, PLAIN)

# How finely each level of detail is built: near, middle, far.
DETAIL = [
    dict(step=0.022, side=22, top=26, cap=30, glass_u=0.03, glass_v=9, roof=14),
    dict(step=0.055, side=9, top=12, cap=13, glass_u=0.08, glass_v=4, roof=6),
    dict(step=0.17, side=5, top=6, cap=12, glass_u=0.28, glass_v=2, roof=3),
]


class Car:
    def __init__(self, spec):
        self.spec = spec
        self.L = spec["length"]
        self.front_axle = spec["front_overhang"]
        self.rear_axle = spec["front_overhang"] + spec["wheelbase"]
        self.arches = [(self.front_axle, spec["arch_front"], spec.get("arch_front_flat", 0.0)),
                       (self.rear_axle, spec["arch_rear"], spec.get("arch_rear_flat", 0.0))]
        self.R = spec["wheel_radius"]
        b = spec["body"]
        self.b = b
        self.s0, self.s1 = b["start"], b["end"]
        self.c = {k: curve(b[k]) for k in ("half_width", "shoulder_y", "crown_in", "crown_y", "deck_edge_x", "deck_edge_y", "deck_y")}
        rise, reach = b.get("valance", (0.11, 0.42))  # the body's bottom edge sweeps up behind the bumpers
        self.valance = lambda s: rise * (1 - smoothstep(0.0, reach, s - self.s0)) + rise * (1 - smoothstep(0.0, reach, self.s1 - s))
        self.lean = {1: curve(b["front_lean"]), -1: curve(b["rear_lean"])}
        self.lines = [curve(l) for l in b.get("snap", [])]  # lines (s, y) along the side the mesh follows: two-tone edges

    def z(self, s):
        return self.L * 0.5 - np.asarray(s, float)

    # --- The lower body ---

    def face(self, end, x, y):
        """How far back from the body's very front (or forward from its tail) the end panel is at (x, y)."""
        b = self.b
        bow, p = b["front_bow"] if end > 0 else b["rear_bow"]
        w = b["half_width_max"]
        return self.lean[end](y) + bow * np.clip(np.abs(x) / w, 0, 1.2) ** p

    def shifted(self, s, x, y):
        """Stations near each end bend to meet the end panels."""
        a = 1.0 - smoothstep(0.0, 0.75, s - self.s0)
        r = 1.0 - smoothstep(0.0, 0.75, self.s1 - s)
        return s + a * self.face(1, x, y) - r * self.face(-1, x, y)

    def arch(self, s):
        """How high the wheel openings lift the bottom edge at s (0: nowhere near a wheel)."""
        y = np.zeros_like(np.asarray(s, float))
        for centre, radius, flat in self.arches:
            d = np.abs(s - centre)
            # `flat`: an opening cut lower than a full circle (a skirted rear wheel).
            h = self.R + np.sqrt(np.maximum(radius * radius - d * d, 0.0))
            if flat:
                h = np.minimum(h, flat - 0.10 * (d / radius) ** 3)
            y = np.where(d < radius, np.maximum(y, h), y)
        return y

    def side(self, s):
        """The door's outward curve at s: (heights, half widths) from the sill to the shoulder."""
        b = self.b
        W = float(self.c["half_width"](s))
        ys = float(self.c["shoulder_y"](s))
        return curve([(b["sill_y"] + float(self.valance(s)), W - b["sill_in"]), (b["wide_y"], W), (ys, W - b["shoulder_in"])]), ys

    def section(self, s, d):
        """Half the body's outline at s, from under the floor's middle, round the side, to the bonnet's middle."""
        b = self.b
        c = self.c
        xside, ys = self.side(s)
        W = float(c["half_width"](s))
        sill = b["sill_y"] + float(self.valance(s))
        arch = float(self.arch(s))
        low = max(sill, min(arch, ys - 0.04))
        floor = b["floor_y"] + float(self.valance(s))
        inner = max(W - 0.40, W * 0.45)
        pts = [(0.0, floor), (inner * 0.5, floor), (inner, floor)]
        lip = float(xside(low)) - 0.018
        up = max(low - 0.004, floor)
        pts += [(inner + 0.006, floor + (up - floor) * 0.5), (inner + 0.012, up), (0.5 * (inner + lip), up), (lip, up)]
        n = d["side"]
        y = np.linspace(low, ys, n)
        for line in self.lines:
            t = float(line(s))
            if low + 0.02 < t < ys - 0.01:
                y[int(np.argmin(np.abs(y - t)))] = t
        x = xside(y)
        # The bottom edge rolls under.
        x[0] -= 0.006
        pts += list(zip(x, y))
        # Over the shoulder and across the top.
        xc = W - float(c["crown_in"](s))
        xe = min(float(c["deck_edge_x"](s)), xc - 0.03)
        top = [(x[-1], ys), (xc, float(c["crown_y"](s))), (xe, float(c["deck_edge_y"](s))),
               (xe * 0.5, float(c["deck_y"](s)) * 0.62 + float(c["deck_edge_y"](s)) * 0.38), (0.0, float(c["deck_y"](s)))]
        # Mirrored past the middle, so that it crosses the centre line level.
        ghost = [(-xe * 0.5, top[3][1])]
        full = np.array(top + ghost)
        run = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(full, axis=0), axis=1))])
        from scipy.interpolate import PchipInterpolator
        f = PchipInterpolator(run, full)
        t = np.linspace(0, run[4], d["top"] + 1)[1:]
        # Finer round the shoulder, where it turns fast.
        t = run[4] * (t / run[4]) ** 1.35
        pts += [tuple(p) for p in f(t)]
        out = np.array(pts)
        out[-1, 0] = 0.0
        return out

    def stations(self, d):
        n = max(10, int((self.s1 - self.s0) / d["step"]))
        s = list(np.linspace(self.s0, self.s1, n + 1))
        for centre, radius, _ in self.arches:  # the round openings, evenly by angle
            m = max(6, int(math.pi * radius / d["step"]))
            s += [centre - radius * math.cos(math.pi * k / m) for k in range(m + 1)]
            s += [centre - radius - 0.0015, centre + radius + 0.0015]
        for v in self.b.get("cuts", []):  # where the paint changes colour: an edge exactly there
            s = [w for w in s if abs(w - v) > 0.004] + [v]
        s = np.unique(np.round([v for v in s if self.s0 < v < self.s1], 5))
        keep = [s[0]]
        for v in s[1:]:
            if v - keep[-1] > (0.0012 if d["step"] < 0.1 else 0.03):
                keep.append(v)
        r = self.b.get("edge_radius", 0.05)
        ends = [r * (1 - math.cos(a)) for a in np.linspace(0, math.pi / 2, 7 if d["step"] < 0.03 else 3)[:-1]]
        keep = [v for v in keep if self.s0 + r < v < self.s1 - r]
        return np.array([self.s0 + e for e in ends] + [self.s0 + r] + keep + [self.s1 - r] + [self.s1 - e for e in reversed(ends)])

    def lower(self, level):
        """The lower body as a grid [stations, ring] going right round, plus its end panels."""
        d = DETAIL[level]
        S = self.stations(d)
        r = self.b.get("edge_radius", 0.05)
        rows = []
        flat = []  # each point's (x, y) and s before the ends are bent
        for s in S:
            half = self.section(float(s), d)
            e = min(s - self.s0, self.s1 - s)
            inset = r - math.sqrt(max(r * r - max(r - e, 0.0) ** 2, 0.0))
            if inset > 0:  # the corner between the body's top and sides and its end panel, rounded
                yc = 0.5 * (half[:, 1].min() + half[:, 1].max())
                hw, hh = half[:, 0].max(), 0.5 * (half[:, 1].max() - half[:, 1].min())
                half = np.stack([half[:, 0] * (1 - inset / hw), yc + (half[:, 1] - yc) * (1 - inset / hh)], 1)
            ring = np.vstack([half, (half * [-1, 1])[-2:0:-1]])
            flat.append(np.column_stack([ring, np.full(len(ring), s)]))
            zz = self.z(self.shifted(s, ring[:, 0], ring[:, 1]))
            rows.append(np.column_stack([ring, zz]))
        return np.array(rows), np.array(flat), S

    def cap(self, ring, end, d):
        """The end panel inside the body's last ring."""
        n = d["cap"]
        yc = 0.5 * (ring[:, 1].min() + ring[:, 1].max())
        k = np.linspace(1.0, 0.0, n + 1)
        G = np.zeros((n + 1, len(ring), 3))
        for i, t in enumerate(k):
            x, y = ring[:, 0] * t, yc + (ring[:, 1] - yc) * t
            s = self.s0 + self.face(1, x, y) if end > 0 else self.s1 - self.face(-1, x, y)
            G[i] = np.column_stack([x, y, self.z(s)])
        return G

    def build_lower(self, level, holes_front=(), holes_rear=(), opening=None, tones=None):
        """Mesh of the lower body. holes: tests on (x, y) for grilles and lamps cut through the ends.
        opening(x, z): True inside the cabin, where the top is open. tones(s, x, y, up) -> index into `tone_looks`."""
        d = DETAIL[level]
        mesh = Mesh()
        G, F, S = self.lower(level)
        N = grid_normals(G, True)
        H = (G.shape[1]) // 2  # index of the top's middle
        if N[len(S) // 2, H, 1] < 0:
            N = -N
        mid = 0.25 * (G[:-1] + G[1:] + np.roll(G, -1, 1)[:-1] + np.roll(G, -1, 1)[1:])
        fm = 0.25 * (F[:-1] + F[1:] + np.roll(F, -1, 1)[:-1] + np.roll(F, -1, 1)[1:])
        j = np.arange(G.shape[1])
        j = np.minimum(j, G.shape[1] - 1 - j)
        under = np.broadcast_to(j < 6, mid.shape[:2])
        which = np.zeros(mid.shape[:2], int)
        looks = [BODY, UNDER] + (tones[1] if tones else [])
        if tones:
            up = np.broadcast_to(j >= 7 + d["side"], mid.shape[:2])
            which = tones[0](fm[..., 2], np.abs(fm[..., 0]), fm[..., 1], up)
            which = np.where(which > 0, which + 1, 0)
        which = np.where(under, 1, which)
        keep = np.ones(mid.shape[:2], bool)
        if opening is not None:
            keep &= ~(opening(mid[..., 0], mid[..., 2]) & (mid[..., 1] > self.b["wide_y"]) & ~under)
        # One sheet with creases where the wheel openings fold under: the floor's own normals.
        quads(mesh, G, N, which, looks, keep, True)
        for end, holes in ((1, holes_front), (-1, holes_rear)):
            C = self.cap(F[0 if end > 0 else -1][:, :2], end, d)
            n = grid_normals(C, True)
            n = np.where((n[..., 2:] * end) < 0, -n, n)
            m = 0.25 * (C[:-1] + C[1:] + np.roll(C, -1, 1)[:-1] + np.roll(C, -1, 1)[1:])
            k = np.ones(m.shape[:2], bool)
            for h in holes:
                k &= ~h(m[..., 0], m[..., 1])
            w = np.zeros(m.shape[:2], int)
            if tones and len(tones) > 2 and end < 0:
                w = np.where(tones[2](np.abs(m[..., 0]), m[..., 1]), 2, 0)
            quads(mesh, C, n, w, looks, k, True)
        return mesh

    # --- Separate fenders (the prewar shape, and a stepside pickup's) ---

    def fender(self, f, level):
        """One left-hand fender standing out from the body: a rounded pontoon with the wheel cut out."""
        d = DETAIL[level]
        s0, s1 = f["start"], f["end"]
        n = max(12, int((s1 - s0) / d["step"]))
        # Closer together at both ends, which curl in fast.
        t = 0.5 - 0.5 * np.cos(np.linspace(0, math.pi, n + 1))
        S = s0 + (s1 - s0) * (0.35 * np.linspace(0, 1, n + 1) + 0.65 * t)
        for centre, radius, _ in self.arches:
            if s0 < centre < s1:
                m = max(6, int(math.pi * radius / d["step"]))
                S = np.concatenate([S, [centre - radius * math.cos(math.pi * k / m) for k in range(m + 1)]])
        S = np.unique(np.round(S, 4))
        S = S[(S >= s0) & (S <= s1)]
        nose, tail = f.get("nose", 0.35), f.get("tail", 0.5)

        def puff(s):
            a = np.clip((s - s0) / nose, 0, 1)
            b = np.clip((s1 - s) / tail, 0, 1)
            end = b ** f["taper"] if "taper" in f else math.sqrt(max(1 - (1 - b) ** 2, 0))  # drawn out to a point, or rounded
            return math.sqrt(max(1 - (1 - a) ** 2, 0)) * end

        xi, xo, yt, yb = curve(f["inner_x"]), curve(f["outer_x"]), curve(f["top_y"]), curve(f["bottom_y"])
        mid_y = f["mid_y"]
        e = 2.0 / f.get("square", 2.5)
        m = d["side"]
        rows, inside = [], []
        for s in S:
            k = max(puff(s), 0.02)
            a, b = float(xi(s)), float(xo(s))
            top = mid_y + (float(yt(s)) - mid_y) * k
            low = mid_y + (float(yb(s)) - mid_y) * k
            out = a + (b - a) * (0.30 + 0.70 * k)
            arch = float(self.arch(s))
            if arch > 0:
                low = max(low, min(arch, top - 0.03))
            th = np.linspace(math.pi / 2, 0.0, m + 1)
            belt = mid_y + f.get("belly", 0.0)
            belt = max(belt, low) if low < top - 0.05 else low
            up = np.column_stack([a + (out - a) * np.cos(th) ** e, belt + (top - belt) * np.sin(th) ** e])
            low_y = np.linspace(belt, low, max(2, m // 2 + 1))[1:]
            tuck = f.get("tuck", 0.04) * ((belt - low_y) / max(belt - float(yb(s)), 0.05)) ** 1.6
            down = np.column_stack([out - tuck, low_y])
            hem = np.array([[down[-1, 0] - 0.02, low - 0.004]])
            sec = np.vstack([up, down, hem])
            z = self.z(s + f.get("sweep", 0.0) * np.clip((sec[:, 1] - mid_y) / 0.4, -1, 1) * (1 - np.clip((s - s0) / nose, 0, 1)))
            rows.append(np.column_stack([sec, z]))
        G = np.array(rows)
        N = grid_normals(G)
        if N[len(S) // 2, m // 2, 0] + N[len(S) // 2, m // 2, 1] < 0:
            N = -N
        mesh = Mesh()
        quads(mesh, G, N, None, [BODY])
        if level < 2:  # its inside, seen up in the wheel opening
            quads(mesh, G - N * 0.012, -N, None, [UNDER])
        return mesh

    # --- The greenhouse ---

    def outline_paths(self, skin, n=400):
        """The windows' bottom line on the body and the roof's edge, half way round (front middle to back middle)."""
        g = self.spec["cabin"]
        belt = np.array([[p[0], p[1]] for p in g["belt"]], float)
        rail = np.array([[p[0], p[1], p[2]] for p in g["rail"]], float)
        return belt, rail

    def greenhouse(self, skin, level):
        """Returns pieces: body-coloured pillars, glass, trim, roof and the inside skins."""
        d = DETAIL[level]
        g = self.spec["cabin"]
        belt, rail = self.outline_paths(skin)
        segs = g["segments"]
        assert len(segs) == len(belt) - 1 == len(rail) - 1
        from scipy.interpolate import PchipInterpolator
        run = np.concatenate([[0], np.cumsum(0.5 * (np.linalg.norm(np.diff(belt, axis=0), axis=1) + np.linalg.norm(np.diff(rail[:, :2], axis=0), axis=1)))])

        def smooth(P):
            # Level across the car's middle at both ends: mirror a point past each.
            a, b = P[1].copy(), P[-2].copy()
            a[1], b[1] = -a[1], -b[1]
            t = np.concatenate([[-run[1]], run, [2 * run[-1] - run[-2]]])
            # Corners stay rounded, never overshooting: Catmull-Rom blended with straight lines.
            Q = np.vstack([a, P, b])
            tan = np.zeros_like(Q)
            for i in range(1, len(Q) - 1):
                h0, h1 = t[i] - t[i - 1], t[i + 1] - t[i]
                m0, m1 = (Q[i] - Q[i - 1]) / h0, (Q[i + 1] - Q[i]) / h1
                tan[i] = (m0 * h1 + m1 * h0) / (h0 + h1)
            from scipy.interpolate import CubicHermiteSpline
            return CubicHermiteSpline(t[1:-1], Q[1:-1], tan[1:-1])

        fb, fr = smooth(belt), smooth(rail)
        drop = g.get("belt_drop", 0.0)
        cache = {}

        def belt_point(t):
            t = round(float(t), 5)
            if t not in cache:
                s, x = fb(t)
                x = max(x, 0.0)
                p, _ = skin.hit((x, 2.6, float(self.z(s))), (0, -1, 0))
                y = p[1] if p is not None else g["belt_y"]
                cache[t] = np.array([x, y - drop, float(self.z(s))])
            return cache[t]

        def rail_point(t):
            s, x, y = fr(float(t))
            return np.array([max(x, 0.0), y, float(self.z(s))])

        m = d["glass_v"]
        v = np.linspace(0, 1, m + 1)
        bulge = g.get("bulge", 0.016)
        inside_point = np.array([0.0, 0, float(self.z(0.5 * (belt[0, 0] + belt[-1, 0])))])

        def panel(t0, t1, n):
            ts = np.linspace(t0, t1, n + 1)
            B, T = np.array([belt_point(t) for t in ts]), np.array([rail_point(t) for t in ts])
            G = B[None] * (1 - v)[:, None, None] + T[None] * v[:, None, None]
            N = grid_normals(G)
            out = G - inside_point
            out[..., 1] = 0
            if (N * out).sum() < 0:
                N = -N
            G = G + N * (bulge * 4 * v * (1 - v))[:, None, None]
            N2 = grid_normals(G)
            if (N2 * N).sum() < 0:
                N2 = -N2
            return G, N2

        parts = {k: Mesh() for k in ("pillars", "glass", "trim", "roof", "lining")}
        self.window_edges = []
        lining = g["lining"]
        i = -1
        for first, kind in enumerate(segs):
            if kind == "same":  # the pane or pillar before carries on round this corner
                continue
            i, last = first, first + 1
            while last < len(segs) and segs[last] == "same":
                last += 1
            n = max(1, int((run[last] - run[i]) / d["glass_u"]))
            G, N = panel(run[i], run[last], n)
            if kind[0] == "glass":
                inset = 0.0 if level == 2 else 0.008
                quads(parts["glass"], G - N * inset, N, None, [PANE])
                if level < 2:
                    quads(parts["glass"], G - N * (inset + 0.0006), -N, None, [PANE])
                if level < 2:
                    frame = kind[1] if len(kind) > 1 else {}
                    lk = frame.get("look", STAINLESS)
                    w = frame.get("width", 0.022)
                    prof = half_round(w, 0.010, 6 if level == 0 else 4)
                    edges = [(G[0], N[0]), (G[-1], N[-1]), (G[:, 0], N[:, 0]), (G[:, -1], N[:, -1])]
                    centre = [run[i] < 1e-6, run[last] > run[-1] - 1e-6]
                    for k, (p, q) in enumerate(edges):
                        if (k == 2 and centre[0] and not frame.get("split")) or (k == 3 and centre[1]):
                            continue  # the middle of the windscreen: no edge there
                        sweep(parts["trim"], p, q, prof, lk)
                        if level == 0:  # the rubber the glass sits in, just inside the frame
                            c = G[m // 2, n // 2]
                            pull = unit(c - p) * (w * 0.5 + 0.003)
                            sweep(parts["trim"], p + pull - q * 0.004, q, half_round(0.010, 0.005, 4), RUBBER)
                    for f in frame.get("dividers", []):
                        c = int(round(f * n))
                        sweep(parts["trim"], G[:, c], N[:, c], half_round(0.020, 0.012, 6), lk)
                if level == 0 and (run[i] < 1e-6 or run[last] > run[-1] - 1e-6):
                    self.window_edges.append(G)
            else:
                lk = kind[1] if len(kind) > 1 else BODY
                quads(parts["pillars"], G, N, None, [lk])
                if level < 2:
                    quads(parts["lining"], G - N * 0.025, -N, None, [lining])
        # The roof: a dome from the rail up to its middle line.
        n = max(8, int(run[-1] / d["glass_u"]))
        ts = np.unique(np.concatenate([np.linspace(run[i], run[i + 1], max(1, int((run[i + 1] - run[i]) / d["glass_u"])) + 1)
                                       for i in range(len(segs))]))
        E = np.array([rail_point(t) for t in ts])
        full = np.vstack([E, (E * [-1, 1, 1])[-2:0:-1]])
        zf, zb = E[0, 2], E[-1, 2]
        zm = 0.5 * (zf + zb)
        k = g.get("spine", 0.45)
        crown = g["crown"]
        r = np.linspace(1, 0, d["roof"] + 1)
        r = 1 - (1 - r) ** 1.0
        rr = np.sin(r * math.pi / 2) if level < 2 else r  # closer together out at the edge, where it turns down
        G = np.zeros((len(r), len(full), 3))
        spine = np.column_stack([np.zeros(len(full)), full[:, 1], zm + (full[:, 2] - zm) * k])
        for i, t in enumerate(rr):
            G[i] = spine + (full - spine) * t
            level_y = full[:, 1] * t ** 2 + full[:, 1].mean() * (1 - t ** 2)
            G[i, :, 1] = level_y + crown * (1 - t ** g.get("dome", 2.4)) ** 0.62
        N = grid_normals(G, True)
        if N[len(r) // 2, :, 1].sum() < 0:
            N = -N
        # The middle: every spoke meets the spine, straight up.
        quads(parts["roof"], G, N, None, [g.get("roof_look", BODY)], None, True)
        if level < 2:
            quads(parts["lining"], G - np.array([0, 0.028, 0]), -N, None, [g["headliner"]], None, True)
            drip = E + np.array([0.004, 0.002, 0])
            out = unit(np.column_stack([E[:, 0], np.zeros(len(E)), E[:, 2] - zm]) * [2.2, 1, 1.0])
            half = Mesh()
            sweep(half, drip, out, half_round(0.018, 0.012, 5), g.get("drip_look", CHROME))
            parts["trim"].extend(half)
        out = {}
        for key, mm in parts.items():
            whole = Mesh()
            if key == "roof":
                whole.extend(mm)
            else:
                # The headliner's already both sides; everything else is the left half.
                if key == "lining" and level < 2:
                    roof_chunk = mm.chunks[-1]
                    halfm = Mesh()
                    for c in mm.chunks[:-1]:
                        halfm.add(c[0], c[1], c[5] - c[5].min(), look(int(c[3][0]), c[2][0], *c[4][0]))
                    whole.both_sides(halfm)
                    c = roof_chunk
                    whole.add(c[0], c[1], c[5] - c[5].min(), look(int(c[3][0]), c[2][0], *c[4][0]))
                else:
                    whole.both_sides(mm)
            out[key] = whole
        self.belt_line = np.array([belt_point(t) for t in np.linspace(0, run[-1], 160)])
        self.belt_t = np.linspace(0, run[-1], 160)
        return out

    def belt_loop(self, inset=0.0, n=120):
        """The windows' bottom line right round, moved `inset` metres in."""
        P = smooth_path(self.belt_line, n)
        full = np.vstack([P, (P * [-1, 1, 1])[-2:0:-1]])
        t = unit(np.roll(full, -1, 0) - np.roll(full, 1, 0))
        inward = np.column_stack([-t[:, 2], np.zeros(len(t)), t[:, 0]])
        c = full.mean(axis=0)
        if np.einsum("ij,ij->i", inward, c - full).sum() < 0:
            inward = -inward
        return full + inward * inset

    def cabin_opening(self, inset):
        loop = self.belt_loop(inset)[:, [0, 2]]
        ahead = np.roll(loop, -1, 0)

        def inside(x, z):
            # Even-odd: how many edges a line toward +x crosses.
            px, pz = np.ravel(x)[:, None], np.ravel(z)[:, None]
            a, b = loop[None], ahead[None]
            crosses = (a[..., 1] > pz) != (b[..., 1] > pz)
            dz = np.where(crosses, b[..., 1] - a[..., 1], 1.0)
            at = a[..., 0] + (pz - a[..., 1]) * (b[..., 0] - a[..., 0]) / dz
            return (np.sum(crosses & (px < at), axis=1) % 2 == 1).reshape(np.shape(x))

        return inside
