"""The period cars' measurements: seven made-up cars drawn to the sizes real ones had (sources: docs/springfield/SOURCES.md).

`s` is metres back from the front bumper's face; heights are off the ground with a driver aboard.
"""

import copy

import numpy as np

from details import running_boards, stepside_bed
from service import WHITE, fitted
from shapes import CHROME, METAL, PAINT, PLAIN, STAINLESS, BODY, look, tone

IVORY = tone((0.80, 0.77, 0.66))
CREAM = tone((0.82, 0.78, 0.62))


def cloth(r, g, b):
    return look(PLAIN, (r, g, b))


# ---------------------------------------------------------------------------------------------
# A 1955 full-size family car: 195.6 in long on a 115 in wheelbase, 72.5 in wide, 60.5 in tall.

def crestway_body(end=4.86, wagon=False):
    return dict(
        start=0.11, end=end, half_width_max=0.92, sill_y=0.235, sill_in=0.055, wide_y=0.60, shoulder_in=0.032, floor_y=0.225, edge_radius=0.045,
        half_width=[(0.11, 0.880), (0.8, 0.912), (2.0, 0.921), (3.6, 0.916), (4.4, 0.895), (4.86, 0.868)],
        shoulder_y=[(0.11, 0.815), (0.8, 0.865), (1.5, 0.885), (1.9, 0.880), (3.2, 0.872), (3.6, 0.890), (4.3, 0.900), (4.86, 0.905)],
        crown_in=[(0.11, 0.105), (1.5, 0.095), (2.0, 0.075), (3.4, 0.075), (3.9, 0.075), (4.86, 0.060)],
        crown_y=[(0.11, 0.925), (0.45, 0.955), (1.4, 0.975), (1.85, 0.966), (3.0, 0.958), (3.28, 0.946), (3.55, 0.972), (4.3, 0.982), (4.86, 0.985)],
        deck_edge_x=[(0.11, 0.50), (0.8, 0.58), (1.6, 0.66), (2.0, 0.72), (3.7, 0.72), (4.1, 0.66), (4.86, 0.62)],
        deck_edge_y=[(0.11, 0.875), (0.5, 0.930), (1.4, 0.985), (1.8, 0.985), (2.2, 0.972), (3.3, 0.955), (3.8, 0.972), (4.3, 0.955), (4.86, 0.885)],
        deck_y=[(0.11, 0.880), (0.35, 0.945), (0.8, 0.995), (1.4, 1.032), (1.75, 1.030), (2.2, 0.985), (3.3, 0.965), (3.8, 1.0), (4.2, 0.995), (4.6, 0.945), (4.86, 0.880)],
        front_lean=[(0.22, 0.13), (0.40, 0.055), (0.60, 0.012), (0.76, 0.0), (0.86, 0.008), (0.97, 0.045)],
        rear_lean=[(0.22, 0.12), (0.42, 0.045), (0.62, 0.006), (0.80, 0.0), (0.90, 0.015), (1.0, 0.06)],
        front_bow=(0.065, 3.4), rear_bow=(0.05, 2.6),
    )


CRESTWAY = dict(
    slug="garland-crestway", length=4.968, front_overhang=0.815, wheelbase=2.921, track_front=1.473, track_rear=1.494, wheel_radius=0.352,
    arch_front=0.392, arch_rear=0.372, arch_rear_flat=0.0,
    body=crestway_body(),
    cabin=dict(
        belt=[(1.60, 0.0), (1.665, 0.42), (1.80, 0.655), (2.03, 0.765), (2.10, 0.782), (2.80, 0.800), (2.88, 0.800), (3.50, 0.785), (3.86, 0.700), (3.99, 0.56), (4.06, 0.0)],
        rail=[(1.995, 0.0, 1.462), (2.02, 0.32, 1.460), (2.07, 0.50, 1.452), (2.15, 0.585, 1.442), (2.215, 0.600, 1.442), (2.80, 0.618, 1.450), (2.87, 0.618, 1.450),
              (3.36, 0.605, 1.440), (3.55, 0.55, 1.430), (3.62, 0.42, 1.430), (3.66, 0.0, 1.434)],
        segments=[("glass",), "same", "same", ("pillar",), ("glass", dict(dividers=[0.24])), ("pillar",), ("glass", dict(dividers=[0.80])), ("pillar",), ("glass", {}), "same"],
        belt_y=0.96, crown=0.088, spine=0.36, dome=2.0, lining=cloth(0.30, 0.33, 0.34), headliner=cloth(0.52, 0.51, 0.46)),
    interior=dict(cloth=cloth(0.20, 0.27, 0.30), cloth2=None, trim=cloth(0.25, 0.32, 0.35), piping=cloth(0.55, 0.56, 0.52), dash=look(METAL, (0.30, 0.38, 0.41), 0.4),
                  floor_y=0.27, driver=(0.38, 0.62, 2.62), rear=(0.38, 0.62, 3.47), seat_half=0.66, rear_half=0.63, doors=[2.30, 3.12],
                  dash_at=(1.93, 0.955, 0.74), wheel=(2.18, 0.99), mirror=(2.10, 1.395), shelf=(3.58, 4.02, 0.945, 0.68)),
    front_bumper=dict(half_width=0.915, y=0.455, height=0.170, wrap=0.36, bow=0.075, guards=[dict(x=0.40, high=0.60, low=0.39)]),
    rear_bumper=dict(half_width=0.905, y=0.455, height=0.170, wrap=0.34, bow=0.05, guards=[dict(x=0.46, high=0.60, low=0.39)]),
    grille=dict(kind="eggcrate", half=0.545, low=0.585, high=0.800, p=5.0, rows=5, columns=19, bar=0.006, surround=0.026,
                lamps=[dict(x=0.655, y=0.63, back=-0.0, size=(0.055, 0.036, 0.018), out=0.25)]),
    headlights=dict(x=0.745, y=0.815, s=0.100, visor=0.045, ring=0.106), exhaust=(0.46, 0.27),
    tail_lights=dict(x=0.800, y=0.815, s=0.075, size=(0.043, 0.088, 0.032), reverse=(0.034, 0.026, 0.014, 0.135)),
    seams=dict(side=[[(1.86, 0.955), (1.86, 0.30)], [(2.84, 0.945), (2.84, 0.26)], [(3.52, 0.955), (3.50, 0.74), (3.42, 0.61)], [(1.86, 0.275), (3.32, 0.275)]],
               top=[[(1.56, 0.0), (1.57, 0.40), (1.62, 0.66)], [(0.20, 0.52), (0.8, 0.60), (1.56, 0.665)], [(4.14, 0.0), (4.13, 0.45), (4.09, 0.62)], [(4.10, 0.64), (4.5, 0.62), (4.82, 0.60)]]),
    mouldings=[dict(points=[(0.36, 0.745), (1.8, 0.735), (3.05, 0.715)], width=0.020, height=0.011, taper_front=0.12, taper_rear=0.10)],
    handles=[(2.72, 0.835), (3.42, 0.835)], mirror=dict(s=1.98, y=0.94), wipers=dict(s=1.60, x=(0.42, -0.16), y=1.035, length=0.36, slope=0.4),
    aerial=(1.35, -0.74), ornament=dict(s=0.52, length=0.34, span=0.09), name=("GARLAND", 0.845, 0.028), plate_front=(0.0, 0.452), plate_rear=(0.0, 0.70),
)


