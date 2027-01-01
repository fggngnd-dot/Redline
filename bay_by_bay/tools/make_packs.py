"""Turns vvslov's finished vehicles that have no game pack yet into light packs for Bay by Bay.

    python make_packs.py <hypercar models> <city and airport models> <semi models> <out folder> [--jobs 3] [--only key,key]

Each <key>_lods.glb + <key>.json becomes <out>/<slug>/<slug>.carpack (RLCARPK3: body, glass, mid, wheel0..,
wheel0_far..) and <slug>.txt, which says what it is called, how it stands and where each wheel goes
(src/Fleet.cpp readOwn). The models themselves stay out of git. Needs Python with numpy, scipy, Pillow and bpy.
"""
import argparse
import glob
import json
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "cars", "newset"))
import convert as C  # noqa: E402
from glb import Glb  # noqa: E402

# key: (section, the catalogue vehicle whose engine, gearbox and springs it borrows[, its name, where the file's own isn't it])
HYPER = {k: ("Future", "valdoro-umbra-v12") for k in """cipher coronal cyclas dunestar eidolon estoc facet ixtli meson oboro perihelion
    phosphene prismata rapier sahir shirogane stillwind tezcat velella vortane""".split()}
TRUCK, VAN, SEDAN, SEMI = "garland-g-650-mover-26", "garland-haulmate-work-van", "garland-trailmaster-pursuit", "freightlurker-roadhog-590"
CITY = {
    "airside": ("Airport", SEDAN), "bevtruck": ("CityCrew", TRUCK), "boattrailer": ("Trailers", VAN), "cablevan": ("CityCrew", VAN),
    "cargotrailer": ("Trailers", VAN), "coach": ("Transit", "prairie-coach-metroline-40"), "cordon": ("Emergency", TRUCK),
    "firebreak": ("Emergency", TRUCK), "foodtruck": ("CityCrew", VAN), "gasvan": ("CityCrew", VAN), "horsetrailer": ("Trailers", VAN),
    "hotdogcart": ("Trailers", VAN), "loopline": ("Transit", "prairie-coach-metroline-40"), "overlook": ("Emergency", SEDAN),
    "potable": ("Airport", "kazehara-hikari-16"), "runway": ("Airport", TRUCK), "shamus": ("Emergency", SEDAN),
    "streetcar": ("Transit", "prairie-coach-metroline-40"), "tbtug": ("Airport", TRUCK), "towdolly": ("Trailers", VAN),
    "ulddolly": ("Airport", VAN, "Kessel Carousel 4"), "utiltrailer": ("Trailers", VAN), "warrant": ("Emergency", SEDAN),
    "waypoint": ("Emergency", SEDAN),
}
SEMIS = {k: ("Semis", SEMI) for k in """showline inter54 inter78 bullock65 bullockheavy yardhand wildfire outback slipstream fjellv8
    fjelltorp fjellgp parade39 panorama74 fernzug73 autostrada drayman59 kaido longhaul phare""".split()}
SEMIS |= {k: ("SemiTrailers", SEMI) for k in "streamt fridge lowboy curtain boxframe sidetip carhaul".split()}
# The handed-over sets of Redline-Vehicles/originals the game has no pack of yet (--originals: that folder).
JEEP, PICKUP, CAR, SPORT = "garland-trailmaster-pursuit", "garland-trailmaster-pursuit", "garland-trailmaster-pursuit", "valdoro-umbra-v12"
ARMY = {k: ("Military", TRUCK) for k in """keiler43 redoubt44 rosomakha43 redoubt6 portage62 sabreur88 bobr86 palisade05 haymaker52 ironback85
    volley10 outrider18 drudge drudgesix drudgeshield bastille""".split()}
