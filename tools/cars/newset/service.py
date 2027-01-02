"""Turns one of vvslov's city service vehicles (city-service-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json;
guide in city-service-handoff.zip) into the game's packs: the same three files heavy.py writes for the heavy set
(<slug>.carpack, <slug>.near.carpack, <slug>.parts), read by the same game code.

    python3 tools/cars/newset/service.py /path/to/citybus [--out assets/cars] --slug prairie-coach-metroline-40

What is different from the heavy set, and handled here (heavy.py does the packs):
  - The files describe the axles the cars' way (front_axle_z, rear_axle_z, track_front, tyre with rear_twin):
    turned into heavy.py's axle list.
  - `track` tables (a roll-up door's slats, a cab's tilt rams, a liftgate's rams): rows in equal steps of the
    piece's control, each a move and a turn about +x through the pivot. Written as `path NAME ...` lines.
  - A sliding door's `path` (out from the body, then back along it): turned into a track the same way.
  - Each vehicle's equipment on job controls of its own (JOBS below): what the game's switches move.

No Blender needed. The files stand nose +Z, up +Y, left +X, on the ground: the game's frame.
"""
import argparse
import re
import json
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from heavy import convert_heavy, write_heavy_parts, table_share  # noqa: E402,F401

# Each vehicle's equipment: piece -> (driver word, table of control -> share of the piece's travel, or None).
# Anything a vehicle doesn't list: the cab's own pieces by name, lockers and back doors on the trunk switch.
JOBS = {
    # The liftgate (the file's notes): arms up about 12 degrees, the platform swung out until it's level, then the
    # flap unfolded; the rams follow the arms by their track.
    "mover": {
        "lift_arms": ("work:liftgate", None),
        "lift_platform": ("work:liftgate", None),
        "lift_flap": ("work:liftgate", None),
        "lift_ram_L_barrel": ("work:liftgate", None), "lift_ram_L_rod": ("work:liftgate", None),
        "lift_ram_R_barrel": ("work:liftgate", None), "lift_ram_R_rod": ("work:liftgate", None),
    },
    # A cab-over's cab tilts forward on its rams for the engine: the hood switch.
    "cabover": {"cab": ("hood", None), "cab_ram_L": ("hood", None), "cab_rod_L": ("hood", None),
                "cab_ram_R": ("hood", None), "cab_rod_R": ("hood", None)},
    # The plumber's roof ladder comes down off its rack on a switch of its own.
    "workvan": {"ladder_drop": ("work:ladder", None)},
}

def seq(*pts):
    """A table: (control, share of the piece's travel) pairs."""
    return [[float(a), float(b)] for a, b in pts]


# The Redline service trucks (redline-service-models-*.zip, the old catalogue's own trucks redrawn).
JOBS.update({
    # Rear packer: the cart tippers on the tailgate; the packing cycle (the file's notes: the sweep panel swings back,
    # the slide panel comes down, the sweep pulls the hopper's load forward, the slide goes up, the sweep home);
    # dumping at the transfer station: latches aside, tailgate up, the ejector pushes the load out.
    "packer": {
        "tipper_L": ("work:tipper", None), "tipper_R": ("work:tipper", None),
        "blade_2": ("work:pack", seq((0, 0), (0.2, 1), (0.4, 1), (0.6, -46 / 95), (0.8, -46 / 95), (1, 0))),
        "blade_1": ("work:pack", seq((0, 0), (0.2, 0), (0.4, 1), (0.6, 1), (0.8, 0), (1, 0))),
        "latch_L": ("work:tailgate", seq((0, 0), (0.15, 1), (1, 1))),
        "latch_R": ("work:tailgate", seq((0, 0), (0.15, 1), (1, 1))),
        "tailgate": ("work:tailgate", seq((0, 0), (0.15, 0), (1, 1))),
        "eject_stage_1": ("work:eject", seq((0, 0), (0.34, 1), (1, 1))),
        "eject_stage_2": ("work:eject", seq((0, 0), (0.34, 0), (0.67, 1), (1, 1))),
        "ejector": ("work:eject", seq((0, 0), (0.67, 0), (1, 1))),
    },
    # Sweeper: the brooms down and spinning while it works; the hopper up on its mast and tipped to empty.
    "sweeper": {
        "broom_main_arm": ("work:brooms", None), "arm_side_L": ("work:brooms", None), "arm_side_R": ("work:brooms", None),
        "broom_main": ("work:spin_broom", {"degrees": 360.0}), "broom_side_L": ("work:spin_broom", {"degrees": 360.0}),
        "broom_side_R": ("work:spin_broom", {"degrees": -360.0}),
        "mast_1": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))), "mast_2": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))),
        "hopper_lift": ("work:hopper", seq((0, 0), (0.6, 1), (1, 1))),
        "hopper": ("work:hopper", seq((0, 0), (0.7, 0), (1, 1))), "hopper_lid": ("work:hopper", seq((0, 0), (0.62, 0), (0.75, 1), (1, 1))),
        "joystick_hopper": ("work:hopper", seq((0, 0), (0.1, 1), (0.9, 1), (1, 0))),
        "steer_rear": ("steer", {}),
        "conveyor_belt": ("fixed", {}),
    },
    # Rollback: the bed slides back first (clear of the cab guard), then tilts, then runs the rest of the way down.
    "rollback": {
        "bed_slide": ("work:deck", seq((0, 0), (0.15, 0.2), (0.45, 0.2), (1, 1))),
        "bed_tilt": ("work:deck", seq((0, 0), (0.15, 0), (0.45, 1), (1, 1))),
        "winch_drum": ("work:spin_winch", {"degrees": 360.0}), "winch_cable": ("fixed", {}), "hook": ("fixed", {}),
    },
    # Patcher: the arrow board up first, the lids open, the augers turning and the gate open to the chute.
    "patcher": {
        "arrow_board": ("work:arrow", None),
        "box_lid": ("work:lids", None), "box_lid_R": ("work:lids", None),
        "gate": ("work:lids", seq((0, 0), (0.6, 0), (1, 1))),
        "auger_L": ("work:spin_auger", {"degrees": 360.0}), "auger_R": ("work:spin_auger", {"degrees": -360.0}),
        "chute": ("work:chute", None),
    },
    # Bucket truck: the crane controls the boom trucks use (Cars.cpp keeps the safe order): outriggers, the lower
    # boom ("boom"), the turret ("slew"), the upper boom ("reach"); the bucket hangs level.
    "buckettruck": {
        "outrigger_FL": ("work:outriggers", None), "outrigger_RL": ("work:outriggers", None),
        "outrigger_FR": ("work:outriggers", None), "outrigger_RR": ("work:outriggers", None),
        "turret": ("work:slew", None), "boom_1": ("work:boom", None), "boom_2": ("work:reach", None),
        "ram_upper_A": ("work:reach", None), "ram_upper_B": ("work:reach", None),
        "bucket": ("level", {}),
    },
    # Plow: the blade down onto the road, angled either way; the wing out; the spreader's chain, gate and spinner.
    "plow": {
        "plow_lift": ("work:plow", None), "plow_blade": ("work:angle", None), "trip_edge": ("fixed", {}),
        "wing_post": ("work:wing", seq((0, 0), (0.5, 1), (1, 1))), "wing_plow": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "wing_arm_1": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))), "wing_arm_2": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "wing_arm_3": ("work:wing", seq((0, 0), (0.5, 0), (1, 1))),
        "spinner": ("work:spin_spread", {"degrees": 360.0}), "conveyor_chain": ("fixed", {}),
        "feed_gate": ("work:spread", None), "spreader_chute": ("fixed", {}),
    },
    # School bus: the entry doors (door1, the kerb side), the stop arm and crossing arm (CityServices' stop arm).
    "schoolbus": {
        "door_entry_F": ("work:entry", None), "door_entry_R": ("work:entry", None),
        "stop_arm": ("work:stoparm", None), "crossing_arm": ("work:stoparm", None),
        "door_emergency": ("trunk", {}),
    },
    # Live trucks: the mast up (its sections in turn), the head and dish aimed; the satellite truck's dish.
    "livetruck": dict(
        {"mast_%d" % k: ("work:mast", seq((0, 0), ((k - 1) / 7.0, 0), (k / 7.0, 1), (1, 1))) for k in range(1, 8)},
        mast_head=("work:aim", None), mast_dish=("work:tilt", None),
        dish_turn=("work:aim", None), dish=("work:mast", None), dish_feed=("work:mast", None),
        generator=("work:generator", None)),
    # Ice cream van: the awning out, the counter folded down, the serving window open; the cone on the roof turns.
    "melty": {
        "awning": ("work:serve", None), "counter_outside": ("work:serve", None),
        "counter_bracket_R": ("work:serve", None), "counter_bracket_F": ("work:serve", None),
        "window_serving": ("work:serve", None), "cone": ("work:spin_cone", {"degrees": 360.0}),
        "door_front_L": ("door0", {}),
    },
    # Mail truck: the driver's sliding door, the cargo door, the roll-up back door.
    "mailtruck": {"door_front_L": ("door0", {}), "door_cargo": ("door2", {})},
    # Ambulance and the medical examiner's van: the cot rolls out of the back once the back doors are open.
    "ambulance": {"cot": ("work:cot", None), "cot_legs_front": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))),
                  "cot_legs_rear": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))), "door_side": ("door3", {})},
    "removal": {"cot": ("work:cot", None), "cot_legs_front": ("work:cot", seq((0, 0), (0.8, 0), (1, 1))),
                "cot_legs_rear": ("work:cot", seq((0, 0), (0.8, 0), (1, 1)))},
    # Pumper: the pump panel, the deck gun turned and raised, the hoses off the bed, the ladder off its rack,
    # the siren's rotor; the cab tilts on the hood switch.
    "vanguard": {
        "pump_door": ("work:pump", None), "monitor": ("work:monitor", None), "monitor_tip": ("work:monitor_tip", None),
        "hose_supply": ("work:hoses", None), "hose_attack_L": ("work:hoses", None), "hose_attack_R": ("work:hoses", None),
        "hose_crosslay_1": ("fixed", {}), "hose_crosslay_2": ("fixed", {}),
        "ladder": ("work:ladder", None), "ladder_fly": ("fixed", {}), "siren_rotor": ("work:spin_siren", {"degrees": 360.0}),
        "cab": ("hood", None), "cab_ram_L": ("hood", None), "cab_rod_L": ("hood", None),
        "cab_ram_R": ("hood", None), "cab_rod_R": ("hood", None), "bumper_lid": ("trunk", {}), "bell": ("fixed", {}),
    },
})