def variant(base, **changes):
    out = copy.deepcopy(base)
    out.update(changes)
    return out


# The same car as a two-door hardtop: no pillar between the side windows, the roof an inch lower, two-tone paint
# split along a bright sash that drops from the window line on the rear quarter.

SASH = [(3.02, 0.955), (3.17, 0.735)]


def coupe_tones(s, x, y, up):
    on_side = (y > 0.728) & (s > np.interp(y, [0.735, 0.955], [3.17, 3.02]))
    deck = s > 3.6
    return np.where(up, np.where(deck | (s > 3.02), 1, 0), np.where(on_side, 1, 0))


CRESTWAY_COUPE = variant(
    CRESTWAY, slug="garland-crestway-coupe",
    body=dict(crestway_body(), snap=[[(3.1, 0.728), (4.9, 0.738)]]),
    tones=(coupe_tones, [IVORY]),
    cabin=dict(
        belt=[(1.60, 0.0), (1.665, 0.42), (1.80, 0.655), (2.03, 0.765), (2.10, 0.782), (2.80, 0.800), (3.45, 0.785), (3.80, 0.715), (3.98, 0.58), (4.08, 0.0)],
        rail=[(1.995, 0.0, 1.437), (2.02, 0.32, 1.435), (2.07, 0.50, 1.427), (2.15, 0.585, 1.417), (2.215, 0.600, 1.417), (2.80, 0.612, 1.422),
              (3.26, 0.595, 1.412), (3.46, 0.555, 1.402), (3.55, 0.43, 1.402), (3.60, 0.0, 1.406)],
        segments=[("glass",), "same", "same", ("pillar", IVORY), ("glass", dict(dividers=[0.18, 0.62])), "same", ("pillar", IVORY), ("glass", {}), "same"],
        belt_y=0.96, crown=0.084, spine=0.34, dome=2.0, roof_look=IVORY, lining=cloth(0.34, 0.16, 0.14), headliner=cloth(0.62, 0.60, 0.53)),
    interior=dict(CRESTWAY["interior"], cloth=cloth(0.62, 0.59, 0.50), cloth2=cloth(0.40, 0.09, 0.08), trim=cloth(0.40, 0.09, 0.08), piping=cloth(0.62, 0.59, 0.50),
                  dash=look(METAL, (0.42, 0.09, 0.08), 0.35), doors=[2.40], shelf=(3.55, 4.02, 0.945, 0.68)),
    seams=dict(CRESTWAY["seams"], side=[[(1.86, 0.955), (1.86, 0.30)], [(3.06, 0.945), (3.10, 0.60), (3.10, 0.26)], [(1.86, 0.275), (3.10, 0.275)]]),
    mouldings=[dict(points=[(0.36, 0.745), (1.8, 0.735), (3.17, 0.728)], width=0.022, height=0.012, taper_front=0.12),
               dict(points=[(3.17, 0.728), (4.80, 0.738)], width=0.022, height=0.012, taper_rear=0.05, far=True),
               dict(points=SASH, width=0.026, height=0.013, sharp=False)],
    handles=[(2.94, 0.835)], clutch=False)


# The wagon: the same body with the roof carried right back, a rear side window and a two-piece tailgate.

def estate_body():
    b = crestway_body(4.90)
    b["crown_y"] = [(0.11, 0.925), (0.45, 0.955), (1.4, 0.975), (1.85, 0.966), (4.9, 0.970)]
    b["deck_edge_y"] = [(0.11, 0.875), (0.5, 0.930), (1.4, 0.985), (1.8, 0.985), (2.2, 0.975), (4.90, 0.972)]
    b["deck_y"] = [(0.11, 0.880), (0.35, 0.945), (0.8, 0.995), (1.4, 1.032), (1.75, 1.030), (2.2, 0.985), (4.90, 0.978)]
    b["deck_edge_x"] = [(0.11, 0.50), (0.8, 0.58), (1.6, 0.66), (2.0, 0.72), (4.9, 0.72)]
    b["shoulder_y"] = [(0.11, 0.815), (0.8, 0.865), (1.5, 0.885), (1.9, 0.880), (4.90, 0.890)]
    b["rear_bow"] = (0.03, 2.6)
    b["rear_lean"] = [(0.22, 0.12), (0.42, 0.045), (0.62, 0.010), (0.80, 0.0), (0.98, 0.012)]
    return b


CRESTWAY_ESTATE = variant(
    CRESTWAY, slug="garland-crestway-estate", length=5.006, body=estate_body(),
    cabin=dict(
        belt=[(1.60, 0.0), (1.665, 0.42), (1.80, 0.655), (2.03, 0.765), (2.10, 0.782), (2.80, 0.800), (2.88, 0.800), (3.50, 0.795), (3.58, 0.793), (4.48, 0.765), (4.58, 0.750), (4.72, 0.64), (4.76, 0.0)],
        rail=[(1.995, 0.0, 1.480), (2.02, 0.32, 1.478), (2.07, 0.50, 1.470), (2.15, 0.590, 1.460), (2.215, 0.605, 1.460), (2.80, 0.625, 1.470), (2.87, 0.625, 1.470),
              (3.50, 0.620, 1.468), (3.57, 0.620, 1.468), (4.30, 0.600, 1.455), (4.39, 0.590, 1.452), (4.49, 0.50, 1.450), (4.53, 0.0, 1.455)],
        segments=[("glass",), "same", "same", ("pillar",), ("glass", dict(dividers=[0.24])), ("pillar",), ("glass", {}), ("pillar",), ("glass", dict(dividers=[0.5])), ("pillar",),
                  ("glass", {}), "same"],
        belt_y=0.97, crown=0.075, spine=0.62, dome=2.0, roof_look=IVORY, lining=cloth(0.34, 0.27, 0.19), headliner=cloth(0.52, 0.51, 0.46)),
    interior=dict(CRESTWAY["interior"], cloth=cloth(0.40, 0.30, 0.19), trim=cloth(0.34, 0.27, 0.19), piping=cloth(0.56, 0.50, 0.38), dash=look(METAL, (0.40, 0.33, 0.24), 0.4),
                  shelf=(3.72, 4.68, 0.66, 0.72), shelf_look=cloth(0.24, 0.19, 0.13)),
    seams=dict(side=CRESTWAY["seams"]["side"], top=CRESTWAY["seams"]["top"][:2]),
    mouldings=[dict(points=[(0.36, 0.745), (1.8, 0.735), (4.78, 0.725)], width=0.020, height=0.011, taper_front=0.12, taper_rear=0.10)],
    tail_lights=dict(x=0.835, y=0.800, s=0.062, size=(0.036, 0.085, 0.028), reverse=(0.030, 0.024, 0.012, 0.130)))


