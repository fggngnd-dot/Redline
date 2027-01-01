"""Lowers a car's front seats (and the hip points the game seats Teo by) where his head meets the roof.

Some low cars came with seats as high as an everyday car's: seated at the wheel, Teo's head goes into the roof
lining. This moves each front seat whole (cushion, back, frame, belt buckle: every piece that lies wholly in
the seat's space) down: the frame under the seat pan closes up to the floor and the cushion is pressed a little thinner;
the back and headrest go down by the same amount. The .parts hip points go down with it, so he sits on the
cushion exactly as before. The seat keeps its shape and look. Only the improved packs get it;
the original handed-over files are left as they are.

It also writes each front seat's back angle into the .parts file ("seat_back SEAT DEGREES": how far the
back leans back from upright), so the seated pose can lean him against it. --angle-only writes just that.

The seated pose (the characters thread's boarding checks) can ask for more, per car:
  --no-drop     leave the seats' height alone (only --recline and --reach)
  --drop M      lower both front seats by M (metres) at least, the cushion's own squash coming first
  --sink M      sink both front seats whole by up to M into a seat well pushed down through the floor and the
                underbody, never lower than the car's lowest point
  --back-now D  the seat backs' angle as the seated pose measured it (else it is measured here)
  --hip-crease M  put the driver's hip point M in front of the seat's crease
  --wheel-max M  how far the wheel may come back (default 0.18)
  --liner-up    lift the roof lining over the front seats toward the roof skin (the outside stays)
  --recline D   lay both front seat backs back to D degrees from upright: the back turns about the line where it
                meets the cushion, as far as the bulkhead or engine wall behind it leaves room (1.5 cm)
  --reach M     his straight arms fall short of the rim by M: the driver's seat slides forward (up to 20 cm, as
                far as the footwell lets the cushion go) and the wheel comes back toward him for the rest (up to 18 cm),
                on a longer column shroud; the .parts steering pivot moves with it
Nothing moves further than asked. Whatever room ran out is printed.

  python seatdrop.py IN.near.carpack IN.parts OUT.near.carpack OUT.parts [--squash 0.30] [--angle-only]
                     [--drop M | --no-drop] [--recline DEG] [--reach M]
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "oneoffs"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import pack
from recab import _comps, _ray
from rebay import _as_part
from kit import Part


def front_seats(parts_path):
    seats = {}
    for line in open(parts_path):
        w = line.split()
        if len(w) >= 5 and w[0] == "seat":
            seats[w[1]] = np.array([float(v) for v in w[2:5]])
    zmax = max(s[2] for s in seats.values())
    return {k: v for k, v in seats.items() if v[2] > zmax - .3}


def down_hits(P, T, at, n=6):
    """Heights of every surface straight down from a point."""
    out, cur = [], np.array(at, float)
    for _ in range(n):
        t, _ = _ray(P, T, tuple(cur), (0, -1, 0), 1.5)
        if t is None:
            break
        out.append(float(cur[1] - t)); cur = cur - (0, t + .004, 0)
    return out


def seat_levels(P, T, hip):
    """Cushion top, the seat pan's underside and the floor under it, straight down through the hip point."""
    x, y, z = hip
    h = down_hits(P, T, (x, y + .25, z))
    top = h[0]
    under = [v for v in h[1:] if v > top - .115]
    pan = under[-1] if under else top - .09
    below = [v for v in h if v < pan - .002]
    floor = below[0] if below else pan - .02
    return top, pan, floor


def seat_pieces(P, T, lab, k, hip, floor, top, U=None):
    """Pieces of the mesh that lie wholly in one seat's space (not the floor, tunnel or sill). With the trim codes
    (U), small pieces up at the headrest that are trimmed in seat leather, suede or cloth count too (the harness
    slots and headrest pads that float off the back)."""
    x, y, z = hip
    tri = P[T]
    lo = np.full((k, 3), np.inf); hi = np.full((k, 3), -np.inf)
    np.minimum.at(lo, lab, tri.min(1)); np.maximum.at(hi, lab, tri.max(1))
    box0 = np.array([x - .34, floor - .004, z - .80]); box1 = np.array([x + .34, top + .80, z + .50])
    inside = np.all(lo >= box0, 1) & np.all(hi <= box1, 1)
    low = lo[:, 1] < top + .20  # (starts down at the seat: not a roof console or a grab handle)
    if U is not None:
        code = np.zeros(k); np.maximum.at(code, lab, np.where(np.abs(U[T[:, 0], 1] + 1) < 1e-3, U[T[:, 0], 0], 0))
        trim = np.isin(np.floor(code), (1, 2, 3, 6)) & (hi[:, 1] - lo[:, 1] < .25) & (lo[:, 1] < top + .75)
        low |= trim
    inside &= low
    inside &= (hi[:, 0] - lo[:, 0] < .62) & (np.minimum(np.abs(lo[:, 0]), np.abs(hi[:, 0])) > .03)
    return np.nonzero(inside)[0]


