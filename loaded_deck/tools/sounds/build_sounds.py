"""Cuts Loaded Deck's sounds (loaded_deck/assets/sounds) out of real, openly licensed recordings.

Nothing is synthesised. A sound is only cut, faded, filtered below hearing, levelled and,
for loops, crossfaded into itself. One room (pachinko/parlour) lays several real recordings over each other. The recordings, their authors and licences are in
sources.json next to this file; CREDITS.md is written from the same list, so a
sound can't be used without being credited.

    python build_sounds.py fetch SOURCES_DIR                 downloads what is missing (no account needed)
    python build_sounds.py build SOURCES_DIR ../../assets/sounds
    python build_sounds.py build SOURCES_DIR ../../assets/sounds tram/ cars/horn    only these; the rest stays as it is
    python build_sounds.py check ../../assets/sounds         format, level and loop-seam checks

Needs numpy, and ffmpeg on the PATH (or `pip install imageio-ffmpeg`).

Output: 48 kHz 16-bit mono FLAC, <group>/<name>_<take>.flac, takes from 1, peak -3 dBFS.
Files whose name is in LOOPS play end to start with no gap.
"""
import json
import os
import shutil
import subprocess
import sys
import time
import urllib.request

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
R = 48000
PEAK = 10 ** (-3 / 20)
SOURCES = json.load(open(os.path.join(HERE, "sources.json"), encoding="utf8")) if os.path.exists(os.path.join(HERE, "sources.json")) else {}

# --- What is cut from where -------------------------------------------------------------
# ("cut",  source, start s, end s)            one take, as it is between two times
# ("hits", source, start s, end s, n, len s)  the n cleanest single hits in a stretch
# ("loop", source, start s, end s, fade s)    a loop: the end is crossfaded into the start
# ("quilt", [(source, start, end), ...], total s, fade s)  a longer loop laid from short clean stretches
# ("scatter", total s, [(source, start, end, times, dB), ...])  a busy room: stretches of real recordings laid over
#                                                         each other at different moments, round and round

EVIAN = "fs/59194"      # one whole spin at a real table: launch, 17 s of roll, the drop, the wheel alone
BANDIT = "fs/316887"    # a mechanical one-armed bandit, taped in 1975
PAJATSO = "fs/278181"   # coins paid into a metal cup

TODEN = "ap/17564_20442"        # a small old hand-driven car on the Toden Arakawa line, Tokyo's last tram
KYOTO_TRAM = "ap/55732_63697"   # the Kyoto tramway, since closed
CHARUMERA = "usc/MUSCWind_Japanese_noodle_vendor_plays_flute_to_summon"
FIREWATCH = "ap/66480_76869"    # hi no yojin: the night fire watch, with wooden clappers
PRINZ = "wm/WWS_CarPrinzNSU1200Cengine"      # small rear-engined air-cooled cars, the nearest found to a 1960s Subaru 360 or Mazda R360
BEETLE = "wm/WWS_VolkswagenBeetle8211engine"
PACHINKO = "ap/69658_81113"     # children at hand-flicked pachinko machines
GIRDERS = "usc/METLMvmt_GIRDERS_Steel_girders_wrench_and_tear_creaking_metal"
FOGHORN = "usc/HORNAir_Fog_horn_in_LA_Harbor_boat_motor_in_foreground"