# ---------------------------------------------------------------------------------------------
# A 1949 slab-sided sedan: 196.8 in long on 114 in, 72.8 in wide, 63.1 in tall, 56 in track.

FORTYNINER = dict(
    slug="halden-custom", length=4.999, front_overhang=0.850, wheelbase=2.896, track_front=1.422, track_rear=1.422, wheel_radius=0.352, whitewalls=False,
    arch_front=0.380, arch_rear=0.368, arch_rear_flat=0.0,
    body=dict(
        start=0.13, end=4.87, half_width_max=0.918, sill_y=0.25, sill_in=0.07, wide_y=0.66, shoulder_in=0.045, floor_y=0.235, edge_radius=0.075, valance=(0.10, 0.40),
        half_width=[(0.13, 0.858), (0.8, 0.902), (1.8, 0.918), (3.6, 0.916), (4.3, 0.880), (4.87, 0.800)],
        shoulder_y=[(0.13, 0.830), (0.8, 0.895), (1.6, 0.930), (3.6, 0.930), (4.3, 0.905), (4.87, 0.820)],
        crown_in=[(0.13, 0.17), (1.0, 0.16), (1.8, 0.10), (3.6, 0.10), (4.2, 0.15), (4.87, 0.17)],
        crown_y=[(0.13, 0.945), (0.6, 0.990), (1.4, 1.015), (1.8, 1.015), (3.5, 1.005), (4.0, 1.005), (4.5, 0.965), (4.87, 0.905)],
        deck_edge_x=[(0.13, 0.42), (0.8, 0.50), (1.5, 0.58), (1.9, 0.68), (3.7, 0.68), (4.1, 0.58), (4.87, 0.50)],
        deck_edge_y=[(0.13, 0.935), (0.5, 1.000), (1.2, 1.055), (1.6, 1.070), (2.1, 1.020), (3.7, 1.010), (4.1, 1.040), (4.5, 0.985), (4.87, 0.880)],
        deck_y=[(0.13, 0.950), (0.4, 1.040), (0.9, 1.095), (1.4, 1.120), (1.7, 1.110), (2.2, 1.03), (3.7, 1.02), (4.0, 1.075), (4.3, 1.045), (4.6, 0.970), (4.87, 0.880)],
        front_lean=[(0.30, 0.10), (0.48, 0.035), (0.68, 0.0), (0.85, 0.010), (0.98, 0.07)],
        rear_lean=[(0.30, 0.10), (0.48, 0.030), (0.68, 0.0), (0.82, 0.020), (0.95, 0.08)],
        front_bow=(0.17, 2.6), rear_bow=(0.13, 2.4)),
    cabin=dict(
        belt=[(1.62, 0.0), (1.70, 0.40), (1.81, 0.660), (1.90, 0.735), (2.74, 0.775), (2.83, 0.775), (3.50, 0.755), (3.93, 0.62), (4.02, 0.44), (4.06, 0.0)],
        rail=[(1.97, 0.0, 1.510), (2.02, 0.33, 1.505), (2.10, 0.520, 1.492), (2.17, 0.565, 1.488), (2.74, 0.595, 1.500), (2.82, 0.595, 1.500), (3.36, 0.575, 1.486), (3.63, 0.46, 1.450), (3.70, 0.34, 1.440),
              (3.73, 0.0, 1.442)],
        segments=[("glass", dict(split=True)), "same", ("pillar",), ("glass", dict(dividers=[0.26])), ("pillar",), ("glass", dict(dividers=[0.78])), ("pillar",), ("glass", {}), "same"],
        belt_y=1.01, crown=0.105, spine=0.40, dome=2.1, drip_look=BODY, lining=cloth(0.27, 0.25, 0.21), headliner=cloth(0.45, 0.42, 0.36)),
    interior=dict(cloth=cloth(0.25, 0.235, 0.205), trim=cloth(0.27, 0.24, 0.20), piping=cloth(0.33, 0.30, 0.25), dash=look(METAL, (0.30, 0.28, 0.24), 0.4), floor_y=0.29,
                  driver=(0.36, 0.66, 2.62), rear=(0.36, 0.67, 3.48), seat_half=0.64, rear_half=0.60, doors=[2.28, 3.10], dash_at=(1.90, 1.01, 0.70), wheel=(2.16, 1.04),
                  mirror=(2.10, 1.435), shelf=(3.58, 3.98, 0.985, 0.62)),
    front_bumper=dict(half_width=0.875, y=0.480, height=0.150, wrap=0.20, bow=0.10, guards=[dict(x=0.34, high=0.62, low=0.40)]),
    rear_bumper=dict(half_width=0.845, y=0.480, height=0.150, wrap=0.20, bow=0.09, guards=[dict(x=0.36, high=0.62, low=0.40)]),
    grille=dict(kind="bars", half=0.640, low=0.590, high=0.790, p=3.4, rows=0, columns=0, surround=0.034, big_bars=[(0.690, 0.050, 0.026)], spinner=(0.690, 0.066, 0.075),
                lamps=[dict(x=0.515, y=0.690, back=-0.006, size=(0.050, 0.030, 0.016), out=0.12)]),
    headlights=dict(x=0.700, y=0.840, s=0.125, visor=0.0, ring=0.108, out=0.0),
    tail_lights=dict(x=0.665, y=0.780, s=0.120, size=(0.080, 0.028, 0.020), out=0.25),
    seams=dict(side=[[(1.80, 1.00), (1.80, 0.32)], [(2.785, 0.99), (2.785, 0.28)], [(3.52, 1.00), (3.50, 0.78), (3.42, 0.64)], [(1.80, 0.292), (3.34, 0.292)]],
               top=[[(1.57, 0.0), (1.59, 0.36), (1.65, 0.60)], [(0.24, 0.43), (0.8, 0.51), (1.60, 0.60)], [(4.12, 0.0), (4.11, 0.40), (4.07, 0.55)], [(4.08, 0.57), (4.45, 0.545), (4.80, 0.50)]]),
    mouldings=[dict(points=[(0.40, 0.655), (4.70, 0.640)], width=0.018, height=0.010, taper_front=0.15, taper_rear=0.15)],
    handles=[(2.66, 0.865), (3.42, 0.865)], mirror=dict(s=1.92, y=0.985), wipers=dict(s=1.64, x=(0.40, -0.18), y=1.115, length=0.33, slope=0.4),
    ornament=dict(s=0.50, length=0.28, wings=False), name=("HALDEN", 0.870, 0.026), plate_front=(0.0, 0.477), plate_rear=(0.0, 0.720), exhaust=(0.44, 0.28), clutch=True)