def back_face(P, T, hip, heights):
    """The seat back's front face: (height above the hip point, z) where rays from just in front of the seat
    meet it."""
    x, y, z = hip
    out = []
    for dy in heights:
        t, _ = _ray(P, T, (x, y + dy, z + .02), (0, 0, -1), 1.5)
        if t is not None:
            out.append((dy, z + .02 - t))
    return np.array(out)


def back_angle(P, T, hip):
    """How far the seat back leans back from upright, in degrees: a straight line fitted through its front face
    from 0.10 to 0.42 m above the hip point (his lower and middle back), leaving out what stands proud of the
    line (a harness bar, a belt guide)."""
    f = back_face(P, T, hip, np.arange(.10, .43, .04))
    if len(f) < 4:
        return None
    for _ in range(2):
        b, a = np.polyfit(f[:, 0], f[:, 1], 1)
        r = f[:, 1] - (a + b * f[:, 0])
        keep = r < .02
        if keep.sum() < 4:
            break
        f = f[keep]
    b, a = np.polyfit(f[:, 0], f[:, 1], 1)
    return float(np.degrees(np.arctan(-b))) if -b > -.05 else None


def lower(y, floor, pan, top, d1, D):
    """Heights after lowering: the floor stays, the frame under the pan closes up by d1, the cushion is
    pressed thinner by D - d1, and everything above the cushion (the back, the headrest) goes down by D."""
    return np.interp(y, [floor, pan, top, top + 10], [floor, pan - d1, top - D, top + 10 - D])


def _dense(P, T, step=.012):
    from rebay import sample_tris
    return sample_tris(P, T, step)


def _clear(tree, Q, r):
    d, _ = tree.query(Q, k=1, distance_upper_bound=r)
    return bool(np.all(np.isinf(d)))


def _turn(Q, hinge, ang, top, soft=.10):
    """Seat back points turned back about the hinge line (x axis through hinge = (y, z)) by up to ang radians:
    full turn from `soft` above the cushion, easing to none at it (the seam stays sewn)."""
    y, z = Q[:, 1] - hinge[0], Q[:, 2] - hinge[1]
    w = np.clip((Q[:, 1] - top + .01) / soft, 0, 1); w = w * w * (3 - 2 * w)
    a = ang * w; c, sn = np.cos(a), np.sin(a)
    R = Q.copy(); R[:, 1] = hinge[0] + y * c + z * sn; R[:, 2] = hinge[1] + z * c - y * sn
    return R, a