# The refuse trucks and the aerial (city-service-models: each file's notes give the order of its moves).
CAB_TILT = {"cab": ("hood", None), "cab_ram_L": ("hood", None), "cab_rod_L": ("hood", None),
            "cab_ram_R": ("hood", None), "cab_rod_R": ("hood", None)}
# Emptying the body at the tip: the tailgate locks off, the tailgate up, then the body tipped on its hoist.
TIP = seq((0, 0), (0.1, 0), (0.4, 1), (1, 1))
SIDE_EMPTY = {
    "tailgate_lock_L": ("work:eject", seq((0, 0), (0.1, 1), (1, 1))), "tailgate_lock_R": ("work:eject", seq((0, 0), (0.1, 1), (1, 1))),
    "tailgate": ("work:eject", TIP), "tailgate_ram_L_barrel": ("work:eject", TIP), "tailgate_ram_L_rod": ("work:eject", TIP),
    "tailgate_ram_R_barrel": ("work:eject", TIP), "tailgate_ram_R_rod": ("work:eject", TIP),
}
# One cart (the "cart" cycle, 0 to 1 and round again): the arm slides out to the kerb, the grips close about 60
# degrees, the slides come back in to 0.3 m, the arm lifts the cart over (170 of its 172 degrees) and shakes it out,
# then back down, the grips open, the arm home.
GRIP = seq((0, 0), (0.25, 0), (0.33, 60 / 78), (0.85, 60 / 78), (0.93, 0), (1, 0))
SLIDE = seq((0, 0), (0.22, 1), (0.33, 1), (0.45, 0.3 / 1.1), (0.88, 0.3 / 1.1), (1, 0))
LIFT = seq((0, 0), (0.45, 0), (0.6, 170 / 172), (0.68, 170 / 172), (0.83, 0), (1, 0))
# One bin (the front loader's "bin" cycle): the forks down flat, in under the bin's pockets, the arms up over the cab
# with the forks folding back to keep the bin upright, tipped into the hopper, and back down.
FORKS = seq((0, 0), (0.12, 1), (0.3, 1), (0.7, 0.25), (0.78, -0.15), (0.84, 0.25), (0.95, 1), (1, 0))
ARMS = seq((0, 0), (0.3, 0), (0.7, 1), (0.84, 1), (0.95, 0), (1, 0))
JOBS.update({
    "sideloader": dict(CAB_TILT, **SIDE_EMPTY, **{
        "arm_slide_1": ("work:cart", SLIDE), "arm_carriage": ("work:cart", SLIDE), "arm_lift": ("work:cart", LIFT),
        "grip_F": ("work:cart", GRIP), "grip_R": ("work:cart", GRIP),
        # Packing: the panel's three stages back in turn, and home.
        "pack_stage_1": ("work:pack", seq((0, 0), (0.17, 1), (0.83, 1), (1, 0))),
        "pack_stage_2": ("work:pack", seq((0, 0), (0.17, 0), (0.33, 1), (0.67, 1), (0.83, 0), (1, 0))),
        "packer": ("work:pack", seq((0, 0), (0.33, 0), (0.5, 1), (0.67, 0), (1, 0))),
        "body_tilt": ("work:eject", seq((0, 0), (0.4, 0), (1, 1))),
        "hoist_L_barrel": ("work:eject", seq((0, 0), (0.4, 0), (1, 1))), "hoist_L_rod": ("work:eject", seq((0, 0), (0.4, 0), (1, 1))),
        "hoist_R_barrel": ("work:eject", seq((0, 0), (0.4, 0), (1, 1))), "hoist_R_rod": ("work:eject", seq((0, 0), (0.4, 0), (1, 1))),
    }),
    "frontloader": dict(CAB_TILT, **SIDE_EMPTY, **{
        "forks": ("work:bin", FORKS), "fork_ram_L_barrel": ("work:bin", FORKS), "fork_ram_L_rod": ("work:bin", FORKS),
        "fork_ram_R_barrel": ("work:bin", FORKS), "fork_ram_R_rod": ("work:bin", FORKS),
        "arms": ("work:bin", ARMS), "arm_ram_L_barrel": ("work:bin", ARMS), "arm_ram_L_rod": ("work:bin", ARMS),
        "arm_ram_R_barrel": ("work:bin", ARMS), "arm_ram_R_rod": ("work:bin", ARMS),
        "hopper_cover": ("work:bin", seq((0, 0), (0.55, 0), (0.68, 1), (0.88, 1), (0.95, 0), (1, 0))),
        # Emptying: the ejector's four stages and the packer push the load out of the opened tail.
        **{"eject_stage_%d" % k: ("work:eject", seq((0, 0), (0.4 + 0.12 * (k - 1), 0), (0.4 + 0.12 * k, 1), (1, 1))) for k in range(1, 5)},
        "packer": ("work:pack", seq((0, 0), (0.5, 1), (1, 0))),
    }),
    # The aerial: the outriggers out and their legs down first, the ladder lifted from its cradle, the turntable
    # turned, the ladder raised (its rams follow) and its three fly sections run out 7.35 m each (107 ft in all);
    # the waterway's monitor at the tip.
    "ladder": dict(CAB_TILT, **{
        "outrigger_L": ("work:outriggers", seq((0, 0), (0.6, 1), (1, 1))), "outrigger_R": ("work:outriggers", seq((0, 0), (0.6, 1), (1, 1))),
        "outrigger_leg_L": ("work:outriggers", seq((0, 0), (0.6, 0), (1, 0.42 / 0.44))),
        "outrigger_leg_R": ("work:outriggers", seq((0, 0), (0.6, 0), (1, 0.42 / 0.44))),
        "turntable": ("work:slew", None),
        "ladder_base": ("work:boom", None),
        "ladder_ram_L_barrel": ("work:boom", None), "ladder_ram_L_rod": ("work:boom", None),
        "ladder_ram_R_barrel": ("work:boom", None), "ladder_ram_R_rod": ("work:boom", None),
        "ladder_2": ("work:reach", seq((0, 0), (1 / 3, 1), (1, 1))),
        "ladder_3": ("work:reach", seq((0, 0), (1 / 3, 0), (2 / 3, 1), (1, 1))),
        "ladder_4": ("work:reach", seq((0, 0), (2 / 3, 0), (1, 1))),
        "monitor_turn": ("work:monitor", None), "monitor_nozzle": ("work:monitor_tip", None),
        "siren_rotor": ("work:spin_siren", {"degrees": 360.0}), "bumper_lid": ("trunk", {}), "bell": ("fixed", {}),
    }),
})

