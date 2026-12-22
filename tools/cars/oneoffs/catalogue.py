"""Writes game/src/OneOffCars.inc: every one-off's measurements (from its spec), hinges (from its built
measurements file) and driving numbers (below) as the game's catalogue entries.

    python catalogue.py --built DIR        DIR: where build.py --pack put <slug>/<slug>.json
"""
import argparse, json, os
import build
from car import *

# Driving. kg; Nm; red line, change up and down (rpm); final drive; gears; drive; sound; cylinders; centre of mass
# height and forward of the middle (m); springs front and rear (Hz); brake Nm a wheel; drag; frontal area; grip front, rear.
# Set from the real cars each one follows (SOURCES.md): their weight, power, gearing and top speed.
D = {
    "widowmaker":        (1270, 392, 7200, 6700, 3600, 3.55, (2.92, 1.77, 1.29, 1.00), "RearWheel", "V8", 12, .44, -.02, 1.55, 1.65, 2100, .36, 1.75, .92, .90, "Coupe"),
    "lakefront-special": (2380, 550, 4800, 4400, 1700, 3.36, (3.97, 2.55, 1.55, 1.00), "RearWheel", "V8", 8, .58, .10, 1.05, 1.10, 2500, .48, 2.55, .82, .82, "Sedan"),
    "ward-boss":         (2090, 480, 4500, 4100, 1600, 3.55, (3.82, 2.63, 1.45, 1.00), "RearWheel", "V8", 8, .62, .10, 1.05, 1.10, 2400, .50, 2.65, .80, .80, "Sedan"),
    "gilt-coast":        (2290, 583, 4800, 4400, 1700, 2.94, (3.97, 2.55, 1.55, 1.00), "RearWheel", "V8", 8, .55, .10, 1.05, 1.10, 2500, .50, 2.45, .82, .82, "Coupe"),
    "magnificent":       (2250, 447, 4500, 4100, 1600, 3.54, (3.82, 2.63, 1.45, 1.00), "RearWheel", "V8", 8, .58, .10, 1.05, 1.10, 2400, .52, 2.50, .80, .80, "Sedan"),
    "night-mayor":       (2420, 650, 5200, 4800, 1900, 2.94, (2.48, 1.48, 1.00), "RearWheel", "V8", 8, .58, .12, 1.30, 1.35, 2900, .47, 2.40, .90, .90, "Sedan"),
    "hustle-street":     (1470, 690, 6500, 6100, 3000, 4.10, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .52, .06, 1.35, 1.35, 2300, .46, 2.10, .88, 1.05, "Muscle"),
    "lincoln-ghost":     (2520, 626, 4800, 4400, 1700, 2.80, (2.46, 1.46, 1.00), "RearWheel", "V8", 8, .55, .12, 1.10, 1.15, 2700, .46, 2.45, .84, .84, "Sedan"),
    "fireball":          (1860, 664, 6000, 5600, 2500, 3.23, (2.45, 1.45, 1.00), "RearWheel", "V8", 8, .52, .14, 1.45, 1.45, 2700, .29, 2.10, .92, .94, "Muscle"),
    "ironside":          (1920, 470, 5000, 4600, 1900, 3.08, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .55, .10, 1.45, 1.45, 2700, .44, 2.20, .92, .92, "Sedan"),
    "tangle-taxi":       (1780, 339, 4600, 4200, 1700, 3.31, (2.52, 1.52, 1.00), "RearWheel", "Inline6", 6, .62, .08, 1.20, 1.25, 2300, .48, 2.45, .82, .82, "Sedan"),
    "marcade-flyer":     (1010, 294, 7800, 7300, 4000, 4.00, (3.00, 2.02, 1.52, 1.23, 1.00), "RearWheel", "V8", 12, .40, -.04, 1.75, 1.85, 1900, .37, 1.55, .98, .97, "Coupe"),
    "south-shoar":       (1430, 640, 7500, 7000, 3500, 3.70, (3.29, 1.98, 1.38, 1.00, .78), "RearWheel", "Inline6", 6, .49, .08, 1.70, 1.70, 2700, .39, 1.95, 1.00, 1.02, "Sedan"),
    "corner-kid":        (1090, 210, 8200, 7700, 4500, 4.40, (3.23, 2.11, 1.46, 1.11, .85), "FrontWheel", "Inline4", 4, .46, .26, 1.90, 2.00, 2100, .34, 1.85, 1.02, 1.00, "Hatchback"),
    "last-run":          (1180, 175, 6500, 6000, 2700, 3.82, (3.58, 2.02, 1.35, .98, .69), "FrontWheel", "Inline4", 4, .51, .24, 1.45, 1.50, 2000, .33, 2.05, .94, .94, "Sedan"),
    "northern-ghost":    (1400, 149, 13000, 12600, 100, 10.95, (1.00,), "FrontWheel", "Electric", 4, .42, .12, 1.45, 1.45, 2000, .19, 1.80, .90, .90, "Coupe"),
    "millennial":        (1620, 290, 12000, 11600, 100, 9.20, (1.00,), "RearWheel", "Electric", 4, .45, .04, 1.60, 1.65, 2500, .26, 2.15, 1.00, 1.00, "Hatchback"),
    "pemberton-bespoke": (1780, 1000, 8200, 7800, 4300, 3.10, (3.42, 2.35, 1.77, 1.40, 1.12, .88, .69), "AllWheel", "V8", 12, .40, -.12, 2.10, 2.20, 3900, .36, 2.05, 1.10, 1.14, "Coupe"),
    "stockyard-bull":    (1990, 515, 4800, 4400, 1700, 3.73, (3.06, 1.63, 1.00), "RearWheel", "V8", 8, .68, .16, 1.40, 1.55, 2600, .52, 2.85, .84, .84, "Pickup"),
    "snowbird":          (2480, 460, 4600, 4200, 1600, 4.10, (3.52, 2.27, 1.46, 1.00), "AllWheel", "V8", 8, .74, .20, 1.55, 1.60, 2900, .56, 3.10, .86, .86, "SUV"),
    "riverboat":         (1130, 88, 5600, 5200, 2300, 4.55, (4.10, 2.33, 1.50, 1.05), "RearWheel", "Inline4", 4, .56, -.14, 1.35, 1.40, 1700, .44, 1.95, .80, .80, "Coupe"),
    "pullmine-parlor":   (1870, 265, 3400, 3100, 1300, 4.45, (3.20, 1.85, 1.00), "RearWheel", "Inline6", 6, .68, -.02, 1.30, 1.30, 1900, .72, 2.55, .72, .72, "Sedan"),
    "blew-island":       (2160, 390, 3700, 3400, 1300, 4.07, (2.95, 1.66, 1.00), "RearWheel", "V8", 8, .70, .02, 1.25, 1.25, 2100, .66, 2.75, .74, .74, "Sedan"),
    "orifice-courier":   (2250, 275, 3700, 3400, 1400, 4.11, (6.40, 3.10, 1.69, 1.00), "RearWheel", "Inline6", 6, .82, .10, 1.40, 1.55, 2400, .58, 3.10, .78, .78, "SUV"),
    # The second 24: relatives in each make's family (specs_f.py).
    "garland-wrecker":   (3200, 420, 3600, 3300, 1300, 5.43, (6.40, 3.09, 1.69, 1.00), "RearWheel", "Inline6", 6, .86, .22, 1.40, 1.70, 2600, .70, 3.60, .78, .78, "Pickup"),
    "garland-ambulance": (2600, 440, 4400, 4000, 1600, 3.36, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .74, .06, 1.20, 1.30, 2600, .52, 3.20, .80, .80, "SUV"),
    "garland-stepvan":   (4300, 560, 3800, 3500, 1400, 4.88, (3.11, 2.22, 1.55, 1.00), "RearWheel", "Diesel", 8, 1.02, .08, 1.30, 1.50, 3000, .72, 5.60, .76, .76, "SUV"),
    "calloway-formal":   (2400, 390, 3600, 3300, 1300, 4.31, (2.47, 1.53, 1.00), "RearWheel", "V8", 8, .70, .04, 1.15, 1.15, 2200, .62, 2.80, .74, .74, "Sedan"),
    "calloway-yacht":    (2350, 680, 4400, 4000, 1600, 2.94, (2.48, 1.48, 1.00), "RearWheel", "V8", 8, .56, .10, 1.10, 1.15, 2700, .48, 2.45, .82, .82, "Coupe"),
    "calloway-limo":     (2900, 400, 4400, 4000, 1600, 3.42, (2.74, 1.57, 1.00, .70), "RearWheel", "V8", 8, .60, .02, 1.15, 1.20, 2900, .40, 2.50, .82, .82, "Sedan"),
    "halden-lakeshore-58": (1660, 474, 4800, 4400, 1700, 3.36, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .55, .08, 1.25, 1.30, 2400, .47, 2.30, .84, .84, "Coupe"),
    "halden-brawler-87": (1420, 407, 5200, 4800, 2000, 3.08, (3.35, 1.93, 1.29, 1.00, .68), "RearWheel", "V8", 8, .50, .06, 1.55, 1.55, 2400, .38, 1.95, .92, .92, "Muscle"),
    "halden-brawler-09": (1720, 529, 6000, 5600, 2400, 3.55, (3.66, 2.43, 1.69, 1.32, 1.00, .65), "RearWheel", "V8", 8, .52, .06, 1.70, 1.75, 3200, .36, 2.20, 1.00, 1.00, "Muscle"),
    "kessick-woodie":    (1700, 300, 3800, 3500, 1400, 3.90, (2.82, 1.61, 1.00), "RearWheel", "V8", 8, .66, .08, 1.20, 1.25, 2200, .52, 2.50, .78, .78, "Sedan"),
    "kessick-wayfarer":  (2800, 470, 4200, 3900, 1500, 4.10, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .96, .04, 1.40, 1.70, 2700, .62, 3.80, .80, .80, "Pickup"),
    "kessick-voyager":   (5400, 520, 4200, 3900, 1500, 5.13, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, 1.10, .00, 1.20, 1.40, 3600, .70, 6.20, .74, .74, "SUV"),
    "holloway-spectre":  (1580, 480, 7600, 7100, 3600, 3.31, (2.94, 1.94, 1.40, 1.08, .84), "RearWheel", "V8", 12, .44, -.10, 1.70, 1.80, 2700, .34, 1.80, .98, 1.02, "Coupe"),
    "holloway-1250":     (1050, 260, 6800, 6300, 3200, 3.77, (3.20, 1.98, 1.32, 1.00), "RearWheel", "V8", 12, .46, -.02, 1.55, 1.60, 1800, .44, 1.55, .92, .92, "Coupe"),
    "holloway-1250r":    (1150, 720, 8800, 8300, 5000, 3.20, (3.08, 2.19, 1.68, 1.35, 1.12, .96), "RearWheel", "V8", 12, .36, -.14, 2.60, 2.70, 4200, .42, 1.70, 1.25, 1.30, "Coupe"),
    "sorano-komachi":    (820, 100, 6200, 5800, 2600, 4.11, (3.59, 2.02, 1.34, 1.00), "FrontWheel", "Inline4", 4, .48, .24, 1.50, 1.55, 1500, .40, 1.75, .84, .84, "Hatchback"),
    "sorano-tenbin":     (720, 60, 6000, 5600, 2500, 5.38, (4.08, 2.35, 1.53, 1.00, .86), "RearWheel", "Inline4", 3, .62, .30, 1.70, 1.90, 1400, .50, 2.20, .80, .80, "Pickup"),
    "sorano-kaze":       (1240, 420, 8000, 7500, 4200, 4.30, (3.32, 1.90, 1.31, 1.00, .76), "RearWheel", "Inline4", 4, .44, .02, 2.10, 2.00, 3000, .40, 1.95, 1.04, .92, "Coupe"),
    "voltaic-spark":     (520, 60, 6000, 5800, 100, 6.20, (1.00,), "FrontWheel", "Electric", 4, .50, -.10, 1.40, 1.40, 1000, .42, 1.40, .78, .78, "Hatchback"),
    "voltaic-current":   (1900, 260, 11000, 10600, 100, 8.80, (1.00,), "FrontWheel", "Electric", 4, .58, .10, 1.40, 1.50, 2400, .33, 2.80, .86, .86, "SUV"),
    "voltaic-arc":       (2150, 720, 16000, 15500, 100, 9.10, (1.00,), "AllWheel", "Electric", 4, .46, .00, 1.70, 1.75, 3600, .21, 2.25, 1.04, 1.06, "Sedan"),
    "packwood-carlisle": (2050, 340, 3600, 3300, 1300, 4.09, (2.43, 1.53, 1.00), "RearWheel", "Inline6", 8, .68, .04, 1.15, 1.15, 2200, .58, 2.70, .76, .76, "Sedan"),
    "packwood-clermont": (2400, 630, 4400, 4000, 1600, 2.89, (2.40, 1.47, 1.00), "RearWheel", "V8", 8, .56, .10, 1.10, 1.15, 2700, .47, 2.45, .82, .82, "Sedan"),
    "packwood-ashgrove": (2950, 610, 4400, 4000, 1600, 3.15, (2.48, 1.48, 1.00), "RearWheel", "V8", 8, .66, .02, 1.15, 1.30, 2900, .55, 3.10, .80, .80, "SUV"),
}


