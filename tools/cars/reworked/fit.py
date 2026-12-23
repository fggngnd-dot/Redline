"""Measures an imported vehicle for the game's catalogue: its outline, axles, seats and hinges.

    python tools/cars/reworked/fit.py       rewrites game/src/ReworkedCars.inc from fits/*.json

The crash structure, the physics hull and the drivers are placed from these numbers, so they are read
off the model itself. A "redline" block in the vehicle's .json wins over anything measured here.
"""
import glob
import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "../../.."))
GLASS, PAINT = 13, 11


def turn(axis, degrees):
    from kit import rot
    return np.asarray(rot(np.asarray(axis, float), degrees))


def hinge(name, part, pivot, axis, degrees):
    """The hinge with its sense set so the piece opens outward (doors) or upward (lids)."""
    P = part.arrays()[0]
    axis = np.asarray(axis, float)
    moved = ((P - pivot) @ turn(axis, degrees).T + pivot - P).mean(0)
    opens = moved[0] if name.startswith("door") else moved[1]
    if name == "trunk" and P[:, 1].mean() > pivot[1] + 0.1:
        opens = -moved[2]  # a tailgate, hinged along its foot: it drops back
    elif name == "trunk" and abs(axis[1]) > 0.5:
        opens = -moved[2]  # a back door on a side hinge: it swings out behind
    return dict(pivot=[round(float(v), 4) for v in pivot], axis=[float(v) for v in (axis if opens >= 0 else -axis)], openDegrees=float(degrees))