# Moves the files leave unmeasured (a slide with no axis or no length, a turn with no stops), filled in from the
# notes: the ladder's fly sections slide out along it, the outriggers out to the sides, the turntable turns half a
# turn either way (the boom trucks' slew), the front loader's hopper cover slides across.
PATCH = {
    "ladder": {"ladder_2": {"axis": [0.0, 0.0, 1.0], "slide": 7.35}, "ladder_3": {"axis": [0.0, 0.0, 1.0], "slide": 7.35},
               "ladder_4": {"axis": [0.0, 0.0, 1.0], "slide": 7.35},
               "outrigger_L": {"axis": [1.0, 0.0, 0.0], "slide": 1.5}, "outrigger_R": {"axis": [-1.0, 0.0, 0.0], "slide": 1.5},
               "turntable": {"open": 180.0, "back": 180.0}},
    "frontloader": {"hopper_cover": {"axis": [1.0, 0.0, 0.0], "slide": 1.8}},
}

# City buses: both pairs of doors open at a stop (front and back on the kerb side), the front kneels (CONTROLS:
# no piece of its own, the game lowers the corner), the wheelchair ramp flips out of the front door and the flip seats
# fold up for the chair, the bike rack folds down; the driver's cab door.
BUS = {
    "door_front_F": ("work:doors", None), "door_front_R": ("work:doors", None),
    "door_rear_F": ("work:doors_rear", None), "door_rear_R": ("work:doors_rear", None),
    "door_middle_F": ("work:doors_rear", None), "door_middle_R": ("work:doors_rear", None),
    "ramp": ("work:ramp", None), "flip_seat_L": ("work:ramp", None), "flip_seat_R": ("work:ramp", None),
    "bike_rack": ("work:bikes", None), "bike_arm_1": ("work:bikes", seq((0, 0), (0.6, 0), (1, 1))),
    "bike_arm_2": ("work:bikes", seq((0, 0), (0.6, 0), (1, 1))),
    "driver_door": ("door0", {}), "window_driver": ("fixed", {}), "sun_blind": ("fixed", {}),
    "hatch_1": ("fixed", {}), "hatch_2": ("fixed", {}), "hatch_3": ("fixed", {}), "hatch_4": ("fixed", {}),
    "arm_tie": ("steerslide", {}), "driveshaft": ("spin:drive", {"degrees": 1.0}),
    "turntable_floor": ("fixed", {}),
}
JOBS.update({"citybus": dict(BUS), "articbus": dict(BUS)})

# The Pop-Top 10 folding camper (rvs-models-5, built set up in camp): one job control, `camp`, 0 packed for the road,
# 1 set up. Setting up (the file's notes, the real one's order): the crank winds the roof up on its three lifts (the
# first half), then the two bunks slide out (the second). The canvas folds down into the box under the roof and the end
# tents go in with their bunks, so packed nothing of it shows (each tent piece follows a track: in with its bunk, then
# down into the box).
_CAMP_ROOF = seq((0, 1), (0.5, 0), (1, 0))   # (share of the lift's travel down: down when packed)
_CAMP_BUNK = seq((0, 1), (0.5, 1), (1, 0))   # (share of the bunk's slide in)
_TENT_DOWN = 0.95                            # how far the canvas folds down into the box (m: about its height)


def _tent(z=0.0):
    """A tent piece's track, shut (set up) to packed in equal steps: in with its bunk by z, then down into the box."""
    return {"table": seq((0, 1), (1, 0)), "track": [[0, 0, 0, 0], [0, 0, z, 0], [0, -_TENT_DOWN, z, 0]]}