SOUNDS = {
    # Roulette
    "roulette/ball_launch": [("cut", EVIAN, 0.195, 1.60)],
    "roulette/ball_roll": [("loop", EVIAN, 4.0, 16.4, 0.8)],
    "roulette/ball_roll_fast": [("loop", EVIAN, 0.55, 3.45, 0.4)],
    "roulette/ball_deflector": [("cut", EVIAN, a, b) for a, b in
                                ((20.020, 20.140), (20.145, 20.258), (20.262, 20.365), (20.372, 20.478), (20.482, 20.615),
                                 (20.625, 20.755), (20.762, 20.885))],
    "roulette/ball_pocket": [("cut", EVIAN, 20.892, 22.0), ("cut", EVIAN, 21.160, 22.0), ("cut", EVIAN, 21.385, 22.0)],
    "roulette/ball_drop": [("cut", EVIAN, 20.020, 22.1)],
    "roulette/wheel_spin": [("quilt", [(EVIAN, 24.35, 26.0), (EVIAN, 25.1, 26.85)], 8.0, 0.4)],

    # Chips
    "chips/single": [("hits", "fs/271392", 2.0, 79.0, 8, 0.30)],
    "chips/stack": [("cut", "fs/445142", 2.405, 2.75), ("cut", "fs/445142", 3.785, 4.15), ("cut", "fs/445142", 0.68, 0.98),
                    ("cut", "fs/445142", 1.03, 1.32), ("cut", "fs/445142", 8.52, 9.02), ("cut", "fs/445142", 9.86, 10.50)],
    "chips/slide": [("cut", "fs/445141", 11.24, 12.50), ("cut", "fs/445141", 6.03, 7.62), ("cut", "fs/707910", 0.46, 0.97)],
    "chips/pile_push": [("cut", "fs/532861", 0.085, 0.80), ("cut", "fs/492639", 1.65, 2.50), ("cut", "fs/541524", 0.23, 1.10),
                        ("cut", "fs/562942", 7.70, 8.95)],

    # Cards
    "cards/deal": [("cut", "fs/571575", 0.02, 0.62), ("cut", "fs/571576", 0.02, 0.62), ("cut", "fs/571577", 0.02, 0.66),
                   ("hits", "fs/539274", 4.0, 18.0, 6, 0.32)],
    "cards/flip": [("hits", "fs/547239", 0.5, 18.6, 6, 0.30)],
    "cards/shuffle": [("cut", "fs/256508", 0.28, 1.76), ("cut", "fs/569069", 0.03, 1.36), ("cut", "fs/19245", 0.09, 0.90),
                      ("cut", "fs/220851", 2.10, 3.45), ("cut", "fs/220851", 5.93, 7.45)],
    "cards/bridge": [("cut", "fs/256508", 3.05, 3.95)],
    "cards/slide": [("cut", "fs/571574", 0.0, 0.33), ("cut", "fs/571581", 0.0, 0.33), ("cut", "fs/547239", 1.68, 2.15),
                    ("cut", "fs/547239", 7.68, 8.25), ("cut", "fs/547239", 10.02, 10.55)],

    # Slot machine
    "slots/lever_pull": [("cut", BANDIT, 14.38, 16.12), ("cut", BANDIT, 19.93, 21.05), ("cut", BANDIT, 24.19, 25.45),
                         ("cut", BANDIT, 30.65, 32.25), ("cut", BANDIT, 9.76, 11.10)],
    "slots/reel_spin": [("quilt", [(BANDIT, 11.12, 12.08), (BANDIT, 25.48, 26.36), (BANDIT, 18.02, 19.22)], 5.0, 0.12)],
    "slots/reel_stop": [("cut", BANDIT, a, b) for a, b in
                        ((12.10, 12.42), (12.84, 13.14), (16.58, 16.92), (17.13, 17.45), (17.68, 17.98),
                         (21.70, 22.02), (22.36, 22.66), (26.38, 26.66), (26.92, 27.20), (33.42, 33.72))],
    "slots/coin_payout": [("cut", BANDIT, 4.62, 5.60), ("cut", BANDIT, 28.38, 29.18), ("cut", BANDIT, 35.62, 36.42),
                          ("cut", BANDIT, 38.42, 39.20)],
    "slots/jackpot": [("cut", BANDIT, 41.19, 56.20)],
    "slots/bell": [("cut", "usc/G20_26_Pinball_Bell", a, b) for a, b in
                   ((4.555, 6.25), (6.81, 7.72), (26.42, 28.10), (28.44, 30.10), (30.595, 32.25), (32.93, 34.60))],
    "slots/bell_ring": [("loop", "usc/R04_60_Small_Constant_Bell", 0.12, 4.15, 0.25)],

    # Coins
    "coins/drop_metal": [("hits", PAJATSO, 80.0, 94.0, 7, 0.20)],
    "coins/drop_coins": [("cut", "fs/349274", 0.05, 0.42), ("cut", "fs/349281", 0.12, 0.60), ("cut", "fs/349275", 0.17, 0.70),
                         ("cut", "fs/240780", 0.59, 0.86)],
    "coins/spin": [("cut", "fs/197214", 0.68, 3.62), ("cut", "fs/197214", 10.48, 14.40), ("cut", "fs/197214", 29.25, 32.95)],
    "coins/cascade": [("cut", PAJATSO, 0.93, 3.25), ("cut", PAJATSO, 8.52, 10.50), ("cut", PAJATSO, 18.98, 20.75),
                      ("cut", "fs/261379", 2.50, 6.50), ("cut", "fs/31377", 0.95, 3.55)],

    # Room
    "room/crowd": [("loop", "usc/G16_05_Casino_Ambience", 2.0, 42.5, 2.5),
                   ("loop", "usc/GAMECas_Casino_roulette_walla_chips_clicking", 0.3, 37.6, 2.5),
                   ("loop", "usc/GAMECas_Casino_barroom_walla_roulette_table", 0.5, 48.0, 3.0)],
    "room/glass_clink": [("hits", "fs/545567", 0.5, 17.4, 6, 0.55), ("hits", "fs/325195", 3.5, 23.0, 4, 0.55)],
    "room/glass_toast": [("cut", "fs/269395", 2.10, 5.0), ("cut", "fs/178178", 0.0, 2.0)],
    "room/step_carpet": [("hits", "fs/205731", 0.0, 75.0, 10, 0.30)],
    "room/step_steel": [("hits", "fs/463665", 17.0, 60.0, 10, 0.60)],

    # Ship
    "ship/hull_creak": [("cut", "usc/G27_11_Ship_Creaks", a, b) for a, b in
                        ((12.20, 14.60), (18.55, 22.60), (22.95, 29.0), (30.05, 39.30), (39.40, 42.60), (43.10, 44.45), (48.40, 54.60))],
    "ship/hull_working": [("loop", "usc/R28_03_Large_Wood_Ship_Creaking", 1.0, 48.0, 3.0)],
    "ship/storm_wind": [("loop", "usc/G56_18_Hurricane_Wind", 5.5, 54.0, 4.0), ("loop", "usc/R03_03_Cold_Wind_on_Ship", 1.2, 26.2, 3.0),
                        ("loop", "usc/G55_08_Stormy_Wind", 4.5, 52.0, 4.0)],
    "ship/waves_hull": [("loop", "usc/G54_30_Waves_Heard_from_Ship_s_Hold", 2.0, 63.0, 4.0), ("loop", "usc/G54_02_Bow_Wave", 1.5, 46.0, 3.0)],
    "ship/wave_hit": [("cut", "usc/G53_05_Heavy_Wave_Hits", 3.1, 11.3)],
    "ship/engine_room": [("loop", "wm/WWS_Steamengineandsignalbell", 5.0, 54.0, 1.0),
                         ("loop", "usc/MOTRTurb_Engine_room_high_whine_from_turbines", 0.3, 24.4, 2.0),
                         ("loop", "wm/WWS_Halfspeed", 3.0, 46.0, 0.6)],
    "ship/valve_wheel": [("cut", "fs/31380", a, b) for a, b in
                         ((2.28, 4.55), (6.98, 8.28), (8.52, 9.82), (10.98, 12.35), (15.80, 16.80), (27.38, 29.55))],
    "ship/valve_crank": [("cut", "usc/G27_03_Metallic_Crank", 14.0, 20.0)],
    "ship/pump_motor": [("loop", "usc/G45_16_Submarine_Compressor_Motor", 6.8, 20.0, 1.0),
                        ("loop", "usc/G40_05_Electric_Motor_with_Hiss", 9.0, 40.0, 2.0)],
    "ship/horn": [("cut", "usc/G37_08_Ship_Horn", 6.50, 11.6), ("cut", "usc/G37_08_Ship_Horn", 12.85, 17.6),
                  ("cut", "usc/G37_08_Ship_Horn", 3.60, 5.0)],
    "ship/bell": [("cut", "usc/G20_17_Ship_s_Bell", 75.0, 77.15)],
    "ship/thunder": [("cut", "usc/R30_28_Classic_Thunder_Clap", 0.50, 9.6), ("cut", "usc/R30_29_Classic_Thunder_Clap", 1.12, 5.05),
                     ("cut", "usc/R30_30_Classic_Thunder_Clap", 0.78, 8.6),
                     ("cut", "usc/G46_06_Treble_Heavy_Thunder_Crack", 4.80, 20.5), ("cut", "usc/G46_06_Treble_Heavy_Thunder_Crack", 73.3, 97.5),
                     ("cut", "usc/G46_10_Thunderclap_and_Roll", 1.93, 7.7), ("cut", "usc/G46_11_Rolling_Thunder", 0.73, 12.1)],
    "ship/thunder_far": [("cut", "usc/THUN_Thunder_long_distant_rolling_sound", 0.0, 15.6), ("cut", "usc/THUN_Rolling_thunder_rumble", 0.0, 21.0)],

    # --- Tokyo, the night of 24 September 1964 ---
    # Trams
    "tram/ride_inside": [("loop", TODEN, 10.0, 50.0, 2.0), ("loop", TODEN, 308.0, 342.0, 2.0), ("loop", KYOTO_TRAM, 44.0, 61.5, 1.5)],
    "tram/motor": [("loop", "usc/G50_04_Trolley_Low_Motor_Idling", 10.0, 43.2, 2.0), ("loop", "usc/G50_05_Trolley_Low_Motor_Rumbling_2", 20.0, 46.0, 2.0)],
    "tram/one_stop": [("cut", "usc/G50_05a_Trolley_Stops_and_Starts", a, b) for a, b in ((10.0, 28.6), (29.0, 52.0), (54.2, 72.0), (98.5, 116.5))],
    "tram/pass": [("cut", "usc/G50_01_Trolley_Street_Scene", 6.0, 27.2), ("cut", "usc/G50_07_Trolley_Passes_By", 3.0, 26.6),
                  ("cut", "usc/G50_03_Trolley_Squeak_and_Rumbling", 14.5, 42.1), ("cut", "usc/G50_06_Trolley_Drive_By", 4.5, 50.4)],
    "tram/bell": [("cut", TODEN, 70.40, 71.75), ("cut", TODEN, 243.05, 244.60), ("cut", "usc/R04_39_Trolley_Bell", 0.27, 1.23),
                  ("cut", "usc/R04_39_Trolley_Bell", 1.24, 3.30), ("cut", "usc/G50_02_Trolley_Rumbling_with_Clangs", 23.42, 28.0)],
    "tram/door_air": [("cut", "ap/66260_76609", 127.40, 129.90), ("cut", "ap/66260_76609", 271.95, 274.0), ("cut", KYOTO_TRAM, 18.20, 19.10),
                      ("cut", KYOTO_TRAM, 40.48, 43.6)],
    "tram/door_slide": [("cut", "usc/G49_05_Metal_Train_Compartment_Doors", a, b) for a, b in ((0.98, 1.85), (2.15, 3.30), (7.50, 8.60), (8.72, 10.2), (11.6, 12.7), (13.0, 14.3))],

    "tram/door_fold": [("cut", "wm/WWS_102Ntramdoors", a, b) for a, b in ((0.45, 2.6), (3.4, 5.6), (7.3, 9.5), (10.6, 12.9), (13.9, 15.7), (16.6, 18.8))],

    # Level crossing
    "crossing/bell": [("loop", "usc/G49_04_Long_Rail_Crossing_Bell", 0.4, 20.2, 0.5), ("loop", "usc/R04_63_Train_Crossing", 0.55, 14.5, 0.3)],
    "crossing/train_pass": [("cut", "ap/32961_37865", 24.0, 47.5), ("cut", "usc/G48_15_Subway_By", 1.4, 27.1)],

    # Streets
    "street/crowd_ginza": [("loop", "ap/17483_20360", 4.0, 55.0, 3.0), ("loop", "ap/17483_20360", 90.0, 135.0, 3.0)],
    "street/station": [("loop", "usc/R07_26_Train_or_Subway_Station", 0.5, 28.7, 2.0), ("loop", "ap/69656_81111", 104.0, 150.0, 3.0)],
    "street/footsteps_many": [("loop", "usc/G17_30_Pedestrian_Footsteps_on_Pavement", 1.2, 40.6, 2.0), ("loop", "usc/G17_31_Pedestrian_Footsteps_on_Pavement", 2.2, 35.7, 2.0)],
    "street/geta": [("hits", "ap/26755_30862", 26.0, 64.0, 9, 0.22)],
    "street/noodle_flute": [("cut", CHARUMERA, 0.20, 13.72), ("cut", CHARUMERA, 14.25, 23.95), ("cut", CHARUMERA, 24.42, 30.25)],
    "street/fire_watch": [("cut", FIREWATCH, a, b) for a, b in ((657.6, 666.2), (672.6, 680.8), (699.2, 707.6), (713.8, 722.2), (726.2, 735.2))],
    "street/clappers": [("hits", FIREWATCH, 655.0, 736.0, 8, 0.60)],
    "street/watch_call": [("cut", FIREWATCH, a, b) for a, b in ((660.4, 663.6), (675.0, 678.3), (702.1, 704.9), (716.7, 719.5), (729.0, 732.2))],
    "street/crockery": [("cut", "usc/CERMCrsh_Pottery_fall_and_breaks", a, b) for a, b in ((3.85, 5.8), (7.05, 9.0), (12.45, 14.7))],
    "street/meow": [("cut", "usc/G12_36_Cat_Meows", a, b) for a, b in ((6.3, 7.35), (10.3, 11.45), (13.2, 14.05))],
    "street/guitar": [("loop", "wm/Barrios_Divagacion_1912", 12.0, 82.0, 1.5)],
    "street/vendor_call": [("cut", "ap/17366_20212", 0.10, 10.0), ("cut", "ap/17366_20212", 10.0, 22.9)],
    "street/bicycle_bell": [("cut", "usc/R04_61_Bicycle_Bell", a, b) for a, b in ((0.25, 2.3), (4.25, 6.6), (12.35, 14.8), (20.6, 23.0), (24.75, 27.2))],
    "street/traffic_jam": [("loop", "usc/G37_01_Traffic_Jam", 8.0, 59.5, 2.0)],

    # Pachinko
    "pachinko/play": [("cut", PACHINKO, a, b) for a, b in ((25.0, 32.5), (50.2, 60.6), (82.5, 91.5), (103.0, 105.9))],
    "pachinko/ball": [("hits", PACHINKO, 0.0, 121.0, 12, 0.14)],
    "pachinko/payout": [("cut", PAJATSO, 0.93, 3.25), ("cut", PAJATSO, 8.52, 10.50), ("cut", PAJATSO, 18.98, 20.75)],
    "pachinko/parlour": [("scatter", 40.0, [("ap/17483_20360", 55.0, 88.0, 3, -9), (PACHINKO, 25.0, 32.5, 12, 0), (PACHINKO, 50.2, 60.6, 9, 0),
                                            (PACHINKO, 82.5, 91.5, 10, -3), (PAJATSO, 0.93, 3.25, 5, -9), (PAJATSO, 8.52, 10.50, 5, -9),
                                            ("usc/GAMEArcd_Pinball_machine_sequence_2", 25.7, 33.0, 3, -8),
                                            ("usc/GAMEArcd_Pinball_machine_sequence_1", 18.8, 25.8, 3, -8)])],

    # Food stalls
    "food/fry": [("loop", "ap/frying-pan-01", 8.0, 45.0, 2.0), ("loop", "ap/47738_54250", 8.0, 40.0, 2.0)],
    "food/stall": [("loop", "ap/17376_20222", 3.8, 32.0, 2.0), ("loop", "ap/17376_20222", 62.0, 106.0, 3.0), ("loop", "ap/17698_20581", 1.5, 28.5, 2.0)],
    "food/big_sizzle": [("cut", "ap/17698_20581", 27.0, 48.0)],

    # Fish market
    "market/fish_market": [("loop", "ap/25484_29528", 5.0, 50.0, 3.0), ("loop", "ap/25484_29528", 95.0, 150.0, 3.0)],
    "market/dawn_port": [("loop", "ap/59474_68271", 5.0, 65.0, 4.0), ("loop", "ap/59474_68271", 200.0, 260.0, 4.0)],
    "market/fish_pens": [("loop", "ap/67577_78228", 120.0, 165.0, 3.0), ("loop", "ap/67577_78228", 380.0, 415.0, 3.0)],

    # The typhoon
    "weather/rain_street": [("loop", "usc/G39_22_Rain_on_Concrete", 5.0, 50.0, 2.0), ("loop", "usc/R23_32_Rain_Downpour", 9.0, 29.4, 1.5),
                            ("loop", "usc/R22_23_Rain_Falls_Hard_on_Cement", 0.4, 13.4, 1.0)],
    "weather/rain_roof": [("loop", "ap/66172_76498", 20.0, 65.0, 3.0), ("loop", "ap/66172_76498", 335.0, 380.0, 3.0),
                          ("loop", "usc/R30_24_Rain_on_Roof_and_Concrete", 12.0, 57.0, 3.0), ("loop", "usc/RAINInt_Rain_on_a_flat_roof", 0.3, 24.8, 1.5)],
    "weather/rain_umbrella": [("loop", "ap/70476_82176", 105.0, 150.0, 2.0), ("loop", "ap/42286_48219", 12.0, 55.0, 2.0)],
    "weather/drips_umbrella": [("loop", "ap/17817_20707", 5.0, 45.0, 2.0)],
    "weather/drain": [("loop", "ap/27597_31815", 10.0, 50.0, 3.0)],
    "weather/car_wet_road": [("cut", "usc/G13_36_Car_in_Rain", 1.7, 19.2), ("cut", "usc/G13_36_Car_in_Rain", 40.2, 57.6),
                             ("cut", "ap/70069_81616", 40.0, 53.0), ("cut", "ap/70069_81616", 186.0, 215.0), ("cut", "ap/70069_81616", 262.0, 279.0)],
    "weather/typhoon_indoors": [("loop", "ap/38818_44344", 4.0, 65.0, 4.0)],
    "weather/gust_metal": [("cut", "ap/41766_47617", a, b) for a, b in ((116.3, 119.4), (121.0, 127.0), (130.0, 137.0), (138.6, 143.0), (150.9, 153.8), (234.5, 243.0))],
    "weather/wind_wires": [("loop", "ap/44454_50543", 36.0, 75.0, 4.0), ("loop", "ap/44454_50543", 85.0, 118.0, 4.0), ("loop", "ap/71909_83976", 122.0, 168.0, 4.0)],

    # Cars, trucks and horns
    "cars/small_start": [("cut", PRINZ, 0.10, 4.4), ("cut", BEETLE, 0.10, 4.6)],
    "cars/small_idle": [("loop", PRINZ, 39.8, 45.2, 0.5), ("loop", PRINZ, 8.0, 12.6, 0.5), ("loop", BEETLE, 44.4, 52.6, 0.6), ("loop", BEETLE, 18.8, 25.6, 0.6)],
    "cars/small_run": [("loop", PRINZ, 54.2, 58.8, 0.5)],
    "cars/small_rev": [("cut", PRINZ, 24.0, 30.6), ("cut", PRINZ, 12.6, 19.0), ("cut", PRINZ, 35.0, 40.0), ("cut", BEETLE, 15.8, 19.2), ("cut", BEETLE, 27.6, 31.0)],
    "cars/small_horn": [("cut", "wm/WWS_CarPrinzNSU1200C8211horn", 0.20, 1.1), ("cut", "wm/WWS_CarPrinzNSU1200C8211horn", 2.75, 3.85),
                        ("cut", "wm/WWS_CarPrinzNSU1200C8211horn", 11.60, 14.75), ("cut", "wm/WWS_VolkswagenBeetle8211horn", 6.40, 8.15),
                        ("cut", "wm/WWS_VolkswagenBeetle8211horn", 10.45, 12.3)],
    "cars/scooter": [("loop", "usc/VEHMoto_Vespa_scooter", 14.0, 23.0, 0.6), ("loop", "usc/G13_20_Small_Motorcycle", 24.0, 60.0, 1.0)],
    "cars/scooter_pass": [("cut", "usc/G41_07_Small_Motorcycle", 1.45, 10.1), ("cut", "usc/R16_49_Motorcycle_In_and_Stop", 1.5, 7.7)],
    "cars/car_park": [("cut", "usc/VEHCar_Volkswagen_in_stop_in_large_garage", 0.15, 9.95)],
    "cars/car_start": [("cut", "usc/G13_1_17_Old_Car_Starts_and_Idles", 6.65, 11.6)],
    "cars/truck_idle": [("loop", "usc/G14_16_Old_Truck_with_Sputtering_Idle", 7.0, 37.0, 1.0), ("loop", "usc/G14_25_Truck_Idling_and_Stop", 18.0, 41.5, 1.0)],
    "cars/truck_drive": [("loop", "usc/G14_07_Low_Rumbling_Truck", 4.0, 50.0, 2.0), ("loop", "usc/G14_10_Loud_Old_Truck", 18.0, 46.0, 1.5)],
    "cars/truck_start": [("cut", "usc/G14_14_Old_Truck_Start_and_Out", 2.65, 40.0)],
    "cars/truck_pass": [("cut", "usc/G14_06_Empty_Truck_Drive_By", 22.0, 49.0), ("cut", "usc/G14_24_Pickup_Truck", 2.3, 26.0),
                        ("cut", "usc/G14_09_Old_Truck_or_Bus", 17.0, 38.5), ("cut", "usc/G14_09_Old_Truck_or_Bus", 43.0, 65.2)],
    "cars/bus": [("loop", "usc/G14_13_Old_Bus_Complete_Sequence", 28.0, 80.0, 2.0)],
    "cars/horn": [("cut", "usc/R12_41_Old_Car_Horn", 1.76, 2.45), ("cut", "usc/R12_41_Old_Car_Horn", 2.50, 4.0),
                  ("cut", "usc/R12_42_Old_Car_Horn", 0.20, 1.0), ("cut", "usc/R12_42_Old_Car_Horn", 2.22, 3.6), ("cut", "usc/R12_42_Old_Car_Horn", 4.08, 5.3),
                  ("cut", "usc/R12_43_Old_Car_Horns", 7.0, 8.55), ("cut", "usc/R12_43_Old_Car_Horns", 12.38, 14.0), ("cut", "usc/R12_43_Old_Car_Horns", 9.2, 10.2),
                  ("cut", "usc/R12_45_Car_Horn_Beeps", 0.25, 1.55), ("cut", "usc/R12_50_Old_Car_Horn_Beeps", 3.45, 4.6),
                  ("cut", "usc/G37_07_Ford_V_8_Horn", 10.62, 11.9), ("cut", "usc/G37_07_Ford_V_8_Horn", 24.85, 26.4)],

    # Harbour
    "harbour/launch_engine": [("loop", "ap/54455_62287", 45.0, 95.0, 2.0), ("loop", "usc/G22_03_Medium_Sized_Motor_Boat", 2.0, 30.4, 1.5),
                              ("loop", "usc/G22_21_Loud_Motor_Boat", 14.0, 41.0, 1.5)],
    "harbour/launch_pass": [("cut", "usc/G22_17_Motor_Boat_Cruising_By", 2.6, 58.2), ("cut", "usc/G22_20_Motor_Boat_Medium_Speed", 0.5, 20.9)],
    "harbour/putt_boat": [("loop", FOGHORN, 12.6, 33.4, 0.5)],
    "harbour/fog_horn": [("cut", FOGHORN, 5.35, 8.3), ("cut", FOGHORN, 9.2, 12.3), ("cut", "usc/G17_11_Horns_at_Dock", 1.68, 6.2),
                         ("cut", "usc/G17_11_Horns_at_Dock", 32.1, 35.3)],
    "harbour/pier_lap": [("loop", "usc/G54_04_Pier_Lap", 4.0, 60.0, 3.0)],
    "harbour/bell_buoy": [("loop", "usc/BELLMisc_BOUY_Bell_buoy", 1.0, 58.0, 1.5)],
    "harbour/boats_moored": [("loop", "ap/74142_86746", 14.0, 50.0, 3.0)],
    "harbour/rigging": [("loop", "ap/19895_23154", 28.0, 75.0, 3.0)],
    "harbour/docks": [("loop", "usc/G17_12_Harbor_Docks_Activity", 1.2, 28.8, 1.5), ("loop", "usc/G17_13_Working_on_Docks", 1.15, 17.9, 0.8)],

    # --- Livening up the night ---
    # People reacting
    "crowd/cheer_small": [("cut", "usc/R02_15_Small_Group_Cheering_and_Clapping", 0.95, 6.9), ("cut", "usc/R02_15_Small_Group_Cheering_and_Clapping", 8.4, 13.55), ("cut", "usc/R02_15_Small_Group_Cheering_and_Clapping", 14.05, 19.4), ("cut", "usc/R02_15_Small_Group_Cheering_and_Clapping", 20.25, 27.3)],
    "crowd/cheer_men": [("cut", "usc/CRWDCheer_Small_group_men_cheering_encouraging", 0.08, 12.75), ("cut", "usc/CRWDCheer_Small_group_men_cheering_encouraging", 12.95, 17.3), ("cut", "usc/R08_07_Men_Cheering_at_Event", 1.8, 34.0)],
    "crowd/cheer_happy": [("cut", "usc/CRWDCheer_Outdoor_crowd_reactions_cheering_very_happy", a, b) for a, b in
                          ((0.6, 10.9), (11.2, 14.3), (14.4, 23.8), (23.9, 31.3), (31.4, 41.9), (41.95, 49.9))],
    "crowd/cheer_big": [("cut", "usc/G29_38_Giant_Crowd_Cheering", 1.4, 35.6), ("cut", "usc/R19_31_Crowd_Cheers_and_Claps", 0.7, 20.0)],
    "crowd/react": [("cut", "usc/CRWDReac_Crowd_reactions_oohs_ahh_cheering_laughing_", a, b) for a, b in
                    ((5.3, 13.4), (13.5, 25.0), (29.3, 43.0), (44.6, 51.1), (51.2, 59.9), (60.9, 84.9), (86.0, 99.8), (100.8, 113.7))],
    "crowd/applause": [("cut", "usc/G28_33_Audience_Cheers_and_Applauds", 7.6, 29.3), ("cut", "usc/G28_33_Audience_Cheers_and_Applauds", 32.5, 41.6)],
    "crowd/cheering": [("loop", "usc/R08_54_Large_Crowd_Cheering_at_Event", 1.0, 26.3, 2.0), ("loop", "usc/G28_29_Medium_Crowd_Cheers_at_Fight", 4.0, 42.0, 2.0)],
    "crowd/gambling": [("loop", "usc/R05_13_Gambling_Group", 1.0, 13.2, 1.0)],

    # Trains over the arches, heard from below
    "train/overhead": [("cut", "ap/17415_20270", 43.0, 63.0), ("cut", "ap/58519_67147", 57.5, 76.0), ("cut", "ap/58519_67147", 107.0, 126.0),
                       ("cut", "ap/12930_15154", 29.5, 41.5), ("cut", "ap/12930_15154", 97.0, 113.0), ("cut", "ap/23389_27156", 235.0, 246.0),
                       ("cut", "ap/24848_28829", 246.0, 262.0), ("cut", "ap/24848_28829", 302.0, 314.0), ("cut", "ap/62756_77011", 50.0, 70.0)],

    # Metal giving way
    "metal/tear": [("cut", GIRDERS, a, b) for a, b in ((2.25, 5.3), (6.0, 11.9), (13.4, 16.6), (18.5, 20.2), (30.2, 33.0), (33.6, 36.6), (41.0, 47.0), (48.2, 53.6))],
    "metal/groaning": [("loop", GIRDERS, 21.6, 52.0, 0.6)],
    "metal/crunch": [("cut", "usc/METLImpt_Metal_foley_for_car_crash_much_crunching", a, b) for a, b in
                     ((0.1, 0.9), (1.05, 3.0), (3.3, 6.0), (6.2, 7.7), (11.7, 13.9), (16.05, 17.3))],
    "metal/crash": [("cut", "usc/R29_28_Large_Metal_Vehicle_Crashes", 7.9, 12.0), ("cut", "usc/R29_28_Large_Metal_Vehicle_Crashes", 16.4, 22.0),
                    ("cut", "usc/R25_09_Big_Sustained_Crash_Wood_and_Metal", 0.1, 17.0)],
    "metal/drag": [("cut", "usc/METLMvmt_Car_skids_on_its_belly_on_cement_foley", 2.8, 8.3)],
    "metal/bang": [("cut", "usc/METLMvmt_Moving_large_metal_objects_around_in_building_", a, b) for a, b in
                   ((0.18, 0.70), (0.84, 2.3), (2.45, 4.65), (5.1, 6.5), (6.5, 8.4), (9.2, 10.95))],
    "metal/flapping": [("loop", "usc/METLMvmt_Fender_flapping_on_damaged_car_bouncing", 1.0, 23.5, 0.5)],

    # Music: whole pieces, not loops. The tunes' own rights are listed in TUNES.
    "music/record_japan": [("cut", "mu/modoribashi_1902", 0.0, 999.0), ("cut", "mu/tsubozakadera_1906", 0.0, 999.0)],
    "music/record_tango": [("cut", "mu/el_choclo_1916", 0.0, 999.0), ("cut", "mu/el_choclo_1914", 0.0, 999.0)],
    "music/record_hawaii": [("cut", "mu/aloha_oe_1915", 0.0, 999.0)],
    "music/record_jazz": [("cut", "mu/panama_1922", 2.1, 999.0), ("cut", "mu/panama_1923", 0.0, 999.0)],
    "music/piano": [("cut", "mu/goldberg_aria", 0.0, 999.0)],
    "music/strings": [("cut", "mu/air_bach", 4.0, 999.0)],
    # Street races and building sites. The engine loops are held at one speed; the game raises and lowers them with the revs.
    "race/twin_low": [("loop", "usc/G13-20_Small_Motorcycle", 58.0, 72.0, 0.4)],     # fires 37 times a second
    "race/twin_high": [("loop", "usc/G41-03_Motorcycle_Rumble", 8.6, 11.6, 0.25)],   # about 69 a second
    "race/car_low": [("loop", PRINZ, 9.2, 13.0, 0.3)],      # 1,590 rpm
    "race/car_high": [("loop", PRINZ, 54.2, 58.8, 0.5)],    # 2,370 rpm, pulling
    "site/pile_blow": [("hits", "wm/WWS_PileDrivingRigSecondpile", 3.0, 60.0, 8, 0.66)],
    "site/rivet_gun": [("cut", "usc/TOOLPneu_Riveting_gun", 3.6, 5.8), ("cut", "usc/TOOLPneu_Riveting_gun", 6.0, 8.6), ("cut", "usc/TOOLPneu_Riveting_gun", 9.4, 11.6), ("cut", "usc/TOOLPneu_Riveting_gun", 13.0, 15.4)],
    "site/riveting_far": [("loop", "usc/MACHCnst_Power_riveting", 1.0, 36.0, 1.0)],
    "site/arc": [("cut", "usc/ELECArc_arcing_and_sparking", 1.0, 3.2), ("cut", "usc/ELECArc_arcing_and_sparking", 9.0, 11.8), ("cut", "usc/ELECArc_arcing_and_sparking", 18.0, 20.5)],
}
# The compositions. A recording being free does not make the tune free, so both are checked: every tune here was
# in print or in performance before 1926 and its composer died before 1956. An old composer is not proof by itself:
# the Donizetti Allegro in C was left out because an edition of it first appeared in 1971.
TUNES = {
    "wm/Barrios_Divagacion_1912": "Divagacion chopiniana, Carlos Garcia Tolsa (1858-1905), on a disc of 1912",
    "mu/modoribashi_1902": "Modoribashi, Kishizawa Shikisa (1833-1898), first staged 1890",
    "mu/tsubozakadera_1906": "Tsubosaka, Toyozawa Danpei II, a puppet play already in performance when this was recorded in 1906",
    "mu/el_choclo_1916": "El choclo, Angel Villoldo (1861-1919)",
    "mu/el_choclo_1914": "El choclo, Angel Villoldo (1861-1919)",
    "mu/aloha_oe_1915": "Aloha Oe, Queen Liliuokalani (1838-1917)",
    "mu/panama_1922": "Panama, William H. Tyers (1870-1924)",
    "mu/panama_1923": "Panama, William H. Tyers (1870-1924)",
    "mu/goldberg_aria": "Goldberg Variations, Aria, J. S. Bach (1685-1750)",
    "mu/air_bach": "Air from Suite no. 3, J. S. Bach (1685-1750); arranger not named, played by the band as US government work",
}
# Takes that must sound the moment they are played: any quiet before the first knock is trimmed off.
PROMPT = ("roulette/ball_deflector", "roulette/ball_pocket", "roulette/ball_drop", "chips/", "slots/bell", "slots/reel_stop", "slots/coin_payout",
          "coins/drop_coins", "room/glass_toast", "ship/horn", "ship/bell", "ship/valve_wheel", "ship/thunder", "tram/bell", "street/bicycle_bell", "cars/horn", "cars/small_horn", "pachinko/payout", "metal/bang", "site/pile_blow")
