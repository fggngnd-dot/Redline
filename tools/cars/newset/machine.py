"""Puts one of vvslov's "any kind" working machines (any-kind-models-*.zip: <key>.glb, <key>_lods.glb, <key>.json with
"pieces", "poses" and, on a crawler, its "track") into the game's packs, by way of heavy.py (the same three files the
heavy trucks have: <slug>.carpack, <slug>.near.carpack, <slug>.parts).

    python3 tools/cars/newset/machine.py SRC_DIR --out OUT_DIR --slug SLUG

What it adds to heavy.py:
  - A crawler's tracks: the files have no wheels (the tracks are part of the body). The physics still stands on four
    wheels, at the ends of the tracks' ground run, which the game doesn't draw (`tracked 1` in the .parts: the game
    steers it by its tracks, VehicleSettings::tracked). Their nodes are added to a copy of the files, on the sprockets'
    meshes, only so heavy.py finds wheels where it looks.
  - The working gear on four levers the player moves (`work:arm_lift`, `arm_swing`, `arm_reach`, `arm_tilt`, each
    -1..1 with 0 the file's rest): each lever's piece turns from the least to the most the file's poses give it, and
    every piece that follows it (a ram's barrel and rod, a bucket's rocker and link) by a table made from the same
    poses, so the rams stay on their pins through the whole move.
  - The sprockets turn with the drive, the fan with the engine; the cab door is door 0; hoods and side doors the hood
    switch.

The files stand nose +X, left +Y, up +Z in their json (glTF: nose +Z, left +X, up +Y), on the ground. Nothing in the
package is changed.
"""
import argparse
import json
import math
import os
import struct
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from glb import Glb  # noqa: E402
from anykind import bounds  # noqa: E402
from heavy import convert_heavy, heavy_driver  # noqa: E402

LEVERS = ("arm_lift", "arm_swing", "arm_reach", "arm_tilt", "arm_swing2", "arm_reach2")  # I/K Q/E T/G, then with Shift

# Each machine: its game name, mass (kg), top speed (km/h), the driver's seat (the json's frame, when its points have
# none), and its levers: lever -> (the piece it turns, then the pieces that follow it, `-piece` = turned the other way
# by the same amount, as a parallelogram's beam). Pieces a lever doesn't list and the poses move are left still.
MACHINES = {
    # Research sheet: a 33 t class crawler excavator, 5.5 km/h high range, ~11 rpm swing.
    "digger": {
        "name": "Grizzard GX33", "mass": 33500, "top": 5.5, "seat": (0.15, 0.98, 1.62), "seat_on": "upper",
        "levers": {"arm_swing": ("upper", []),
                   "arm_lift": ("boom", ["boom_barrel", "boom_rod"]),
                   "arm_reach": ("stick", ["stick_barrel", "stick_rod"]),
                   "arm_tilt": ("bucket", ["rocker", "hlink", "bucket_barrel", "bucket_rod"])},
        "swing": 180.0, "wraps": True,
        "followers": {"joystick_L": ("arm_swing", 20.0), "joystick_R": ("arm_lift", 20.0)},
        "labels": {"arm_lift": "boom", "arm_swing": "swing", "arm_reach": "stick", "arm_tilt": "bucket"},
        "tools": ["bucket", "stick"],
    },
    # A 20 t class crawler dozer: 10.5 km/h forward.
    "dozer": {
        "name": "Grizzard Ox", "mass": 20500, "top": 10.5,
        "levers": {"arm_lift": ("blade", ["lift_barrel", "lift_rod"]),
                   "arm_reach": ("ripper_arm", ["-ripper_beam", "ripper_lift_barrel", "ripper_lift_rod",
                                                "ripper_tilt_barrel", "ripper_tilt_rod"])},
        "followers": {"joystick_L": ("arm_lift", 20.0), "joystick_R": ("arm_reach", 20.0)},
        "labels": {"arm_lift": "blade", "arm_reach": "ripper"},
        "tools": ["blade", "ripper_beam"],
    },
}