ARMY |= {k: ("Military", JEEP) for k in "packrat89 packratgun packratsky drudgeii".split()}
MORE = {k: ("Trucks", PICKUP) for k in "bandera banderahd hundred thunder baja r6 yamaneko haul cayuse talus kodiaka1 kodiakb2 gila mawler".split()}
MORE |= {"fjellraid": ("Heavy", TRUCK), "fjelloverland": ("Campers", TRUCK), "interstate89": ("Semis", SEMI), "interstatecoe": ("CityCrew", TRUCK), "hikari": ("CityCrew", TRUCK)}
MORE |= {k: ("OneOffs", CAR) for k in """merganser courier stratoline hellbender wrencrab vanish kawasemi vidda radial balance teardrop tractrice""".split()}
MORE |= {k: ("OneOffs", SPORT) for k in "sipario afterburn strider grebe fieldfare haut auszug sei".split()}
SERVICE = {"articbus": ("Transit", "prairie-coach-metroline-40"), "airshuttle": ("Transit", VAN), "paratransit": ("Transit", VAN), "prisonbus": ("Emergency", TRUCK),
           "rescue": ("Emergency", TRUCK), "cmdpost": ("Emergency", TRUCK), "threewheel": ("CityCrew", VAN)}
SERVICE |= {k: ("CityCrew", TRUCK) for k in "vactruck wrecker rolloff watertruck linepainter".split()}
# On tracks: how fast it goes (m/s).
TRACKED = {"keiler43": 11, "redoubt44": 11, "rosomakha43": 14, "redoubt6": 19, "portage62": 18, "sabreur88": 18, "bastille": 6}
STEER4 = {"bobr86", "palisade05", "ironback85"}  # the first two axles steer
# What the levers move: piece: (the piece it rides on, its control). `aim:x` points at x's pin, `level` hangs.
GUN = {"turret": ("", "swing"), "gun": ("turret", "lift")}
MOVES = {k: GUN for k in "keiler43 redoubt44 rosomakha43 redoubt6 sabreur88 bobr86 packratgun outrider18".split()}
MOVES["portage62"] = {"cupola": ("", "swing"), "gun": ("cupola", "lift")}
MOVES["packratsky"] = {"turret": ("", "swing"), "launcher": ("turret", "lift")}
MOVES["bastille"] = {"turret": ("", "swing"), "gun_L": ("turret", "lift"), "gun_R": ("turret", "lift")}
MOVES["volley10"] = {"turntable": ("", "swing"), "launcher": ("turntable", "lift")}
MOVES["volley10"] |= {"lift_ram_" + s: ("turntable", "aim:lift_rod_" + s) for s in "LR"} | {"lift_rod_" + s: ("launcher", "aim:lift_ram_" + s) for s in "LR"}
MOVES["ironback85"] = {"crane_slew": ("", "swing"), "crane_mast": ("crane_slew", "tilt"), "crane_boom": ("crane_mast", "lift"), "crane_boom_2": ("crane_boom", "reach"),
                       "crane_boom_3": ("crane_boom_2", "reach"), "crane_hook": ("crane_boom_3", "level"), "crane_ram": ("crane_mast", "aim:crane_ram_rod"),
                       "crane_ram_rod": ("crane_boom", "aim:crane_ram")}
WORDS = {"swing": "turret", "lift": "gun up, down", "reach": "boom out, in", "tilt": "mast up, down"}
# Left out: the other three of the container dollies' train (one is enough to park).
DROP = {"ulddolly": ("drawbar_2",)}
WHEEL = re.compile(r"(^|_)wheels?(_|$)")
NOT_WHEEL = re.compile(r"leg_|weapon|steering|jack|mower|castor|hand_?wheel|fifth|gauge|spare")
TOWED = re.compile(r"trailer|hotdogcart|towdolly|streamt|fridge|lowboy|curtain|boxframe|sidetip|carhaul")


def hull_points(P, low=0.32):
    """The outermost points in ~90 directions, kept off the ground: what the physics box is built round."""
    k = np.arange(90) + 0.5
    phi, th = np.arccos(1 - 2 * k / 90), np.pi * (1 + 5 ** 0.5) * k
    D = np.c_[np.cos(th) * np.sin(phi), np.cos(phi), np.sin(th) * np.sin(phi)]
    Q = P.copy()
    Q[:, 1] = np.maximum(Q[:, 1], low)
    lo, hi = Q.min(0), Q.max(0)
    return np.unique(np.round(Q[np.argmax((Q / np.maximum(hi - lo, 1e-3)) @ D.T, axis=0)], 3), axis=0)


# Earlier packs of the Redline-Vehicles set that no catalogue entry uses any more: only the page of words is made.
OLD = {"fraud-f-650-sump-thing-pump-truck": "CityCrew", "fraud-f-750-utility": "CityCrew", "internationale-durastir-chip-dump": "Heavy",
       "internationale-strongbox": "Heavy"}


