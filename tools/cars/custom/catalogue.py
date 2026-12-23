"""Writes game/src/CustomCars.inc: the custom cars' names and driving numbers. Their sizes, seats, hinges and paint
come from their models (tools/cars/reworked: import_vehicle.py writes fits/<slug>.json, fit.py ReworkedCars.inc).

    python catalogue.py

To add a car: import its model under a new slug, then give it a row here. New rows go at the end (an index is a
model id). Slugs are permanent.
"""
import math, os

# slug: make, model, year, body style; then its driving, in the order of tools/cars/oneoffs/catalogue.py:
# kg; Nm; red line, change up and down (rpm); final drive; gears; drive; sound; cylinders; centre of mass height and
# forward of the middle (m); springs front and rear (Hz); brake Nm a wheel; drag; frontal area; grip front, rear.
# Estimates, set near the class of car each one is sized on (weight, power, gearing), not measured from one.
CARS = {
    "ashcombe-vesper-gt8":        ("Ashcombe", "Vesper GT8", 2014, "Coupe",
                                   1610, 685, 7000, 6600, 3000, 2.93, (4.71, 3.14, 2.11, 1.67, 1.29, 1.00, .84, .67), "RearWheel", "V8", 8, .46, .02, 1.85, 1.90, 3300, .34, 2.10, 1.08, 1.12),
    "valdoro-kestrel-v10":        ("Valdoro", "Kestrel V10", 2012, "Coupe",
                                   1520, 560, 8500, 8100, 4300, 4.10, (3.13, 2.18, 1.63, 1.29, 1.03, .84, .69), "RearWheel", "V8", 10, .42, -.14, 2.05, 2.15, 3600, .35, 2.05, 1.12, 1.18),
    "falke-6r":                   ("Falke", "6R", 2022, "Coupe",
                                   1470, 470, 9000, 8500, 4600, 3.75, (3.75, 2.38, 1.72, 1.34, 1.11, .96, .84), "RearWheel", "Flat6", 6, .43, -.24, 2.05, 2.20, 3500, .34, 2.05, 1.12, 1.20),
    "kazehara-ronin-gtr-6":       ("Kazehara", "Ronin GTR-6", 1995, "Coupe",
                                   1560, 640, 7400, 7000, 3500, 3.27, (3.83, 2.36, 1.69, 1.31, 1.00, .79), "RearWheel", "Inline6", 6, .47, .06, 1.75, 1.75, 2900, .33, 2.00, 1.04, 1.08),
    "redfield-mustero-68":        ("Redfield", "Mustero 68", 1968, "Muscle",
                                   1520, 579, 5800, 5400, 2400, 3.25, (2.32, 1.69, 1.29, 1.00), "RearWheel", "V8", 8, .52, .12, 1.45, 1.40, 2300, .46, 2.10, .92, .94),
    "harlan-hexen-wb":            ("Harlan", "Hexen WB", 2018, "Muscle",
                                   2030, 881, 6200, 5900, 2500, 2.62, (4.71, 3.14, 2.10, 1.67, 1.29, 1.00, .84, .67), "RearWheel", "V8", 8, .53, .14, 1.65, 1.65, 3400, .38, 2.35, 1.00, 1.04),
    "montresca-volpe-hf4":        ("Montresca", "Volpe HF4", 1988, "Hatchback",
                                   1300, 314, 6700, 6300, 3000, 3.11, (3.50, 2.18, 1.52, 1.16, .92), "AllWheel", "Inline4", 4, .50, .20, 1.75, 1.75, 2300, .41, 1.95, 1.00, 1.00),
    "hartwin-baron-s8":           ("Hartwin", "Baron S8", 2020, "Sedan",
                                   1930, 750, 7200, 6800, 2900, 3.15, (5.00, 3.20, 2.14, 1.72, 1.31, 1.00, .82, .64), "AllWheel", "V8", 8, .50, .10, 1.75, 1.80, 3600, .33, 2.35, 1.08, 1.10),
    "voltra-e-one":               ("Voltra", "E-One", 2022, "Coupe",
                                   2150, 1360, 16500, 16000, 100, 3.60, (2.00,), "AllWheel", "Electric", 4, .38, -.02, 2.00, 2.10, 4200, .30, 2.10, 1.16, 1.20),
    "serafino-v12":               ("Serafino", "V12", 2014, "Coupe",
                                   1450, 1000, 6200, 5900, 2600, 2.84, (3.08, 2.08, 1.48, 1.15, .94, .78, .65), "RearWheel", "V8", 12, .40, -.14, 2.05, 2.15, 3800, .34, 2.05, 1.14, 1.20),
    "redfield-dustwolf-r":        ("Redfield", "Dustwolf R", 2020, "Pickup",
                                   2650, 691, 6000, 5600, 2200, 4.10, (4.70, 2.99, 2.15, 1.80, 1.52, 1.28, 1.00, .85, .69, .64), "AllWheel", "V6", 6, .80, .20, 1.35, 1.40, 4000, .50, 3.70, .92, .92),
    "nordlund-kodiak-4x4":        ("Nordlund", "Kodiak 4x4", 2019, "SUV",
                                   2560, 850, 6500, 6100, 2500, 3.27, (5.35, 3.24, 2.25, 1.64, 1.21, 1.00, .87, .72, .60), "AllWheel", "V8", 8, .68, .08, 1.50, 1.55, 3900, .54, 3.35, .88, .90),
    "valdoro-tauron-sv":          ("Valdoro", "Tauron SV", 2022, "SUV",
                                   2200, 850, 6800, 6400, 2700, 3.40, (5.00, 3.20, 2.14, 1.72, 1.32, 1.00, .82, .64), "AllWheel", "V8", 8, .62, .10, 1.70, 1.75, 4000, .36, 2.75, 1.06, 1.08),
    "corliss-la-reina-64":        ("Corliss", "La Reina 64", 1964, "Coupe",
                                   1700, 488, 5200, 4800, 1900, 3.36, (1.82, 1.00), "RearWheel", "V8", 8, .50, .10, 1.10, 1.10, 2200, .48, 2.35, .82, .82),
    "redfield-coyle-32":          ("Redfield", "Coyle 32", 1932, "Coupe",
                                   1180, 610, 6000, 5600, 2500, 3.50, (2.52, 1.52, 1.00), "RearWheel", "V8", 8, .50, -.02, 1.35, 1.35, 1900, .60, 1.85, .84, .98),
    "kazehara-kitsune-d-spec":    ("Kazehara", "Kitsune D-Spec", 1998, "Coupe",
                                   1250, 420, 7800, 7400, 3700, 3.69, (3.63, 2.38, 1.76, 1.32, 1.00, .77), "RearWheel", "Inline4", 4, .45, .06, 1.95, 1.95, 2700, .36, 1.95, 1.06, 1.04),
    "minato-pixel-660":           ("Minato", "Pixel 660", 1995, "Coupe",
                                   720, 118, 9000, 8500, 4800, 5.00, (3.75, 2.18, 1.52, 1.12, .89), "RearWheel", "Inline4", 3, .42, -.12, 1.80, 1.85, 1500, .38, 1.50, .96, 1.00),
    "minato-zephyr-r":            ("Minato", "Zephyr R", 2015, "Coupe",
                                   1060, 205, 7500, 7000, 3500, 2.87, (5.09, 2.99, 2.04, 1.59, 1.29, 1.00), "RearWheel", "Inline4", 4, .43, .02, 1.70, 1.70, 2200, .38, 1.80, 1.00, 1.02),
    "valdoro-cuneo-512":          ("Valdoro", "Cuneo 512", 1985, "Coupe",
                                   1490, 500, 7500, 7000, 3600, 4.09, (2.26, 1.52, 1.13, .86, .71), "RearWheel", "V8", 12, .42, -.16, 1.80, 1.90, 2900, .42, 1.90, 1.02, 1.12),
    "regent-sovereign-2018":           ("Regent", "Sovereign", 2018, "Sedan",
                                   2560, 900, 6000, 5500, 2000, 2.81, (4.71, 3.14, 2.10, 1.67, 1.29, 1.00, .84, .67), "RearWheel", "V8", 12, .62, .08, 1.10, 1.15, 3500, .36, 2.85, .92, .94),
    "nordlund-boreal-rs-estate":  ("Nordlund", "Boreal RS Estate", 2020, "Hatchback",
                                   2075, 800, 6600, 6200, 2600, 3.20, (5.00, 3.20, 2.14, 1.72, 1.31, 1.00, .82, .64), "AllWheel", "V8", 8, .53, .12, 1.65, 1.70, 3700, .35, 2.45, 1.06, 1.08),
    "harlan-nomad-boogie":        ("Harlan", "Nomad Boogie", 1976, "SUV",
                                   1850, 434, 4800, 4400, 1700, 3.55, (2.45, 1.45, 1.00), "RearWheel", "V8", 8, .78, .14, 1.25, 1.30, 2300, .52, 3.05, .82, .86),
    "ashcombe-apex-gt3-r":        ("Ashcombe", "Apex GT3-R", 2016, "Coupe",
                                   1300, 635, 7600, 7200, 4200, 3.60, (2.90, 2.10, 1.65, 1.34, 1.12, .95), "RearWheel", "V8", 8, .38, .00, 2.60, 2.70, 3900, .45, 2.05, 1.28, 1.32),
    "redfield-stormhawk-66":      ("Redfield", "Stormhawk 66", 1966, "Coupe",
                                   1200, 570, 6600, 6200, 3000, 2.77, (2.22, 1.43, 1.19, 1.00), "RearWheel", "V8", 8, .38, -.14, 1.90, 2.00, 2700, .38, 1.70, .97, 1.03),
}