# The wheeled ones. Their wheels are pieces of the pack, drawn on whatever carries them (a loader's front frame, a
# crane's knuckles), turning with the drive; the physics stands on four unseen wheels at the first and last axles.
# `steer`: the pieces that turn with the steering, each to the degrees at full left lock (from the file's "steer" or
# "turn" pose when it has one; + left), and the lock the physics steers by. `rear_steer`: the back pair steers (a
# forklift). `wraps`: the swing goes round and round. `ranges`: a lever's (low, high) when the file's rest isn't its
# middle (as the levers of the file give them, -1..1).
MACHINES.update({
    # A 25 t class wheel loader: articulated, 40 km/h.
    "loader": {
        "name": "Grizzard L90", "mass": 24500, "top": 38.0, "lock": 37.0,
        "steer": {"front_frame": 37.0},
        "levers": {"arm_lift": ("boom", []),
                   "arm_tilt": ("bucket", ["bellcrank", "link"])},
        "followers": {"joystick_R": ("arm_lift", 18.0)},
        "labels": {"arm_lift": "arm", "arm_tilt": "bucket"},
        "tools": ["bucket"],
    },
    # A 180 t mining haul truck: about 60 km/h loaded, the bed tipping in 20 s.
    "titan": {
        "name": "Grizzard Colossus", "mass": 165000, "top": 60.0, "lock": 32.0,
        "steer": {"steer_L": 32.0, "steer_R": 32.0},
        "levers": {"arm_lift": ("dump_body", ["hoist_barrel", "hoist_stage_1", "hoist_stage_2"])},
        "labels": {"arm_lift": "bed"},
        "tools": ["dump_body"],
    },
    # A 12 t soil compactor: articulated, the drum in front, 11 km/h. Nothing of its own to work but the drum.
    "roller": {
        "name": "Grizzard R12", "mass": 12500, "top": 11.0, "lock": 30.0,
        "steer": {"hitch": 30.0},
        "drum": "drum",
        "levers": {},
    },
    # A 5 t counterbalance forklift: steered by the back pair, 20 km/h.
    "forklift": {
        "name": "Grizzard F50", "mass": 8200, "top": 20.0, "lock": 38.0, "rear_steer": True,
        "seat": (-1.02, 0.0, 1.06),
        "steer": {"steer_knuckle_L": -38.0, "steer_knuckle_R": -38.0},
        "levers": {"arm_lift": ("mast_inner", ["carriage"]),
                   "arm_tilt": ("mast_outer", []),
                   "arm_reach": ("fork_L", ["-fork_R"])},
        "followers": {"lever_lift": ("arm_lift", 14.0), "lever_tilt": ("arm_tilt", 14.0), "lever_shift": ("arm_reach", 14.0)},
        "labels": {"arm_lift": "forks up", "arm_tilt": "mast tilt", "arm_reach": "forks apart"},
        "tools": ["fork_L", "fork_R"],
    },
    # A 19 t motor grader: front wheels steered and the frame bent, 45 km/h.
    "grader": {
        "name": "Grizzard G14", "mass": 19500, "top": 44.0, "lock": 28.0,
        "steer": {"knuckle_front_L": 28.0, "knuckle_front_R": 28.0, "front_frame": 16.0},
        "levers": {"arm_lift": ("drawbar", []),
                   "arm_swing": ("circle", ["circle_pinion"]),
                   "arm_reach": ("blade", []),
                   "arm_tilt": ("ripper_arm", ["ripper", "ripper_link"]),
                   "arm_reach2": ("blade_tilt", [])},
        "swing": 60.0,
        "followers": {"joystick_L": ("arm_lift", 18.0), "joystick_R": ("arm_swing", 18.0)},
        "labels": {"arm_lift": "blade", "arm_swing": "blade turn", "arm_reach": "blade shift", "arm_tilt": "ripper",
                   "arm_reach2": "blade pitch"},
        "tools": ["blade", "ripper"],
    },
    # A 60 t all-terrain crane: three axles steered, 85 km/h on the road.
    "crane": {
        "name": "Grizzard AT60", "mass": 36000, "top": 80.0, "lock": 24.0,
        "seat": (4.62, 0.62, 1.42),
        "steer": "steer",
        "levers": {"arm_swing": ("upper", []),
                   "arm_lift": ("boom", []),
                   "arm_reach": ("boom_1", ["boom_2", "boom_3", "boom_4", "boom_5"]),
                   "arm_tilt": ("outrigger_front_L", ["outrigger_front_L_inner", "outrigger_front_L_jack",
                                                      "outrigger_front_R", "outrigger_front_R_inner", "outrigger_front_R_jack",
                                                      "outrigger_rear_L", "outrigger_rear_L_inner", "outrigger_rear_L_jack",
                                                      "outrigger_rear_R", "outrigger_rear_R_inner", "outrigger_rear_R_jack"])},
        "swing": 180.0, "wraps": True,
        "level": ["hook_block"],
        "followers": {"joystick_L": ("arm_swing", 18.0), "joystick_R": ("arm_lift", 18.0)},
        "labels": {"arm_lift": "boom", "arm_swing": "swing", "arm_reach": "telescope", "arm_tilt": "outriggers"},
        "tools": ["hook_block", "boom_5"],
    },
    # An 8 t backhoe loader: the loader on I/K and Shift+I/K, the backhoe's swing on Q/E, its boom on T/G, stick on
    # Shift+T/G and bucket on Shift+Q/E.
    "backhoe": {
        "name": "Grizzard B3", "mass": 8300, "top": 38.0, "lock": 25.0,
        "steer": "steer",
        "levers": {"arm_lift": ("loader_arm", []),
                   "arm_tilt": ("loader_bucket", ["bellcrank", "loader_link"]),
                   "arm_swing": ("swing_post", []),
                   "arm_reach": ("dig_boom", []),
                   "arm_reach2": ("stick", []),
                   "arm_swing2": ("dig_bucket", ["rocker", "dig_link"])},
        "swing": 88.0,
        "followers": {"dig_lever_L": ("arm_swing", 16.0), "dig_lever_R": ("arm_reach", 16.0)},
        "labels": {"arm_lift": "loader arm", "arm_swing": "backhoe swing", "arm_reach": "backhoe boom", "arm_tilt": "loader bucket",
                   "arm_swing2": "backhoe bucket", "arm_reach2": "backhoe stick"},
        "tools": ["loader_bucket", "dig_bucket"],
    },
    # A port straddle carrier: eight wheels all steered, 30 km/h, a 40 ft box under it.
    "straddle": {
        "name": "Grizzard Highlegs", "mass": 62000, "top": 30.0, "lock": 44.0,
        "steer": "turn",
        "levers": {"arm_lift": ("headframe", []),
                   "arm_swing": ("spreader", []),
                   "arm_reach": ("spreader_end_rear", ["-spreader_end_front"]),
                   "arm_tilt": ("twistlock_front_L", ["twistlock_front_R", "twistlock_rear_L", "twistlock_rear_R"])},
        "ropes": ("hoist_ropes", "headframe"),
        "followers": {"joystick_L": ("arm_lift", 18.0), "joystick_R": ("arm_swing", 18.0)},
        "labels": {"arm_lift": "spreader", "arm_swing": "side shift", "arm_reach": "20/40 ft", "arm_tilt": "twistlocks"},
        "tools": ["container"],
    },
})