def old(vehicles, slug, out_root):
    L = [x.split() for x in open(os.path.join(vehicles, slug, slug + ".parts"), encoding="utf8") if x.strip()]
    v = {x[0]: x[1:] for x in L if x[0] != "#"}
    name = re.match(r"# (.*) \(", open(os.path.join(vehicles, slug, slug + ".parts"), encoding="utf8").readline()).group(1)
    ax = [x[1:] for x in L if x[0] == "axle"]
    front, rest = float(ax[0][1]), [float(a[1]) for a in ax[1:]]
    text = ["# an earlier pack, from bay_by_bay/tools/make_packs.py", "name " + name, "group " + OLD[slug], "like " + TRUCK, "pack vehicles/%s/%s.carpack" % (slug, slug),
            "paint " + " ".join(v["paint"]), "mass " + v["mass"][0], "steer 42", "axles %.4g %.4g" % (front, np.mean(rest)), "track " + v["track"][0],
            "tyres %s %s %s" % (v["tyre"][0], v["tyre_rear"][0], v["tyre"][1])]
    for i, a in enumerate(ax):
        for left in (1, 0):
            text.append("wheel %d %.4g %s %s %d %d %d %s" % (i > 0, float(a[2]) * (0.5 if left else -0.5), a[3], a[1], left, (0 if i == 0 else 2) + 1 - left, i == 0, a[3]))
    os.makedirs(os.path.join(out_root, slug), exist_ok=True)
    open(os.path.join(out_root, slug, slug + ".txt"), "w", encoding="utf8", newline="\n").write("\n".join(text) + "\n")
    print(slug, "(its own pack)", name)


def hitches(spec, move, f):
    """Where it is towed from, and where it tows: a trailer's coupler or kingpin, a tractor's fifth wheel."""
    out = []
    r, points = spec.get("redline", {}), spec.get("points") or {}
    near = r.get("points", {})
    if "kingpin" in points:
        x, y, z = points["kingpin"]  # (the semis are drawn nose to +x, z up)
        out.append("takes wheel " + f(*(np.array([y, z, x]) - move)))
    elif r.get("towed") and "tow_front" in near:
        out.append("takes %s " % ("ball" if r.get("hitch") == "ball" else "pin") + f(*(np.array(near["tow_front"]) - move)))
    pieces = spec.get("pieces") or {}
    if isinstance(pieces, dict) and "fifth_wheel" in pieces:
        x, y, z = pieces["fifth_wheel"]["pivot"]
        out.append("pulls wheel " + f(*(np.array([y, 1.22, x]) - move)))
    return out


def moving(key, spec, move, f):
    """Lines for the pieces its levers move, and each lever's reach."""
    out, reach = [], {}
    for name, (parent, how) in MOVES.get(key, {}).items():
        q = spec["pieces"][name]
        x, y, z = q["pivot"]
        at = np.array([y, z, x]) - move
        a = q.get("axis", [0, 1, 0])
        a = {"X": [1, 0, 0], "Y": [0, 1, 0], "Z": [0, 0, 1]}.get(a, a) if isinstance(a, str) else a
        axis, deg, slide = np.array([a[1], a[2], a[0]], float), 0.0, 0.0
        lim = q["limits"]
        if isinstance(lim, dict):
            v = lim["vector"]
            v = np.array([v[1], v[2], v[0]], float)
            slide = float(np.linalg.norm(v))
            axis, lo, hi = v / slide, 0.0, 1.0
        else:
            lo, hi = (-360, 360) if lim == "spin" else lim
            if how == "swing":
                lo, hi = max(lo, -180), min(hi, 180)
            elif how == "lift" and key != "ironback85" and abs(axis[0]) > 0.9 and axis[0] > 0:
                axis, lo, hi = -axis, -hi, -lo  # (up is a turn about -x)
            deg = max(abs(lo), abs(hi), 1e-3)
            lo, hi = lo / deg, hi / deg
        out.append("part %s %s %s %s %s" % (name, parent or "-", how, f(*at), f(*axis, deg, slide)))
        if how in WORDS and how not in reach:
            reach[how] = (lo, hi)
    for how, (lo, hi) in reach.items():
        word = "launcher round" if how == "swing" and key in ("volley10", "packratsky") else {"swing": "crane round", "lift": "boom up, down"}.get(how, WORDS[how]) if key == "ironback85" else WORDS[how]
        out.append("lever %s %.4g %.4g %s" % (how, lo, hi, word if not (how == "lift" and key in ("volley10", "packratsky")) else "launcher up, down"))
    return out