JOBS["rvpop"] = {
    "lift_1": ("work:camp", _CAMP_ROOF), "lift_2": ("work:camp", _CAMP_ROOF), "lift_3": ("work:camp", _CAMP_ROOF),
    "lift_crank": ("work:camp", {"table": _CAMP_ROOF, "degrees": 360.0 * 24}),  # (about 24 turns of the crank)
    # (the roof and its vent ride on the top lift: on the control too, so they're cut out of the far bodies with it)
    "roof": ("work:camp", {"slide": 0.0, "table": _CAMP_ROOF}), "roof_vent": ("work:camp", {"degrees": 0.0, "table": _CAMP_ROOF}),
    "bed_front": ("work:camp", _CAMP_BUNK), "bed_rear": ("work:camp", _CAMP_BUNK),
    "tent_front": ("work:camp", _tent(-1.56)), "tent_poles_F": ("work:camp", _tent(-1.56)),
    "tent_rear": ("work:camp", _tent(1.24)), "tent_poles_R": ("work:camp", _tent(1.24)),
    "tent_sides": ("work:camp", _tent()), "tent_door": ("work:camp", _tent()), "tent_cord": ("work:camp", _tent()),
    "tent_lantern": ("work:camp", _tent()), "tent_cups": ("work:camp", _tent()),
}

# Job controls a vehicle has with no piece of its own to move (the game acts on them: a bus's kneel).
CONTROLS = {"citybus": ["kneel"], "articbus": ["kneel"]}

# News trucks: one file, four stations (the game's four catalogue entries): each keeps its own livery and hides the
# others' (and the mast or the dish, as the file's variants say).
VARIANTS = {"livetruck": {"chevrolay-excess-3500-live-truck-wgn-ope-9": "channel9",
                          "chevrolay-excess-3500-live-truck-eyewitless-7": "action7",
                          "chevrolay-excess-3500-live-truck-nbsee-5": "news5",
                          "chevrolay-excess-3500-sng-truck-faux-32": "ktv32"}}

# The lock the tyres clear (check_heavy.py: at rest and 5 cm up, lock to lock), where the file's is more: the
# vans' tyres meet their strut towers past 29 degrees, the cab-over's its cab step past 32.
LOCK = {"rvbell": 24.0, "bagtug": 28.0, "beltloader": 30.0, "apronbus": 30.0, "medlift": 32.0, "parcelvan": 29.0, "workvan": 29.0, "paxvan": 29.0, "prisonvan": 29.0, "cabover": 32.0,
        "ambulance": 30.0, "kennel": 30.0, "removal": 29.0, "livetruck": 29.0, "schoolbus": 34.0, "melty": 40.0,
        "mailtruck": 39.0}

# A back wheel the file's one tyre size doesn't fit (the sweeper's small steered twin at the tail, measured).
REAR_TYRE = {"sweeper": {"radius": 0.383, "width": 0.25, "rim_radius": 0.2286},
             # The tug's back wheels are bigger than its front ones (measured on the model: 0.324 m, 7.5" wide, the
             # rim and its brake out to 0.167 m).
             "bagtug": {"radius": 0.324, "width": 0.19, "rim_radius": 0.167}}
# Axles where the model's wheels are, when the file's figures are off (m, front and back, after tug_alone):
# the tug's file puts both 4 cm behind its wheels.
AXLE_AT = {"bagtug": (0.801, -0.72)}
# The power cart's file gives a 2.54 m track; its wheels stand 1.27 m apart (0.635 either side).
TRACK = {"gpu": 1.27}

# The bump the tyres clear where the file's (half its travel) is more: the prisoner van's cell floor sits lower over
# its back wheels.
# The airport set's machines (12-26): the Kessel machines' files give 3-5 cm of travel (the real ones ride on their tyres),
# which left them on their stops over a kerb cut or a parking-lot bump; the apron bus and the lift truck rode on
# theirs too over the lot bump.
# How far a wheel hangs below rest (m), where the file's own drawing allows less than a truck's 9 cm: the Kessel tug's
# and belt loader's back axles are bolted to the frame (as on the real machines), with only the tyres' give.
DROOP = {"bagtug": 0.044, "beltloader": 0.03}
# A tug handed over with its train behind it: the pieces left off (drawbars, carts, their wheels and loads).
TRAIN = {"bagtug": ("drawbar_", "cart_")}
BUMP_AIRPORT = {"bagtug": 0.06, "beltloader": 0.06, "uldloader": 0.06, "apronbus": 0.05, "stairs": 0.05, "medlift": 0.07}
BUMP = {**BUMP_AIRPORT, "prisonvan": 0.07, "sideloader": 0.05, "frontloader": 0.05, "schoolbus": 0.055, "melty": 0.055, "mailtruck": 0.065, "rollback": 0.075,
        # The "any kind" set's old buses (12-27): their arches leave 4-5.5 cm of bump (the Duchess's front at full lock).
        "akdoubledeck": 0.045, "akdecocoach": 0.055,
        # The RVs (12-27): what their arches leave at full bump (the Fjell's front flares 5 cm over its tyres pushed up, so its
        # body goes up 4 cm for the 8.5 cm an 18-tonne truck needs over a parking-lot bump; the
        # Second Bell's front tyre meets its hood's skirt pushed up at full lock: 24 degrees, and its body 2 cm up).
        "rvbw34": 0.06, "rvbell": 0.05, "rvmer": 0.063, "rvnoct": 0.063, "rvfjell": 0.045}

CAB = {"door_front_L": "door0", "door_front_R": "door1", "door_rear_L": "door2", "door_rear_R": "door3",
       "window_L": "window0", "window_R": "window1", "hood": "hood", "steering_wheel": "steer", "gear_lever": "gear",
       "pedal_brake": "pedal:brake", "pedal_throttle": "pedal:throttle", "pedal_drive": "pedal:throttle", "needle_speed": "needle:speed",
       "needle_tach": "needle:tach", "fuel_flap": "flap"}