# Farm and forest. The tractors' three-point hitch on I/K (the lower links lead, the lift arms and drop links follow),
# a big tractor's front hitch on T/G; the combine's header on I/K, reel on Shift+I/K, unloading auger on Q/E and grain
# tank covers on T/G; the forest harvester's crane like an excavator's, its head on Shift+I/K.
MACHINES.update({
    # A 1951 row-crop tractor on a narrow front (two wheels on one pedestal): about 26 km/h in road gear, 2.7 t.
    "hartland51": {
        "name": "Hartland 40", "mass": 2750, "top": 26.0, "lock": 35.0,
        "seat": (0.04, 0.0, 1.22),
        "steer": {"front_pedestal": 35.0},
        "levers": {"arm_lift": ("lower_links", ["lift_arms", "drop_links"])},
        "labels": {"arm_lift": "hitch"},
        "tools": ["lower_links"],
    },
    # A 2025 large tractor: 300 kW, 60 km/h on the road, 11 t, both hitches.
    "hartland9": {
        "name": "Hartland 900", "mass": 11200, "top": 60.0, "lock": 21.0,
        "steer": {"knuckle_L": 21.0, "knuckle_R": 21.0},
        "levers": {"arm_lift": ("lift_arms", ["lower_links", "drop_links"]),
                   "arm_reach": ("front_arms", [])},
        "labels": {"arm_lift": "rear hitch", "arm_reach": "front hitch"},
        "tools": ["lower_links", "front_arms"],
    },
    # A 2024 combine harvester with its grain header on: 40 km/h on the road, 18 t, steered by the back pair.
    "combine": {
        "name": "Hartland Harvester", "mass": 18500, "top": 40.0, "lock": 28.0, "rear_steer": True,
        "steer": {"knuckle_L": -28.0, "knuckle_R": -28.0},
        "levers": {"arm_lift": ("feeder", []),
                   "arm_tilt": ("reel_arms", []),
                   "arm_swing": ("unload_auger", []),
                   "arm_reach": ("tank_cover_L", ["tank_cover_R"])},
        "followers": {"joystick_R": ("arm_lift", 16.0)},
        "labels": {"arm_lift": "header", "arm_tilt": "reel", "arm_swing": "unloading auger", "arm_reach": "tank covers"},
        "tools": ["header"],
    },
    # A 2024 eight-wheel-class forest harvester (two bogies in front): 25 km/h, 20 t, its crane on the front frame.
    "harvester": {
        "name": "Grizzard Timberjaw 8", "mass": 20500, "top": 25.0, "lock": 35.0,
        "steer": {"front_frame": 35.0},
        "levers": {"arm_swing": ("crane_slew", []),
                   "arm_lift": ("main_boom", []),
                   "arm_reach": ("jib", []),
                   "arm_tilt": ("head", []),
                   "arm_reach2": ("jib_ext_1", ["jib_ext_2"]),
                   "arm_swing2": ("front_knife_L", ["front_knife_R", "rear_knife_L", "rear_knife_R", "roller_arm_L",
                                                    "roller_arm_R"])},
        "swing": 125.0,
        "followers": {"joystick_L": ("arm_swing", 18.0), "joystick_R": ("arm_lift", 18.0)},
        "labels": {"arm_lift": "boom", "arm_swing": "crane swing", "arm_reach": "jib", "arm_tilt": "head tilt",
                   "arm_reach2": "jib extension", "arm_swing2": "grip"},
        "tools": ["head"],
    },
    # A 1922 eight-horse steam traction engine: 8 km/h, 11 t, the whole front axle swung by chains off a roller.
    "traction22": {
        "name": "Hartland Traction 8", "mass": 11000, "top": 8.0, "lock": 22.0,
        "seat": (-1.0, -0.05, 0.73),
        "steer": {"front_axle": 22.0},
        "levers": {},
        # Its motion turns with its engine: the crankshaft, flywheel and governor spin, the crosshead, connecting rod
        # and valve gear follow the file's quarter-turn poses.
        "crank": ("quarter", "half", "three_quarter"),
        "crank_spin": ["crankshaft", "clutch_and_pinion", "governor", "governor_pulley"],
    },
})

# Airport and fire, and the rink. The crash tender's two turrets each turn and aim on a lever pair; the 1934 fire
# engine's windscreen folds flat and its spotlight swings; the ice resurfacer lifts its conditioner, tips its snow tank
# and swings out its edger brush; the pushback tug raises its cab to see over an airliner's nose.
MACHINES.update({
    # A 2023 6x6 airport crash tender: 36 t full, 0-80 km/h in about 25 s, 115 km/h.
    "crash": {
        "name": "Watchfire Firebreak 6x6", "mass": 36000, "top": 115.0, "lock": 22.0,
        "steer": {"knuckle_L": 22.0, "knuckle_R": 22.0},
        "levers": {"arm_swing": ("roof_cannon", []),
                   "arm_lift": ("roof_cannon_barrel", []),
                   "arm_swing2": ("bumper_cannon", []),
                   "arm_reach2": ("bumper_cannon_barrel", [])},
        "swing": 120.0,
        "followers": {"cannon_joystick": ("arm_swing", 18.0)},
        "labels": {"arm_swing": "roof turret turn", "arm_lift": "roof turret aim", "arm_swing2": "bumper turret turn",
                   "arm_reach2": "bumper turret aim"},
        "tools": ["bumper_cannon_barrel"],
    },
    # A 1934 open-cab pumper: a V12 of about 180 kW, 6 t, 80 km/h.
    "pumper34": {
        "name": "Watchfire Imperial 1000", "mass": 6000, "top": 80.0, "lock": 28.0,
        "steer": {"knuckle_L": 26.0, "knuckle_R": 26.0},
        "levers": {"arm_tilt": ("windscreen", []),
                   "arm_swing": ("spot_lamp", [])},
        "labels": {"arm_tilt": "windscreen", "arm_swing": "spotlight"},
        "tools": ["windscreen"],
    },
    # A 2022 electric ice resurfacer: 4.6 t with its water, about 15 km/h.
    "icemaker": {
        "name": "Boreas Glaze", "mass": 4600, "top": 15.0, "lock": 25.0,
        "steer": {"knuckle_L": 24.0, "knuckle_R": 24.0},
        "levers": {"arm_lift": ("lift_arm_lower_L", ["lift_arm_lower_R", "lift_arm_upper_L", "lift_arm_upper_R", "conditioner"]),
                   "arm_tilt": ("snow_tank", ["dump_door"]),
                   "arm_swing": ("brush_arm", [])},
        "followers": {"blade_lever": ("arm_lift", 14.0), "dump_lever": ("arm_tilt", 14.0)},
        "labels": {"arm_lift": "conditioner", "arm_tilt": "snow tank", "arm_swing": "edger brush"},
        "tools": ["conditioner", "snow_tank"],
    },
    # A 2021 conventional (tow-bar) pushback tug: 38 t of ballast, 32 km/h, all four wheels steered (the physics steers
    # the front pair to the lock that gives the same turn), the cab rising 72 cm. Handed over as the Grizzard Skidder
    # T40, given the airport set's make (12-28; its lettering and badge redrawn by rebadge.py). `towbar`: where a tow
    # bar's eye sits in the front hitch jaw, between its two plates, under the pin (the hitch pins lever lifts it 18 cm).
    "pushback": {
        "name": "Kessel Pushline 40", "mass": 38000, "top": 32.0, "lock": 35.0,
        "points": {"towbar": (4.14, 0.0, 0.475)},
        "seat": (3.15, 0.66, 0.85), "seat_on": "cab",
        "steer": {"knuckle_F_L": 17.0, "knuckle_F_R": 17.0, "knuckle_R_L": -17.0, "knuckle_R_R": -17.0},
        "levers": {"arm_lift": ("cab", []),
                   "arm_reach": ("hitch_pin_front", ["hitch_pin_rear"])},
        "followers": {"cab_lift_switch": ("arm_lift", 12.0)},
        "labels": {"arm_lift": "cab up", "arm_reach": "hitch pins"},
        "tools": ["cab"],
    },
})