def measure(key, info, pieces, near, shift):
    r = info.get("redline", {})
    at = {n: o + shift for n, (o, _) in pieces.items()}
    fixed = [p for k, p in near.items() if not k.startswith(("wheel_", "brake_", "glass", "boom_"))]
    P = np.concatenate([p.arrays()[0] for p in fixed]); M = np.concatenate([p.arrays()[3] for p in fixed])
    G = np.concatenate([p.arrays()[0] for k, p in near.items() if k.startswith("glass")])
    GN = np.concatenate([p.arrays()[1] for k, p in near.items() if k.startswith("glass")])
    L = float(P[:, 2].max() - P[:, 2].min()); H = float(P[M == PAINT][:, 1].max())
    fz, rz = float(at["wheel_FL"][2]), float(at["wheel_RL"][2])
    spread = abs(rz - float(at["wheel_R2L"][2])) if "wheel_R2L" in at else 0.0
    rz -= spread / 2  # (a tractor's two drive axles are one to the physics, in the middle of them)
    front = lambda z: L / 2 - z  # distance back from the nose
    def top(z):
        for reach in (.06, .12, .25, .5, 1.0):  # (a long flat panel has few points along its middle)
            Q = P[(np.abs(P[:, 2] - z) < reach) & (np.abs(P[:, 0]) < .30)]
            if len(Q):
                return float(Q[:, 1].max())
        return H
    low = lambda z0, z1: float(P[(P[:, 2] > z0) & (P[:, 2] < z1)][:, 1].min())
    W = r["size"][1] if "size" in r else 2 * float(np.percentile(np.abs(P[(M == PAINT) & (P[:, 1] < .7 * H)][:, 0]), 99.9))  # (without the mirrors)
    if "size" in r and W < abs(float(at["wheel_FL"][0])) * 2 + float((r.get("tyre") or r["tyre_front"])["width"]):  # (its sheet gives the width of the cabin, not of the fenders)
        W = 2 * float(np.percentile(np.abs(P[(M == PAINT) & (P[:, 1] < .55 * H)][:, 0]), 99.9))
    if "size_mm" in info:  # (the custom cars' own size counts their mirrors)
        W = min(W, 2 * float(np.percentile(np.abs(P[(M == PAINT) & (P[:, 1] < .55 * H)][:, 0]), 99.9)))
    if any(k.startswith("gear_") for k in near):  # (a plow's blade is wider than its truck)
        Q = np.concatenate([p.arrays()[0] for k, p in near.items() if not k.startswith(("wheel_", "brake_", "glass", "boom_", "gear_"))])
        QM = np.concatenate([p.arrays()[3] for k, p in near.items() if not k.startswith(("wheel_", "brake_", "glass", "boom_", "gear_"))])
        W = min(W, 2 * float(np.percentile(np.abs(Q[QM == PAINT][:, 0]), 99.9)))
    # The windscreen and back window on the centre line, by which way they face; side glass for the belt line.
    mid = (np.abs(G[:, 0]) < .25) & (G[:, 1] > .5 * H)
    screen, back = G[mid & (GN[:, 2] > .25)], G[mid & (GN[:, 2] < -.12) & (G[:, 2] < 0)]
    if len(screen):  # (the inner face of the back window looks forward too: only the pane that starts at the front)
        z = -np.sort(-screen[:, 2]); gap = np.flatnonzero(z[:-1] - z[1:] > .35)
        screen = screen[screen[:, 2] >= (z[gap[0]] if len(gap) else z[-1])]
    side = [p.arrays()[0] for k, p in near.items() if k.startswith(("glass_door_front", "glass_gear_door_front"))]
    side = np.concatenate(side) if side else G[(np.abs(G[:, 0]) > .4 * W) & (G[:, 2] > at["steering_wheel"][2] - 1) & (G[:, 2] < at["steering_wheel"][2])]  # (a bus driver has no door)
    if not len(side):  # an open car without side windows: the top of its door
        door = near["door_front_left"].arrays()[0]
        side = door[door[:, 1] > door[:, 1].max() - .03]
    ws, rf = float(screen[:, 2].max()), float(screen[:, 2].min())
    if len(back) > 20:
        rb, bb = float(back[:, 2].max()), float(back[:, 2].min())
    else:
        rb, bb = float(side[:, 2].min()), float(side[:, 2].min()) - .35
    belt = float(np.percentile(side[:, 1], 1))
    roof = P[(M == PAINT) & (P[:, 1] > H - .10)]
    hinges = {}
    for n, to, axis, deg in (("door_front_L", "door_front", (0, 1, 0), 62), ("door_L", "door_front", (0, 1, 0), 62), ("door_rear_L", "door_rear", (0, 1, 0), 62),
                             ("hood", "hood", (1, 0, 0), 55), ("trunk", "trunk", (1, 0, 0), 65), ("engine_lid", "trunk", (1, 0, 0), 62)):
        if n in at and (to + "_left" if to.startswith("door") else to) in near:  # (a door that slides: gear.py)
            j = info.get("pieces", {}).get(n, {}).get("limits")
            deg = max(abs(v) for v in j) if isinstance(j, list) else deg
            m = r.get("moving", {}).get(n)
            if m and "open" in m:
                axis, deg = m["axis"], m["open"]
            hinges[to] = hinge(to, near[to + "_left" if to.startswith("door") else to], at[n], axis, deg)
    for n, to in (("axle_rear", "part_axle_solid"), ("axle_front", "part_axle_solid_front")):
        if n in at:
            hinges[to] = dict(pivot=[round(float(v), 4) for v in at[n]], axis=[0.0, 0.0, 1.0], openDegrees=0.0)
    for n, to in (("bed_tilt", "part_bed_tilt"), ("bed_slide", "part_bed_slide"), ("ram_tilt_L_barrel", "part_bed_ram"), ("ram_tilt_L_rod", "part_bed_rod")):
        if n in at:  # a rollback's bed
            m = r["moving"][n]
            hinges[to] = dict(pivot=[round(float(v), 4) for v in at[n]], axis=[float(v) for v in m.get("axis", (1, 0, 0))], openDegrees=float(m.get("open", 0)), slide=float(m.get("slide", 0)))
    tilt = np.radians(info.get("column_tilt_deg", 24))
    column = np.asarray(r.get("moving", {}).get("steering_wheel", {}).get("axis", (0.0, np.sin(tilt), -np.cos(tilt))), float)
    column *= -np.sign(column[2]) / np.linalg.norm(column)  # pointing at the driver
    hinges["steering"] = dict(pivot=[float(v) for v in at["steering_wheel"]], axis=[float(v) for v in column], openDegrees=170.0)
    wheel = near["wheel_front"].arrays()[0]; rear = near["wheel_rear"].arrays()[0]
    radius = lambda Q: float(np.hypot(Q[:, 1], Q[:, 2]).max())
    tread = lambda Q: float(np.ptp(Q[np.hypot(Q[:, 1], Q[:, 2]) > .9 * radius(Q)][:, 0]))
    sw = at["steering_wheel"]
    f = dict(key=key, length=L, width=W, roofHeight=H, frontOverhang=front(fz), wheelbase=fz - rz, wheelRadius=radius(wheel), rearWheelRadius=radius(rear),
             tyreWidth=tread(wheel), rearTyreWidth=tread(rear) if tread(rear) < 1.6 * tread(wheel) else 0.0,  # (0: a truck's twin tyres)
             frontTrack=2 * abs(float(at["wheel_FL"][0])), rearTrack=2 * abs(float(at["wheel_RL"][0])),
             clearance=max(.08, low(rz + .5, fz - .5)), bumperFront=low(L / 2 - .12, L / 2), bumperRear=low(-L / 2, -L / 2 + .12),
             beltFront=belt, beltRear=belt + .02, noseHeight=top(L / 2 - .12), cowlHeight=top(ws), deckHeight=top(max(bb - .08, -L / 2 + .15)), tailHeight=max(top(-L / 2 + .12), .5 * top(max(bb - .08, -L / 2 + .15))),
             windshieldBase=front(ws), roofFront=front(rf), roofBack=front(min(rb, rf - .3)), backlightBase=front(min(bb, rb - .05)),
             tumblehome=float(min(.95, 2 * np.percentile(np.abs(roof[:, 0]), 99) / W)), twoDoors="door_rear" not in hinges,
             driverHips=[float(v) for v in (r["seats"]["seat_driver"] + shift if "seats" in r else sw - (0, .36, .45))], hinges=hinges)
    f.update({k: r[j] for k, j in (("suspensionTravel", "suspension_travel"), ("maxSteerDegrees", "steer_lock"), ("mass", "mass_kg")) if j in r})
    if spread:
        f.update(tandemSpread=spread, noseHeight=top(L / 2 - .5), cowlHeight=min(f["cowlHeight"], f["beltFront"] + .1))  # (a heavy truck: past the bumper, under the sun visor)
    if "fifth_wheel_kingpin" in r.get("points", {}):  # a tractor
        king = np.asarray(r["points"]["fifth_wheel_kingpin"], float) + shift
        cab = float(P[(M == PAINT) & (P[:, 1] > .85 * H)][:, 2].min())  # (the sleeper's back wall; the frame behind it is bare)
        f.update(fifthWheelZ=float(king[2]), couplingHeight=float(king[1]), roofBack=front(cab + .06), backlightBase=front(cab),
                 beltRear=f["beltFront"], deckHeight=float(king[1]) - .15, tailHeight=float(king[1]) - .15)
    if "part_bed_slide" in hinges:  # a rollback: flat from the headboard to the tail
        f["deckHeight"] = f["tailHeight"] = hinges["part_bed_slide"]["pivot"][1]
    if "seat_rear_L" in r.get("seats", {}):
        f["rearSeatZ"] = r["seats"]["seat_rear_L"][2] + float(shift[2])
    if "engine" in r.get("points", {}) and "engine_lid" not in at:  # (behind the axle: nothing in the nose)
        f["engineZ"] = max(0.0, r["points"]["engine"][2] + float(shift[2]))  # (0: not in front)
    tips = sorted(k for k in r.get("points", {}) if k.startswith("exhaust_tip"))  # (where the smoke comes out)
    f["tailpipes"] = [[round(float(v), 4) for v in np.asarray(r["points"][k], float) + shift] for k in tips]
    paint = [m["colour"] for _, pr in pieces.values() for _, _, _, m in pr if m["name"] == "paint"]
    if paint:
        c = np.clip(np.asarray(paint[0], float), 0, 1)
        f["paint"] = [round(float(v), 3) for v in np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)]
    if "boom_1" in at:  # a line truck: the boom's hinges as it stands stowed
        m = r["moving"]; p = lambda n: [round(float(v), 4) for v in at[n]]
        f["boom"] = dict(turret=p("turret"), lower=p("boom_1"), upper=p("boom_2"), bucket=p("bucket"), floor=[round(float(v), 4) for v in np.asarray(r["points"]["bucket_floor"], float) + shift],
                         barrel=p("ram_lower_barrel"), rod=p("ram_lower_rod"), foldRams=round(m["ram_upper_A"]["slide"] / float(np.radians(m["boom_2"]["open"])), 4),
                         legAxis=[float(v) for v in m["outrigger_FL"]["axis"]], legSlide=m["outrigger_FL"]["slide"])
    return {k: round(v, 4) if isinstance(v, float) else v for k, v in f.items()}