BUMP = 0.05  # m: the models' tyres clear their arches this far up, at full lock

fl = lambda v: (lambda s: (s + "0f") if s.endswith(".") else s + "f")(("%.4f" % float(v)).rstrip("0"))


def entry(slug, c):
    make, model, year, style, *m = c
    electric = m[8] == "Electric"
    travel = 9.81 / (2 * math.pi * max(m[12], m[13])) ** 2 + BUMP  # how far it settles on its springs, and the rest up to the stops
    return f'''    {{ // {make} {model}
        CarDesign d;
        d.make = "{make}"; d.model = "{model}"; d.slug = "{slug}"; d.year = {year}; d.oneOff = d.custom = true;
        d.style = BodyStyle::{style}; d.bed = {str(style == "Pickup").lower()};
        d.paints = {{glm::vec3(0.5f)}}; d.metallicShare = 0.0f; // (its model's own colour)
        d.physics.mass = {fl(m[0])}; d.physics.engineTorque = {fl(m[1])}; d.physics.idleRpm = {"0.0f" if electric else fl(800)}; d.physics.redlineRpm = {fl(m[2])}; d.physics.shiftUpRpm = {fl(m[3])}; d.physics.shiftDownRpm = {fl(m[4])};
        d.physics.finalDrive = {fl(m[5])}; d.physics.gearRatios = {{{", ".join(fl(g) for g in m[6])}}}; d.physics.drive = DriveLayout::{m[7]}; d.sound = EngineSound::{m[8]}; d.cylinders = {m[9]};
        d.physics.centerOfMassHeight = {fl(m[10])}; d.physics.centerOfMassForward = {fl(m[11])}; d.physics.frontSpringHz = {fl(m[12])}; d.physics.rearSpringHz = {fl(m[13])}; d.physics.brakeTorque = {fl(m[14])};
        d.physics.dragCoefficient = {fl(m[15])}; d.physics.frontalArea = {fl(m[16])}; d.physics.frontGrip = {fl(m[17])}; d.physics.rearGrip = {fl(m[18])}; d.physics.suspensionTravel = {fl(travel)};
        list.push_back(std::move(d));
    }}
'''


if __name__ == "__main__":
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../..")
    with open(os.path.join(root, "game/src/CustomCars.inc"), "w") as f:
        f.write("// Written by tools/cars/custom/catalogue.py: change the table there, not this.\n" + "".join(entry(s, c) for s, c in CARS.items()))
    print(len(CARS), "cars")