# Snow, the half-track, the amphibian and the moon rover.
MACHINES.update({
    # A 2025 crossover snowmobile, ridden astride: skis steer, the track behind drives. The physics: a pair at the
    # skis and a narrow pair under the track's middle.
    "snowmobile": {
        "name": "Boreas Ermine 850", "mass": 330, "top": 120.0, "lock": 12.5,
        "axles": {"front": [0.98, 0.12, 1.10], "rear": [-0.40, 0.16, 0.44], "borrow": "drive_axle"},
        "steer": {"handlebar": -24.0, "lower_column": 24.0, "spindle_L": 12.55, "spindle_R": 11.9},
        "levers": {},
        "tools": [],
    },
    # A 1956 four-track polar crawler: a pontoon pair on each of two steered axles (they turn opposite ways), 25 km/h,
    # 5.5 t, bunks inside. The physics stands on the axles, front-steered to the lock that gives the same turn.
    "polarcrawler": {
        "name": "Boreas Longnight", "mass": 5500, "top": 25.0, "lock": 26.0,
        "seat": (0.62, 0.52, 1.42),
        "axles": {"front": [2.0, 0.62, 1.96], "rear": [-1.75, 0.62, 1.96], "borrow": "sprocket_F_L"},
        "steer": {"axle_F": 13.0, "axle_R": -13.0},
        "levers": {"arm_swing": ("searchlight", [])},
        "swing": 170.0,
        "labels": {"arm_swing": "searchlight"},
        "tools": ["searchlight"],
    },
    # A 2022 snow groomer on two wide tracks: 23 km/h, 9.5 t, its blade in front and tiller behind.
    "snowcat": {
        "name": "Boreas 600", "mass": 9500, "top": 23.0, "travel": 0.12,
        "crawler": {"front": 1.25, "rear": -1.4, "gauge": 2.44, "radius": 0.41, "borrow": "sprocket_L"},
        "levers": {"arm_lift": ("blade_lift", []),
                   "arm_swing": ("blade_turn", []),
                   "arm_tilt": ("blade_tilt", []),
                   "arm_reach": ("tiller_lift", []),
                   "arm_swing2": ("blade_wing_L", ["=blade_wing_R"]),
                   "arm_reach2": ("side_finisher_L", ["=side_finisher_R"])},
        "swing": 20.0,
        "followers": {"joystick": ("arm_lift", 18.0)},
        "labels": {"arm_lift": "blade", "arm_swing": "blade turn", "arm_tilt": "blade tilt", "arm_reach": "tiller",
                   "arm_swing2": "blade wings", "arm_reach2": "side finishers"},
        "tools": ["blade", "tiller"],
    },
    # A 1948 wooden snow coach: skis in front, tracks behind, 50 km/h, 2.3 t. The physics: the skis, and the tracks'
    # middle.
    "snowcoach": {
        "name": "Boreas Coach", "mass": 2300, "top": 50.0, "lock": 24.0,
        "axles": {"front": [1.92, 0.26, 1.24], "rear": [-0.69, 0.26, 1.48]},
        "steer": {"spindle_L": 24.0, "spindle_R": 24.0},
        "levers": {"arm_swing": ("spot_lamp", [])},
        "swing": 120.0,
        "labels": {"arm_swing": "spotlight"},
        "tools": ["spot_lamp"],
    },
    # A 1942 half-track: wheels in front, tracks behind, 72 km/h, 9 t. Its gun ring turns, the gun lifts, the
    # windscreen's armour shutter drops.
    "halftrack": {
        "name": "Corvane M-Half", "mass": 9000, "top": 72.0, "lock": 22.0,
        "axles": {"front": [1.95, 0.48, 1.64], "rear": [-1.5, 0.30, 1.62]},
        "steer": {"knuckle_L": 22.0, "knuckle_R": 19.4},
        "levers": {"arm_swing": ("gun_carriage", []),
                   "arm_lift": ("gun", []),
                   "arm_tilt": ("windshield_armour", [])},
        "swing": 180.0,
        "labels": {"arm_swing": "gun ring", "arm_lift": "gun", "arm_tilt": "windscreen armour"},
        "tools": ["gun"],
    },
    # A 1943 amphibious light truck (on land for now; afloat comes with the boats): 80 km/h, 1.6 t.
    "duckling": {
        "name": "Corvane Duckling", "mass": 1650, "top": 80.0, "lock": 20.0,
        "steer": {"knuckle_L": 20.0, "knuckle_R": 18.0},
        "levers": {"arm_tilt": ("windshield", []),
                   "arm_lift": ("surf_shield", [])},
        "labels": {"arm_tilt": "windscreen", "arm_lift": "surf shield"},
        "tools": ["surf_shield"],
    },
    # A 2034 pressurised moon rover: six wheels, the front and back pairs steered opposite ways, 20 km/h, 4 t here.
    # Its arm on the lever keys like an excavator's, the solar wings on Shift+T/G.
    "rover": {
        "name": "Selene", "mass": 4000, "top": 20.0, "lock": 40.0,
        "steer": {"steer_1_L": 22.0, "steer_1_R": 22.0, "steer_3_L": -22.0, "steer_3_R": -22.0},
        "levers": {"arm_swing": ("arm_base", []),
                   "arm_lift": ("arm_shoulder", []),
                   "arm_reach": ("arm_elbow", []),
                   "arm_tilt": ("arm_wrist", []),
                   "arm_swing2": ("gripper_b", ["-gripper_a"]),
                   "arm_reach2": ("solar_inner_L", ["-solar_inner_R", "-solar_outer_L", "=solar_outer_R"])},
        "swing": 95.0,
        "followers": {"hand_control_L": ("arm_swing", 12.0), "hand_control_R": ("arm_lift", 12.0)},
        "labels": {"arm_swing": "arm swing", "arm_lift": "arm shoulder", "arm_reach": "arm elbow", "arm_tilt": "wrist",
                   "arm_swing2": "gripper", "arm_reach2": "solar wings"},
        "tools": ["gripper_a", "gripper_b"],
    },
})