def measure_trailer(key, info, pieces, near, shift):
    """A semi-trailer: where it couples, its tandem, and how its legs, crank and axles move."""
    r = info["redline"]
    at = {n: o + shift for n, (o, _) in pieces.items()}
    P = np.concatenate([p.arrays()[0] for k, p in near.items() if not k.startswith("wheel_")])
    wheel = near["wheel_front"].arrays()[0]
    a, b = float(at["wheel_RL"][2]), float(at["wheel_R2L"][2])
    king = np.asarray(r["points"]["kingpin"], float) + shift
    m = r["moving"]
    v = lambda q: [round(float(x), 4) for x in q]
    legs = m["landing_leg_L"]
    hinges = {"part_landing_legs": dict(pivot=v(at["landing_leg_L"]), axis=v(legs["axis"]), openDegrees=0.0, slide=float(legs["slide"])),
              "part_landing_crank": dict(pivot=v(at["landing_crank"]), axis=v(m["landing_crank"]["axis"]), openDegrees=360.0 * 14)}
    for n, to, z in (("suspension_1", "part_axle_front", a), ("suspension_2", "part_axle_rear", b)):
        # (Turning about +X lifts what trails behind the pivot. slide: how far behind it the axle is.)
        hinges[to] = dict(pivot=v(at[n]), axis=[1.0, 0.0, 0.0], openDegrees=0.0, slide=round(float(at[n][2]) - z, 4))
    f = dict(key=key, trailer=True, length=float(np.ptp(P[:, 2])), width=float(2 * np.abs(P[:, 0]).max()), roofHeight=float(P[:, 1].max()), frontOverhang=float(P[:, 2].max() - king[2]),
             wheelbase=a - b, wheelRadius=float(at["wheel_RL"][1]), tyreWidth=float(r["tyre"]["width"]), rimRadius=float(r["tyre"]["rim_radius"]), track=2 * abs(float(at["wheel_RL"][0])),
             axleCenter=(a + b) / 2, kingpin=float(king[2]), couplingHeight=float(king[1]) + 0.02,  # (its floor is 2 cm under the plate it rests on)
             landingShoe=v([abs(at["landing_leg_L"][0]), at["landing_leg_L"][1], at["landing_leg_L"][2]]), emptyMass=float(r["mass_kg"]), suspensionTravel=float(r["suspension_travel"]), hinges=hinges)
    return {k: round(x, 4) if isinstance(x, float) else x for k, x in f.items()}