LOOPS = {k for k, v in SOUNDS.items() if v[0][0] in ("loop", "quilt", "scatter")}


def ffmpeg():
    exe = shutil.which("ffmpeg")
    if not exe:
        import imageio_ffmpeg
        exe = imageio_ffmpeg.get_ffmpeg_exe()
    return exe


def decode(path):
    raw = subprocess.run([ffmpeg(), "-v", "error", "-i", path, "-ac", "1", "-ar", str(R), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


_cache = {}


def load(root, key):
    """A whole recording, with everything below 25 Hz (tape rumble, DC) taken out."""
    if key not in _cache:
        x = decode(os.path.join(root, key + "." + SOURCES[key]["ext"]))
        n = len(x)
        f = np.fft.rfftfreq(n + R, 1 / R)
        g = 1 / np.sqrt(1 + (25 / np.maximum(f, 1e-3)) ** 8)
        _cache[key] = np.fft.irfft(np.fft.rfft(x, n + R) * g, n + R)[:n]
    return _cache[key]


def piece(x, a, b):
    return x[max(0, int(round(a * R))):int(round(b * R))].copy()


def fade(x, head, tail):
    h, t = max(1, int(head * R)), max(1, min(len(x) // 2, int(tail * R)))
    x = x.copy()
    x[:h] *= np.sin(np.linspace(0, np.pi / 2, h)) ** 2
    x[-t:] *= np.cos(np.linspace(0, np.pi / 2, t)) ** 2
    return x


def cut(x):
    """Fades sized to the sound: short ones keep their attack, long ones ride out."""
    d = len(x) / R
    return fade(x, 0.002 if d < 3 else 0.008, min(1.5, 0.25 * d))


def prompt(x):
    """Starts 4 ms before the sound first comes within 20 dB of its peak."""
    first = int(np.argmax(np.abs(x) > 0.1 * np.abs(x).max()))
    return x[max(0, first - int(0.004 * R)):]


def hits(x, a, b, count, length):
    """The `count` cleanest single hits: a sharp onset out of quiet, with nothing else until it has died away."""
    y = piece(x, a, b)
    hop = int(0.002 * R)
    n = len(y) // hop
    e = np.sqrt((y[:n * hop].reshape(n, hop) ** 2).mean(axis=1)) + 1e-7
    floor = np.percentile(e, 20)
    span = int(length / 0.002)
    found, last = [], -span
    for i in range(12, n - span):
        before = e[i - 12:i - 1].max()
        if e[i:i + 4].max() > 4 * before and e[i] > 2 * before and e[i:i + 8].max() > 6 * floor and i - last > 20:
            last = i
            peak = e[i:i + 15].max()
            tail = e[i + span - 10:i + span].max()
            again = e[i + 40:i + span].max()  # a second hit inside the take
            found.append((np.log(peak / before) + np.log(peak / tail) + 1.5 * np.log(peak / again), i))
    # Best first, no overlaps; then back in time order so takes come from across the recording.
    keep = []
    for _, i in sorted(found, reverse=True):
        if all(abs(i - j) >= span for j in keep):
            keep.append(i)
        if len(keep) == count:
            break
    if len(keep) < count:
        print(f"    only {len(keep)} of {count} clean hits")
    return [y[max(0, i * hop - int(0.004 * R)):i * hop + int(length * R)] for i in sorted(keep)]


def join(a, b, n):
    """Lays b over the last n samples of a. Power-true fade: straight when the two agree, equal-power when they don't."""
    t = np.linspace(0, 1, n)
    p, q = a[-n:], b[:n]
    r = float(np.clip((p * q).sum() / (np.sqrt((p * p).sum() * (q * q).sum()) + 1e-12), 0, 1))
    fo, fi = np.cos(t * np.pi / 2), np.sin(t * np.pi / 2)
    g = 1 / np.sqrt(1 + 2 * r * fo * fi)
    return np.concatenate([a[:-n], (p * fo + q * fi) * g, b[n:]])


def loop(x, a, b, xf):
    """Slides the end point up to 0.6 s to where the machine or wave is at the same point of its cycle, then folds the tail over the head."""
    n = int(xf * R)
    s = int(a * R)
    e = min(int(b * R), len(x))
    head = x[s:s + n]
    reach = min(int(0.6 * R), (e - s) // 6)
    seg = x[e - n - reach:e]
    m = len(seg) + n
    c = np.fft.irfft(np.fft.rfft(seg, m) * np.conj(np.fft.rfft(head, m)), m)[:reach + 1]
    k = int(np.argmax(c))
    tail = seg[k:k + n]
    body = x[s + n:e - n - reach + k]
    # body, then tail fading into head; the file ends where the body begins
    return np.concatenate([body, join(tail, head, n)])


def quilt(root, parts, total, xf):
    """Lays short clean stretches one after another, equal in level, and closes the ring."""
    n = int(xf * R)
    src = [piece(load(root, s), a, b) for s, a, b in parts]
    lev = np.median([np.sqrt((p ** 2).mean()) for p in src])
    src = [p * lev / np.sqrt((p ** 2).mean()) for p in src]
    y, i = src[0], 1
    while len(y) < total * R:
        y = join(y, src[i % len(src)], n)
        i += 1
    return np.concatenate([y[n:-n], join(y[-n:], y[:n], n)])


def scatter(root, total, layers):
    """Lays every stretch down several times, evenly spaced with some drift, on a ring, so the end already runs into the start."""
    n, rng, y = int(total * R), np.random.default_rng(1964), np.zeros(int(total * R))
    for s, a, b, times, db in layers:
        p = piece(load(root, s), a, b)
        p = fade(p / np.sqrt((p ** 2).mean()), min(0.5, len(p) / R / 6), min(0.8, len(p) / R / 5)) * 10 ** (db / 20)
        first = rng.random()
        for i in range(times):
            at = int(((i + first + rng.uniform(-0.25, 0.25)) / times % 1) * n)
            np.add.at(y, (at + np.arange(len(p))) % n, p * 10 ** (rng.uniform(-5, 0) / 20))
    return y


def save(path, x):
    x = x * (PEAK / np.abs(x).max())
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = np.round(x * 32767 + (np.random.default_rng(1).random(len(x)) - np.random.default_rng(2).random(len(x)))).astype("<i2")
    subprocess.run([ffmpeg(), "-v", "error", "-y", "-f", "s16le", "-ar", str(R), "-ac", "1", "-i", "-", "-map_metadata", "-1", "-fflags", "+bitexact",
                    "-flags:a", "+bitexact", "-c:a", "flac", "-compression_level", "8", path], input=pcm.tobytes(), check=True)


def build(root, out, only=()):
    used = {}
    for name, takes in SOUNDS.items():
        k = 0
        if only and not name.startswith(only):  # keep the files that are there; only note where they came from
            for t in takes:
                srcs = {p[0] for p in t[2]} if t[0] == "scatter" else {p[0] for p in t[1]} if t[0] == "quilt" else {t[1]}
                for _ in range(t[4] if t[0] == "hits" else 1):
                    k += 1
                    assert os.path.exists(os.path.join(out, f"{name}_{k}.flac")), f"{name}_{k} is missing: build it too"
                    for s in srcs:
                        used.setdefault(s, {}).setdefault(name, []).append(k)
            continue
        for t in takes:
            kind = t[0]
            srcs = sorted({p[0] for p in (t[2] if kind == "scatter" else t[1])}) if kind in ("quilt", "scatter") else [t[1]]
            if kind == "cut":
                p = piece(load(root, t[1]), t[2], t[3])
                made = [cut(prompt(p) if name.startswith(PROMPT) else p)]
            elif kind == "hits":
                made = [fade(h, 0.002, 0.35 * len(h) / R) for h in hits(load(root, t[1]), *t[2:])]
            elif kind == "loop":
                made = [loop(load(root, t[1]), *t[2:])]
            elif kind == "scatter":
                made = [scatter(root, *t[1:])]
            else:
                made = [quilt(root, *t[1:])]
            for m in made:
                k += 1
                save(os.path.join(out, f"{name}_{k}.flac"), m)
                for s in srcs:
                    used.setdefault(s, {}).setdefault(name, []).append(k)
        print(f"{name}: {k}")
    credits(out, used)


def credits(out, used):
    unused = set(SOURCES) - set(used)
    assert not unused, f"in sources.json but not used: {unused}"
    lines = ["# Loaded Deck sound credits", "",
             "Every sound is cut from a **real recording**. Nothing is synthesised or AI-made. All are **public domain** (CC0, marked so by the recordist or the archive, records published before 1926, or US government work) or",
             "**CC BY** (free for commercial use, with credit); never NC or ND. This page is written by",
             "`loaded_deck/tools/sounds/build_sounds.py`, which also cuts the sounds; edit that and its `sources.json`, not this file.", "",
             "Changes made to every recording: cut to length, faded, mixed to mono, rumble below 25 Hz removed, levelled to -3 dBFS peak,",
             "and loops crossfaded into themselves. `pachinko/parlour` is several of them laid over each other. The Freesound recordings are the site's high-quality previews.", "",
             "**Loops** (play end to start): " + ", ".join(f"`{n}`" for n in SOUNDS if n in LOOPS) + ".", "",
             "| Used for (takes) | Recording | By | Licence |", "|---|---|---|---|"]
    rows = []
    for s, names in used.items():
        i = SOURCES[s]
        what = ", ".join(f"{n} ({ranges(t)})" for n, t in names.items())
        rows.append((what, f"| {what} | [{i['title'].replace('|', '/')}]({i['page']}) | {i['author']} | [{i['licence']}]({i['licence_url']}) |"))
    order = list(SOUNDS)
    rows.sort(key=lambda r: order.index(r[0].split(" (")[0]))
    rights = ["", "**Music.** A free recording of a tune is not enough: the tune must be free too. These are the tunes used, all in print or",
              "in performance before 1926, by composers who died before 1956.", ""]
    rights += [f"- {', '.join(f'`{n}_{k}`' for n, t in used[s].items() for k in t)}: {tune}" for s, tune in TUNES.items() if s in used]
    with open(os.path.join(out, "CREDITS.md"), "w", encoding="utf8", newline="\n") as f:
        f.write("\n".join(lines + [r[1] for r in rows] + rights) + "\n")


def ranges(t):
    return str(t[0]) if len(t) == 1 else f"{t[0]}-{t[-1]}" if t == list(range(t[0], t[-1] + 1)) else ", ".join(map(str, t))


def check(out):
    """Fails on a wrong format, a wrong level, a click at either end of a take, or an audible loop seam."""
    bad = count = 0
    for name in SOUNDS:
        k = 1
        while os.path.exists(p := os.path.join(out, f"{name}_{k}.flac")):
            head = open(p, "rb").read(42)
            v = int.from_bytes(head[18:26], "big")
            rate, ch, bits = v >> 44, (v >> 41 & 7) + 1, (v >> 36 & 31) + 1
            x = decode(p)
            why = []
            if (rate, ch, bits) != (48000, 1, 16):
                why.append(f"format {rate}/{ch}/{bits}")
            pk = 20 * np.log10(np.abs(x).max())
            if abs(pk + 3) > 0.1:
                why.append(f"peak {pk:.1f}")
            if name in LOOPS:
                y = np.concatenate([x[-R:], x[:R]])
                d = np.abs(np.diff(y, 2))  # a click is a jump in slope
                if d[R - 4:R + 2].max() > np.percentile(d, 99.95) * 1.5:
                    why.append("click at the seam")
                w = int(0.1 * R)
                e = np.array([np.sqrt((x[i:i + w] ** 2).mean()) for i in range(0, len(x) - w, w)])
                j = np.abs(np.diff(20 * np.log10(e + 1e-6)))
                seam = abs(20 * np.log10(np.sqrt((x[-w:] ** 2).mean()) / np.sqrt((x[:w] ** 2).mean())))
                if seam > max(1.5, np.percentile(j, 99)):
                    why.append(f"level jumps {seam:.1f} dB at the seam")
            elif max(abs(x[0]), abs(x[-1])) > 0.003:
                why.append("does not start and end in silence")
            count += 1
            if why:
                bad += 1
                print("BAD", p, "; ".join(why))
            k += 1
        if k == 1:
            bad += 1
            print("MISSING", name)
    print(f"{count} files, {bad} problems")
    return bad


def fetch(root):
    for key, s in SOURCES.items():
        p = os.path.join(root, key + "." + s["ext"])
        if not os.path.exists(p):
            os.makedirs(os.path.dirname(p), exist_ok=True)
            print("fetching", s["file"])
            with urllib.request.urlopen(urllib.request.Request(s["file"], headers={"User-Agent": "sound-build/1.0"}), timeout=300) as r:
                data = r.read()
            with open(p, "wb") as f:
                f.write(data)
            time.sleep(1)


if __name__ == "__main__":
    mode = sys.argv[1]
    if mode == "fetch":
        fetch(sys.argv[2])
    elif mode == "build":
        build(sys.argv[2], sys.argv[3], tuple(sys.argv[4:]))
    else:
        sys.exit(1 if check(sys.argv[2]) else 0)