def fit_seats(m, seats, parts_lines, recline=None, reach=0.0, back_now=None, wheel_max=.18):
    """Recline both front seat backs toward `recline` degrees and bring the driver's hands `reach` nearer the rim
    (seat forward first, wheel back for the rest). Returns (moves per seat: dz, steering dz)."""
    from scipy.spatial import cKDTree
    P, N, C, M, U, T = m["body"]
    P = P.copy(); N = N.copy()
    lab, k = _comps(P, T)
    moved = {nm: 0.0 for nm in seats}
    turned = {nm: 0.0 for nm in seats}
    mine = np.zeros(len(T), bool)
    info = {}
    for nm, hip in seats.items():
        top, pan, floor = seat_levels(P, T, hip)
        pcs = seat_pieces(P, T, lab, k, hip, floor, top, U)
        tri = np.isin(lab, pcs); mine |= tri
        info[nm] = (top, pan, floor, np.unique(T[tri]))
    walls = [_dense(P, T[~mine])]
    for nm2, g in m.items():
        if nm2.startswith("glass"):
            walls.append(_dense(g[0], g[5]))
    walls = np.vstack(walls)
    driver = max(seats, key=lambda n: seats[n][0]) if any(seats[n][0] > 0 for n in seats) else next(iter(seats))
    for nm, hip in seats.items():
        top, pan, floor, vs = info[nm]
        vs = vs[P[vs, 1] > floor + .002]
        tris = T[np.all(np.isin(T, vs), 1)]
        # what the seat already touches where it stands (its rails, the tunnel, belts) doesn't count as in the way
        d0, _ = cKDTree(_dense(P, tris)).query(walls, k=1, distance_upper_bound=.04)
        free = walls[np.isinf(d0)]
        free = free[(free[:, 1] > floor + .03) & (np.abs(free[:, 0] - hip[0]) < .28)]  # (not the floor or the sill)
        ahead = cKDTree(free[free[:, 2] > hip[2]])    # what a seat sliding forward can meet: the footwell, the dash
        behind = cKDTree(free[free[:, 2] < hip[2]])   # what a back laid back can meet: the bulkhead, the rear glass
        # 1. forward (the driver only, for his reach)
        if nm == driver and reach > 0:
            want = min(.20, reach)
            for dz in np.arange(want, 0, -.01):
                Q = _dense(P, tris) + (0, 0, dz)
                if _clear(ahead, Q[Q[:, 1] > floor + .03], .012):
                    P[vs, 2] += dz; moved[nm] = float(dz); break
        # 2. recline
        if recline is not None:
            hip2 = hip + (0, 0, moved[nm])
            now = back_now if back_now is not None else back_angle(P, T, hip2)
            if now is not None and recline > now + .5:
                t, _ = _ray(P, T, (hip2[0], top + .06, hip2[2] + .02), (0, 0, -1), 1.5)
                hinge = (top, hip2[2] + .02 - (t if t is not None else .10))
                up = vs[(P[vs, 1] > top - .01) & (P[vs, 2] < hinge[1] + .06) & (P[vs, 2] > hinge[1] - .40)]
                got = 0.0
                for deg in np.arange(recline - now, 0, -1.0):
                    R, _ = _turn(P[up], hinge, np.radians(deg), top)
                    Pt = P.copy(); Pt[up] = R
                    Q = _dense(Pt, tris)
                    if _clear(behind, Q[Q[:, 1] > top + .12], .015):
                        got = float(deg); break
                if got > 0:
                    R, a = _turn(P[up], hinge, np.radians(got), top)
                    P[up] = R
                    c, sn = np.cos(a), np.sin(a); n = N[up].copy()
                    N[up, 1] = n[:, 1] * c + n[:, 2] * sn; N[up, 2] = n[:, 2] * c - n[:, 1] * sn
                print(f"{nm}: back {now:.1f} deg -> {now + got:.1f} (asked {recline:.1f})")
                turned[nm] = got
    m["body"] = (P, N, C, M, U, T)
    # 3. the wheel comes back for the rest of the reach, level (it doesn't drop onto his thighs), on a longer shroud
    sdz = min(wheel_max, max(0.0, reach - moved[driver]))  # (a column much longer than that reads wrong)
    if sdz > .005:
        for i, line in enumerate(parts_lines):
            w = line.split()
            if len(w) >= 6 and w[0] == "piece" and w[1] == "steering_wheel":
                px, py, pz = float(w[4]), float(w[5]), float(w[6])
                w[6] = f"{pz - sdz:.4f}"; parts_lines[i] = " ".join(w) + "\n"
                if "steering_wheel" in m:
                    q = m["steering_wheel"]
                    arr = list(q.ch[0]) if hasattr(q, "ch") else list(q)
                    arr[0] = arr[0].copy(); arr[0][:, 2] -= sdz
                    m["steering_wheel"] = tuple(arr)
                shroud(m, (px, py, pz), sdz)
                break
    return moved, sdz, turned


def liner_up(m, seats, keep=.008):
    """The roof lining over the front seats lifted toward the roof skin above it, leaving `keep` (the outside of the
    car doesn't change): the down-facing lining over the seats (cloth or headliner code) goes up by the smallest gap
    found over both seats, easing in from 5 cm lower so its edges stretch instead of tearing. Returns the lift."""
    P, N, C, M, U, T = m["body"]
    P = P.copy()
    hy = max(h[1] for h in seats.values())
    gaps = []
    for hip in seats.values():
        for dx in (-.12, 0, .12):
            for dz in (-.30, -.15, 0, .10):
                cur = np.array([hip[0] + dx, hip[1] + .30, hip[2] + dz]); hits = []
                for _ in range(3):
                    t, _ = _ray(P, T, tuple(cur), (0, 1, 0), 1.0)
                    if t is None:
                        break
                    hits.append(cur[1] + t); cur = cur + (0, t + .003, 0)
                if len(hits) >= 3 and hits[0] > hy + .40:
                    gaps.append(hits[2] - hits[0] - .006)   # (lining face, its back, the roof skin)
    if not gaps:
        return 0.0
    d = max(0.0, float(np.percentile(gaps, 10)) - keep)
    if d < .003:
        return 0.0
    liner = (np.abs(U[:, 1] + 1) < 1e-3) & np.isin(np.floor(U[:, 0]), (6, 13)) & (N[:, 1] < -.3) & (P[:, 1] > hy + .35)
    w = np.clip((P[:, 1] - (hy + .35)) / .05, 0, 1)
    P[liner, 1] += d * w[liner]
    m["body"] = (P, N, C, M, U, T)
    print(f"  roof lining over the front seats lifted {d*100:.1f} cm toward the roof skin ({int(liner.sum())} points)")
    return d