def fl(v): s = ("%.4f" % float(v)).rstrip("0"); return (s + "0f") if s.endswith(".") else s + "f"
def v3(v): return "{" + ", ".join(fl(x) for x in v) + "}"



# Production cars of the second 24 also run in traffic (the cars thread slots them by district and era): after the
# Collection's own colour, the colours each was really sold in, by its decade. Unique cars keep their one colour.
TRAFFIC = {"garland-wrecker", "garland-ambulance", "garland-stepvan", "calloway-formal", "calloway-yacht", "calloway-limo",
           "halden-lakeshore-58", "halden-brawler-87", "halden-brawler-09", "kessick-woodie", "kessick-wayfarer", "kessick-voyager",
           "holloway-spectre", "sorano-komachi", "sorano-tenbin", "sorano-kaze", "voltaic-spark", "voltaic-current", "voltaic-arc",
           "packwood-carlisle", "packwood-clermont", "packwood-ashgrove"}
ERA = {1930: ["0d0d0e", "1d2a3a", "3b2a22", "2f3a2c", "5a1e1e", "6e6a5e", "23262b", "4a4136"],
       1950: ["0e0f10", "f2efe4", "7fb5b0", "e8c9a0", "9a2d2a", "3f6c8f", "c9d6c3", "6b7a5a"],
       1960: ["101012", "eae6da", "1f4e79", "8c1c1c", "d8b25a", "4f6f52", "a9b4b8", "6f2d3d"],
       1970: ["111113", "eeeae0", "b5651d", "6b7d2a", "c79c2b", "2d4a6e", "7a2a20", "9c8f78"],
       1980: ["0f0f11", "f4f4f2", "8e1b1f", "26324a", "b9bcc0", "4b4f54", "6c2a2a", "d7cfb8"],
       1990: ["0e0e10", "f3f3f1", "1b3a5c", "2f4f3a", "7d1820", "a7abaf", "5a5f66", "c8b48a"],
       2000: ["0c0c0d", "f5f5f3", "9fa4a8", "3c4148", "1d2f4a", "6e1416", "d9d6cc", "2b2b2e"],
       2020: ["0b0b0c", "f6f6f4", "b8bcc0", "4a5058", "2a3e56", "8a1a1e", "56606b", "ced3d6"]}