# ---------------------------------------------------------------------------------------------
# A 1954 luxury sedan: 216.4 in long on 129 in, 79.8 in wide, 62.1 in tall.

REGENT = dict(
    slug="regent-sovereign", length=5.497, front_overhang=0.885, wheelbase=3.277, track_front=1.524, track_rear=1.603, wheel_radius=0.368, tyre_width=0.203, rim_radius=0.195,
    arch_front=0.402, arch_rear=0.395, arch_rear_flat=0.640,
    body=dict(
        start=0.17, end=5.36, half_width_max=1.005, sill_y=0.235, sill_in=0.060, wide_y=0.62, shoulder_in=0.045, floor_y=0.225, edge_radius=0.060, valance=(0.12, 0.45),
        half_width=[(0.17, 0.945), (0.8, 0.985), (2.0, 0.990), (3.2, 0.985), (3.7, 1.005), (4.6, 0.990), (5.36, 0.930)],
        shoulder_y=[(0.17, 0.860), (0.8, 0.905), (1.7, 0.920), (3.3, 0.900), (3.7, 0.915), (4.6, 0.940), (5.36, 0.960)],
        crown_in=[(0.17, 0.12), (1.0, 0.12), (2.1, 0.095), (3.4, 0.095), (4.0, 0.105), (4.6, 0.085), (5.36, 0.070)],
        crown_y=[(0.17, 0.965), (0.5, 1.000), (1.5, 1.010), (2.0, 0.995), (3.2, 0.980), (3.7, 0.990), (4.5, 1.010), (4.9, 1.045), (5.2, 1.075), (5.36, 1.060)],
        deck_edge_x=[(0.17, 0.52), (0.8, 0.60), (1.7, 0.70), (2.2, 0.78), (4.0, 0.78), (4.4, 0.72), (5.36, 0.66)],
        deck_edge_y=[(0.17, 0.905), (0.5, 0.965), (1.4, 1.025), (1.8, 1.030), (2.3, 1.000), (3.6, 0.985), (4.1, 0.995), (4.6, 0.975), (5.0, 0.945), (5.36, 0.875)],
        deck_y=[(0.17, 0.915), (0.45, 0.995), (0.9, 1.050), (1.5, 1.080), (1.85, 1.070), (2.4, 1.01), (3.7, 1.00), (4.2, 1.045), (4.7, 1.020), (5.1, 0.955), (5.36, 0.875)],
        front_lean=[(0.24, 0.13), (0.45, 0.05), (0.62, 0.012), (0.80, 0.0), (0.92, 0.008), (1.05, 0.045)],
        rear_lean=[(0.24, 0.12), (0.45, 0.045), (0.66, 0.006), (0.82, 0.0), (0.95, 0.010), (1.08, 0.03)],
        front_bow=(0.070, 3.4), rear_bow=(0.04, 2.6)),
    cabin=dict(
        belt=[(1.80, 0.0), (1.87, 0.46), (2.01, 0.715), (2.25, 0.830), (2.33, 0.845), (3.06, 0.858), (3.15, 0.858), (3.84, 0.835), (4.10, 0.775), (4.28, 0.62), (4.36, 0.0)],
        rail=[(2.20, 0.0, 1.492), (2.23, 0.36, 1.490), (2.28, 0.55, 1.482), (2.37, 0.635, 1.472), (2.44, 0.650, 1.472), (3.06, 0.668, 1.480), (3.14, 0.668, 1.480),
              (3.68, 0.650, 1.468), (3.85, 0.60, 1.458), (3.93, 0.46, 1.455), (3.97, 0.0, 1.460)],
        segments=[("glass",), "same", "same", ("pillar",), ("glass", dict(dividers=[0.26])), ("pillar",), ("glass", dict(dividers=[0.78])), ("pillar",), ("glass", {}), "same"],
        belt_y=0.99, crown=0.090, spine=0.40, dome=2.0, lining=cloth(0.24, 0.25, 0.28), headliner=cloth(0.55, 0.54, 0.50)),
    interior=dict(cloth=cloth(0.27, 0.29, 0.34), cloth2=cloth(0.16, 0.18, 0.23), trim=cloth(0.17, 0.19, 0.24), piping=cloth(0.45, 0.46, 0.48), dash=look(METAL, (0.16, 0.18, 0.23), 0.35), floor_y=0.27,
                  driver=(0.40, 0.63, 2.87), rear=(0.40, 0.64, 3.78), seat_half=0.72, rear_half=0.70, back=0.54, doors=[2.55, 3.40], dash_at=(2.14, 0.985, 0.80), wheel=(2.40, 1.02), wheel_look=cloth(0.10, 0.11, 0.13),
                  mirror=(2.33, 1.42), shelf=(3.90, 4.32, 0.975, 0.72)),
    front_bumper=dict(half_width=0.995, y=0.465, height=0.190, wrap=0.40, bow=0.095, face=0.075,
                      guards=[dict(x=0.47, high=0.665, low=0.43, w=0.075, d=0.07, bullet=(0.066, 0.115), bullet_up=0.15)], bar=0.60),
    rear_bumper=dict(half_width=0.985, y=0.470, height=0.190, wrap=0.42, bow=0.05, guards=[dict(x=0.80, high=0.66, low=0.40, w=0.10, d=0.06)]),
    grille=dict(kind="eggcrate", half=0.690, low=0.560, high=0.790, p=4.5, rows=5, columns=25, bar=0.007, surround=0.034, big_bars=[(0.785, 0.030, 0.020)],
                lamps=[dict(x=0.800, y=0.610, back=-0.0, size=(0.050, 0.050, 0.018), out=0.2)]),
    headlights=dict(x=0.790, y=0.850, s=0.150, visor=0.060, ring=0.108),
    tail_lights=dict(x=0.862, y=0.980, s=0.105, size=(0.036, 0.062, 0.050), reverse=(0.034, 0.034, 0.018, 0.150)),
    seams=dict(side=[[(2.06, 0.985), (2.06, 0.31)], [(3.105, 0.97), (3.105, 0.27)], [(3.86, 0.98), (3.83, 0.78), (3.76, 0.66)], [(2.06, 0.282), (3.72, 0.282)]],
               top=[[(1.755, 0.0), (1.77, 0.44), (1.83, 0.71)], [(0.28, 0.54), (0.8, 0.615), (1.77, 0.715)], [(4.45, 0.0), (4.44, 0.48), (4.40, 0.68)], [(4.41, 0.70), (4.9, 0.675), (5.30, 0.65)]]),
    mouldings=[dict(points=[(0.42, 0.745), (2.0, 0.735), (3.35, 0.715)], width=0.026, height=0.014, taper_front=0.15, taper_rear=0.10),
               dict(points=[(3.52, 0.91), (3.52, 0.50)], width=0.055, height=0.020, taper_front=0.06, taper_rear=0.06),
               dict(points=[(2.0, 0.300), (3.70, 0.300)], width=0.035, height=0.008)],
    handles=[(2.98, 0.845), (3.74, 0.850)], mirror=dict(s=2.19, y=0.965), wipers=dict(s=1.80, x=(0.45, -0.18), y=1.078, length=0.38, slope=0.4),
    aerial=(1.50, -0.80), ornament=dict(s=0.62, length=0.40, span=0.11), name=("REGENT", 0.858, 0.030), plate_front=(0.0, 0.460), plate_rear=(0.0, 0.700), exhaust=(0.50, 0.30), clutch=False)