# (The way into a cabin you walk in from behind or the side, a polar crawler's back door, a moon rover's hatch: a door
# slot of its own, so tools/cars/walkin.py can make it the entry.)
DOORS = {"cab_door": "door0", "cab_door_L": "door0", "cab_door_R": "door1", "door_L": "door0", "door_R": "door1",
         "rear_door": "door3", "side_hatch": "door2"}
HOODS = ("engine_hood", "engine_door_L", "engine_door_R", "cooler_door", "pump_door", "hood_side_L", "hood_side_R", "hood_L", "hood_R", "hood", "side_panel_L", "side_panel_R",
         "hood_top")


def game_point(p, mid):
    """The json's frame (nose +X, left +Y, up +Z) -> the game's (left +X, up +Y, nose +Z), origin at half the length."""
    return [round(float(p[1]), 4), round(float(p[2]), 4), round(float(p[0]) - mid, 4)]


def game_axis(a):
    return [round(float(a[1]), 4), round(float(a[2]), 4), round(float(a[0]), 4)]


def lever_tables(spec, levers, spin=180.0):
    """{piece: (lever, [[control, value], ...])}: each lever's own piece from the least to the most its poses turn it
    (control -1..1, 0 its rest; a sliding piece over its whole range), each follower by the values the same poses give
    it against the lever's. Values are degrees, or metres for a slide."""
    poses = spec.get("poses", {})
    out = {}
    for lever, (lead, followers) in levers.items():
        if lever == "arm_swing" and lead == "upper":
            continue
        q = spec["pieces"][lead]
        slide = isinstance(q["limits"], dict)
        lim = q["limits"]["range"] if slide else q["limits"]
        if lim == "spin":  # (a grader's circle: round and round on its own, as far as the swing goes here)
            lim = [-spin, spin]
        vals = sorted({0.0} | {float(p[lead]) for p in poses.values() if lead in p})
        lo, hi = min(vals), max(vals)
        if lo >= 0.0 or slide:
            lo = min(float(lim[0]), 0.0)  # (no pose takes it below rest: as far as it goes)
        if hi <= 0.0 or slide:
            hi = max(float(lim[1]), 0.0)
        rows = [[-1.0, lo]] if lo < 0.0 else []
        rows += [[0.0, 0.0]] + ([[1.0, hi]] if hi > 0.0 else [])
        out[lead] = (lever, rows)
        ctl = lambda a: a / hi if a > 0.0 else (-a / lo if a < 0.0 else 0.0)  # noqa: E731
        for f in followers:
            sign = -1.0 if f.startswith("-") else 1.0
            same = f.startswith("=")  # (`=piece`: turned with it by the same amount, no pose needed)
            f = f.lstrip("-=")
            if sign < 0 or same:
                out[f] = (lever, [[c, sign * v] for c, v in rows])
                continue
            got = {0.0: 0.0}
            for p in poses.values():
                if lead in p and f in p:
                    got[round(ctl(float(p[lead])), 5)] = float(p[f])
            fq = spec["pieces"][f]
            if isinstance(fq["limits"], dict):
                # (A slide that follows a slide, a crane's boom sections: in step with it the whole way, as far as
                # its own range goes.)
                end = max(got)
                if 0.0 < end < 1.0:
                    flim = fq["limits"]["range"]
                    got[1.0] = max(min(got[end] / end, float(flim[1])), float(flim[0]))
            out[f] = (lever, [[c, got[c]] for c in sorted(got)])
    return out


def with_wheels(src, key, r, mid, spec, borrow="sprocket_L", renames=None):
    """A copy of the files with four wheel nodes at the physics wheels' places (on `borrow`'s mesh: never drawn), and
    the nodes in `renames` renamed (a wheeled machine's own wheels and knuckles, which become pieces)."""
    renames = renames or {}
    out = os.path.join(tempfile.mkdtemp(prefix=key + "-machine-"), key)
    os.makedirs(out)
    corners = {"FL": (r["front_track"] / 2, r["front_z"]), "FR": (-r["front_track"] / 2, r["front_z"]),
               "RL": (r["rear_track"] / 2, r["rear_z"]), "RR": (-r["rear_track"] / 2, r["rear_z"])}
    for name, suffixes in ((key + ".glb", [""]), (key + "_lods.glb", ["_LOD1", "_LOD2", "_LOD3"])):
        raw = open(os.path.join(src, name), "rb").read()
        n = struct.unpack_from("<I", raw, 12)[0]
        j = json.loads(raw[20:20 + n])
        rest = raw[20 + n:]
        roots = j["scenes"][j.get("scene", 0)]["nodes"]
        for root in roots:
            j["nodes"][root].setdefault("translation", [0.0, 0.0, 0.0])[2] -= mid
        for nd in j["nodes"]:
            nm = nd.get("name", "")
            for old, new in renames.items():
                for sfx in suffixes:
                    if nm == old + sfx:
                        nd["name"] = new + sfx
        mesh_of = {nd.get("name"): nd.get("mesh") for nd in j["nodes"]}
        for sfx in suffixes:
            m = mesh_of.get(borrow + sfx)
            if m is None:
                continue
            for c, (x, z) in corners.items():
                radius = r["front_radius"] if c[0] == "F" else r["rear_radius"]
                j["nodes"].append({"name": "wheel_" + c + sfx, "mesh": m, "translation": [x, radius, z]})
                roots.append(len(j["nodes"]) - 1)
        js = json.dumps(j, separators=(",", ":")).encode()
        js += b" " * (-len(js) % 4)
        with open(os.path.join(out, name), "wb") as f:
            f.write(raw[:8] + struct.pack("<I", 20 + len(js) + len(rest)) + struct.pack("<I", len(js)) + b"JSON" + js + rest)
    json.dump(spec, open(os.path.join(out, key + ".json"), "w"), indent=1)
    return out