def sink_seats(m, seats, want):
    """Sink both front seats whole into the floor by up to `want`, as low cars do: the floor under each seat's base
    and the underbody skin below it go down together into a seat well (their edges stretch into its walls). The
    well never reaches lower than the car's lowest point (splitter, diffuser, sills) less half a centimetre.
    Returns how far each seat went down."""
    P, N, C, M, U, T = m["body"]
    P = P.copy()
    lab, k = _comps(P, T)
    lowest = float(P[:, 1].min())
    got = {}
    for nm, hip in seats.items():
        top, pan, floor = seat_levels(P, T, hip)
        pcs = seat_pieces(P, T, lab, k, hip, floor, top, U)
        vs = np.unique(T[np.isin(lab, pcs)])
        base = vs[P[vs, 1] < pan + .02]
        if len(base) == 0:
            got[nm] = 0.0; continue
        lo = P[base].min(0) - (.015, 0, .015); hi = P[base].max(0) + (.015, 0, .015)
        others = np.setdiff1d(np.arange(len(P)), vs)
        inbox = others[(P[others, 0] > lo[0]) & (P[others, 0] < hi[0]) & (P[others, 2] > lo[2]) & (P[others, 2] < hi[2])]
        well = inbox[(P[inbox, 1] > floor - .045) & (P[inbox, 1] < floor + .02)]   # the floor and the skin under it
        if len(well) == 0:
            got[nm] = 0.0; continue
        d = float(max(0.0, min(want, P[well, 1].min() - lowest - .005)))
        if d < .003:
            got[nm] = 0.0
            print(f"{nm}: no room under the seat to sink it (floor {floor:.3f}, car's lowest point {lowest:.3f})"); continue
        P[well, 1] -= d
        P[vs[P[vs, 1] > floor - .005], 1] -= d
        got[nm] = d
        print(f"{nm}: sunk {d*100:.1f} cm into a seat well (asked {want*100:.1f}; floor {floor:.3f}, well bottom "
              f"{P[well, 1].min():.3f}, car's lowest point {lowest:.3f}); {len(well)} floor points")
    m["body"] = (P, N, C, M, U, T)
    return got


def shroud(m, hub, dz):
    """A column shroud from the dash to the moved wheel: dark moulded plastic, marked inside."""
    from kit import cyl
    from looks import tone
    q = Part("shroud")
    a = np.array([hub[0], hub[1] - .02, hub[2] + .02]); b = np.array([hub[0], hub[1] - .02, hub[2] - dz + .045])
    cyl(q, a, b, .040, tone((.07, .07, .075)), 24, r2=.034, bevel=.004)
    Pq, Nq, Cq, Mq, Uq, Tq = q.arrays()
    Uq = Uq.copy(); Uq[:, 0] = 7; Uq[:, 1] = -1   # moulded plastic, inside
    P, N, C, M, U, T = m["body"]
    m["body"] = (np.vstack([P, Pq]), np.vstack([N, Nq]), np.vstack([C, Cq]), np.concatenate([M, Mq]),
                 np.vstack([U, Uq]), np.vstack([T, Tq + len(P)]))