# ---------------------------------------------------------------------------------------------
# A 1948 four-door with separate fenders: 197.8 in long on 116 in, 6.00-16 tyres.

FLEETWAY = dict(
    slug="garland-fleetway", length=5.023, front_overhang=0.840, wheelbase=2.946, track_front=1.463, track_rear=1.524, wheel_radius=0.358, tyre_width=0.152, rim_radius=0.205, whitewalls=False,
    arch_front=0.395, arch_rear=0.385, arch_rear_flat=0.0,
    body=dict(
        start=0.24, end=4.84, half_width_max=0.80, sill_y=0.33, sill_in=0.055, wide_y=0.72, shoulder_in=0.060, floor_y=0.275, edge_radius=0.10, valance=(0.10, 0.45),
        half_width=[(0.24, 0.330), (0.6, 0.400), (1.2, 0.540), (1.75, 0.745), (2.4, 0.800), (3.4, 0.795), (4.0, 0.730), (4.84, 0.600)],
        shoulder_y=[(0.24, 0.900), (0.7, 0.980), (1.5, 1.020), (2.0, 1.020), (3.5, 1.015), (4.2, 0.985), (4.84, 0.820)],
        crown_in=[(0.24, 0.080), (0.8, 0.085), (1.8, 0.070), (3.6, 0.080), (4.3, 0.14), (4.84, 0.18)],
        crown_y=[(0.24, 0.985), (0.7, 1.065), (1.5, 1.105), (2.0, 1.090), (3.5, 1.085), (4.2, 1.060), (4.6, 0.980), (4.84, 0.900)],
        deck_edge_x=[(0.24, 0.17), (0.8, 0.24), (1.5, 0.40), (1.9, 0.60), (3.6, 0.60), (4.2, 0.44), (4.84, 0.32)],
        deck_edge_y=[(0.24, 1.020), (0.7, 1.110), (1.4, 1.160), (1.7, 1.150), (2.1, 1.095), (3.6, 1.090), (4.1, 1.110), (4.5, 1.030), (4.84, 0.910)],
        deck_y=[(0.24, 1.035), (0.5, 1.120), (1.0, 1.170), (1.5, 1.190), (1.75, 1.175), (2.2, 1.10), (3.6, 1.095), (4.0, 1.150), (4.35, 1.090), (4.65, 0.990), (4.84, 0.900)],
        front_lean=[(0.40, 0.08), (0.60, 0.02), (0.80, 0.0), (0.95, 0.03), (1.08, 0.10)],
        rear_lean=[(0.33, 0.06), (0.55, 0.0), (0.75, 0.03), (0.92, 0.12)],
        front_bow=(0.34, 2.0), rear_bow=(0.22, 2.2)),
    fenders=[
        dict(start=0.16, end=2.15, inner_x=[(0.16, 0.22), (0.6, 0.30), (1.2, 0.46), (1.7, 0.66), (2.15, 0.72)], outer_x=[(0.16, 0.845), (0.6, 0.905), (1.2, 0.912), (1.7, 0.862), (2.15, 0.800)],
             top_y=[(0.16, 0.915), (0.7, 0.975), (1.2, 0.930), (1.7, 0.800), (2.15, 0.700)], bottom_y=[(0.16, 0.42), (0.45, 0.37), (1.25, 0.34), (2.15, 0.36)], mid_y=0.70, nose=0.30, tail=0.95, taper=0.85, square=2.3, tuck=0.05),
        dict(start=3.18, end=4.80, inner_x=[(3.18, 0.72), (3.8, 0.68), (4.4, 0.58), (4.80, 0.50)], outer_x=[(3.18, 0.840), (3.8, 0.920), (4.3, 0.900), (4.80, 0.790)],
             top_y=[(3.18, 0.800), (3.7, 0.930), (4.1, 0.920), (4.80, 0.760)], bottom_y=[(3.18, 0.36), (4.2, 0.34), (4.80, 0.42)], mid_y=0.62, nose=0.42, tail=0.55, square=2.3, tuck=0.05)],
    cabin=dict(
        belt=[(1.74, 0.0), (1.81, 0.36), (1.92, 0.585), (2.00, 0.655), (2.76, 0.690), (2.86, 0.690), (3.52, 0.665), (3.90, 0.53), (3.99, 0.38), (4.03, 0.0)],
        rail=[(2.02, 0.0, 1.578), (2.07, 0.30, 1.572), (2.15, 0.475, 1.560), (2.22, 0.520, 1.556), (2.76, 0.550, 1.570), (2.85, 0.550, 1.570), (3.36, 0.525, 1.548), (3.66, 0.38, 1.490), (3.72, 0.28, 1.475),
              (3.745, 0.0, 1.478)],
        segments=[("glass", dict(split=True)), "same", ("pillar",), ("glass", dict(dividers=[0.28])), ("pillar",), ("glass", dict(dividers=[0.78])), ("pillar",), ("glass", {}), "same"],
        belt_y=1.09, crown=0.115, spine=0.40, dome=2.2, drip_look=BODY, lining=cloth(0.24, 0.215, 0.18), headliner=cloth(0.42, 0.39, 0.33)),
    interior=dict(cloth=cloth(0.27, 0.24, 0.20), trim=cloth(0.25, 0.22, 0.18), piping=cloth(0.31, 0.27, 0.22), dash=look(METAL, (0.28, 0.23, 0.17), 0.4), floor_y=0.33,
                  driver=(0.33, 0.72, 2.66), rear=(0.33, 0.73, 3.47), seat_half=0.60, rear_half=0.58, doors=[2.34, 3.12], dash_at=(1.99, 1.085, 0.63), wheel=(2.22, 1.12), wheel_look=cloth(0.09, 0.075, 0.06),
                  mirror=(2.15, 1.495), shelf=(3.58, 3.95, 1.065, 0.52)),
    front_bumper=dict(half_width=0.905, y=0.500, height=0.115, wrap=0.10, bow=0.14, guards=[dict(x=0.36, high=0.655, low=0.42, w=0.028)]),
    rear_bumper=dict(half_width=0.880, y=0.500, height=0.115, wrap=0.10, bow=0.13, guards=[dict(x=0.36, high=0.655, low=0.42, w=0.028)]),
    grille=dict(kind="bars", half=0.300, low=0.560, high=0.900, p=3.2, rows=0, columns=0, surround=0.016, big_bars=[(0.61, 0.026, 0.014), (0.68, 0.026, 0.014), (0.75, 0.026, 0.014), (0.82, 0.026, 0.014)]),
    headlights=dict(x=0.665, y=0.840, s=0.205, visor=0.0, ring=0.106, deep=0.22),
    tail_lights=dict(x=0.690, y=0.690, s=0.330, size=(0.030, 0.055, 0.026), out=0.2),
    seams=dict(side=[[(1.93, 1.075), (1.93, 0.88)], [(2.81, 1.065), (2.81, 0.36)], [(3.55, 1.075), (3.53, 0.95)], [(2.15, 0.375), (3.18, 0.375)]],
               top=[[(1.68, 0.0), (1.70, 0.30), (1.76, 0.50)], [(0.40, 0.0), (1.0, 0.0), (1.68, 0.0)], [(4.08, 0.0), (4.07, 0.32), (4.03, 0.46)], [(4.04, 0.48), (4.4, 0.42), (4.76, 0.34)]]),
    mouldings=[dict(points=[(0.75, 0.985), (1.9, 1.000), (3.9, 0.985)], width=0.016, height=0.009, taper_front=0.15, taper_rear=0.15)],
    handles=[(2.70, 0.940), (3.44, 0.935)], mirror=dict(s=2.03, y=1.055), wipers=dict(s=1.755, x=(0.34, -0.16), y=1.175, length=0.28, slope=0.4),
    ornament=dict(s=0.62, length=0.30, wings=False), plate_front=(0.0, 0.498), plate_rear=(0.0, 0.780), exhaust=(0.42, 0.30),
    extras=running_boards([(1.45, 3.45, 0.70, 0.86, 0.335)], (0.30, 0.72, 0.40, 0.84)), clutch=True)