def treads(spec, lod, move, f):
    """One shoe of the track, lying flat with its pin line at the origin, and the line it runs round."""
    P, N, C0, M, U, T = lod["track_L"][0].arrays()
    n = spec["track"]["shoes"]
    pitch = spec["track"]["pitch_m"]
    line = np.array([[q[1], q[0]] for q in spec["track"]["path_xz"]], float)  # (y, z)
    low = line[line[:, 0] < line[:, 0].min() + 0.004]
    flat = (low[:, 1].min() + low[:, 1].max()) / 2
    # Mostly the shoes lie one after the other in the file, all alike. If not: the loose bits it is made of, and of those on the ground the ones that make one shoe.
    each = len(T) // n
    if len(T) == each * n:
        bit = np.repeat(np.arange(n), each)
    else:
        bit = None
    _, same = np.unique(np.round(P, 4), axis=0, return_inverse=True)
    W = same.ravel()[T]
    k = coo_matrix((np.ones(2 * len(W)), (np.r_[W[:, 0], W[:, 1]], np.r_[W[:, 1], W[:, 2]])), shape=(W.max() + 1,) * 2)
    if bit is None:
        bit = connected_components(k, directed=False)[1][W[:, 0]]
    at = np.array([[P[T[bit == b].ravel()][:, j].mean() for j in (1, 2)] for b in range(bit.max() + 1)])
    size = np.array([np.sum(bit == b) for b in range(bit.max() + 1)])
    ground = at[:, 0] < line[:, 0].mean()
    big = np.flatnonzero(ground & (size == size[ground].max()))
    z0 = at[big[np.argmin(np.abs(at[big, 1] - flat))], 1]
    mine = np.flatnonzero(ground & (at[:, 1] > z0 - pitch * 0.5) & (at[:, 1] <= z0 + pitch * 0.5))
    t = T[np.isin(bit, mine)]
    if np.ptp(P[t.ravel()][:, 2]) > 3 * pitch:
        raise ValueError("the shoe is not in one place")
    used, t = np.unique(t.ravel(), return_inverse=True)
    middle = np.array([(P[:, 0].min() + P[:, 0].max()) / 2, line[:, 0].min(), z0])
    mesh = (P[used] - middle, N[used], C0[used], M[used], U[used], t.reshape(-1, 3))
    return mesh, ["treads %d %.4g" % (n, middle[0])] + ["tread " + f(y - move[1], z - move[2]) for y, z in line]


def source(folder, key):
    """Where a vehicle's files are, without their ending (several folders: split by ;)."""
    for folder in folder.split(";"):
        for at in [os.path.join(folder, key), os.path.join(folder, key, key)] + [x[:-9] for p in ("", key) for x in glob.glob(os.path.join(glob.escape(folder), "*", "*", p, key + "_lods.glb"))]:
            if os.path.exists(at + "_lods.glb"):
                return at
    raise FileNotFoundError(key)