def main(a):
    squash, margin = .30, .006
    def opt(name, conv=float, default=None):
        if name in a:
            i = a.index(name); v = conv(a[i + 1]); del a[i:i + 2]; return v
        return default
    want_drop = opt("--drop", float, 0.0)
    no_drop = "--no-drop" in a
    if no_drop:
        a.remove("--no-drop")
    recline = opt("--recline", float, None)
    reach = opt("--reach", float, 0.0)
    sink = opt("--sink", float, 0.0)
    back_now = opt("--back-now", float, None)
    wheel_max = opt("--wheel-max", float, .18)
    hip_crease = opt("--hip-crease", float, None)
    liner = "--liner-up" in a
    if liner:
        a.remove("--liner-up")
    keep_height = "--angle-only" in a
    if keep_height:
        a.remove("--angle-only")
    keep_cushion = opt("--cushion-keep", float, .5)
    if "--squash" in a:
        i = a.index("--squash"); squash = float(a[i + 1]); del a[i:i + 2]
    src, parts_in, dst, parts_out = a
    m = pack.read(src)
    P, N, C, M, U, T = m["body"]
    lab, k = _comps(P, T)
    seats = front_seats(parts_in)
    drops = {}
    P = P.copy()
    for name, hip in seats.items():
        top, pan, floor = seat_levels(P, T, hip)
        d1 = 0.0 if keep_height or no_drop else max(0.0, pan - floor - margin)
        D = 0.0 if keep_height or no_drop else d1 + squash * (top - pan)
        if not keep_height and want_drop > 0:
            # (the cushion keeps at least half its thickness, or --cushion-keep of it: what that leaves short is printed)
            D = max(D, min(want_drop, d1 + (1.0 - keep_cushion) * (top - pan)))
            if D < want_drop - .005:
                print(f"{name}: room to lower only {D*100:.1f} cm of the {want_drop*100:.1f} asked")
        pcs = seat_pieces(P, T, lab, k, hip, floor, top, U)
        vs = np.unique(T[np.isin(lab, pcs)])
        vs = vs[P[vs, 1] > floor]
        P[vs, 1] = lower(P[vs, 1], floor, pan, top, d1, D)
        drops[name] = D
        print(f"{name}: cushion {top:.3f} pan {pan:.3f} floor {floor:.3f}; {len(pcs)} pieces; "
              f"frame closes {d1*100:.1f} cm, cushion {100*(D-d1):.1f} cm thinner: lowered {D*100:.1f} cm")
    m["body"] = (P, N, C, M, U, T)
    plines = open(parts_in).readlines()
    lowered = {nm: hip - (0, drops[nm], 0) for nm, hip in seats.items()}
    hipdz = {nm: 0.0 for nm in seats}
    moved, sdz, turned = ({nm: 0.0 for nm in seats}, 0.0, {nm: 0.0 for nm in seats})
    if hip_crease is not None:
        # the driver's hip point back where it belongs: this far in front of the crease between cushion and back
        nm = max(seats, key=lambda n: seats[n][0]); hip = lowered[nm]
        top, _, _ = seat_levels(P, T, hip)
        cr = back_face(P, T, np.array([hip[0], top, hip[2]]), [.03])
        if len(cr):
            dz = float(cr[0, 1] + hip_crease - hip[2])
            print(f"{nm}: hip point moved {dz*100:+.1f} cm to sit {hip_crease*100:.0f} cm in front of the crease")
            reach -= dz      # (further back, the wheel is further to reach)
            hipdz[nm] = dz; lowered[nm] = hip + (0, 0, dz)
    if (recline is not None or reach > 0) and not keep_height:
        moved, sdz, turned = fit_seats(m, lowered, plines, recline, reach, back_now, wheel_max)
        print("driver's seat forward %.1f cm, wheel back %.1f cm (reach asked %.1f cm)" % (100 * max(moved.values()), 100 * sdz, 100 * reach))
    if sink > 0 and not keep_height:
        sunk = sink_seats(m, {nm: lowered[nm] + (0, 0, moved[nm]) for nm in seats}, sink)
        for nm in drops:
            drops[nm] += sunk.get(nm, 0.0)
    if liner and not keep_height:
        liner_up(m, {nm: lowered[nm] + (0, 0, moved[nm]) for nm in seats})
    P, N, C, M, U, T = m["body"]
    angles = {}
    for name, hip in seats.items():
        hip = hip - (0, drops[name], -moved[name] - hipdz[name])
        # (given the angle it was measured at, the seat's turn is added to that: the fitted face reads high where
        # a headrest or harness bar stands proud of it)
        angles[name] = back_now + turned[name] if back_now is not None else back_angle(P, T, hip)
        print(f"{name}: seat back leans {angles[name]:.1f} deg from upright" if angles[name] is not None else f"{name}: seat back not found")
    if not keep_height:
        pack.write(dst, {kk: _as_part(kk, v) for kk, v in m.items()})
    lines = []
    for line in plines:
        w = line.split()
        if len(w) >= 5 and w[0] == "seat" and w[1] in drops:
            w[3] = f"{float(w[3]) - drops[w[1]]:.4f}"
            w[4] = f"{float(w[4]) + moved[w[1]] + hipdz[w[1]]:.4f}"
            line = " ".join(w) + "\n"
        if len(w) >= 3 and w[0] == "seat_back":
            continue  # (written again below)
        lines.append(line)
    # seat_back SEAT DEGREES: how far that seat's back leans back from upright, for the seated pose
    for name, ang in angles.items():
        if ang is not None:
            lines.append(f"seat_back {name} {ang:.1f}\n")
    open(parts_out, "w").writelines(lines)
    print("wrote", dst, parts_out)


if __name__ == "__main__":
    main(sys.argv[1:])