def traffic_paints(i, year):
    if i not in TRAFFIC: return []
    k = max(d for d in ERA if d <= max(year, 1930)); return [[int(h[j:j + 2], 16) / 255 for j in (0, 2, 4)] for h in ERA[k]]


def entry(i, S, paint, metal, J):
    c = Car(S, 2); g = S["gh"]; b = S["body"]; L = S["L"]; z = c.z; y = lambda fn, d: float(fn(z(d))); m = D[i]; open_ = bool(g.get("open")); W = S["W"]
    f0, f1 = g["front"]; r0, r1 = g["rear"]
    if open_: r1 = min(r1, r0 - .45)
    q = lambda *a: ", ".join(fl(x) for x in a)
    hips = J["driverHips"]; row = S["cab"].get("rear"); nd = len(S["doors"]); trunk = "trunk" in J["hinges"]
    H = ["{\"%s\", %s, %s, %s%s}" % (k, v3(h["pivot"]), v3(h["axis"]), fl(h["openDegrees"]), (", " + v3(h["slide"])) if "slide" in h else "") for k, h in J["hinges"].items()]; ex = S.get("exhaust")
    pipes = [] if not ex else [(s * ex.get("x", .42), ex.get("y", S["clr"] + .03), -L / 2 + .02) for s in ((1, -1) if ex.get("n", 2) > 1 else (1,))]
    return f'''    {{ // {S["name"]} ({S["year"]})
        CarDesign d;
        d.make = "{S["maker"]}"; d.model = "{S["name"]}"; d.slug = "{S["game"]}"; d.year = {S["year"]}; d.oneOff = true;
        d.style = BodyStyle::{m[19]}; d.twoDoors = {str(nd < 2).lower()}; d.convertible = false; d.bed = {str(i == "stockyard-bull").lower()};
        d.length = {fl(L)}; d.width = {fl(W)}; d.roofHeight = {fl(S["H"])}; d.frontOverhang = {fl(S["foh"])}; d.wheelbase = {fl(S["wb"])};
        d.wheelRadius = {fl(S["R"])}; d.tyreWidth = {fl(S["tw"])}; d.rimRadius = {fl(S["rim"])}; d.frontTrack = {fl(S["trf"])}; d.rearTrack = {fl(S["trr"])}; d.rearWheelRadius = {fl(S.get("Rr", S["R"]))};
        d.clearance = {fl(S["clr"])}; d.bumperFront = {fl(y(c.yb, .10))}; d.bumperRear = {fl(y(c.yb, L - .10))}; d.beltFront = {fl(min(y(c.ys, f0), y(c.yc, f0)))}; d.beltRear = {fl(min(y(c.ys, r0), y(c.yc, r0)))};
        d.noseHeight = {fl(y(c.yc, .12))}; d.cowlHeight = {fl(y(c.yc, f0))}; d.deckHeight = {fl(y(c.yc, r0))}; d.tailHeight = {fl(y(c.yc, L - .12))};
        d.windshieldBase = {fl(f0)}; d.roofFront = {fl(f1)}; d.roofBack = {fl(max(r1, f1 + .30))}; d.backlightBase = {fl(max(r0, r1 + .05))}; d.tumblehome = {fl(min(.95, g["hw"][1] / g["hw"][0]))};
        d.paints = {{{", ".join("glm::vec3(" + q(*p_) + ")" for p_ in [paint] + traffic_paints(i, S["year"]))}}}; d.metallicShare = {"1.0f" if metal else "0.0f"};
        d.driverHips = {v3(hips)}; d.rearSeatZ = {fl(row) if row is not None else "0.0f"}; d.hasRearSeat = {str(row is not None).lower()};
        d.tailpipes = {{{", ".join("glm::vec3(" + q(*p) + ")" for p in pipes)}}};
        d.hinges = {{{", ".join(H)}}};
        d.physics.mass = {fl(m[0])}; d.physics.engineTorque = {fl(m[1])}; d.physics.idleRpm = {"0.0f" if m[8] == "Electric" else fl(700)}; d.physics.redlineRpm = {fl(m[2])}; d.physics.shiftUpRpm = {fl(m[3])}; d.physics.shiftDownRpm = {fl(m[4])};
        d.physics.finalDrive = {fl(m[5])}; d.physics.gearRatios = {{{q(*m[6])}}}; d.physics.drive = DriveLayout::{m[7]}; d.sound = EngineSound::{m[8]}; d.cylinders = {m[9]};
        d.physics.centerOfMassHeight = {fl(m[10])}; d.physics.centerOfMassForward = {fl(m[11])}; d.physics.frontSpringHz = {fl(m[12])}; d.physics.rearSpringHz = {fl(m[13])}; d.physics.brakeTorque = {fl(m[14])};
        d.physics.dragCoefficient = {fl(m[15])}; d.physics.frontalArea = {fl(m[16])}; d.physics.frontGrip = {fl(m[17])}; d.physics.rearGrip = {fl(m[18])};
        d.physics.suspensionTravel = {fl(FIT[i]["suspensionTravel"])}; d.physics.maxSteerDegrees = {fl(FIT[i]["maxSteerDegrees"])}; // wheelfit.json: the tyres clear the body at full lock and bump
        list.push_back(std::move(d));
    }}
'''


FIT = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "wheelfit.json")))


if __name__ == "__main__":
    import re
    ap = argparse.ArgumentParser(); ap.add_argument("--built", required=True); a = ap.parse_args(); here = os.path.dirname(os.path.abspath(__file__)); C = build.load(); PAL = json.load(open(os.path.join(here, "paints.json"))); root = os.path.join(here, "../../..")
    src = open(os.path.join(root, "game/src/buildings/Collection.cpp")).read(); rows = {r[0]: (int(r[1], 16), r[2] == "true") for r in re.findall(r'\{"([a-z-]+)", "[^"]+",.*?0x([0-9A-F]{6}), (true|false)', src, re.S)}; out = []
    for i in C:
        S = C[i](); J = json.load(open(os.path.join(a.built, S["game"], S["game"] + ".json"))); p, met = rows.get(i, (0x808080, False)); out.append(entry(i, S, [(p >> s & 255) / 255 for s in (16, 8, 0)], met, J))
    open(os.path.join(root, "game/src/OneOffCars.inc"), "w").write("// Written by tools/cars/oneoffs/catalogue.py: edit the specs there, not here.\n" + "".join(out)); print(len(out), "cars")