def prepare(spec, key="", slug=None):
    """The cars' way of giving axles -> heavy.py's list (a front steer axle, a back axle: twin tyres or not)."""
    r = spec["redline"]
    r["own_jobs"] = key in JOBS  # (heavy.py leaves its tailgate on its job control)
    import convert
    convert.DROP = set()
    variant = VARIANTS.get(key, {}).get(slug)
    if variant:
        vs = r["variants"]
        keep = vs[variant]["livery"]
        drop = set(vs[variant].get("hide", []))
        drop |= {n for n in r["moving"] if n.startswith("livery_") and not n.startswith(keep)}
        convert.DROP = drop
        for n in drop:
            r["moving"].pop(n, None)
    if key in TRAIN:  # (the carts it pulls are towed vehicles of their own: off the driven tug)
        cut = {n for n in r["moving"] if n.startswith(TRAIN[key])}
        convert.DROP |= cut
        for n in cut:
            r["moving"].pop(n, None)
        p = r["points"]
        r["size"] = [round(p["tow_front"][2] - p["tow_rear"][2] + 0.1, 4)] + list(r["size"][1:])
    for name, fill in PATCH.get(key, {}).items():
        r["moving"][name].update(fill)
        r["moving"][name].pop("motion", None)
    if key in LOCK:
        r["steer_lock"] = min(float(r["steer_lock"]), LOCK[key])
    if key == "rvpop":
        # The roof's three lifts nest, each riding 0.42 m down on the one under it, the roof on the top one (the
        # model's own parents): a plain slide each, not the van door's carriage-and-door track anykind makes of them.
        for name, down in (("lift_1", 0.42), ("lift_2", 0.42), ("lift_3", 0.42)):
            m = r["moving"][name]
            m.pop("path", None)
            m.pop("parent", None)
            m["track"] = [[0.0, -down * k / 24.0, 0.0, 0.0] for k in range(25)]
        r["moving"]["roof"].pop("path", None)
        r["moving"]["roof"]["parent"] = "lift_3"
    for k, v in TRACK.items():  # (a file's track twice its wheels' spread)
        if key == k:
            r["track_front"] = r["track_rear"] = v
    if r.get("drive") == "none":  # a towed cart: nobody rides it (its "seats" are where one stands to work it)
        r["seats"] = {}
    if key in BUMP_AIRPORT:  # (the travel heavy.py writes is the least of the bump and the file's figure)
        r["suspension_travel"] = max(float(r.get("suspension_travel", 0.0)), BUMP_AIRPORT[key] + BODY_LIFT.get(key, 0.0))
    if "axles" in r:
        return
    if key in AXLE_AT:
        r["front_axle_z"], r["rear_axle_z"] = AXLE_AT[key]
        r["wheelbase"] = AXLE_AT[key][0] - AXLE_AT[key][1]
    t = r["tyre"]
    rear_t = REAR_TYRE.get(key, t)
    rear_steer = r.get("steer_axle") == "rear"
    drive = r.get("drive", "rear")
    bump = BUMP.get(key, 0.5 * float(r.get("suspension_travel", 0.16))) + BODY_LIFT.get(key, 0.0)
    base = {"tyre_radius": t["radius"], "tyre_width": t["width"], "rim_radius": t["rim_radius"], "bump": bump,
            "droop": bump, "liftable": False, "wheel_centre_height": t["radius"]}
    twin = bool(t.get("rear_twin"))
    rear = dict(base, tyre_radius=rear_t["radius"], tyre_width=rear_t["width"], rim_radius=rear_t["rim_radius"],
                wheel_centre_height=rear_t["radius"])
    r["axles"] = [
        dict(base, name="F", z=r["front_axle_z"], track=r["track_front"], twin=False, twin_spacing=0.0,
             steering_lock_deg=0 if rear_steer else r["steer_lock"], driven=drive in ("front", "all", "awd", "4wd")),
        dict(rear, name="R", z=r["rear_axle_z"], track=r["track_rear"], twin=twin, twin_spacing=0.32 if twin else 0.0,
             steering_lock_deg=r["steer_lock"] if rear_steer else 0, driven=drive != "front"),
    ]
    if r.get("rear2"):
        # A third axle measured on its wheels (the RVs: a tandem's back pair, a 6x6's last axle, a coach's tag axle).
        a2 = r["rear2"]
        r["axles"].append(dict(r["axles"][1], name="R2", z=a2["z"], track=a2["track"], twin=a2["twin"],
                               twin_spacing=0.32 if a2["twin"] else 0.0, tyre_radius=a2["radius"], tyre_width=a2["width"],
                               rim_radius=a2["rim_radius"], wheel_centre_height=a2["radius"], steering_lock_deg=0))
    elif "axle_rear2" in r["moving"]:
        # A tandem (the refuse trucks, the vac and water trucks): the second back axle's beam gives its place.
        z2 = float(r["moving"]["axle_rear2"]["pivot"][2])
        r["axles"].append(dict(r["axles"][1], name="R2", z=z2, steering_lock_deg=0))


def driver_for(key):
    jobs = dict(JOBS.get(key, {}), **TRAIN_PIECES.get(key, {}))

    def driver(name, m, r, poses):
        if name.startswith(("knuckle_", "wheel_")):
            return None
        if name in jobs:
            word, tab = jobs[name]
            if isinstance(tab, dict):
                return word, dict(tab)
            return word, ({"table": tab} if tab else {})
        if name in CAB:
            return CAB[name], {}
        m2 = re.match(r"^(door_(?:front|rear)_[LR])_\d$", name)
        if m2:  # (a second leaf on the same doorway: the school bus's folding entry doors)
            return CAB[m2.group(1)], {}
        if name == "door_side":
            # The kerb side's sliding door: the back door on that side.
            return ("door3" if m["pivot"][0] < 0 else "door2"), {}
        if name.startswith("wiper") and name[5:].isdigit():
            return "wiper", {}
        if name.startswith("propshaft"):
            return "spin:drive", {"degrees": 1.0}
        # The steering's linkage slides across with the wheels (a ram on a back axle that doesn't steer stays put).
        if name.startswith(("arm_tie_rod", "arm_drag_link", "tie_rod", "drag_link", "arm_steer_ram")):
            return ("fixed", {}) if name.endswith("_rear") else ("steerslide", {})
        if name in ("fan", "pump_fan") or name.startswith("radiator_fan"):
            return "spin:engine", {"degrees": 1.0}
        if name in ("axle_front", "axle_rear", "axle_rear2"):
            return "wheel:" + name, {}
        if key.startswith("rv") and not name.startswith(("hatch_", "service_hatch", "garage_door", "engine_door",
                                                          "radiator_door", "nose_hatch", "door_back")):
            # The RVs' insides (lockers, drawers, beds, fridge, bath, slide-out rooms, levelling jacks): shut while
            # nobody can walk in to use them. Only the outside bays open with the trunk switch.
            return "fixed", {}
        motion = str(m.get("motion", ""))
        if motion.startswith("aims at its "):
            # A ram: barrel and rod aim at each other's pins (the partner: the other half's name).
            other = motion[len("aims at its "):].split(",")[0].strip()
            for end in ("_barrel", "_rod", "_tube"):
                if name.endswith(end):
                    return "aim:" + name[: -len(end)] + "_" + other, {}
        if name.startswith(("badge", "lettering", "livery", "load_")) or motion.startswith(("fixed", "loose", "moves with", "drawn", "free")):
            return "fixed", {}
        if motion in ("spin", "turns without end") or motion.startswith("spin along"):
            return "work:spin_" + name, {"degrees": 360.0}
        # Whatever opens from the outside to load or work it (back doors, roll-up doors, lockers, drawers, steps,
        # cell doors): the trunk switch.
        return "trunk", {}

    return driver


# Rest places moved, before anything is read (piece -> degrees turned or metres slid out at rest; the piece's travel
# shrinks by as much): the plow's stowed wing lay 114 mm inside its right back tyre, so it rests 7 degrees out from
# the side (its bracing arms with it, by their share of the swing), clear of the tyres at full bump.
REST = {"plow": [("wing_plow", 7.0), ("wing_arm_1", 7.0 / 40.0 * 20.6), ("wing_arm_2", 7.0 / 40.0 * 0.428),
                 ("wing_arm_3", 7.0 / 40.0 * 0.428)]}