def renamed(spec, renames):
    """The json with its pieces renamed (keys, parents and poses)."""
    spec = json.loads(json.dumps(spec))
    rn = lambda n: renames.get(n, n)  # noqa: E731
    spec["pieces"] = {rn(n): dict(q, parent=rn(q.get("parent", "body"))) for n, q in spec["pieces"].items()}
    spec["poses"] = {pn: {rn(n): v for n, v in p.items()} for pn, p in spec.get("poses", {}).items()}
    return spec


def mesh_box(g, name):
    """(lo, hi) of a node's mesh in the files' frame (glTF: left +X, up +Y, nose +Z), or None."""
    i = [k for k, nd in enumerate(g.j["nodes"]) if nd.get("name") == name and "mesh" in nd]
    if not i:
        return None
    W = g.world[i[0]]
    P = np.vstack([g._acc(pr["attributes"]["POSITION"]) for pr in g.j["meshes"][g.j["nodes"][i[0]]["mesh"]]["primitives"]])
    P = P @ W[:3, :3].T + W[:3, 3]
    return P.min(0), P.max(0)


def tool_tips(g, piece):
    """A tool's corners that meet the world first (game frame, at rest): on each side of its middle, the point
    farthest out from where it's carried, the lowest and the foremost."""
    i = [k for k, nd in enumerate(g.j["nodes"]) if nd.get("name") == piece]
    if not i or "mesh" not in g.j["nodes"][i[0]]:
        return []
    W = g.world[i[0]]
    P = np.vstack([g._acc(pr["attributes"]["POSITION"]) for pr in g.j["meshes"][g.j["nodes"][i[0]]["mesh"]]["primitives"]])
    P = P @ W[:3, :3].T + W[:3, 3]
    mid = P.mean(0)
    out = []
    for side in (P[P[:, 0] >= mid[0]], P[P[:, 0] < mid[0]]):
        if len(side) == 0:
            continue
        for q in (side[np.argmax(np.linalg.norm(side - mid, axis=1))], side[np.argmin(side[:, 1])], side[np.argmax(side[:, 2])]):
            if not any(np.linalg.norm(q - o) < 0.05 for o in out):
                out.append(q)
    # (A tool that rests on the ground, an ice resurfacer's conditioner: its corners a little above it, else the
    # machine settling on its tyres would press them in and stop the first lift.)
    return [[round(float(q[0]), 4), round(max(float(q[1]), 0.03), 4), round(float(q[2]), 4)] for q in out]