# ---------------------------------------------------------------------------------------------
# A 1955 half-ton stepside pickup: 185.7 in long on a 114 in wheelbase, 60.5 and 61 in track.

HAULER = dict(
    slug="garland-hauler", length=4.717, front_overhang=0.760, wheelbase=2.896, track_front=1.537, track_rear=1.549, wheel_radius=0.362, tyre_width=0.170, whitewalls=False, tank_in_cab=True,
    arch_front=0.415, arch_rear=0.410, arch_rear_flat=0.0,
    body=dict(
        start=0.12, end=2.66, half_width_max=0.945, sill_y=0.40, sill_in=0.045, wide_y=0.82, shoulder_in=0.050, floor_y=0.42, edge_radius=0.055, valance=(0.06, 0.30),
        half_width=[(0.12, 0.905), (0.7, 0.940), (1.3, 0.930), (1.8, 0.905), (2.66, 0.885)],
        shoulder_y=[(0.12, 0.985), (0.8, 1.050), (1.4, 1.090), (1.8, 1.110), (2.66, 1.110)],
        crown_in=[(0.12, 0.13), (1.0, 0.13), (1.6, 0.09), (2.66, 0.07)],
        crown_y=[(0.12, 1.085), (0.5, 1.125), (1.1, 1.155), (1.6, 1.185), (2.66, 1.185)],
        deck_edge_x=[(0.12, 0.52), (0.8, 0.58), (1.3, 0.66), (1.6, 0.74), (2.66, 0.74)],
        deck_edge_y=[(0.12, 1.085), (0.45, 1.165), (0.9, 1.205), (1.3, 1.225), (1.7, 1.200), (2.66, 1.190)],
        deck_y=[(0.12, 1.095), (0.4, 1.190), (0.9, 1.250), (1.25, 1.265), (1.6, 1.215), (2.66, 1.195)],
        front_lean=[(0.40, 0.06), (0.55, 0.02), (0.75, 0.0), (0.98, 0.0), (1.10, 0.02), (1.22, 0.09)],
        rear_lean=[(0.40, 0.03), (0.70, 0.0), (1.20, 0.0)], front_bow=(0.08, 3.0), rear_bow=(0.03, 3.0)),
    fenders=[dict(start=3.10, end=4.30, inner_x=[(3.10, 0.63), (4.30, 0.63)], outer_x=[(3.10, 0.900), (3.66, 0.955), (4.30, 0.900)], top_y=[(3.10, 0.80), (3.60, 0.905), (4.0, 0.880), (4.30, 0.72)],
                  bottom_y=[(3.10, 0.42), (4.30, 0.42)], mid_y=0.56, nose=0.45, tail=0.50, square=2.6, tuck=0.03)],
    cabin=dict(
        belt=[(1.27, 0.0), (1.33, 0.44), (1.44, 0.690), (1.66, 0.765), (1.75, 0.775), (2.38, 0.770), (2.47, 0.725), (2.53, 0.60), (2.55, 0.0)],
        rail=[(1.53, 0.0, 1.745), (1.55, 0.36, 1.743), (1.60, 0.56, 1.735), (1.70, 0.655, 1.725), (1.78, 0.670, 1.725), (2.32, 0.680, 1.725), (2.41, 0.64, 1.720), (2.46, 0.52, 1.718), (2.48, 0.0, 1.720)],
        segments=[("glass",), "same", "same", ("pillar",), ("glass", dict(dividers=[0.28])), ("pillar",), "same", ("glass", {})],
        belt_y=1.20, crown=0.115, spine=0.35, dome=2.2, drip_look=BODY, lining=cloth(0.30, 0.31, 0.30), headliner=cloth(0.36, 0.36, 0.34)),
    interior=dict(cloth=cloth(0.23, 0.13, 0.08), trim=cloth(0.30, 0.31, 0.30), piping=cloth(0.26, 0.16, 0.10), dash=look(METAL, (0.33, 0.35, 0.33), 0.45), floor_y=0.52,
                  driver=(0.38, 0.92, 2.18), seat_half=0.66, back=0.50, doors=[2.05], dash_at=(1.60, 1.205, 0.74), wheel=(1.76, 1.26), wheel_look=cloth(0.06, 0.06, 0.06), mirror=(1.66, 1.67)),
    front_bumper=dict(half_width=0.930, y=0.560, height=0.150, wrap=0.16, bow=0.09, guards=[dict(x=0.38, high=0.68, low=0.48)]),
    rear_bumper=dict(half_width=0.62, y=0.545, height=0.130, wrap=0.05, bow=0.0, face=0.06),
    grille=dict(kind="eggcrate", half=0.520, low=0.725, high=1.010, p=5.0, rows=4, columns=9, bar=0.016, surround=0.050, surround_look=IVORY, look=IVORY,
                lamps=[dict(x=0.720, y=0.755, back=0.0, size=(0.050, 0.030, 0.016), out=0.2)]),
    headlights=dict(x=0.755, y=0.950, s=0.115, visor=0.030, ring=0.110),
    tail_lights=dict(x=0.700, y=0.800, s=0.135, size=(0.042, 0.042, 0.020)),
    seams=dict(side=[[(1.50, 1.175), (1.50, 0.86)], [(2.46, 1.17), (2.46, 0.45)], [(1.50, 0.86), (1.56, 0.45)], [(1.56, 0.45), (2.46, 0.45)]],
               top=[[(1.17, 0.0), (1.19, 0.44), (1.26, 0.66)], [(0.24, 0.53), (0.7, 0.58), (1.20, 0.655)]]),
    mouldings=[], handles=[(2.36, 1.030)], mirror=dict(s=1.66, y=1.160), wipers=dict(s=1.27, x=(0.42, -0.16), y=1.255, length=0.36, slope=0.4),
    name=("GARLAND", 1.085, 0.036), plate_front=(0.0, 0.555), plate_rear=(-0.40, 0.700, 0.115), exhaust=(0.60, 0.30),
    extras=stepside_bed(2.74, 4.60, 0.640, 0.700, 1.060, cloth(0.24, 0.16, 0.10)), clutch=True)