# Chassis bits the steered front tyres would meet before the file's own lock: (box on the left side, mirrored to the
# right, and how far in towards the middle to move whatever loose part lies wholly inside it). The city buses' air
# spring brackets (iron, 14 cm blocks just behind the axle) and the drag link's back end stood 0.67-0.87 m out, in
# the tyres' way past 27 degrees; tucked in on the frame they clear the file's 42.
TUCK = {k: [((0.66, 0.58, 3.76), (0.82, 0.74, 3.88), 0.11), ((0.70, 0.52, 4.03), (0.78, 0.60, 4.11), 0.09),
            ((0.64, 0.27, 4.05), (0.88, 0.58, 5.69), 0.09)] for k in ("citybus", "articbus")}
# The loaders' lifted bodies (BODY_LIFT) bring the foot of the tandem's front hanger bracket (on the frame, ahead of the
# leading axle) 8 mm into its twin tyres' tread: the bracket goes 1.5 cm forward on the frame, clear of it.
TUCK["sideloader"] = [((0.55, 0.455, -1.17), (1.07, 0.905, -0.455), (0.0, 0.0, 0.015))]
TUCK["frontloader"] = [((0.55, 0.455, -1.375), (1.07, 0.905, -0.66), (0.0, 0.0, 0.015))]
# The step van's front leaf springs, their plates and the steering arms over the axle are in its body: they stay on
# the axle when the body goes up (moved down as much first), so the springs still sit on it and the steering arm
# stays out of the tyre's way at lock.
TUCK["melty"] = [((0.36, 0.43, 2.09), (0.92, 0.59, 2.50), (0.0, -0.03, 0.0))]
# The tug's file has a second set of back wheel bolts in its body, a few mm outboard of the wheels' own: they would
# stay put while the wheels turn and hang, so they go ("cut": each loose part folded to a point).
TUCK["bagtug"] = [((0.555, 0.15, -0.95), (0.63, 0.45, -0.55), "cut"),
                  # and its front brake hoses' frame fittings, 2 cm off the tyres' inner walls at lock: 4 cm in.
                  ((0.25, 0.2, 0.4), (0.52, 1.0, 1.0), 0.04)]


# The RVs' steering rods are part of their bodies, so they stand still while the knuckles steer: the Pathway 26's tie
# rods (behind its front axle, from the knuckle arm in to the centre link) and the Fjell 6x6's track rod (across the
# whole axle, 22 cm behind it) lie in the tyres' sweep from the first degrees of lock. They go ("cut").
TUCK["rvpath26"] = [((0.32, 0.26, 2.55), (0.87, 0.43, 2.60), "cut")]
TUCK["rvfjell"] = [((-0.83, 0.53, 3.17), (0.83, 0.59, 3.23), "cut"),
                   ((0.66, 0.74, 3.47), (0.74, 0.82, 3.54), "cut"),  # (and its drag link: the ball end on the left arm,
                   ((0.57, 0.75, 3.49), (0.73, 0.87, 4.37), "cut")]  # the rod forward to the steering box)
# The Brightwater 34's black water tank hangs over its right inner back tyre, its corner 2 cm below the tyre's top: up
# 7 cm under the floor, clear of it at full bump.
TUCK["rvbw34"] = [((-0.82, 0.88, -2.92), (0.82, 1.37, -1.48), (0.0, 0.09, 0.0)),
                  # and its inner mud shields, 1-2 cm inside the inner tyres' walls: 2.5 cm in
                  ((0.65, 0.57, -2.03), (0.67, 0.98, -0.98), 0.025)]


def loose_parts(P, T):
    """A label per point of P: the same for points joined by triangles T (welded by position)."""
    _, inv = np.unique(np.round(P, 5), axis=0, return_inverse=True)
    inv = inv.ravel()
    e = np.r_[T[:, [0, 1]], T[:, [1, 2]]]
    a, b = inv[e[:, 0]], inv[e[:, 1]]
    lab = np.arange(inv.max() + 1)
    while True:
        m = np.minimum(lab[a], lab[b])
        new = lab.copy()
        np.minimum.at(new, a, m)
        np.minimum.at(new, b, m)
        new = new[new]
        if (new == lab).all():
            break
        lab = new
    return lab[inv]


def tuck(g, boxes, node="body"):
    """Moves each loose part (welded by position) of `node` that lies wholly inside a box in towards the middle."""
    orig = g._acc
    done = {}
    for i, n in enumerate(g.j["nodes"]):
        if n.get("name") != node or "mesh" not in n:
            continue
        rot = g.world[i][:3, :3]
        off = g.world[i][:3, 3]
        inv_rot = np.linalg.inv(rot)
        for prim in g.j["meshes"][n["mesh"]]["primitives"]:
            ia = prim["attributes"]["POSITION"]
            P0 = orig(ia)
            P = P0 @ rot.T + off
            T = orig(prim["indices"]).reshape(-1, 3) if "indices" in prim else np.arange(len(P)).reshape(-1, 3)
            lab = loose_parts(P, T)
            move = np.zeros_like(P)
            for lo, hi, dx in boxes:
                for side in (1.0, -1.0):
                    l = np.array([lo[0] if side > 0 else -hi[0], lo[1], lo[2]]) - 0.005
                    h = np.array([hi[0] if side > 0 else -lo[0], hi[1], hi[2]]) + 0.005
                    inside = np.all((P >= l) & (P <= h), axis=1)
                    for c in np.unique(lab[inside]):
                        sel = lab == c
                        if inside[sel].all():
                            if isinstance(dx, str):  # "cut": folded to a point, no area left to draw
                                # (on the middle line: a point left by the wheel would still be in the tyre's way)
                                move[sel] = P[sel].mean(axis=0) * np.array([0.0, 1.0, 1.0]) - P[sel]
                            elif isinstance(dx, tuple):  # (a move of its own: x out from the middle, y, z)
                                move[sel] = [side * dx[0], dx[1], dx[2]]
                            else:
                                move[sel, 0] = -side * dx
            if move.any():
                done[ia] = (P + move - off) @ inv_rot.T
    g._acc = lambda i: done[i] if i in done else orig(i)
    return len(done)


# The body lifted off its axles (m, BODY_LIFT): where a file's arches hug the tyres, so tightly that the half of its own
# suspension travel the tyres may rise (its BUMP) is less than the truck needs over a parking-lot bump. The body,
# its pieces, seats and lamps go up; the wheels, knuckles and axles stay. The arches clear the tyres by as much more,
# and the tyres may rise that much further. (City bus: 5 cm at the back, the twin tyres' outer arch lips; loaders:
# 5 cm at the tandem. Each now rises 9 cm, a real truck's jounce.)
BODY_LIFT = {"akdoubledeck": 0.02, "akdecocoach": 0.02, "rvbell": 0.02, "rvfjell": 0.04, "rvbw34": 0.025,  # the old buses: 6-7.5 cm of rise each over a parking-lot bump
             "citybus": 0.04, "articbus": 0.04, "sideloader": 0.045, "frontloader": 0.045, "cabover": 0.03, "melty": 0.03,
             # The airport machines: the Kessels' small tyres sit in tight arches (9 cm of rise each over a 15 cm
             # kerb cut), the apron bus's back pair and the stair truck's back twins brush their lips at full bump.
             "bagtug": 0.03, "beltloader": 0.03, "uldloader": 0.03, "apronbus": 0.02, "stairs": 0.03}