def one(job):
    folder, key, out_root, (group, like, *name) = job
    at = source(folder, key)
    spec = json.load(open(at + ".json", encoding="utf8"))
    name = name[0] if name else re.sub(r" \(\d{4}\)$", "", spec["name"])
    make = spec.get("make")
    slug = re.sub(r"[^a-z0-9]+", "-", name.lower()).strip("-")
    g = Glb(at + "_lods.glb")
    C.DROP = set(DROP.get(key, ()))
    C.ARCHES[:] = []
    bare = [re.sub(r"_LOD\d$", "", n.get("name", "")) for n in g.j["nodes"]]
    tracked = key in TRACKED
    wheels = sorted({n for n in bare if (WHEEL.search(n) or tracked and re.match(r"sprocket|idler|return_", n)) and not NOT_WHEEL.search(n)})
    moves = MOVES.get(key, {})
    rolls = tracked and "track" in spec
    lod = {k: C.collect(g, set(wheels) | set(moves) | ({"track_L", "track_R"} if rolls else set()), strip="_LOD%d" % k, only="_LOD%d" % k) for k in (1, 2)}
    wheels = [w for w in wheels if w in lod[1] and lod[1][w][0].P]
    spots, kinds = [], {}
    for w in wheels:
        P = np.concatenate(lod[1][w][0].P)
        lo, hi = P.min(0), P.max(0)
        mid = (lo + hi) / 2
        kind = re.sub(r"(_?[LR])$", "", re.sub(r"(?<!_bogie)_?\d+", "", w))
        if tracked:
            kind += " %.2f %.2f" % (hi[1] - lo[1], hi[0] - lo[0])
        spots.append({"name": w, "at": mid, "r": float((hi[1] - lo[1] + hi[2] - lo[2]) / 4), "width": float(hi[0] - lo[0]), "kind": kind, "left": mid[0] >= -0.02})
    for s in sorted(spots, key=lambda s: not s["left"]):
        kinds.setdefault(s["kind"], s)
    body = [p for p in lod[1] if p not in wheels and p not in moves and not (rolls and p in ("track_L", "track_R"))]
    solid = C.join(*[lod[1][p][0] for p in body])
    glass = C.join(*[lod[1][p][1] for p in body])
    mid = C.opaque(C.join(*[m for p, (a, b) in lod[2].items() if p not in wheels and p not in moves for m in (a, b)]))
    P2 = mid.arrays()[0]
    own = P2
    for p in moves:
        if p in lod[2] and lod[2][p][0].P:
            q = lod[2][p][0].arrays()[0]
            P2 = np.concatenate([P2, q])
            if moves[p][1] == "swing":
                own = np.concatenate([own, q])  # (solid: the hull and the turret, not the gun)
    # Standing on the ground, its middle at the middle.
    ground = float(P2[:, 1].min()) if tracked or key == "vidda" else min(s["at"][1] - s["r"] for s in spots)
    move = np.array([0.0, ground, (P2[:, 2].min() + P2[:, 2].max()) / 2])
    for s in spots:
        s["at"] = s["at"] - move
    meshes = [("body", solid.shifted(move).arrays())]
    if glass.P:
        meshes.append(("glass", glass.shifted(move).arrays()))
    meshes.append(("mid", mid.shifted(move).arrays()))
    meshes = C.mark_inside(meshes)
    order = list(kinds)
    for i, k in enumerate(order):
        w = kinds[k]
        for level, tail in ((1, ""), (2, "_far")):
            m = lod[level].get(w["name"], lod[1][w["name"]])[0]
            meshes.append(("wheel%d%s" % (i, tail), m.shifted(w["at"] + move).arrays()))
    for p in moves:
        for level in (1, 2):
            if p in lod[level] and (lod[level][p][0].P or lod[level][p][1].P):
                meshes.append(("lp%d:%s" % (level, p), C.opaque(C.join(*lod[level][p])).shifted(move).arrays()))
    more = moving(key, spec, move, lambda *v: " ".join("%.4g" % float(x) for x in v))
    if rolls:
        mesh, lines = treads(spec, lod[1], move, lambda *v: " ".join("%.5g" % float(x) for x in v))
        meshes.append(("shoe", mesh))
        more += lines
    P = P2 - move
    half = np.abs(P).max(0)
    z = np.array([s["at"][2] for s in spots])
    towed = bool(TOWED.search(key))
    rail = key in ("loopline", "streetcar")
    front = float(z.max())
    rest = z[z < front - 0.6]
    lifted = [s["at"][2] for s in spots if s["at"][1] - s["r"] > 0.04]  # (a lift axle up off the road carries nothing)
    rest = [v for v in rest if not any(abs(v - q) < 0.1 for q in lifted)]
    rear = float(np.mean(rest)) if len(rest) else front
    main = max(spots, key=lambda s: s["r"])
    steer = {"Future": 34, "Semis": 46, "Transit": 48}.get(group, 42)
    if towed:
        # Nothing tows it: it rolls on its own wheels, and where the hitch would hold it up it is steered.
        rear = float(np.mean(z))
        front = float(max(rear + 1.0, min(P[:, 2].max() - 0.5, rear + 9.0)))
        steer = 46
    if rail:
        front, rear = front - 0.9, max(float(z.min()) + 0.9, front - 9.5)
    if key in STEER4:
        z2 = (z.max() + z.min()) / 2
        front, rear = float(z[z > z2].mean()), float(z[z < z2].mean())
    if tracked:
        road = [s for s in spots if s["kind"].startswith("wheel")]
        ends = np.array([s["at"][2] for s in road])
        front, rear = float(ends.max()), float(ends.min())
        if key == "bastille":  # (so long that it could not slew round on its ends)
            front, rear = (front + rear) / 2 + 3.6, (front + rear) / 2 - 3.6
        for s in road:
            s["r0"] = s["at"][1]
    if key == "vidda":  # (on skis in front)
        front = rear + 2.9
    track = float(max(0.9, 2 * max(abs(s["at"][0]) for s in spots))) if not rail else 2.2
    back = [s for s in spots if abs(s["at"][2] - rear) < 1.6] or spots
    fr = [s for s in spots if abs(s["at"][2] - front) < 0.6] or [main]
    r = spec.get("redline", {})
    mass = float(r.get("mass_kg") or {"Future": 1450, "Semis": 8600, "SemiTrailers": 6800}.get(group, 2000))
    paint = C.paint_colour(g) or [0.8, 0.8, 0.8]
    f = lambda *v: " ".join("%.4g" % float(x) for x in v)  # noqa: E731
    text = ["# %s, from bay_by_bay/tools/make_packs.py" % key, "name " + name, "group " + group, "like " + like, "paint " + f(*paint),
            "mass " + f(mass), "steer " + f(steer), "axles " + f(front, rear), "track " + f(track),
            "tyres " + (f(road[0]["r0"], road[0]["r0"], 0.4) if tracked else f(fr[0]["r"], back[0]["r"], min(0.4, back[0]["width"])))]
    if tracked:
        text.append("tracked %g" % TRACKED[key])
    text += more
    if towed:
        text.append("towed")
    text += hitches(spec, move, f)
    for s in spots:
        steers = not towed and not rail and not tracked and s["at"][2] > (front + rear) / 2 if key in STEER4 else not towed and not rail and not tracked and s["at"][2] > front - 0.6
        corner = (0 if s["left"] else 1) if s["at"][2] > (front + rear) / 2 and not towed else (2 if s["left"] else 3)
        text.append("wheel %d %s %d %d %d %.4g" % (order.index(s["kind"]), f(*s["at"]), s["left"], corner, steers, s["r"]))
    text += ["hull " + f(*q) for q in hull_points(own - move, 0.5 if tracked else 0.32)]
    out = os.path.join(out_root, slug)
    os.makedirs(out, exist_ok=True)
    C.write_pack(os.path.join(out, slug + ".carpack"), meshes)
    open(os.path.join(out, slug + ".txt"), "w", encoding="utf8", newline="\n").write("\n".join(text) + "\n")
    return "%-34s %-13s %.2f x %.2f x %.2f axles %.2f %.2f track %.2f r %.3f %d wheels %d kinds, %dk/%dk triangles, %.1f MB, lift %.3f" % (
        slug, group, half[0] * 2, half[1], half[2] * 2, front, rear, track, back[0]["r"], len(spots), len(order), solid.triangles() // 1000, mid.triangles() // 1000,
        os.path.getsize(os.path.join(out, slug + ".carpack")) / 1e6, ground)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("hyper"); ap.add_argument("city"); ap.add_argument("semis"); ap.add_argument("out")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--vehicles", default="", help="the game's assets/vehicles, for the earlier packs")
    ap.add_argument("--originals", default="", help="Redline-Vehicles/originals, for the military and the other handed-over sets")
    ap.add_argument("--service", default="", help="Redline-Vehicles/models/city-service")
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    for slug in OLD if a.vehicles else ():
        old(a.vehicles, slug, a.out)
    only = set(filter(None, a.only.split(",")))
    jobs = [(d, k, a.out, v) for d, t in ((a.hyper, HYPER), (a.city, CITY), (a.semis, SEMIS), (a.originals, ARMY | MORE), (a.service, SERVICE)) if d for k, v in t.items() if not only or k in only]
    bad = 0
    with ProcessPoolExecutor(a.jobs) as pool:
        for job, done in [(j, pool.submit(one, j)) for j in jobs]:
            try:
                print(done.result(), flush=True)
            except Exception as e:  # noqa: BLE001 (say which, go on with the rest)
                bad += 1
                print("FAILED", job[1], repr(e), flush=True)
    sys.exit(bad > 0)