# ---------------------------------------------------------------------------------------------
# A 1926 five-passenger sedan, as the police bought them for squad cars: 179 in long on a 120 in wheelbase,
# 6 ft 3 in tall, 31 x 5.25 balloon tyres on wood-spoked wheels, a tall nickel radiator shell, drum headlamps on a
# bar, flat glass, a flat roof, running boards between long separate fenders, a spare at the back. Black.

def twenties_tone(s, x, y, up):
    return np.zeros_like(np.asarray(s))


TWENTIES_PATROL = dict(
    slug="halden-eight-police", length=4.55, front_overhang=0.62, wheelbase=3.05, track_front=1.42, track_rear=1.42, wheel_radius=0.395, tyre_width=0.135,
    rim_radius=0.27, whitewalls=False, arch_front=0.44, arch_rear=0.44, arch_rear_flat=0.0,
    body=dict(
        start=0.30, end=4.20, half_width_max=0.84, sill_y=0.52, sill_in=0.03, wide_y=0.98, shoulder_in=0.020, floor_y=0.50, edge_radius=0.03, valance=(0.03, 0.20),
        half_width=[(0.30, 0.330), (0.6, 0.345), (1.40, 0.380), (1.62, 0.600), (1.78, 0.830), (2.2, 0.840), (4.0, 0.840), (4.20, 0.800)],
        shoulder_y=[(0.30, 1.120), (1.40, 1.170), (1.62, 1.250), (1.80, 1.300), (4.20, 1.300)],
        crown_in=[(0.30, 0.060), (1.40, 0.060), (1.70, 0.035), (4.20, 0.030)],
        crown_y=[(0.30, 1.215), (1.40, 1.265), (1.62, 1.310), (1.80, 1.335), (4.20, 1.335)],
        deck_edge_x=[(0.30, 0.25), (1.40, 0.30), (1.62, 0.52), (1.80, 0.76), (4.20, 0.74)],
        deck_edge_y=[(0.30, 1.225), (1.40, 1.275), (1.62, 1.320), (1.80, 1.345), (4.20, 1.345)],
        deck_y=[(0.30, 1.230), (1.40, 1.280), (1.62, 1.325), (1.80, 1.350), (4.20, 1.350)],
        front_lean=[(0.55, 0.0), (0.80, 0.0), (1.00, 0.0), (1.20, 0.02)],
        rear_lean=[(0.55, 0.0), (0.90, 0.0), (1.30, 0.03)],
        front_bow=(0.02, 3.0), rear_bow=(0.03, 3.0)),
    fenders=[
        dict(start=0.18, end=1.78, inner_x=[(0.18, 0.46), (0.62, 0.48), (1.2, 0.52), (1.78, 0.62)], outer_x=[(0.18, 0.80), (0.62, 0.875), (1.2, 0.870), (1.78, 0.880)],
             top_y=[(0.18, 0.700), (0.40, 0.835), (0.62, 0.870), (0.95, 0.820), (1.35, 0.680), (1.78, 0.575)], bottom_y=[(0.18, 0.62), (0.40, 0.55), (0.9, 0.52), (1.78, 0.545)],
             mid_y=0.74, nose=0.25, tail=0.30, taper=0.95, square=3.0, tuck=0.01),
        dict(start=3.20, end=4.28, inner_x=[(3.20, 0.66), (3.67, 0.66), (4.28, 0.64)], outer_x=[(3.20, 0.880), (3.67, 0.880), (4.28, 0.840)],
             top_y=[(3.20, 0.575), (3.42, 0.780), (3.67, 0.870), (3.95, 0.840), (4.28, 0.650)], bottom_y=[(3.20, 0.545), (3.67, 0.52), (4.28, 0.60)],
             mid_y=0.70, nose=0.30, tail=0.35, square=3.0, tuck=0.01)],
    cabin=dict(
        belt=[(1.80, 0.0), (1.805, 0.50), (1.82, 0.795), (1.92, 0.800), (2.80, 0.800), (2.90, 0.800), (3.78, 0.800), (4.06, 0.795), (4.10, 0.50), (4.105, 0.0)],
        rail=[(1.84, 0.0, 1.805), (1.845, 0.50, 1.803), (1.86, 0.770, 1.798), (1.96, 0.772, 1.798), (2.80, 0.772, 1.800), (2.90, 0.772, 1.800), (3.78, 0.772, 1.798),
              (4.01, 0.770, 1.795), (4.05, 0.50, 1.800), (4.055, 0.0, 1.802)],
        segments=[("glass", dict(split=True)), "same", ("pillar",), ("glass", {}), ("pillar",), ("glass", dict(dividers=[0.62])), ("pillar",), ("glass", {}), "same"],
        belt_y=1.35, crown=0.035, spine=0.30, dome=3.0, drip_look=BODY, lining=cloth(0.20, 0.18, 0.15), headliner=cloth(0.40, 0.37, 0.31)),
    interior=dict(cloth=cloth(0.22, 0.20, 0.17), trim=cloth(0.20, 0.18, 0.15), piping=cloth(0.26, 0.23, 0.19), dash=look(METAL, (0.12, 0.10, 0.08), 0.4), floor_y=0.56,
                  driver=(0.33, 0.98, 2.50), rear=(0.33, 0.98, 3.45), seat_half=0.62, rear_half=0.62, doors=[2.30, 3.30], dash_at=(1.90, 1.34, 0.70), wheel=(2.18, 1.36),
                  wheel_look=cloth(0.06, 0.05, 0.04), mirror=(1.92, 1.82), shelf=(3.90, 4.02, 1.36, 0.60)),
    front_bumper=dict(half_width=0.820, y=0.560, height=0.055, wrap=0.02, bow=0.02, guards=[]),
    rear_bumper=dict(half_width=0.800, y=0.560, height=0.055, wrap=0.02, bow=0.02, guards=[]),
    grille=dict(kind="bars", half=0.265, low=0.640, high=1.175, p=6.0, rows=0, columns=17, bar=0.005, surround=0.034),
    headlights=dict(x=0.520, y=1.010, s=0.200, visor=0.0, ring=0.115, deep=0.20),
    tail_lights=dict(x=0.640, y=0.820, s=4.200, size=(0.035, 0.035, 0.030), out=0.1),
    seams=dict(side=[[(1.95, 1.340), (1.95, 0.56)], [(2.85, 1.340), (2.85, 0.56)], [(3.78, 1.340), (3.78, 0.56)]],
               top=[[(0.36, 0.0), (1.0, 0.0), (1.58, 0.0)], [(0.38, 0.30), (1.56, 0.34)]]),
    mouldings=[dict(points=[(1.80, 1.300), (3.0, 1.300), (4.15, 1.300)], width=0.012, height=0.006, taper_front=0.02, taper_rear=0.02)],
    handles=[(2.75, 1.180), (3.68, 1.180)], mirror=dict(s=1.84, y=1.36), wipers=dict(s=1.82, x=(0.30,), y=1.86, length=0.24, slope=-1.2),
    ornament=dict(s=0.32, length=0.10, wings=False), plate_front=(0.0, 0.640), plate_rear=(-0.40, 0.780), exhaust=(0.42, 0.40),
    extras=None, clutch=True, tones=(twenties_tone, [WHITE]), plate=dict(state="KASKAW", ground=(0.05, 0.05, 0.05), letters=(0.78, 0.66, 0.30)))