_AXLE_SIDE = re.compile(r"^(wheel_|knuckle_|axle_|arm_upper_|arm_lower_|arm_tie|arm_drag|arm_steer|brake_|tie_rod|track_rod|drag_link)")


def lift_body(r, gs, dy):
    """Raises everything but the wheels and what they hang on by `dy` (in the files and in the file's notes)."""
    for g in gs:
        for i, node in enumerate(g.j["nodes"]):
            if i in g.world and not _AXLE_SIDE.match(re.sub(r"_LOD\d+$", "", node.get("name", ""))):
                g.world[i] = g.world[i].copy()
                g.world[i][1, 3] += dy
    for name, m in r["moving"].items():
        if not _AXLE_SIDE.match(name) and "pivot" in m:
            m["pivot"] = [m["pivot"][0], m["pivot"][1] + dy, m["pivot"][2]]
    for table in ("seats", "points"):
        for name, at in r.get(table, {}).items():
            if isinstance(at, list) and len(at) == 3:
                at[1] += dy
    r["size"][2] = float(r["size"][2]) + dy


def rest_for(key):
    moves = REST.get(key, [])
    boxes = TUCK.get(key)
    dy = BODY_LIFT.get(key, 0.0)
    if not moves and not boxes and not dy:
        return None

    def rest(r, full, lods):
        if boxes:
            tuck(full, boxes)
            tuck(lods, boxes, "body_LOD1")
        import re
        moving = r["moving"]
        bare = lambda nm: re.sub(r"_LOD\d+$", "", nm)  # noqa: E731
        for piece, amount in moves:
            m = moving[piece]
            pivot, axis = np.asarray(m["pivot"], float), np.asarray(m.get("axis", [0, 1, 0]), float)
            axis = axis / max(np.linalg.norm(axis), 1e-9)
            T = np.eye(4)
            if "slide" in m:
                T[:3, 3] = axis * amount
                m["slide"] = float(m["slide"]) - amount
            else:
                a = np.radians(amount)
                K = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
                R = np.eye(3) + np.sin(a) * K + (1 - np.cos(a)) * K @ K
                T[:3, :3] = R
                T[:3, 3] = pivot - R @ pivot
                m["open"] = float(m["open"]) - amount
            # The piece and everything hung on it (by the file's parents), in both files.
            moved = {piece}
            grew = True
            while grew:
                grew = False
                for n, q in moving.items():
                    if q.get("parent") in moved and n not in moved:
                        moved.add(n)
                        grew = True
            for g in (full, lods):
                for i, node in enumerate(g.j["nodes"]):
                    k = i
                    while k is not None and bare(g.j["nodes"][k].get("name", "")) not in moved:
                        k = g.parents.get(k)
                    if k is not None:
                        g.world[i] = T @ g.world[i]
            for n in moved - {piece}:
                q = moving[n]
                q["pivot"] = [float(v) for v in (T[:3, :3] @ np.asarray(q["pivot"], float) + T[:3, 3])]
                if "axis" in q:
                    q["axis"] = [float(v) for v in T[:3, :3] @ np.asarray(q["axis"], float)]

        if dy:
            lift_body(r, (full, lods), dy)  # (after the tucks and rests: their boxes and pivots are the file's)

    return rest


def path_track(path, steps=24):
    """A sliding door's way points (from shut) -> equal steps along the way, no turn."""
    pts = np.vstack([[0.0, 0.0, 0.0], np.asarray(path, float)])
    seg = np.linalg.norm(np.diff(pts, axis=0), axis=1)
    run = np.concatenate([[0.0], np.cumsum(seg)])
    out = []
    for s in np.linspace(0.0, run[-1], steps + 1):
        k = min(int(np.searchsorted(run, s, side="right")) - 1, len(seg) - 1)
        f = (s - run[k]) / max(seg[k], 1e-9)
        p = pts[k] + (pts[k + 1] - pts[k]) * f
        out.append([float(p[0]), float(p[1]), float(p[2]), 0.0])
    return out


def finish(r, pieces, full, index):
    moving = r["moving"]
    for p in pieces:
        m = moving.get(p["name"], {})
        if "track" in m:
            p["track"] = [[float(v) for v in row[:4]] for row in m["track"]]
            p.pop("slide", None)
            p["degrees"] = 0.0
        elif "path" in m:
            p["track"] = path_track(m["path"])
            p.pop("slide", None)
        if p["driver"].startswith("wheel:axle"):
            p["corner"] = 0 if p["name"].endswith("front") else 2  # (a tandem's two beams both roll with the back)
        if p["driver"] == "hood":
            p["cut"] = True  # (a tilt cab or a hood that's opened at work: posed at any distance)
    return pieces