def convert_machine(src, out_root, slug):
    key = os.path.basename(os.path.normpath(src))
    m = MACHINES[key]
    spec = json.load(open(os.path.join(src, key + ".json")))
    g0 = Glb(os.path.join(src, key + ".glb"))
    lo, hi = bounds(g0)
    mid = float(lo[2] + hi[2]) / 2
    tracked = "track" in spec or "crawler" in m
    renames = {}
    if "crawler" in m:
        # A file with its tracks but no track path (a snow groomer): where its ground run starts and ends, its gauge.
        c = m["crawler"]
        fr = rr = float(c.get("radius", 0.30))
        ft = rt = float(c["gauge"])
        front_z, rear_z = float(c["front"]) - mid, float(c["rear"]) - mid
        borrow = c["borrow"]
    elif tracked:
        # The tracks: their ground run (the path's bottom), the sprockets' spread for the gauge.
        path = np.asarray(spec["track"]["path_xz"], float)
        ground = path[path[:, 1] < path[:, 1].min() + 0.06]
        fr = rr = 0.30
        ft = rt = 2.0 * abs(float(spec["pieces"]["sprocket_L"]["pivot"][1]))
        front_z = float(ground[:, 0].max()) - mid - 0.5 * fr
        rear_z = float(ground[:, 0].min()) - mid + 0.5 * rr
        borrow = "sprocket_L"
    else:
        # Its own wheels (and a roller's drum) become pieces: `tyre_*`, their knuckles `kn_*`, so heavy.py leaves
        # them to the pieces. The physics wheels stand at the first and last axles, as wide and as tall as theirs.
        wheels = [n for n, q in spec["pieces"].items() if n.startswith("wheel_") or n == m.get("drum")]
        for n in spec["pieces"]:
            if n.startswith("wheel_"):
                renames[n] = "tyre_" + n[len("wheel_"):]
            elif n.startswith("knuckle_"):
                renames[n] = "kn_" + n[len("knuckle_"):]
        if m.get("drum"):
            renames[m["drum"]] = "tyre_drum"  # (heavy.py's own "drum" is a mixer's)
        boxes = {n: mesh_box(g0, n) for n in wheels}
        xs = {n: float(spec["pieces"][n]["pivot"][0]) for n in wheels}
        def axle(x):
            on = [n for n in wheels if abs(xs[n] - x) < 0.3 and boxes[n] is not None]
            radius = max(float(boxes[n][1][1] - boxes[n][0][1]) / 2 for n in on)
            outer = max(max(abs(float(boxes[n][0][0])), abs(float(boxes[n][1][0]))) for n in on)
            width = min(float(boxes[n][1][0] - boxes[n][0][0]) for n in on)
            return radius, 2.0 * (outer - 0.5 * min(width, outer)), width, on[0]
        if m.get("axles"):
            # Where the physics stands when the drawn wheels don't say (a half-track's or snow coach's tracks behind,
            # a coach's skis in front): (x, radius, gauge) each, the json's frame.
            fx, fr, ft = (float(v) for v in m["axles"]["front"])
            rx, rr, rt = (float(v) for v in m["axles"]["rear"])
            fw = rw = 0.3
            borrow = m["axles"].get("borrow") or wheels[0]
        else:
            fx, rx = max(xs.values()), min(xs.values())
            fr, ft, fw, borrow = axle(fx)
            rr, rt, rw, _ = axle(rx)
        front_z, rear_z = fx - mid, rx - mid
        borrow = renames.get(borrow, borrow)
    spec = renamed(spec, renames)
    rn = lambda n: renames.get(n, n)  # noqa: E731
    levers = {lv: (rn(lead), [("-" if f.startswith("-") else "") + rn(f.lstrip("-")) for f in fl]) for lv, (lead, fl) in m["levers"].items()}
    pieces = spec["pieces"]
    tables = lever_tables(spec, levers, m.get("swing", 180.0))
    swing = levers.get("arm_swing", (None,))[0]
    # The steering: each piece to its degrees at full left lock.
    steer = m.get("steer", {})
    if isinstance(steer, str):
        steer = {n: float(v) for n, v in spec["poses"][steer].items()
                 if not n.endswith(("_barrel", "_rod")) and not n.startswith(("track_rod", "tie_rod"))}
    steer = {rn(n): v for n, v in steer.items()}
    lock = float(m.get("lock", 1.0))
    # A steam engine's motion (`crank`: the file's poses at a quarter, half and three quarters of a turn): each piece
    # the crank works (crosshead, connecting rod, valve gear) by its table over one turn of the engine.
    crank = {}
    if m.get("crank"):
        turn = [(0.25, spec["poses"][m["crank"][0]]), (0.5, spec["poses"][m["crank"][1]]), (0.75, spec["poses"][m["crank"][2]])]
        for n in set().union(*(set(p) for _, p in turn)):
            if pieces[n]["limits"] == "spin":
                continue  # (the crankshaft and the governor just spin)
            # (Four points a turn: through them a smooth round, a0 + a1 cos + b1 sin + a2 cos 2, the shape a crank and
            # its rods make, in 24 steps.)
            v = [0.0] + [float(p.get(n, 0.0)) for _, p in turn]
            a0 = (v[0] + v[1] + v[2] + v[3]) / 4.0
            a2 = (v[0] - v[1] + v[2] - v[3]) / 4.0
            a1 = (v[0] - v[2]) / 2.0
            b1 = (v[1] - v[3]) / 2.0
            crank[n] = [(k / 24.0, round(a0 + a1 * math.cos(k / 24.0 * 2 * math.pi) + b1 * math.sin(k / 24.0 * 2 * math.pi)
                                         + a2 * math.cos(k / 12.0 * 2 * math.pi), 5)) for k in range(25)]

    moving = {}
    for n, q in pieces.items():
        if tracked and n.startswith(("wheel_", "knuckle_")):
            continue
        d = {"pivot": game_point(q["pivot"], mid), "axis": game_axis(q["axis"])}
        lim = q["limits"]
        if isinstance(lim, dict):
            # A slide: along its vector, its share of the farther end of its range.
            rng = [float(v) for v in lim["range"]]
            d["axis"] = game_axis(lim["vector"]) if any(lim["vector"]) else d["axis"]
            d["slide"] = max(abs(rng[0]), abs(rng[1])) or 1.0
        elif isinstance(lim, list):
            far = lim[1] if abs(lim[1]) >= abs(lim[0]) else lim[0]
            d["open"] = round(abs(float(far)), 1)
            if far < 0 and n not in tables and n not in steer and n not in crank:  # (doors, hoods: opened the way their far limit says)
                d["axis"] = [-a for a in d["axis"]]
        else:
            d["open"] = 1.0
        parent = q.get("parent", "body")
        if parent != "body":
            d["parent"] = parent
        moving[n] = d

    def driver(name, mv, r, poses):
        got = own_driver(name, mv, r, poses)
        if got is None:
            return None
        word, extra = got
        # What moves at any distance is cut out of the light body too (heavy.py cuts the job controls' pieces): the
        # wheels, what steers, and whatever rides on something that moves (a crane's winches on its upper).
        if not word.startswith(("work:", "aim:", "level")) and (word in ("steer", "spin:wheel", "crank") and name != "steering_wheel"
                                                                 or word == "spin:engine" and m.get("crank")
                                                                 or pieces[name].get("parent", "body") != "body"):
            extra = dict(extra, cut=True)
        return word, extra

    def own_driver(name, mv, r, poses):
        for end, other in (("_barrel", "_rod"), ("_rod", "_barrel")):
            # A ram's barrel and rod (boom_barrel, steer_barrel_L): each aims at the other's pin (the game's Aim), so
            # they stay on their pins.
            at = name.rfind(end)
            if at > 0 and name[at + len(end):] in ("", "_L", "_R") and name[:at] + other + name[at + len(end):] in pieces:
                return "aim:" + name[:at] + other + name[at + len(end):], {}
        if name in crank:
            if "slide" in mv:
                return "crank", {"table": [[c, v / mv["slide"]] for c, v in crank[name]]}
            return "crank", {"table": [[c, v] for c, v in crank[name]], "degrees": 1.0}
        if name in m.get("crank_spin", ()):
            return "spin:engine", {"degrees": 1.0}
        if name in tables:
            lever, rows = tables[name]
            if "slide" in mv:
                full = mv["slide"]
                return "work:" + lever, {"table": [[c, v / full] for c, v in rows]}
            return "work:" + lever, {"table": rows, "degrees": 1.0}
        if name == swing and name not in tables:
            s_ = m.get("swing", 180.0)
            return "work:arm_swing", {"table": [[-1.0, -s_], [0.0, 0.0], [1.0, s_]], "degrees": 1.0}
        if name in m.get("level", []):
            return "level", {}
        if name in m.get("followers", {}):
            lever, deg = m["followers"][name]
            return "work:" + lever, {"table": [[-1.0, -deg], [0.0, 0.0], [1.0, deg]], "degrees": 1.0}
        if name in steer:
            # (The game's Steer turns -degrees at full left lock: + left in the files.)
            return "steer", {"degrees": -steer[name]}
        if name.startswith("tyre_") or (pieces[name]["limits"] == "spin" and name.startswith(
                ("bogie_", "idler_", "return_roller_", "road_wheel_", "rear_idler", "drive_axle"))):
            return "spin:wheel", {"degrees": 1.0}
        if m.get("ropes") and name == m["ropes"][0]:
            return "work:" + tables[m["ropes"][1]][0], {"table": [[-1.0, 0.0], [1.0, 0.0]], "degrees": 0.0}
        if name.startswith("sprocket_"):
            return "spin:drive", {"degrees": 1.0}
        if name in DOORS:
            return DOORS[name], {}
        if name in HOODS:
            return "hood", {}
        if name.startswith("wiper"):
            return "wiper", {}
        if name == "fan":
            return "spin:engine", {"degrees": 1.0}
        if mv.get("open", 0) and isinstance(pieces[name]["limits"], list) and name.startswith(("locker_", "cabinet_door", "generator_door", "battery_door", "fuel_cap", "deck_hatch")):
            return "hood", {}
        return heavy_driver(name, mv, r, {})

    seat = (m.get("seat") or spec.get("points", {}).get("seat_driver"))
    seats = {"seat_driver": [round(float(seat[1]), 4), round(float(seat[2]) + 0.10, 4), round(float(seat[0]) - mid, 4)]} if seat else {}
    size = [round(float(hi[2] - lo[2]), 3), round(float(hi[0] - lo[0]), 3), round(float(hi[1] - lo[1]), 3)]
    axle = {"tyre_radius": fr, "tyre_width": 0.6, "rim_radius": 0.6 * fr, "bump": 0.05, "droop": 0.05, "liftable": False,
            "wheel_centre_height": fr, "track": round(ft, 4), "twin": False, "twin_spacing": 0.0, "driven": True}
    rear_axle = dict(axle, tyre_radius=rr, rim_radius=0.6 * rr, wheel_centre_height=rr, track=round(rt, 4))
    rear_lock = 0.0
    front_lock = lock if not m.get("rear_steer") else 1.0
    if not tracked:
        axle["tyre_width"], rear_axle["tyre_width"] = round(fw, 3), round(rw, 3)
        # (No springs on most of them: they ride on their big tyres' give, about a tenth of a metre.)
        for a in (axle, rear_axle):
            a["bump"], a["droop"] = 0.10, 0.06
        if m.get("rear_steer"):
            rear_lock = lock
    if m.get("travel"):  # (a groomer's sprung road wheels: real travel, it runs at twenty-odd over the moguls)
        for a in (axle, rear_axle):
            a["bump"] = a["droop"] = float(m["travel"])
    r = {"size": size, "steer_lock": lock if not tracked else 0.0,
         "suspension_travel": m.get("travel", 0.06 if tracked else 0.10),
         "mass_kg": m["mass"], "seats": seats,
         "points": {"engine": game_point(pieces["fan"]["pivot"], mid) if "fan" in pieces else [0.0, 1.2, 0.0],
                    "tow_front": [0.0, 0.5, round(float(hi[2]) - mid - 0.1, 4)], "tow_rear": [0.0, 0.5, round(float(lo[2]) - mid + 0.1, 4)]},
         "moving": moving,
         # (heavy.py wants a steering front axle: a crawler's or a forklift's front pair has a lock of a degree it never uses)
         "axles": [dict(axle, name="F", z=round(front_z, 4), steering_lock_deg=front_lock if not tracked else 1.0),
                   dict(rear_axle, name="R", z=round(rear_z, 4), steering_lock_deg=rear_lock)]}
    for name, at in m.get("points", {}).items():  # (named points of its own, in the json's frame: a tow bar's eye)
        r["points"][name] = game_point(at, mid)
    spec["redline"] = r
    spec["name"] = m["name"]
    wsrc = with_wheels(src, key, {"front_track": ft, "rear_track": rt, "front_z": front_z, "rear_z": rear_z,
                                  "front_radius": fr, "rear_radius": rr}, mid, spec, borrow=borrow, renames=renames)
    info = convert_heavy(wsrc, out_root, slug, driver=driver)
    with open(os.path.join(out_root, slug, slug + ".parts"), "a") as f:
        if tracked:
            f.write("tracked 1\n")
        else:
            f.write("wheels_hidden 1\n")  # (its own wheels are pieces)
        if m.get("rear_steer"):
            f.write("rear_steer\n")
        f.write("top_speed %.4g\n" % m["top"])
        moved = Glb(os.path.join(wsrc, key + ".glb"))
        for piece in m.get("tools", []):
            for q in tool_tips(moved, rn(piece)):
                f.write("tip %s %.4f %.4f %.4f\n" % (rn(piece), q[0], q[1], q[2]))
        if m.get("seat_on"):
            f.write("seat_on %s\n" % m["seat_on"])
        if m.get("wraps"):
            f.write("swing_wraps\n")
        for n, lever in enumerate(LEVERS):
            if lever in levers:
                f.write("work %s\n" % lever)
                f.write("lever %d %s\n" % (n, m["labels"][lever]))
                lead = levers[lever][0]
                if lead in tables:
                    rows = tables[lead][1]
                    if rows[0][0] > -1.0 or rows[-1][0] < 1.0:
                        f.write("lever_range %d %g %g\n" % (n, rows[0][0], rows[-1][0]))  # (the rest is one end)
        if m.get("ropes"):
            # The hoist ropes from the top sheaves down to the headframe: as long as the gap.
            rope, frame = m["ropes"]
            q = pieces[rope]["limits"]
            length = float(q["length"])
            top = game_point(pieces[rope]["pivot"], mid)
            rows = tables[frame][1]
            tab = " ".join("%g %.4f" % (c, max(length - v, 0.05) / length) for c, v in rows)
            f.write("stretch %s %s %.4f %.4f %.4f 0 -1 0 %s\n" % (rope, tables[frame][0], top[0], top[1], top[2], tab))
    return info


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("src")
    ap.add_argument("--out", required=True)
    ap.add_argument("--slug", required=True)
    a = ap.parse_args()
    i = convert_machine(a.src, a.out, a.slug)
    print(i["name"], "->", a.slug, i["triangles"], "pieces", len(i["pieces"]))