# ---------------------------------------------------------------------------------------------
# The police's and the ambulance: the same cars, black with white front doors and roof, or white all over.

PAINTER = "assets/fonts/archivoblack/ArchivoBlack-Regular.ttf"


def white_doors(s0, s1):
    return lambda s, x, y, up: np.where((s > s0) & (s < s1), 1, 0)


CRESTWAY_PATROL = variant(
    CRESTWAY, slug="garland-crestway-patrol", whitewalls=False, body=dict(crestway_body(), cuts=[1.86, 2.84]), tones=(white_doors(1.86, 2.84), [WHITE]),
    cabin=dict(CRESTWAY["cabin"], roof_look=WHITE), ornament=dict(CRESTWAY["ornament"]), aerial=(1.35, -0.74),
    extras=fitted(roof=(2.72, 1.545), siren_at=(0.62, 0.70), spot=(1.98, 0.83, 1.085), whip=(4.42, 0.70),
                  words=[("POLICE", PAINTER, 2.35, 0.605, 0.115), ("CITY OF SPRINGFIELD", PAINTER, 2.35, 0.480, 0.036)]))

FLEETWAY_PATROL = variant(
    FLEETWAY, slug="garland-fleetway-patrol", body=dict(FLEETWAY["body"], cuts=[1.93, 2.81]), tones=(white_doors(1.93, 2.81), [WHITE]),
    cabin=dict(FLEETWAY["cabin"], roof_look=WHITE),
    extras=fitted([FLEETWAY["extras"]], roof=(2.75, 1.672), siren_at=(0.62, 0.62), spot=(2.06, 0.76, 1.20), whip=(4.25, 0.50),
                  words=[("POLICE", PAINTER, 2.40, 0.770, 0.105), ("CITY OF SPRINGFIELD", PAINTER, 2.40, 0.655, 0.034)]))

ESTATE_AMBULANCE = variant(
    CRESTWAY_ESTATE, slug="garland-crestway-ambulance", whitewalls=False, cabin=dict(CRESTWAY_ESTATE["cabin"], roof_look=WHITE),
    extras=fitted(roof=(2.40, 1.545), siren_at=(0.62, 0.70), whip=(1.45, 0.76), words=[("AMBULANCE", PAINTER, 2.62, 0.590, 0.100)]))

TWENTIES_PATROL["extras"] = fitted([running_boards([(1.78, 3.20, 0.66, 0.90, 0.540)], (0.24, 0.34, 0.52, 0.64))], siren_at=(0.70, 0.60),
                                   words=[("POLICE", PAINTER, 2.40, 1.000, 0.105, look(PLAIN, (0.70, 0.56, 0.25))),
                                          ("SHY TOWN", PAINTER, 2.40, 0.880, 0.040, look(PLAIN, (0.70, 0.56, 0.25)))])

MODELS = [CRESTWAY, CRESTWAY_COUPE, CRESTWAY_ESTATE, FORTYNINER, REGENT, FLEETWAY, HAULER, CRESTWAY_PATROL, FLEETWAY_PATROL, ESTATE_AMBULANCE, TWENTIES_PATROL]