def tug_alone(src, key):
    """A copy of a tug-and-train's files with the tug at the origin: its files put the root (the tug) 6 m ahead of the
    train's middle, so with the carts left off the driven body would sit far off its own centre (its mass too)."""
    import struct
    import tempfile
    dz = None
    out = tempfile.mkdtemp(prefix=key + "-tug-")
    out = os.path.join(out, key)
    os.makedirs(out)
    for name in (key + ".glb", key + "_lods.glb"):
        b = open(os.path.join(src, name), "rb").read()
        n = struct.unpack("<I", b[12:16])[0]
        j = json.loads(b[20:20 + n])
        for k in j["scenes"][0]["nodes"]:
            t = j["nodes"][k].setdefault("translation", [0.0, 0.0, 0.0])
            dz = t[2] if dz is None else dz
            t[2] -= dz
        js = json.dumps(j, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        rest = b[20 + n:]
        with open(os.path.join(out, name), "wb") as f:
            f.write(b[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)
    spec = json.load(open(os.path.join(src, key + ".json")))
    r = spec["redline"]
    at = lambda v: [v[0], v[1], v[2] - dz] + list(v[3:])  # noqa: E731
    r["points"] = {k: at(v) for k, v in r["points"].items()}
    r["seats"] = {k: at(v) for k, v in r["seats"].items()}
    for m in r["moving"].values():
        if "pivot" in m:
            m["pivot"] = at(m["pivot"])
        for rows in ("track", "path"):
            if rows in m:
                m[rows] = [at(v) for v in m[rows]]
    r["front_axle_z"] -= dz
    r["rear_axle_z"] -= dz
    json.dump(spec, open(os.path.join(out, key + ".json"), "w"), indent=1)
    return out


# A cart cut off a tug-and-train's files as a towed vehicle of its own: cart -> (the train's key, which cart). Its
# front axle rides on its drawbar (the files' fifth-wheel steering): in the game the cart is one body with its
# drawbar, swinging about the pin ahead, and its front axle castors after the drawbar (VehicleSettings::dolly), so the
# drawbar stays fixed to the body (turned with the wheels, its eye would leave the pin).
CART = {"bagcart": ("bagtug", 1)}
TRAIN_PIECES = {"bagcart": {"drawbar": ("fixed", {})}}


def cart_alone(src, key):
    """A cart's own files from its train's (CART): its drawbar, body, wheels, pin and load, the cart's middle at the
    origin, renamed as a vehicle's (body, wheel_FL...), the rest of the train left out. The cart's body (on the
    drawbar in the files) and its front wheels move up beside the drawbar, the drawbar staying where it was."""
    import struct
    import tempfile
    train, n = CART[key]
    tsrc = os.path.join(os.path.dirname(os.path.normpath(src)), train)
    out = os.path.join(tempfile.mkdtemp(prefix=key + "-"), key)
    os.makedirs(out)
    pre = "cart_%d" % n
    rename = {pre: "body", pre + "_luggage": "luggage", pre + "_pin": "pin", "drawbar_%d" % n: "drawbar"}
    for w in ("FL", "FR", "RL", "RR"):
        rename["%s_wheel_%s" % (pre, w)] = "wheel_" + w
    spec = json.load(open(os.path.join(tsrc, train + ".json")))
    r = spec["redline"]
    mv = r["moving"]
    # The cart's middle (between its axles), in the files' frame; its axles and pins.
    front, rear = mv[pre + "_wheel_FL"]["pivot"][2], mv[pre + "_wheel_RL"]["pivot"][2]
    dz = 0.5 * (front + rear)
    for name in (train + ".glb", train + "_lods.glb"):
        b = open(os.path.join(tsrc, name), "rb").read()
        m = struct.unpack("<I", b[12:16])[0]
        j = json.loads(b[20:20 + m])
        N = j["nodes"]
        par = {c: i for i, nd in enumerate(N) for c in nd.get("children", [])}
        base = lambda nm: nm.split("_LOD")[0]  # noqa: E731
        suffix = lambda nm: nm[len(base(nm)):]  # noqa: E731
        keep = {i for i, nd in enumerate(N) if base(nd.get("name", "")) in rename}
        roots = []
        for k in j["scenes"][0]["nodes"]:
            root = N[k]
            bar = [c for c in root.get("children", []) if base(N[c].get("name", "")) == "drawbar_%d" % n]
            if not bar:
                continue
            bar = bar[0]
            bt = N[bar].get("translation", [0.0, 0.0, 0.0])
            moved = [c for c in N[bar].get("children", []) if c in keep]
            for c in moved:  # (up beside the drawbar: the drawbar has no turn at rest, so a plain sum of offsets)
                ct = N[c].get("translation", [0.0, 0.0, 0.0])
                N[c]["translation"] = [bt[0] + ct[0], bt[1] + ct[1], bt[2] + ct[2]]
            N[bar]["children"] = [c for c in N[bar].get("children", []) if c not in moved]
            root["children"] = [bar] + moved
            t = root.setdefault("translation", [0.0, 0.0, 0.0])
            t[2] -= dz
            root["name"] = key + suffix(root.get("name", ""))
            roots.append(k)
        j["scenes"][0]["nodes"] = roots
        for i in keep:  # (the next drawbar hangs off the cart's body: the rest of the train stays behind)
            N[i]["children"] = [c for c in N[i].get("children", []) if c in keep]
        live = set(roots)
        stack = list(roots)
        while stack:
            i = stack.pop()
            for c in N[i].get("children", []):
                live.add(c)
                stack.append(c)
        for i, nd in enumerate(N):
            if i not in live:  # (out of the scene, and off the names: the tug's own are wheel_FL and so on)
                nd.pop("mesh", None)
                nd["children"] = []
                nd["name"] = "off_" + nd.get("name", "")
            elif base(nd.get("name", "")) in rename:
                nd["name"] = rename[base(nd["name"])] + suffix(nd["name"])
        js = json.dumps(j, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        rest = b[20 + m:]
        with open(os.path.join(out, name.replace(train, key)), "wb") as f:
            f.write(b[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)
    at = lambda v: [v[0], v[1], v[2] - dz] + list(v[3:])  # noqa: E731
    pin = at(mv[pre + "_pin"]["pivot"])
    eye = at(mv["drawbar_%d" % n]["pivot"])
    fa, ra = front - dz, rear - dz
    moving = {
        "drawbar": {"pivot": [0.0, eye[1], fa], "motion": "fixed to the body"},
        "luggage": {"pivot": at(mv[pre + "_luggage"]["pivot"]), "motion": "fixed to the body"},
        "pin": {"pivot": pin, "motion": "fixed to the body"},
    }
    track = 2.0 * abs(mv[pre + "_wheel_FL"]["pivot"][0])
    rad = mv[pre + "_wheel_FL"]["pivot"][1]
    spec["name"] = "Kessel Towline 25 baggage cart"
    spec["redline"] = {
        "steer_lock": 45, "suspension_travel": 0.03, "mass_kg": 900, "drive": "none", "driver_side": "none",
        "max_speed_kmh": 25, "badges": {}, "size": [round(eye[2] - (pin[2] - 0.05), 4), 1.73, 2.13],
        "wheelbase": round(fa - ra, 4), "front_axle_z": round(fa, 4), "rear_axle_z": round(ra, 4),
        "track_front": round(track, 4), "track_rear": round(track, 4),
        "tyre": {"radius": round(rad, 4), "width": 0.14, "rim_radius": round(rad * 0.55, 4), "rear_twin": False},
        "points": {"tow_front": eye, "tow_rear": pin}, "seats": {}, "moving": moving,
    }
    import glb
    P = np.concatenate([q[0] for _, _, prims in glb.Glb(os.path.join(out, key + ".glb")).nodes() for q in prims])
    r2 = spec["redline"]
    r2["size"] = [round(float(P[:, 2].max() - P[:, 2].min()), 4), round(float(2.0 * np.abs(P[:, 0]).max()), 4),
                  round(float(P[:, 1].max()), 4)]
    json.dump(spec, open(os.path.join(out, key + ".json"), "w"), indent=1)
    return out


def convert_service(src, out_root, slug=None):
    key = os.path.basename(os.path.normpath(src))
    if key in TRAIN:
        src = tug_alone(src, key)
    if key in CART:
        src = cart_alone(src, key)
    i = convert_heavy(src, out_root, slug, prepare=lambda spec: prepare(spec, key, slug), driver=driver_for(key), finish=finish,
                     rest=rest_for(key))
    spec = json.load(open(os.path.join(src, key + ".json")))
    with open(os.path.join(out_root, slug or key, (slug or key) + ".parts"), "a") as f:
        if spec["redline"].get("steer_axle") == "rear":
            f.write("rear_steer 1\n")
        for name in CONTROLS.get(key, []):
            f.write("work %s\n" % name)
        if key in DROOP:
            f.write("droop %.4g\n" % DROOP[key])
        if "kneel" in spec["redline"]:
            f.write("kneel %.4g\n" % float(spec["redline"]["kneel"]))
    return i


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "..", "..", "assets", "cars"))
    ap.add_argument("--slug")
    a = ap.parse_args()
    i = convert_service(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug or i["source"], i["triangles"], "pieces", len(i["pieces"]))