def fl(v):
    s = ("%.4f" % float(v)).rstrip("0")
    return s + ("0f" if s.endswith(".") else "f")


def v3(v):
    return "{" + ", ".join(fl(x) for x in v) + "}"


SIZES = ("length", "width", "roofHeight", "frontOverhang", "wheelbase", "wheelRadius", "rearWheelRadius", "tyreWidth", "rearTyreWidth", "frontTrack", "rearTrack", "clearance", "bumperFront", "bumperRear",
         "beltFront", "beltRear", "noseHeight", "cowlHeight", "deckHeight", "tailHeight", "windshieldBase", "roofFront", "roofBack", "backlightBase", "tumblehome")


def write_catalogue():
    out = ["// Written by tools/cars/reworked/fit.py from fits/*.json: change those, not this.\n"]
    for path in sorted(glob.glob(os.path.join(HERE, "fits", "*.json"))):
        f = json.load(open(path)); slug = os.path.basename(path)[:-5]
        hinges = "    d.hinges = {%s};\n" % ", ".join('{"%s", %s, %s, %s, %s}' % (k, v3(h["pivot"]), v3(h["axis"]), fl(h["openDegrees"]), fl(h.get("slide", 0))) for k, h in f["hinges"].items())
        if f.get("trailer"):
            out.append('if (d.slug == "%s") { // %s\n    d.reworked = true; d.duals = false; // (each wheel is modelled with both its tyres)\n' % (slug, f["key"]))
            out.append("    " + " ".join("d.%s = %s;" % (k, fl(f[k])) for k in ("length", "width", "frontOverhang", "wheelbase", "wheelRadius", "tyreWidth", "rimRadius")) + "\n")
            out.append("    d.frontTrack = d.rearTrack = %s; d.fifthWheelZ = %s; d.couplingHeight = %s; d.landingShoe = %s;\n" % (fl(f["track"]), fl(f["kingpin"]), fl(f["couplingHeight"]), v3(f["landingShoe"])))
            out.append("    d.physics.centerOfMassForward += d.physics.axleCenter - %s; d.physics.axleCenter = %s; // the load stays where it was\n" % (fl(f["axleCenter"]), fl(f["axleCenter"])))
            out.append("    d.physics.mass = %s + d.cargoMass; d.physics.suspensionTravel = %s;\n" % (fl(f["emptyMass"]), fl(f["suspensionTravel"])))
            out += [hinges, "}\n"]
            continue
        out.append('if (d.slug == "%s") { // %s\n    d.reworked = true; d.twoDoors = %s;\n' % (slug, f["key"], str(f["twoDoors"]).lower()))
        for i in range(0, len(SIZES), 6):
            out.append("    " + " ".join("d.%s = %s;" % (k, fl(f[k])) for k in SIZES[i:i + 6]) + "\n")
        out.append("    d.driverHips = %s; d.hasRearSeat = %s; d.rearSeatZ = %s;\n" % (v3(f["driverHips"]), str("rearSeatZ" in f).lower(), fl(f.get("rearSeatZ", 0))))
        out.append("    d.tailpipes = {%s};\n" % ", ".join("glm::vec3" + v3(p).replace("{", "(").replace("}", ")") for p in f["tailpipes"]))
        out.append(hinges)
        if "tandemSpread" in f:
            out.append("    d.tandemSpread = %s;\n" % fl(f["tandemSpread"]))
        if "fifthWheelZ" in f:
            out.append("    d.duals = false; d.fifthWheelZ = %s; d.couplingHeight = %s; // (each drive wheel is modelled with both its tyres)\n" % tuple(fl(f[k]) for k in ("fifthWheelZ", "couplingHeight")))
        if "boom" in f:
            b = f["boom"]
            out.append("    d.boom = {true, %s, %s, %s};\n" % (", ".join(v3(b[k]) for k in ("turret", "lower", "upper", "bucket", "floor", "barrel", "rod")), fl(b["foldRams"]) + ", " + v3(b["legAxis"]), fl(b["legSlide"])))
        if "paint" in f:
            out.append("    if (d.paints.size() == 1) d.paints = {%s}; // (a livery's own colour; the rest are sold in several)\n" % v3(f["paint"]))
        if f.get("engineZ"):
            out.append("    d.engineZ = %s;\n" % fl(f["engineZ"]))
        out += ["    d.physics.%s = %s;\n" % (k, fl(f[k])) for k in ("suspensionTravel", "maxSteerDegrees", "mass") if k in f]
        out.append("}\n")
    open(os.path.join(REPO, "game/src/ReworkedCars.inc"), "w").write("".join(out))


if __name__ == "__main__":
    write_catalogue()
