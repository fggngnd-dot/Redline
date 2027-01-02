"""Driving numbers for vvslov's handed-over cars, from each real car the model follows (research/cars.md in
the handoff), written into assets/handling/handling.txt (the game reads it live: game/src/vehicles/Handling.h).

    python3 tools/cars/newset/handling.py [--write] [--table out.md]

Each car's section is replaced whole. Suspension travel is the bump the handed-over file measured (how far the
wheel can rise before it would touch its arch) plus the spring's sag under the car (physics/Vehicle.cpp), so every
wheel uses its whole arch and no more. Engine torque is the real figure at the crank; the gearbox and final drive
are the real car's. Old cars of 1948-55 run on narrow bias-ply tyres (less grip), soft springs with weak dampers
and barely any anti-roll bar (they wallow, lean and dive), and drum brakes (they stop long).
"""
import argparse
import math
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
FILE = os.path.join(HERE, "..", "..", "..", "assets", "handling", "handling.txt")

TEN = "4.70 2.99 2.15 1.80 1.52 1.28 1.00 0.85 0.69 0.64"  # the ten-speed in the trucks and the SUV

def R(tyre, drive, mass, cmh, cmf, fhz, rhz, damping, anti_roll, rear_share, fgrip, rgrip, brake, torque, idle, redline,
      reverse, final, up, down, shift, cd, area, gears, **extra):
    """One car's values in the table's usual order (the later sections use this to stay short)."""
    v = dict(tyre=tyre, drive=drive, mass=mass, center_of_mass_height=cmh, center_of_mass_forward=cmf, front_spring_hz=fhz,
             rear_spring_hz=rhz, damping=damping, anti_roll=anti_roll, rear_anti_roll_share=rear_share, front_grip=fgrip,
             rear_grip=rgrip, brake_torque=brake, handbrake_torque=3400, engine_torque=torque, idle_rpm=idle, redline_rpm=redline,
             reverse_ratio=reverse, final_drive=final, shift_up_rpm=up, shift_down_rpm=down, shift_time=shift,
             drag_coefficient=cd, frontal_area=area, gears=gears)
    v.update(extra)
    return v


# section name: (what it follows, bump m, lock deg, values). The bump is what the car's own arches allow
# (tools/cars/newset/check.py --fit: the tyre steered lock to lock and pushed up clips nothing), not the
# handed-over file's travel figure, which is the whole travel.
CARS = {
    "Hoshida Serene": ("2018 mid-size saloon, 2.5 four, eight-speed", 0.06, 32, dict(extra_droop=-0.04, 
        tyre="street", drive="front", mass=1520, center_of_mass_height=0.53, center_of_mass_forward=0.28,
        front_spring_hz=1.45, rear_spring_hz=1.6, damping=0.38, anti_roll=17000, rear_anti_roll_share=0.55,
        front_grip=1, rear_grip=1, brake_torque=2300, handbrake_torque=3200, engine_torque=250, idle_rpm=700,
        redline_rpm=6800, reverse_ratio=-4.4, final_drive=2.8, shift_up_rpm=6300, shift_down_rpm=2400, shift_time=0.25,
        drag_coefficient=0.28, frontal_area=2.28, gears="5.519 3.184 2.05 1.492 1.235 1.0 0.801 0.673")),
    "Sorano Pace": ("2019 compact hatchback, 2.5 four, six-speed", 0.065, 32, dict(extra_droop=-0.025, 
        tyre="street", drive="front", mass=1398, center_of_mass_height=0.51, center_of_mass_forward=0.25,
        front_spring_hz=1.55, rear_spring_hz=1.7, damping=0.42, anti_roll=18000, rear_anti_roll_share=0.6,
        front_grip=1, rear_grip=1, brake_torque=2200, handbrake_torque=3200, engine_torque=252, idle_rpm=700,
        redline_rpm=6500, reverse_ratio=-3.89, final_drive=4.09, shift_up_rpm=6100, shift_down_rpm=2400, shift_time=0.25,
        drag_coefficient=0.29, frontal_area=2.2, gears="3.552 2.022 1.452 1.0 0.708 0.599")),
    "Halden Brawler": ("big rear-drive muscle saloon, 6.4 V8, eight-speed", 0.06, 31, dict(extra_droop=-0.02, 
        tyre="performance", drive="rear", mass=1935, center_of_mass_height=0.54, center_of_mass_forward=0.12,
        front_spring_hz=1.75, rear_spring_hz=1.9, damping=0.42, anti_roll=26000, rear_anti_roll_share=0.55,
        front_grip=1, rear_grip=0.97, brake_torque=3300, handbrake_torque=3600, engine_torque=637, idle_rpm=650,
        redline_rpm=6400, reverse_ratio=-3.3, final_drive=3.09, shift_up_rpm=6000, shift_down_rpm=2600, shift_time=0.2,
        drag_coefficient=0.34, frontal_area=2.35, gears="4.71 3.14 2.1 1.67 1.29 1.0 0.84 0.67")),
    "Halden Brawler Pursuit": ("the Brawler with the police package: heavier, stiffer, bigger brakes", 0.06, 31, dict(extra_droop=-0.01, 
        tyre="performance", drive="rear", mass=2065, center_of_mass_height=0.56, center_of_mass_forward=0.1,
        front_spring_hz=1.8, rear_spring_hz=1.95, damping=0.46, anti_roll=30000, rear_anti_roll_share=0.55,
        front_grip=1.03, rear_grip=1.0, brake_torque=3700, handbrake_torque=3600, engine_torque=637, idle_rpm=650,
        redline_rpm=6400, reverse_ratio=-3.3, final_drive=3.09, shift_up_rpm=6000, shift_down_rpm=2600, shift_time=0.2,
        drag_coefficient=0.36, frontal_area=2.6, gears="4.71 3.14 2.1 1.67 1.29 1.0 0.84 0.67")),
    "Garland Trailmaster": ("2020 three-row SUV, 3.3 V6, ten-speed", 0.065, 32, dict(extra_droop=0.05, 
        tyre="street", drive="rear", mass=2010, center_of_mass_height=0.68, center_of_mass_forward=0.18,
        front_spring_hz=1.35, rear_spring_hz=1.5, damping=0.4, anti_roll=20000, rear_anti_roll_share=0.55,
        front_grip=0.98, rear_grip=0.98, brake_torque=2700, handbrake_torque=3400, engine_torque=353, idle_rpm=650,
        redline_rpm=6500, reverse_ratio=-4.87, final_drive=3.58, shift_up_rpm=6000, shift_down_rpm=2300, shift_time=0.22,
        drag_coefficient=0.33, frontal_area=2.9, gears=TEN)),
    "Garland G-1500": ("2020 crew-cab pickup, 5.3 V8, ten-speed, four-wheel drive, live rear axle", 0.07, 32, dict(extra_droop=0.05, 
        tyre="truck", drive="all", mass=2220, center_of_mass_height=0.78, center_of_mass_forward=0.35,
        front_spring_hz=1.3, rear_spring_hz=1.45, damping=0.38, anti_roll=16000, rear_anti_roll_share=0.4,
        front_grip=1, rear_grip=1, brake_torque=3200, handbrake_torque=3800, engine_torque=556, idle_rpm=600,
        redline_rpm=6000, reverse_ratio=-4.87, final_drive=3.55, shift_up_rpm=5600, shift_down_rpm=2200, shift_time=0.25,
        drag_coefficient=0.48, frontal_area=3.4, gears=TEN)),
    "Albrecht 920 Kestrel": ("rear-engined sports car, 3.0 twin-turbo flat six, eight-speed twin-clutch", 0.049, 31, dict(extra_droop=0.035, 
        tyre="performance", drive="rear", mass=1515, center_of_mass_height=0.44, center_of_mass_forward=-0.28,
        front_spring_hz=2.3, rear_spring_hz=2.6, damping=0.48, anti_roll=32000, rear_anti_roll_share=0.8,
        front_grip=1.06, rear_grip=1.08, brake_torque=3600, handbrake_torque=3400, engine_torque=450, idle_rpm=750,
        redline_rpm=7500, reverse_ratio=-3.4, final_drive=3.31, shift_up_rpm=7200, shift_down_rpm=3500, shift_time=0.08,
        drag_coefficient=0.29, frontal_area=2.05, gears="4.89 3.17 2.15 1.56 1.18 0.94 0.76 0.61")),
    "Rhenwald R5": ("executive sports saloon, 3.0 turbo straight six, eight-speed", 0.065, 32, dict(extra_droop=-0.005, 
        tyre="performance", drive="rear", mass=1705, center_of_mass_height=0.52, center_of_mass_forward=0.05,
        front_spring_hz=1.6, rear_spring_hz=1.8, damping=0.42, anti_roll=24000, rear_anti_roll_share=0.6,
        front_grip=1.02, rear_grip=1.02, brake_torque=3000, handbrake_torque=3400, engine_torque=450, idle_rpm=650,
        redline_rpm=7000, reverse_ratio=-3.46, final_drive=2.81, shift_up_rpm=6600, shift_down_rpm=2600, shift_time=0.15,
        drag_coefficient=0.27, frontal_area=2.3, gears="5.0 3.2 2.14 1.72 1.31 1.0 0.82 0.64")),
    "Voltaic Lumen": ("electric saloon, two motors, one speed, battery in the floor", 0.065, 32, dict(extra_droop=0.0, 
        tyre="performance", drive="all", mass=1844, center_of_mass_height=0.45, center_of_mass_forward=0.04,
        front_spring_hz=1.8, rear_spring_hz=2.0, damping=0.45, anti_roll=24000, rear_anti_roll_share=0.6,
        front_grip=1.02, rear_grip=1.02, brake_torque=3000, handbrake_torque=3200, engine_torque=510, idle_rpm=300,
        redline_rpm=16000, reverse_ratio=-1.0, final_drive=9.0, shift_up_rpm=17000, shift_down_rpm=100, shift_time=0.0,
        drag_coefficient=0.23, frontal_area=2.22, gears="1.0")),
    "Varenna Fulmine": ("mid-engined V12 supercar (follows the 2011 Aventador LP 700-4): 6.5 V12, seven-speed, all-wheel drive", 0.052, 31, dict(extra_droop=0.005, 
        tyre="performance", drive="all", mass=1680, center_of_mass_height=0.42, center_of_mass_forward=-0.15,
        front_spring_hz=2.6, rear_spring_hz=2.9, damping=0.52, anti_roll=40000, rear_anti_roll_share=0.65,
        front_grip=1.12, rear_grip=1.15, brake_torque=4600, handbrake_torque=3600, engine_torque=690, idle_rpm=900,
        redline_rpm=8500, reverse_ratio=-3.0, final_drive=2.87, shift_up_rpm=8300, shift_down_rpm=4500, shift_time=0.06,
        drag_coefficient=0.33, frontal_area=2.0, diff_lock=1.2, launch_rpm=4500, lift_front=0.04, lift_kmh=50, gears="3.909 2.438 1.81 1.458 1.185 0.967 0.844")),
    "Garland G-1500 Ridgeback": ("the G-1500 lifted on long-travel springs and 35-inch mud tyres", 0.06, 32, dict(extra_droop=0.05, 
        tyre="mud", drive="all", mass=2540, center_of_mass_height=0.9, center_of_mass_forward=0.3,
        front_spring_hz=1.15, rear_spring_hz=1.2, damping=0.35, anti_roll=15000, rear_anti_roll_share=0.4,
        front_grip=0.92, rear_grip=0.9, brake_torque=3400, handbrake_torque=3800, engine_torque=556, idle_rpm=600,
        redline_rpm=6000, reverse_ratio=-4.87, final_drive=4.1, shift_up_rpm=5400, shift_down_rpm=2200, shift_time=0.25,
        drag_coefficient=0.52, frontal_area=3.7, gears=TEN)),
    # The supercars (handoff research/sizes_vs_real_cars.md names the real car each follows). Downforce is
    # Cl*A (m2): the real car's quoted downforce at its quoted speed, F = 0.5 * 1.225 * ClA * v^2.
    "Sovrano W16": ("2006 W16 hypercar (follows the Veyron 16.4): 8.0 quad-turbo W16, seven-speed twin-clutch, all-wheel drive", 0.05, 30, dict(extra_droop=0.0, 
        tyre="performance", drive="all", mass=1888, center_of_mass_height=0.45, center_of_mass_forward=-0.12,
        front_spring_hz=2.3, rear_spring_hz=2.5, damping=0.5, anti_roll=42000, rear_anti_roll_share=0.55,
        front_grip=1.12, rear_grip=1.15, brake_torque=5200, handbrake_torque=3600, engine_torque=1250, idle_rpm=900,
        redline_rpm=6600, reverse_ratio=-2.9, final_drive=2.73, shift_up_rpm=6300, shift_down_rpm=3600, shift_time=0.1,
        drag_coefficient=0.36, frontal_area=2.07, downforce_area=0.35, downforce_front=0.4, diff_lock=1.15, launch_rpm=3500, lift_front=0.035, lift_rear=0.035, lift_kmh=50,
        gears="3.18 2.26 1.68 1.29 1.06 0.88 0.78")),
    "Lancet R": ("2019 track-bred road car (follows the Senna): 4.0 twin-turbo V8, seven-speed twin-clutch, 800 kg of downforce at 250 km/h", 0.05, 30, dict(extra_droop=0.01, 
        tyre="performance", drive="rear", mass=1309, center_of_mass_height=0.40, center_of_mass_forward=-0.22,
        front_spring_hz=2.9, rear_spring_hz=3.1, damping=0.55, anti_roll=46000, rear_anti_roll_share=0.6,
        front_grip=1.22, rear_grip=1.28, brake_torque=4800, handbrake_torque=3600, engine_torque=800, idle_rpm=1000,
        redline_rpm=8250, reverse_ratio=-3.3, final_drive=3.9, shift_up_rpm=8100, shift_down_rpm=4500, shift_time=0.06,
        drag_coefficient=0.45, frontal_area=2.1, downforce_area=2.66, downforce_front=0.42, diff_lock=1.15, launch_rpm=4000, lift_front=0.04, lift_rear=0.04, lift_kmh=50,
        gears="3.98 2.61 1.91 1.48 1.16 0.91 0.69")),
    "Halcyon Seraph": ("2022 V12 hybrid hypercar (follows the Valkyrie): 6.5 V12 to 11,100 rpm with a motor, seven-speed, about 1,000 kg of downforce at 240 km/h", 0.05, 26, dict(extra_droop=0.02, 
        tyre="performance", drive="rear", mass=1355, center_of_mass_height=0.36, center_of_mass_forward=-0.24,
        front_spring_hz=3.2, rear_spring_hz=3.4, damping=0.58, anti_roll=50000, rear_anti_roll_share=0.6,
        front_grip=1.18, rear_grip=1.22, brake_torque=5000, handbrake_torque=3600, engine_torque=900, idle_rpm=1100,
        redline_rpm=11100, reverse_ratio=-3.2, final_drive=3.5, shift_up_rpm=10900, shift_down_rpm=6000, shift_time=0.05,
        drag_coefficient=0.56, frontal_area=1.95, downforce_area=3.6, downforce_front=0.42, diff_lock=1.15, launch_rpm=5500, lift_front=0.045, lift_rear=0.035, lift_kmh=50,
        gears="3.2 2.3 1.8 1.45 1.2 1.0 0.85")),
    # Group 1 of the other 21 (12-23). Engines, mass, gearing, balance and aero follow the real class each was sized on.
    "Valdoro Umbra V12": ("2024 V12 hybrid flagship (follows the Revuelto): 6.5 V12 to 9,500 rpm with three motors, eight-speed twin-clutch, all-wheel drive", 0.05, 30, dict(extra_droop=-0.01,
        tyre="performance", drive="all", mass=1880, center_of_mass_height=0.43, center_of_mass_forward=-0.14,
        front_spring_hz=2.2, rear_spring_hz=2.4, damping=0.5, anti_roll=42000, rear_anti_roll_share=0.55,
        front_grip=1.12, rear_grip=1.15, brake_torque=5200, handbrake_torque=3600, engine_torque=950, idle_rpm=1000,
        redline_rpm=9500, reverse_ratio=-3.0, final_drive=3.3, shift_up_rpm=9300, shift_down_rpm=5000, shift_time=0.06,
        drag_coefficient=0.43, frontal_area=2.05, downforce_area=0.5, downforce_front=0.42, diff_lock=1.2, launch_rpm=4000, lift_front=0.045, lift_rear=0.035, lift_kmh=40,
        gears="3.54 2.43 1.85 1.48 1.22 1.02 0.86 0.73")),
    "Redfield Stormhawk GTX": ("2017 twin-turbo V6 supercar (follows the second Ford GT): 3.5 V6, seven-speed twin-clutch, raised ride height below 40 km/h", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="rear", mass=1450, center_of_mass_height=0.41, center_of_mass_forward=-0.2,
        front_spring_hz=2.6, rear_spring_hz=2.8, damping=0.55, anti_roll=44000, rear_anti_roll_share=0.6,
        front_grip=1.15, rear_grip=1.2, brake_torque=4600, handbrake_torque=3600, engine_torque=746, idle_rpm=900,
        redline_rpm=7000, reverse_ratio=-3.1, final_drive=4.08, shift_up_rpm=6800, shift_down_rpm=4000, shift_time=0.07,
        drag_coefficient=0.31, frontal_area=2.0, downforce_area=1.0, downforce_front=0.4, diff_lock=1.2, launch_rpm=3500, lift_front=0.05, lift_rear=0.05, lift_kmh=40,
        gears="3.27 2.13 1.55 1.2 0.97 0.79 0.66")),
    "Falke H8 Spyder": ("2014 open V8 hybrid (follows the 918 Spyder): 4.6 V8 to 9,150 rpm with two motors, seven-speed twin-clutch, all-wheel drive", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="all", mass=1675, center_of_mass_height=0.4, center_of_mass_forward=-0.16,
        front_spring_hz=2.4, rear_spring_hz=2.6, damping=0.52, anti_roll=42000, rear_anti_roll_share=0.55,
        front_grip=1.15, rear_grip=1.18, brake_torque=5000, handbrake_torque=3600, engine_torque=900, idle_rpm=1000,
        redline_rpm=9150, reverse_ratio=-3.0, final_drive=3.7, shift_up_rpm=8900, shift_down_rpm=5000, shift_time=0.06,
        drag_coefficient=0.44, frontal_area=1.95, downforce_area=0.6, downforce_front=0.4, diff_lock=1.15, launch_rpm=3800, lift_front=0.035, lift_kmh=40,
        gears="3.91 2.38 1.74 1.35 1.07 0.86 0.71")),
    "Vargr V8": ("2021 twin-turbo V8 megacar (follows the Jesko Attack): 5.0 V8 to 8,500 rpm, nine-speed multi-clutch, 1,000 kg of downforce at 275 km/h", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="rear", mass=1600, center_of_mass_height=0.4, center_of_mass_forward=-0.18,
        front_spring_hz=2.6, rear_spring_hz=2.8, damping=0.55, anti_roll=46000, rear_anti_roll_share=0.6,
        front_grip=1.2, rear_grip=1.26, brake_torque=5200, handbrake_torque=3600, engine_torque=1300, idle_rpm=1000,
        redline_rpm=8500, reverse_ratio=-3.0, final_drive=2.85, shift_up_rpm=8300, shift_down_rpm=4500, shift_time=0.04,
        drag_coefficient=0.6, frontal_area=2.05, downforce_area=2.74, downforce_front=0.42, diff_lock=1.15, launch_rpm=4000, lift_front=0.04, lift_rear=0.04, lift_kmh=50,
        gears="3.6 2.65 2.05 1.65 1.37 1.16 1.0 0.87 0.76")),
    "Serafino Lama": ("2022 V12 with a blade tail (follows the Daytona SP3): 6.5 V12 to 9,500 rpm, seven-speed twin-clutch, nose lift", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="rear", mass=1590, center_of_mass_height=0.41, center_of_mass_forward=-0.16,
        front_spring_hz=2.5, rear_spring_hz=2.7, damping=0.54, anti_roll=44000, rear_anti_roll_share=0.58,
        front_grip=1.17, rear_grip=1.22, brake_torque=5000, handbrake_torque=3600, engine_torque=697, idle_rpm=1000,
        redline_rpm=9500, reverse_ratio=-3.1, final_drive=4.3, shift_up_rpm=9300, shift_down_rpm=5200, shift_time=0.05,
        drag_coefficient=0.37, frontal_area=1.95, downforce_area=1.2, downforce_front=0.42, diff_lock=1.15, launch_rpm=4500, lift_front=0.04, lift_kmh=40,
        gears="3.1 2.2 1.68 1.33 1.07 0.89 0.74")),
    # Group 2 (12-23).
    "Redfield Stormhawk 05": ("2005 supercharged V8 (follows the first Ford GT): 5.4 V8, six-speed manual (launch_rpm stands for a held-revs clutch start); the nose lift is ours (the real car has none: its splitter would scrape a driveway)", 0.05, 30, dict(extra_droop=0,
        tyre="performance", drive="rear", mass=1520, center_of_mass_height=0.43, center_of_mass_forward=-0.18,
        front_spring_hz=2.2, rear_spring_hz=2.4, damping=0.5, anti_roll=38000, rear_anti_roll_share=0.58,
        front_grip=1.1, rear_grip=1.17, brake_torque=4200, handbrake_torque=3600, engine_torque=740, idle_rpm=900,
        redline_rpm=6500, reverse_ratio=-3.0, final_drive=3.36, shift_up_rpm=6300, shift_down_rpm=3500, shift_time=0.18,
        drag_coefficient=0.33, frontal_area=1.85, downforce_area=0.3, downforce_front=0.4, diff_lock=1.25, launch_rpm=4500, lift_front=0.035, lift_kmh=40,
        gears="2.61 1.71 1.23 0.94 0.77 0.63")),
    "Valdoro Kestrel Terra": ("2023 lifted V10 on all-terrain tyres (follows the Huracan Sterrato): 5.2 V10 to 8,500 rpm, seven-speed twin-clutch, all-wheel drive, held to about 255 km/h by a short top gear (the real car is held to 260 by its all-terrain tyres)", 0.05, 30, dict(extra_droop=-0.04,
        tyre="street", drive="all", mass=1560, center_of_mass_height=0.47, center_of_mass_forward=-0.12,
        front_spring_hz=1.8, rear_spring_hz=2.0, damping=0.45, anti_roll=32000, rear_anti_roll_share=0.55,
        front_grip=1.08, rear_grip=1.1, brake_torque=4400, handbrake_torque=3800, engine_torque=560, idle_rpm=950,
        redline_rpm=8500, reverse_ratio=-2.8, final_drive=4.06, shift_up_rpm=8300, shift_down_rpm=4500, shift_time=0.07,
        drag_coefficient=0.42, frontal_area=2.2, downforce_area=0.25, downforce_front=0.4, diff_lock=1.3, launch_rpm=4000,
        gears="3.13 2.59 1.96 1.55 1.3 1.16 1.08")),
    "Serafino Aperta": ("2021 open speedster with no windscreen (follows the Elva): 4.0 twin-turbo V8, seven-speed twin-clutch, an air curtain in place of glass", 0.05, 30, dict(extra_droop=0.01,
        tyre="performance", drive="rear", mass=1350, center_of_mass_height=0.38, center_of_mass_forward=-0.2,
        front_spring_hz=2.6, rear_spring_hz=2.8, damping=0.54, anti_roll=44000, rear_anti_roll_share=0.6,
        front_grip=1.18, rear_grip=1.24, brake_torque=4800, handbrake_torque=3600, engine_torque=800, idle_rpm=1000,
        redline_rpm=8200, reverse_ratio=-3.0, final_drive=3.31, shift_up_rpm=8000, shift_down_rpm=4500, shift_time=0.05,
        drag_coefficient=0.42, frontal_area=1.85, downforce_area=0.6, downforce_front=0.4, diff_lock=1.15, launch_rpm=4000, lift_front=0.04, lift_kmh=40,
        gears="3.98 2.61 1.91 1.48 1.16 0.91 0.69")),
    "Voltra E-Two": ("2027 electric hypercar (follows the Evija): four motors, 2,000 PS, one speed, battery behind the seats", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="all", mass=1680, center_of_mass_height=0.4, center_of_mass_forward=-0.08,
        front_spring_hz=2.5, rear_spring_hz=2.7, damping=0.54, anti_roll=44000, rear_anti_roll_share=0.55,
        front_grip=1.18, rear_grip=1.22, brake_torque=5200, handbrake_torque=3600, engine_torque=1700, idle_rpm=300,
        redline_rpm=16000, reverse_ratio=-1.0, final_drive=6.2, shift_up_rpm=17000, shift_down_rpm=100, shift_time=0.0,
        drag_coefficient=0.38, frontal_area=1.95, downforce_area=1.4, downforce_front=0.42, lift_front=0.04, lift_kmh=40,
        gears="1.0")),
    "Falke One": ("2023 road car with a race engine (follows the AMG One): 1.6 turbo V6 to 11,000 rpm with four motors, seven-speed automated manual, all-wheel drive", 0.05, 30, dict(extra_droop=0.01,
        tyre="performance", drive="all", mass=1695, center_of_mass_height=0.39, center_of_mass_forward=-0.14,
        front_spring_hz=2.8, rear_spring_hz=3.0, damping=0.56, anti_roll=48000, rear_anti_roll_share=0.58,
        front_grip=1.22, rear_grip=1.26, brake_torque=5400, handbrake_torque=3600, engine_torque=800, idle_rpm=1200,
        redline_rpm=11000, reverse_ratio=-3.0, final_drive=3.5, shift_up_rpm=10800, shift_down_rpm=6500, shift_time=0.08,
        drag_coefficient=0.45, frontal_area=2.0, downforce_area=2.0, downforce_front=0.42, diff_lock=1.15, launch_rpm=4500, lift_front=0.04, lift_rear=0.035, lift_kmh=40,
        gears="3.6 2.5 1.88 1.48 1.2 1.0 0.86")),
    # Group 3 (12-23). The three cars of the 1990s keep bulb tails, no launch control and no lift.
    "Halcyon Grace": ("1992 twin-turbo V6 grand tourer (follows the XJ220): 3.5 V6, five-speed manual, rear-wheel drive; the small nose lift is ours (its chin met a driveway)", 0.05, 30, dict(extra_droop=-0.01,
        tyre="performance", drive="rear", mass=1470, center_of_mass_height=0.44, center_of_mass_forward=-0.16,
        front_spring_hz=1.9, rear_spring_hz=2.1, damping=0.55, anti_roll=32000, rear_anti_roll_share=0.55,
        front_grip=1.04, rear_grip=1.08, brake_torque=3800, handbrake_torque=3600, engine_torque=720, idle_rpm=850,
        redline_rpm=7200, reverse_ratio=-2.9, final_drive=2.88, shift_up_rpm=7000, shift_down_rpm=3800, shift_time=0.22,
        drag_coefficient=0.34, frontal_area=1.9, downforce_area=0.2, downforce_front=0.4, diff_lock=1.25, lift_front=0.025, lift_kmh=40,
        gears="2.9 1.86 1.38 1.1 0.87")),
    "Halcyon Turbine": ("2011 electric concept with two micro gas turbines charging it (follows the C-X75): four motors, one speed, all-wheel drive", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="all", mass=1350, center_of_mass_height=0.4, center_of_mass_forward=-0.06,
        front_spring_hz=2.4, rear_spring_hz=2.6, damping=0.52, anti_roll=40000, rear_anti_roll_share=0.55,
        front_grip=1.12, rear_grip=1.16, brake_torque=4600, handbrake_torque=3600, engine_torque=1600, idle_rpm=300,
        redline_rpm=16000, reverse_ratio=-1.0, final_drive=6.8, shift_up_rpm=17000, shift_down_rpm=100, shift_time=0.0,
        drag_coefficient=0.36, frontal_area=1.95, downforce_area=0.4, downforce_front=0.4, lift_front=0.04, lift_kmh=40,
        gears="1.0")),
    "Vargr Longtail": ("2023 low-drag top-speed version of the V8 (follows the Jesko Absolut): 5.0 twin-turbo V8, nine-speed multi-clutch, no big wing", 0.05, 30, dict(extra_droop=0,
        tyre="performance", drive="rear", mass=1500, center_of_mass_height=0.4, center_of_mass_forward=-0.18,
        front_spring_hz=2.5, rear_spring_hz=2.7, damping=0.54, anti_roll=44000, rear_anti_roll_share=0.6,
        front_grip=1.18, rear_grip=1.24, brake_torque=5200, handbrake_torque=3600, engine_torque=1300, idle_rpm=1000,
        redline_rpm=8500, reverse_ratio=-3.0, final_drive=2.6, shift_up_rpm=8300, shift_down_rpm=4500, shift_time=0.04,
        drag_coefficient=0.3, frontal_area=1.95, downforce_area=0.5, downforce_front=0.42, diff_lock=1.15, launch_rpm=4000, lift_front=0.04, lift_rear=0.04, lift_kmh=50,
        gears="3.6 2.65 2.05 1.65 1.37 1.16 1.0 0.84 0.7")),
    "Lancet LT": ("1997 long-tail V12 endurance racer made road-legal (follows the F1 GTR Longtail): 6.0 V12, six-speed sequential, 1,000 kg; it rides up 6 cm front and 4 cm rear below 40 km/h (ours: at its race height it can't take a driveway)", 0.05, 30, dict(extra_droop=0.015,
        tyre="performance", drive="rear", mass=1000, center_of_mass_height=0.36, center_of_mass_forward=-0.18,
        front_spring_hz=3.2, rear_spring_hz=3.4, damping=0.58, anti_roll=48000, rear_anti_roll_share=0.6,
        front_grip=1.2, rear_grip=1.26, brake_torque=4400, handbrake_torque=3200, engine_torque=650, idle_rpm=1100,
        redline_rpm=7500, reverse_ratio=-3.0, final_drive=2.9, shift_up_rpm=7300, shift_down_rpm=4500, shift_time=0.08,
        drag_coefficient=0.4, frontal_area=1.85, downforce_area=1.6, downforce_front=0.42, diff_lock=1.3, lift_front=0.06, lift_rear=0.04, lift_kmh=40,
        gears="3.23 2.19 1.71 1.39 1.16 0.93")),
    "Minato Hayate N6": ("1991 aluminium mid-engine V6 (follows the first NSX): 3.0 V6 to 8,000 rpm, five-speed manual, pop-up lamps", 0.05, 30, dict(extra_droop=-0.03,
        tyre="performance", drive="rear", mass=1365, center_of_mass_height=0.44, center_of_mass_forward=-0.16,
        front_spring_hz=1.8, rear_spring_hz=2.0, damping=0.45, anti_roll=28000, rear_anti_roll_share=0.55,
        front_grip=1.0, rear_grip=1.04, brake_torque=3300, handbrake_torque=3400, engine_torque=320, idle_rpm=800,
        redline_rpm=8000, reverse_ratio=-2.9, final_drive=4.06, shift_up_rpm=7800, shift_down_rpm=3800, shift_time=0.25,
        drag_coefficient=0.3, frontal_area=1.8, diff_lock=1.2,
        gears="3.07 1.73 1.23 0.97 0.77")),
    # Group 4 (12-23): the period cars and racers. None has launch control; the racers sit at race height.
    "Sovrano Type A": ("1937 supercharged straight-eight coupe (follows the Type 57SC Atlantic): 3.3 straight eight, four-speed manual, drum brakes, leaf springs", 0.05, 26, dict(extra_droop=-0.065,
        tyre="street", drive="rear", mass=1250, center_of_mass_height=0.55, center_of_mass_forward=0.05,
        front_spring_hz=1.5, rear_spring_hz=1.6, damping=0.3, anti_roll=9000, rear_anti_roll_share=0.45,
        front_grip=0.78, rear_grip=0.8, brake_torque=1700, handbrake_torque=2200, engine_torque=290, idle_rpm=600,
        redline_rpm=5000, reverse_ratio=-3.5, final_drive=3.9, shift_up_rpm=4700, shift_down_rpm=1800, shift_time=0.5,
        drag_coefficient=0.42, frontal_area=1.9,
        gears="2.9 1.85 1.3 1.0")),
    "Falke K12": ("1970 flat-12 endurance racer made road-legal (follows the 917 K): 4.9 flat twelve, five-speed manual, 800 kg", 0.05, 30, dict(extra_droop=0.015,
        tyre="performance", drive="rear", mass=830, center_of_mass_height=0.36, center_of_mass_forward=-0.18,
        front_spring_hz=2.8, rear_spring_hz=3.0, damping=0.55, anti_roll=40000, rear_anti_roll_share=0.6,
        front_grip=1.1, rear_grip=1.16, brake_torque=3600, handbrake_torque=3000, engine_torque=570, idle_rpm=1100,
        redline_rpm=8400, reverse_ratio=-3.0, final_drive=2.9, shift_up_rpm=8200, shift_down_rpm=5000, shift_time=0.2,
        drag_coefficient=0.38, frontal_area=1.65, downforce_area=0.4, downforce_front=0.4, diff_lock=1.3, lift_front=0.05, lift_rear=0.04, lift_kmh=40,
        gears="2.5 1.71 1.32 1.08 0.9")),
    "Falke C86": ("1986 ground-effect endurance racer made road-legal (follows the 962 C): 3.0 turbo flat six, five-speed manual, venturi floor", 0.05, 30, dict(extra_droop=0.01,
        tyre="performance", drive="rear", mass=900, center_of_mass_height=0.34, center_of_mass_forward=-0.18,
        front_spring_hz=3.2, rear_spring_hz=3.4, damping=0.58, anti_roll=48000, rear_anti_roll_share=0.6,
        front_grip=1.22, rear_grip=1.28, brake_torque=4200, handbrake_torque=3000, engine_torque=650, idle_rpm=1100,
        redline_rpm=8200, reverse_ratio=-3.0, final_drive=3.0, shift_up_rpm=8000, shift_down_rpm=5000, shift_time=0.18,
        drag_coefficient=0.38, frontal_area=1.8, downforce_area=2.4, downforce_front=0.42, diff_lock=1.3, lift_front=0.06, lift_rear=0.05, lift_kmh=40,
        gears="2.4 1.65 1.29 1.06 0.88")),
    "Minato Hayate R4": ("1992 four-rotor open prototype made road-legal (follows the 787 B): 2.6 four-rotor to 9,000 rpm, five-speed manual", 0.05, 30, dict(extra_droop=0.005,
        tyre="performance", drive="rear", mass=880, center_of_mass_height=0.34, center_of_mass_forward=-0.16,
        front_spring_hz=2.8, rear_spring_hz=3.0, damping=0.57, anti_roll=46000, rear_anti_roll_share=0.6,
        front_grip=1.2, rear_grip=1.26, brake_torque=4000, handbrake_torque=3000, engine_torque=608, idle_rpm=1500,
        redline_rpm=9000, reverse_ratio=-3.0, final_drive=3.1, shift_up_rpm=8800, shift_down_rpm=6000, shift_time=0.18,
        drag_coefficient=0.42, frontal_area=1.75, downforce_area=2.0, downforce_front=0.42, diff_lock=1.3, lift_front=0.07, lift_rear=0.05, lift_kmh=40,
        gears="2.5 1.75 1.36 1.1 0.92")),
    "Lancet S1": ("1977 wedge sports car (follows the first Esprit): 2.0 four, five-speed manual, pop-up lamps, glass-fibre body", 0.05, 30, dict(extra_droop=-0.02,
        tyre="street", drive="rear", mass=1000, center_of_mass_height=0.45, center_of_mass_forward=-0.12,
        front_spring_hz=1.7, rear_spring_hz=1.9, damping=0.42, anti_roll=22000, rear_anti_roll_share=0.5,
        front_grip=0.95, rear_grip=0.98, brake_torque=2600, handbrake_torque=3000, engine_torque=190, idle_rpm=850,
        redline_rpm=6500, reverse_ratio=-3.2, final_drive=4.38, shift_up_rpm=6300, shift_down_rpm=3000, shift_time=0.3,
        drag_coefficient=0.34, frontal_area=1.7,
        gears="2.92 1.94 1.36 0.97 0.76")),
    "Serafino 67 P": ("2020s revival of a 1960s prototype (follows the P72): 5.0 supercharged V8, six-speed manual, carbon tub", 0.047, 30, dict(extra_droop=0.01,
        tyre="performance", drive="rear", mass=1400, center_of_mass_height=0.4, center_of_mass_forward=-0.18,
        front_spring_hz=2.4, rear_spring_hz=2.6, damping=0.52, anti_roll=40000, rear_anti_roll_share=0.58,
        front_grip=1.14, rear_grip=1.2, brake_torque=4600, handbrake_torque=3600, engine_torque=820, idle_rpm=900,
        redline_rpm=7500, reverse_ratio=-3.0, final_drive=3.4, shift_up_rpm=7300, shift_down_rpm=4000, shift_time=0.18,
        drag_coefficient=0.33, frontal_area=1.9, downforce_area=0.5, downforce_front=0.4, diff_lock=1.2, lift_front=0.04, lift_kmh=40,
        gears="2.97 2.07 1.43 1.0 0.84 0.56")),
    # vvslov's city service cars (city-service-models-1, Round 1) and the realistic set (first-24-cars), 12-23. Each
    # follows the real class its size came from (the handoff's research/sizes_vs_real_cars.md).
    "Checkered Metro Cab": ("1978 purpose-built cab (follows the Checker A11): 5.0 V8, three-speed automatic, live rear axle, built for 300,000 miles", 0.045, 34, R(
        "street", "rear", 1700, 0.58, 0.12, 1.3, 1.45, 0.4, 9000, 0.4, 0.92, 0.92, 2000, 325, 600, 4400, -2.07, 2.73, 4000, 1800, 0.35,
        0.47, 2.4, "2.52 1.52 1.0", extra_droop=0.05)),
    "Hoshida Serene Hybrid Cab": ("2018 mid-size hybrid saloon on taxi duty (follows the Camry Hybrid): 2.5 four and two motors, e-CVT, heavy-duty springs", 0.06, 32, R(
        "street", "front", 1640, 0.54, 0.26, 1.5, 1.65, 0.4, 17000, 0.55, 1, 1, 2300, 320, 700, 5700, -3.0, 3.54, 5200, 2000, 0.0,
        0.28, 2.28, "1.8 1.3 1.0 0.8 0.6", extra_droop=-0.005)),
    "Hoshida Haven Access Cab": ("wheelchair-access minivan cab (follows a lowered-floor Sienna/Grand Caravan conversion): 2.5 hybrid four, e-CVT, ramp in a dropped floor", 0.055, 24, R(
        "street", "front", 2130, 0.62, 0.2, 1.4, 1.55, 0.4, 16000, 0.5, 0.97, 0.97, 2600, 320, 700, 5700, -3.0, 3.54, 5200, 2000, 0.0,
        0.31, 2.95, "1.8 1.3 1.0 0.8 0.6", extra_droop=-0.055)),
    "Garland Trailmaster Pursuit": ("2020 police utility (follows the Explorer-based Police Interceptor Utility): 3.0 twin-turbo V6, ten-speed, all-wheel drive, police springs and brakes", 0.06, 32, R(
        "street", "all", 2150, 0.66, 0.16, 1.55, 1.7, 0.44, 26000, 0.55, 1.02, 1.02, 3300, 515, 650, 6500, -4.87, 3.73, 6100, 2600, 0.2,
        0.34, 2.95, TEN, extra_droop=0.05)),
    "Regent Laureate": ("2018 long-wheelbase luxury limousine (follows the Phantom VIII): 6.75 twin-turbo V12, eight-speed, air springs, all-wheel steer", 0.045, 31, R(
        "street", "rear", 2560, 0.6, 0.06, 1.1, 1.2, 0.72, 22000, 0.5, 0.98, 0.98, 3600, 900, 600, 5600, -3.7, 2.81, 5200, 1800, 0.2,
        0.32, 2.75, "5.0 3.2 2.14 1.72 1.31 1.0 0.82 0.64", extra_droop=-0.16)),
    "Ashcombe Vesper GT8": ("2014 front-engine grand tourer (follows the V8 Vantage): 4.7 V8, six-speed, rear transaxle", 0.05, 31, R(
        "performance", "rear", 1630, 0.46, 0.04, 1.8, 2.0, 0.45, 30000, 0.55, 1.05, 1.07, 3600, 490, 750, 7300, -2.9, 3.91, 7000, 3200, 0.16,
        0.34, 2.0, "3.13 2.03 1.44 1.1 0.87 0.69", extra_droop=-0.035)),
    "Valdoro Kestrel V10": ("2012 mid-engine supercar (follows the Huracan's class): 5.2 V10, seven-speed twin-clutch, rear drive", 0.05, 30, R(
        "performance", "rear", 1450, 0.43, -0.15, 2.2, 2.4, 0.5, 36000, 0.58, 1.1, 1.14, 4400, 540, 900, 8500, -2.9, 3.35, 8300, 4200, 0.1,
        0.35, 1.95, "3.13 2.59 1.96 1.55 1.24 1.0 0.8", diff_lock=1.1, launch_rpm=4000, extra_droop=-0.015)),
    "Falke 6R": ("2022 rear-engine sports car (follows the 992 911 Carrera S): 3.0 twin-turbo flat six, eight-speed twin-clutch, 2+2", 0.05, 31, R(
        "performance", "rear", 1515, 0.45, -0.22, 2.0, 2.2, 0.48, 34000, 0.6, 1.08, 1.12, 4200, 530, 800, 7500, -3.4, 3.3, 7200, 3400, 0.1,
        0.29, 2.0, "4.89 3.17 2.27 1.75 1.4 1.15 0.96 0.78", diff_lock=1.1, launch_rpm=5000, extra_droop=-0.025)),
    "Kazehara Kensei": ("1995 turbo coupe (follows the A80 Supra Turbo): 3.0 twin-turbo straight six, six-speed manual", 0.05, 31, R(
        "performance", "rear", 1570, 0.47, 0.08, 1.7, 1.9, 0.42, 26000, 0.55, 1.03, 1.05, 3400, 431, 750, 6800, -3.8, 3.27, 6500, 3000, 0.28,
        0.32, 1.95, "3.83 2.36 1.69 1.31 1.0 0.79", extra_droop=-0.04)),
    "Redfield Mustero 68": ("1968 fastback (follows the '68 Mustang GT 390): 6.4 V8, four-speed manual, live rear axle, leaf springs, drum rear brakes", 0.05, 31, R(
        "street", "rear", 1480, 0.52, 0.1, 1.2, 1.3, 0.5, 14000, 0.4, 0.9, 0.9, 2400, 576, 650, 5200, -2.8, 3.25, 4900, 2000, 0.4,
        0.45, 1.95, "2.78 1.93 1.36 1.0", extra_droop=-0.09)),
    "Harlan Hexen WB": ("2016 widebody muscle coupe (follows the Challenger Hellcat Widebody): 6.2 supercharged V8, eight-speed", 0.05, 31, R(
        "performance", "rear", 2020, 0.53, 0.14, 1.7, 1.85, 0.42, 28000, 0.55, 1.04, 1.06, 4000, 880, 700, 6200, -3.0, 2.62, 5900, 2600, 0.2,
        0.38, 2.25, "4.71 3.14 2.11 1.67 1.29 1.0 0.84 0.67", diff_lock=1.1, launch_rpm=2200, extra_droop=-0.04)),
    "Montresca Volpe HF4": ("1988 rally homologation hatch (follows the Delta Integrale): 2.0 turbo four, five-speed, all-wheel drive", 0.05, 31, R(
        "performance", "all", 1300, 0.5, 0.22, 1.5, 1.65, 0.42, 22000, 0.5, 1.02, 1.02, 3000, 314, 850, 6500, -3.5, 3.11, 6200, 3200, 0.28,
        0.36, 2.05, "3.5 2.18 1.52 1.08 0.86", extra_droop=-0.04)),
    "Hartwin Baron S8": ("2020 super saloon (follows the F90 M5): 4.4 twin-turbo V8, eight-speed, all-wheel drive", 0.05, 32, R(
        "performance", "all", 1940, 0.52, 0.12, 1.75, 1.95, 0.45, 30000, 0.55, 1.06, 1.08, 4300, 750, 650, 7200, -3.7, 3.15, 6800, 2800, 0.15,
        0.31, 2.3, "5.0 3.2 2.14 1.72 1.31 1.0 0.82 0.64", launch_rpm=3000, extra_droop=-0.12)),
    "Voltra E-One": ("2022 electric hypercar (follows the Nevera): four motors, one-speed, torque vectoring", 0.05, 30, R(
        "performance", "all", 2300, 0.42, 0.0, 2.2, 2.4, 0.52, 40000, 0.55, 1.12, 1.14, 5400, 1600, 300, 16000, -1.0, 6.0, 17000, 100, 0.0,
        0.3, 2.0, "1.0", downforce_area=0.3, downforce_front=0.45, extra_droop=-0.015)),
    "Serafino V12": ("2014 V12 hypercar (follows the Huayra): 6.0 twin-turbo V12, seven-speed single-clutch, active flaps", 0.05, 30, R(
        "performance", "rear", 1350, 0.42, -0.14, 2.3, 2.5, 0.5, 40000, 0.58, 1.12, 1.16, 4800, 1000, 900, 6500, -2.9, 3.5, 6300, 3600, 0.12,
        0.31, 1.95, "2.85 2.15 1.6 1.3 1.06 0.89 0.75", downforce_area=0.35, downforce_front=0.4, diff_lock=1.15, launch_rpm=3500, extra_droop=-0.01)),
    "Redfield Dustwolf R": ("2020 desert pickup (follows the F-150 Raptor): 3.5 twin-turbo V6, ten-speed, four-wheel drive, long-travel dampers", 0.05, 30, R(
        "mud", "all", 2600, 0.8, 0.3, 1.1, 1.25, 0.36, 14000, 0.4, 0.94, 0.94, 3100, 691, 650, 6000, -4.87, 4.1, 5700, 2300, 0.22,
        0.5, 3.4, TEN, extra_droop=0.05, diff_lock=1.3)),
    "Nordlund Kodiak 4x4": ("2019 boxy off-roader (follows the G63): 4.0 twin-turbo V8, nine-speed, three locking diffs", 0.05, 31, R(
        "street", "all", 2560, 0.78, 0.2, 1.45, 1.6, 0.42, 22000, 0.5, 0.98, 0.98, 3600, 850, 650, 6200, -4.8, 3.42, 5900, 2400, 0.18,
        0.54, 3.25, "5.35 3.24 2.25 1.64 1.21 1.0 0.87 0.72 0.6", extra_droop=0.05, diff_lock=1.4)),
    "Valdoro Tauron SV": ("2022 super SUV (follows the Urus): 4.0 twin-turbo V8, eight-speed, all-wheel drive, air springs", 0.05, 31, R(
        "performance", "all", 2200, 0.6, 0.18, 1.6, 1.75, 0.46, 34000, 0.55, 1.06, 1.08, 4600, 850, 700, 6800, -3.3, 3.2, 6500, 2800, 0.15,
        0.34, 2.8, "4.71 3.14 2.11 1.67 1.29 1.0 0.84 0.67", launch_rpm=3000, extra_droop=0.03)),
    "Corliss La Reina 64": ("1964 full-size hardtop on hydraulics (follows the '64 Impala SS lowrider): 5.4 V8, two-speed automatic, coil-spring live axle", 0.05, 31, R(
        "street", "rear", 1660, 0.53, 0.12, 1.3, 1.4, 0.26, 12000, 0.4, 0.86, 0.86, 2200, 488, 600, 4800, -1.82, 3.08, 4300, 1700, 0.45,
        0.47, 2.25, "1.82 1.0", extra_droop=-0.028)),
    "Redfield Coyle 32": ("1932 three-window hot rod (follows a '32 Ford with a small-block): 5.7 V8, three-speed manual, transverse-leaf axles, drum brakes", 0.05, 33, R(
        "street", "rear", 1050, 0.55, 0.15, 1.3, 1.4, 0.3, 6000, 0.4, 0.88, 0.9, 1700, 520, 700, 5800, -2.8, 3.55, 5400, 2200, 0.45,
        0.6, 1.7, "2.64 1.61 1.0", extra_droop=0.05, crumple_strength=0.65)),
    "Kazehara Kitsune D-Spec": ("1998 drift coupe (follows the S15 Silvia Spec-R): 2.0 turbo four, six-speed manual, welded diff", 0.05, 31, R(
        "performance", "rear", 1250, 0.46, 0.08, 1.9, 2.1, 0.46, 26000, 0.6, 1.04, 0.98, 3100, 275, 800, 7200, -3.4, 4.08, 7000, 3500, 0.25,
        0.29, 1.9, "3.32 1.9 1.31 1.0 0.84 0.7", diff_lock=1.5, extra_droop=-0.025)),
    "Minato Pixel 660": ("1995 tiny mid-engine coupe (follows the AZ-1): 0.66 turbo three, five-speed manual, gull-wing kei car", 0.04, 32, R(
        "street", "rear", 720, 0.4, -0.08, 1.8, 2.0, 0.42, 9000, 0.55, 1.0, 1.02, 1500, 100, 950, 9000, -4.0, 5.38, 8500, 4500, 0.22,
        0.35, 1.35, "3.64 2.24 1.48 1.0 0.73", extra_droop=0.05, crumple_strength=0.8)),
    "Minato Zephyr R": ("2015 open roadster (follows the ND MX-5 2.0): 2.0 four, six-speed manual", 0.05, 31, R(
        "street", "rear", 1060, 0.43, 0.06, 1.75, 1.9, 0.4, 16000, 0.5, 1.0, 1.02, 2500, 205, 800, 7500, -3.75, 2.87, 7200, 3200, 0.22,
        0.33, 1.75, "5.09 2.99 2.03 1.54 1.18 1.0", extra_droop=-0.015)),
    "Valdoro Cuneo 512": ("1985 wedge supercar (follows the Countach LP5000 QV): 5.2 V12, five-speed dog-leg manual", 0.05, 30, R(
        "performance", "rear", 1490, 0.43, -0.1, 1.9, 2.1, 0.45, 30000, 0.58, 1.04, 1.08, 3600, 500, 950, 7500, -2.6, 4.09, 7200, 4000, 0.35,
        0.42, 1.85, "2.23 1.5 1.06 0.86 0.71", extra_droop=-0.025)),
    "Nordlund Boreal RS Estate": ("2020 fast estate (follows the RS6 Avant C8): 4.0 twin-turbo V8, eight-speed, all-wheel drive", 0.05, 31, R(
        "performance", "all", 2075, 0.53, 0.14, 1.7, 1.9, 0.45, 30000, 0.55, 1.05, 1.06, 4400, 800, 650, 6800, -3.3, 3.08, 6500, 2700, 0.15,
        0.33, 2.4, "4.71 3.14 2.11 1.67 1.29 1.0 0.84 0.67", launch_rpm=3000, extra_droop=-0.04)),
    "Harlan Nomad Boogie": ("1976 custom short van (follows the B-series Tradesman): 5.9 V8, three-speed automatic, leaf-sprung live axle", 0.05, 31, R(
        "street", "rear", 1900, 0.75, 0.2, 1.35, 1.5, 0.3, 12000, 0.35, 0.88, 0.88, 2400, 400, 600, 4400, -2.2, 3.55, 4000, 1600, 0.45,
        0.5, 3.4, "2.45 1.45 1.0", extra_droop=-0.019)),
    "Ashcombe Apex GT3-R": ("2016 GT3 race car, road-registered (follows the AMG GT3): 6.2 V8, six-speed sequential, big wing and splitter", 0.045, 29, R(
        "performance", "rear", 1300, 0.4, -0.04, 2.8, 3.0, 0.56, 50000, 0.58, 1.18, 1.22, 5000, 650, 1100, 7400, -2.9, 3.6, 7200, 4200, 0.06,
        0.4, 1.95, "2.85 2.05 1.6 1.32 1.13 0.98", downforce_area=0.8, downforce_front=0.42, diff_lock=1.25, extra_droop=-0.12)),
    "Redfield Stormhawk 66": ("1966 endurance racer (follows the GT40 Mk II): 7.0 V8, four-speed manual transaxle", 0.05, 30, R(
        "performance", "rear", 1100, 0.4, -0.12, 2.0, 2.2, 0.46, 24000, 0.58, 1.06, 1.1, 3400, 640, 900, 6500, -2.6, 3.33, 6200, 3600, 0.35,
        0.38, 1.7, "2.42 1.47 1.09 0.84", downforce_area=0.15, downforce_front=0.4, extra_droop=-0.02)),
    # vvslov's seven period cars (redline-cars-models-2/3, 12-22; their game files came again in the "redline-49"
    # package 12-24). They replace the period cars in place (same slugs). Bias-ply tyres, drum brakes, soft coil or leaf
    # springs and little damping, so they wallow, lean and stop long (the coordinator's 12-22 brief).
    "Garland Crestway": ("1955 four-door sedan (follows the '55 Bel Air sedan): 4.3 V8, two-speed automatic, drum brakes", 0.06, 31, R(
        "street", "rear", 1460, 0.58, 0.1, 1.05, 1.2, 0.27, 7000, 0.35, 0.84, 0.84, 1700, 350, 550, 4800, -1.82, 3.55, 4300, 1600, 0.55,
        0.5, 2.3, "1.82 1.0", extra_droop=0.05)),
    "Garland Crestway Sport Coupe": ("1955 two-door hardtop (follows the '55 Bel Air Sport Coupe with the four-barrel): 4.3 V8, three-speed manual", 0.06, 31, R(
        "street", "rear", 1500, 0.56, 0.1, 1.05, 1.2, 0.26, 8000, 0.35, 0.85, 0.85, 1700, 380, 550, 5000, -2.94, 3.7, 4600, 1700, 0.45,
        0.48, 2.25, "2.94 1.68 1.0", extra_droop=0.05)),
    "Garland Crestway Estate": ("1955 four-door wagon (follows the '55 Bel Air Beauville wagon): 4.3 V8, two-speed automatic, leaf rear", 0.06, 31, R(
        "street", "rear", 1590, 0.6, 0.06, 1.08, 1.25, 0.27, 7000, 0.35, 0.84, 0.84, 1700, 350, 550, 4800, -1.82, 3.7, 4300, 1600, 0.55,
        0.5, 2.35, "1.82 1.0", extra_droop=0.05)),
    "Garland Fleetway": ("1948 fastback sedan (follows the Fleetmaster/Fleetline): 3.5 straight six, three-speed column manual, knee-action front", 0.06, 33, R(
        "street", "rear", 1460, 0.6, 0.1, 0.95, 1.1, 0.22, 5000, 0.35, 0.8, 0.8, 1500, 236, 450, 3800, -2.94, 4.11, 3500, 1300, 0.6,
        0.52, 2.35, "2.94 1.68 1.0", extra_droop=0.05)),
    "Garland Hauler": ("1955 half-ton pickup (follows the 3100): 3.9 straight six, four-speed manual, beam axle on leaves front and rear", 0.06, 33, R(
        "street", "rear", 1480, 0.66, 0.2, 1.15, 1.35, 0.26, 6000, 0.35, 0.82, 0.82, 1600, 270, 450, 3900, -7.06, 4.11, 3600, 1300, 0.6,
        0.55, 2.7, "7.06 3.58 1.71 1.0", extra_droop=0.05)),
    "Halden Custom": ("1949 four-door sedan (follows the '49 Custom Fordor): 3.9 flathead V8, three-speed manual with overdrive, slab sides", 0.07, 34, R(
        "street", "rear", 1470, 0.58, 0.1, 1.0, 1.15, 0.24, 6000, 0.35, 0.82, 0.82, 1600, 265, 450, 3800, -2.82, 3.73, 3500, 1300, 0.55,
        0.5, 2.3, "2.82 1.6 1.0 0.7", extra_droop=0.05)),
    "Regent Sovereign": ("1954 full-size luxury sedan (follows the Series 62): 5.4 V8, four-speed automatic, power brakes", 0.06, 32, R(
        "street", "rear", 2000, 0.6, 0.1, 0.95, 1.1, 0.24, 9000, 0.35, 0.84, 0.84, 2000, 447, 500, 4600, -3.82, 3.36, 4200, 1500, 0.5,
        0.5, 2.5, "3.82 2.63 1.45 1.0", extra_droop=0.05)),
    # vvslov's true-to-life cars, group 1 (12-24): the real cars' figures; bump and lock from check.py --fit.
    # vvslov's luxury pack (12-24, catalogue 220-239): the real cars' figures; bump and lock from check.py --fit. Their
    # soft springs would let a wheel hang 15-25 cm into the arch liner: extra_droop keeps the hang to 7 cm. The two
    # 1930s cars ride their stiff leaf springs (1.4 Hz) and the slammed Shirane stiffer still, so none lifts a wheel cornering
    # (less where a skirt sits low beside the tyre: the slammed Shirane's lips hang below its hubs, 1 cm).
    "Regent Sovereign I": ("1931 coachbuilt limousine (follows the Phantom II): 7.7 overhead-valve straight six, four-speed, beam axles on leaf springs", 0.07, 30, R(
        "street", "rear", 2500, 0.75, 0.05, 1.4, 1.5, 0.38, 14000, 0.5, 0.8, 0.8, 1500, 400, 400, 3000, -4.2, 3.9, 2700, 1000, 0.8, 0.65, 3.1, "3.45 2.06 1.4 1.0", extra_droop=-0.057)),
    "Corliss Grand Eight": ("1932 grand tourer (follows the Duesenberg Model J): 6.9 twin-cam straight eight, three-speed, leaf springs", 0.07, 30, R(
        "street", "rear", 2400, 0.72, 0.06, 1.4, 1.5, 0.38, 14000, 0.5, 0.82, 0.82, 1500, 580, 450, 4200, -3.8, 3.8, 3900, 1300, 0.8, 0.62, 2.9, "2.5 1.5 1.0", extra_droop=-0.057)),
    "Regent Merrow": ("1956 luxury saloon (follows the Silver Cloud I): 4.9 straight six, four-speed automatic", 0.07, 30, R(
        "street", "rear", 1880, 0.62, 0.08, 1.05, 1.15, 0.38, 9000, 0.4, 0.86, 0.86, 1900, 340, 450, 4200, -4.1, 3.42, 3900, 1500, 0.5, 0.5, 2.5, "3.82 2.63 1.45 1.0", extra_droop=-0.155)),
    "Corliss Imperatrice": ("1959 finned convertible (follows the Eldorado Biarritz): 6.4 V8, three carburettors, four-speed automatic, air springs", 0.07, 30, R(
        "street", "rear", 2300, 0.58, 0.08, 1.2, 1.3, 0.38, 12000, 0.35, 0.86, 0.86, 2000, 590, 500, 4800, -3.8, 2.94, 4400, 1500, 0.5, 0.52, 2.6, "3.97 2.55 1.55 1.0", extra_droop=-0.103)),
    "Regent Sovereign V": ("1962 state limousine (follows the Phantom V): 6.2 V8, four-speed automatic, drum brakes with a servo", 0.07, 30, R(
        "street", "rear", 2600, 0.66, 0.06, 1.0, 1.1, 0.38, 9000, 0.4, 0.84, 0.84, 2100, 450, 450, 4500, -4.1, 3.89, 4200, 1500, 0.5, 0.55, 3.0, "3.82 2.63 1.45 1.0", extra_droop=-0.178)),
    "Hartwin Kanzler 63": ("1963 state saloon (follows the 600 W100): 6.3 V8, four-speed automatic, air springs", 0.05, 30, R(
        "street", "rear", 2500, 0.62, 0.06, 1.1, 1.2, 0.42, 14000, 0.45, 0.9, 0.9, 2400, 500, 550, 5000, -5.1, 3.23, 4600, 1700, 0.45, 0.46, 2.7, "3.98 2.46 1.58 1.0", extra_droop=-0.135)),
    "Ashcombe Merrivale": ("1986 long low saloon (follows the Double Six): 5.3 V12, three-speed automatic, independent rear", 0.07, 30, R(
        "street", "rear", 1900, 0.52, 0.06, 1.15, 1.25, 0.4, 16000, 0.45, 0.94, 0.94, 2300, 400, 650, 6000, -2.09, 2.88, 5500, 1800, 0.4, 0.4, 2.2, "2.48 1.48 1.0", extra_droop=-0.118)),
    "Kazehara Shirane": ("1991 VIP-style executive saloon (after the Legend and the Century, with our own V8): 4.0 V8, four-speed automatic", 0.07, 30, R(
        "street", "rear", 1700, 0.53, 0.06, 1.6, 1.7, 0.42, 26000, 0.45, 0.96, 0.96, 2400, 360, 650, 6200, -2.21, 3.73, 5800, 1900, 0.35, 0.32, 2.2, "2.53 1.53 1.0 0.71", extra_droop=-0.087)),
    "Corliss Grand Avenue": ("1998 stretch limousine (follows a 120 in Town Car stretch): 4.6 V8, four-speed automatic, heavy-duty springs", 0.05, 30, R(
        "street", "rear", 3000, 0.62, 0.0, 1.0, 1.1, 0.42, 12000, 0.45, 0.88, 0.88, 2600, 380, 600, 5200, -2.32, 3.55, 4600, 1600, 0.4, 0.38, 2.5, "2.84 1.55 1.0 0.7", extra_droop=-0.178)),
    "Regent Marquise": ("2006 four-seat convertible (follows the Continental GTC): 6.0 twin-turbo W12, six-speed automatic, all-wheel drive", 0.05, 30, R(
        "performance", "all", 2495, 0.5, 0.12, 1.5, 1.6, 0.45, 24000, 0.5, 1.0, 1.0, 3600, 650, 650, 6200, -3.4, 3.08, 5900, 2200, 0.25, 0.34, 2.3, "4.17 2.34 1.52 1.14 0.87 0.69", extra_droop=-0.04)),
    "Montresca Senatore": ("2016 performance saloon (follows the Quattroporte GTS): 3.8 twin-turbo V8, eight-speed automatic", 0.05, 30, R(
        "performance", "rear", 1900, 0.5, 0.04, 1.6, 1.7, 0.45, 24000, 0.55, 1.02, 1.04, 3400, 710, 700, 6800, -3.3, 2.65, 6500, 2400, 0.2, 0.31, 2.3, "4.71 3.14 2.11 1.67 1.29 1.0 0.84 0.67", extra_droop=-0.027)),
    "Kazehara Miyabi": ("2018 chauffeur saloon (follows the Century G60): 5.0 V8 hybrid, CVT-style automatic, air springs", 0.05, 30, R(
        "street", "rear", 2370, 0.55, 0.05, 1.2, 1.3, 0.45, 16000, 0.45, 0.94, 0.94, 2800, 510, 600, 5800, -3.3, 2.94, 5200, 1800, 0.2, 0.3, 2.5, "3.54 2.06 1.4 1.0 0.71 0.59", extra_droop=-0.103)),
    "Ashcombe Moorland II": ("2020 long-wheelbase luxury 4x4 (follows the Range Rover L405 LWB): 5.0 supercharged V8, eight-speed automatic, air springs", 0.05, 30, R(
        "street", "all", 2500, 0.68, 0.08, 1.3, 1.4, 0.45, 20000, 0.5, 0.96, 0.96, 3400, 625, 650, 6500, -3.3, 3.73, 6000, 2200, 0.2, 0.36, 3.1, "4.71 3.14 2.11 1.67 1.29 1.0 0.84 0.67", diff_lock=1.1, extra_droop=-0.077)),
    "Regent Highmoor": ("2022 luxury SUV (follows the Cullinan): 6.75 twin-turbo V12, eight-speed automatic, all-wheel drive, air springs", 0.05, 30, R(
        "street", "all", 2660, 0.7, 0.06, 1.2, 1.3, 0.5, 22000, 0.5, 0.96, 0.96, 3800, 850, 600, 5500, -3.7, 3.15, 5200, 1800, 0.2, 0.37, 3.3, "5.0 3.2 2.14 1.72 1.31 1.0 0.82 0.64", extra_droop=-0.103)),
    "Regent Tidewater": ("2023 boat-tail convertible (follows the Boat Tail): 6.75 twin-turbo V12, eight-speed automatic", 0.05, 30, R(
        "street", "rear", 2700, 0.55, 0.04, 1.15, 1.25, 0.5, 22000, 0.5, 0.96, 0.96, 3700, 850, 600, 5500, -3.7, 2.81, 5200, 1800, 0.2, 0.36, 2.6, "5.0 3.2 2.14 1.72 1.31 1.0 0.82 0.64", extra_droop=-0.118)),
    "Corliss Paramount": ("2023 long luxury SUV (follows the Escalade ESV): 6.2 V8, ten-speed automatic, all-wheel drive, magnetic dampers", 0.05, 30, R(
        "street", "all", 2750, 0.75, 0.06, 1.25, 1.35, 0.45, 20000, 0.5, 0.94, 0.94, 3600, 624, 600, 5800, -4.87, 3.23, 5500, 1800, 0.2, 0.39, 3.5, "4.7 2.99 2.15 1.8 1.52 1.28 1.0 0.85 0.69 0.64", extra_droop=-0.089)),
    "Regent Nocturne": ("2024 electric fastback coupe (follows the Spectre): two motors, one speed, 102 kWh battery in the floor", 0.05, 30, R(
        "street", "all", 2975, 0.48, 0.02, 1.25, 1.35, 0.5, 24000, 0.55, 0.98, 0.98, 4000, 900, 300, 15000, -1.0, 8.0, 16000, 100, 0.0, 0.25, 2.5, "1.0", extra_droop=-0.104)),
    "Hartwin Kanzler S12": ("2024 V12 chauffeur saloon (follows the Maybach S 680): 6.0 twin-turbo V12, nine-speed automatic, all-wheel drive", 0.05, 30, R(
        "street", "all", 2350, 0.55, 0.06, 1.3, 1.4, 0.5, 22000, 0.5, 0.98, 0.98, 3800, 900, 600, 6000, -4.8, 2.47, 5500, 1800, 0.2, 0.27, 2.5, "5.5 3.33 2.31 1.66 1.21 1.0 0.86 0.72 0.6", extra_droop=-0.077)),
    "Hartwin Salon": ("2024 executive van (follows the V-Class extra long): 2.0 turbodiesel four, nine-speed automatic", 0.05, 30, R(
        "street", "rear", 2500, 0.75, 0.1, 1.4, 1.5, 0.45, 16000, 0.45, 0.92, 0.92, 2800, 500, 700, 4600, -4.8, 3.27, 4200, 1500, 0.25, 0.33, 3.4, "5.35 3.24 2.25 1.64 1.21 1.0 0.86 0.72 0.6", extra_droop=-0.057)),
    "Voltra Lumen": ("2025 electric saloon (follows the Air Grand Touring): two motors, one speed, 117 kWh battery in the floor", 0.05, 30, R(
        "performance", "all", 2360, 0.45, 0.0, 1.5, 1.6, 0.48, 26000, 0.55, 1.02, 1.02, 3800, 1200, 300, 16000, -1.0, 9.0, 17000, 100, 0.0, 0.2, 2.3, "1.0", extra_droop=-0.07)),
    "Hartwin Baron 3S": ("1988 homologation saloon (follows the E30 M3): 2.3 sixteen-valve four, five-speed dogleg manual", 0.05, 30, R(
        "performance", "rear", 1200, 0.48, 0.05, 1.6, 1.75, 0.42, 22000, 0.5, 1.02, 1.04, 2800, 240, 850, 7250, -3.7, 4.1, 6900, 3200, 0.3, 0.33, 1.9, "3.72 2.40 1.77 1.26 1.00", extra_droop=-0.04)),
    "Minato Hayate RE-T": ("1995 rotary sports coupe (follows the FD RX-7): 1.3 twin-rotor, sequential twin turbos, five-speed", 0.05, 30, R(
        "performance", "rear", 1280, 0.45, 0.02, 1.8, 1.95, 0.45, 26000, 0.55, 1.05, 1.07, 3200, 294, 800, 8000, -3.47, 4.1, 7700, 3600, 0.25, 0.29, 1.8, "3.48 2.02 1.39 1.00 0.72", extra_droop=-0.04)),
    "Kazehara Suzaku 240": ("1970 sports coupe (follows the 240Z): 2.4 straight six, twin carburettors, four-speed, all-round struts", 0.05, 30, R(
        "street", "rear", 1050, 0.5, 0.04, 1.3, 1.4, 0.4, 14000, 0.45, 0.92, 0.92, 2200, 198, 750, 6500, -3.38, 3.36, 6200, 2600, 0.4, 0.45, 1.75, "3.32 2.08 1.31 1.00", extra_droop=-0.04)),
    "Kazehara Kitsune 86": ("1986 hatchback coupe (follows the AE86 Trueno GT-Apex): 1.6 twin-cam four, five-speed, live rear axle", 0.05, 30, R(
        "street", "rear", 940, 0.5, 0.1, 1.5, 1.6, 0.4, 16000, 0.45, 0.96, 0.96, 2300, 149, 850, 7600, -3.48, 4.3, 7300, 3500, 0.3, 0.37, 1.8, "3.59 2.02 1.38 1.00 0.86", extra_droop=-0.04)),
    "Kazehara Tanuki 22": ("1998 widebody rally coupe (follows the Impreza 22B STi): 2.2 turbo flat four, five-speed, all-wheel drive", 0.05, 30, R(
        "performance", "all", 1270, 0.5, 0.15, 1.7, 1.8, 0.45, 26000, 0.5, 1.04, 1.04, 3200, 363, 850, 7500, -3.4, 3.9, 7200, 3500, 0.28, 0.36, 2.0, "3.17 1.88 1.30 0.97 0.74", diff_lock=1.1, extra_droop=-0.04)),
    "Pembrey Wren": ("1965 small saloon (follows the Mini Cooper S 1275): transverse 1.3 four, four-speed in the sump, rubber-cone springs", 0.05, 30, R(
        "street", "front", 650, 0.45, 0.25, 1.7, 1.8, 0.4, 10000, 0.5, 0.94, 0.94, 1600, 108, 800, 6500, -3.55, 3.44, 6200, 2800, 0.4, 0.42, 1.6, "3.20 1.92 1.36 1.00", extra_droop=-0.04)),
    "Lindau Eins": ("1963 economy car (follows the Beetle 1200): rear air-cooled 1.2 flat four, four-speed, swing axles, torsion bars", 0.05, 30, R(
        "street", "rear", 760, 0.55, -0.15, 1.2, 1.3, 0.35, 8000, 0.5, 0.88, 0.88, 1400, 82, 800, 4200, -3.88, 4.43, 4000, 1800, 0.5, 0.48, 1.8, "3.80 2.06 1.32 0.89", extra_droop=-0.04)),
    "Redfield Marshal": ("2008 full-size fleet sedan (follows the Crown Victoria Police Interceptor): 4.6 V8, four-speed automatic, body on frame", 0.05, 30, R(
        "street", "rear", 1900, 0.56, 0.1, 1.35, 1.45, 0.4, 18000, 0.45, 0.96, 0.96, 3000, 407, 600, 5500, -2.3, 3.55, 5200, 2000, 0.3, 0.34, 2.4, "2.84 1.55 1.00 0.70", extra_droop=-0.04)),
    "Boreal Kort": ("1984 short rally coupe (follows the Sport Quattro): 2.1 turbo five, five-speed, four-wheel drive", 0.05, 30, R(
        "performance", "all", 1300, 0.5, 0.25, 1.7, 1.8, 0.45, 24000, 0.5, 1.03, 1.03, 3200, 480, 900, 7000, -3.5, 3.88, 6800, 3500, 0.3, 0.38, 1.95, "3.60 2.11 1.46 1.07 0.87", diff_lock=1.1, extra_droop=-0.04)),
    "Corliss La Reina 57": ("1957 hardtop coupe (follows the '57 Bel Air fuelie): 4.6 fuel-injected V8, three-speed manual, drum brakes", 0.06, 30, R(
        "street", "rear", 1550, 0.55, 0.1, 1.1, 1.2, 0.3, 10000, 0.4, 0.88, 0.88, 1800, 393, 600, 5200, -2.26, 3.55, 4900, 2000, 0.4, 0.5, 2.2, "2.21 1.32 1.00", extra_droop=-0.04)),
    "Corliss Argent": ("1981 stainless gullwing coupe (follows the DeLorean): 2.85 V6 behind the rear axle, five-speed", 0.05, 30, R(
        "street", "rear", 1230, 0.48, -0.2, 1.35, 1.45, 0.4, 14000, 0.55, 0.96, 0.98, 2600, 207, 800, 5500, -3.5, 3.44, 5200, 2200, 0.35, 0.34, 1.9, "3.36 2.06 1.38 1.06 0.82", extra_droop=-0.04)),
    "Falke F2": ("1967 rear-engine coupe (follows the short-wheelbase 911 S): 2.0 air-cooled flat six, five-speed", 0.06, 30, R(
        "street", "rear", 1030, 0.47, -0.25, 1.5, 1.65, 0.4, 12000, 0.55, 0.95, 0.97, 2400, 179, 900, 7300, -3.33, 4.43, 7000, 3500, 0.35, 0.38, 1.7, "3.09 1.78 1.22 0.93 0.76", extra_droop=-0.07)),
    "Kazehara Ronin GTR-6": ("1989 four-wheel-drive coupe (follows the R32 Skyline GT-R): 2.6 twin-turbo straight six, five-speed", 0.05, 30, R(
        "performance", "all", 1430, 0.5, 0.15, 1.8, 1.95, 0.45, 28000, 0.55, 1.05, 1.06, 3600, 353, 800, 8000, -3.38, 4.11, 7700, 3500, 0.28, 0.34, 1.95, "3.21 1.93 1.30 1.00 0.75", diff_lock=1.1, extra_droop=-0.04)),
    "Corliss Rampart Turbo": ("1987 turbo coupe (follows the Regal Grand National): 3.8 turbo V6 with intercooler, four-speed automatic", 0.05, 30, R(
        "street", "rear", 1600, 0.55, 0.1, 1.3, 1.4, 0.38, 16000, 0.45, 0.95, 0.95, 2600, 481, 650, 5000, -2.29, 3.42, 4700, 2000, 0.35, 0.4, 2.1, "2.74 1.57 1.00 0.67", extra_droop=-0.04)),
    "Corliss Bastille": ("1969 muscle coupe (follows the Camaro SS 396): 6.5 big-block V8, four-barrel, three-speed automatic", 0.05, 30, R(
        "street", "rear", 1600, 0.53, 0.1, 1.25, 1.35, 0.38, 14000, 0.4, 0.92, 0.92, 2300, 563, 650, 5500, -2.08, 3.55, 5200, 2000, 0.4, 0.42, 2.0, "2.48 1.48 1.00", extra_droop=-0.04)),
    "Harlan Hexen 440": ("1970 muscle coupe (follows the Challenger R/T 440): 7.2 V8, three two-barrels, three-speed automatic", 0.06, 30, R(
        "street", "rear", 1750, 0.54, 0.12, 1.25, 1.35, 0.38, 14000, 0.4, 0.92, 0.92, 2400, 664, 650, 5600, -2.2, 3.54, 5300, 2000, 0.4, 0.45, 2.1, "2.45 1.45 1.00", extra_droop=-0.04)),
    "Corliss Halyard": ("1963 split-window coupe (follows the Sting Ray): 5.4 V8, four-speed manual, independent rear", 0.05, 30, R(
        "street", "rear", 1430, 0.48, 0.03, 1.4, 1.5, 0.38, 14000, 0.45, 0.95, 0.96, 2300, 474, 650, 6200, -2.26, 3.7, 5900, 2400, 0.4, 0.4, 1.85, "2.20 1.64 1.27 1.00", extra_droop=-0.04)),
    "Valdoro Falcata": ("1987 mid-engine supercar (follows the F40): 2.9 twin-turbo V8, five-speed manual, no driver aids", 0.06, 30, R(
        "performance", "rear", 1250, 0.42, -0.15, 2.2, 2.4, 0.5, 34000, 0.58, 1.1, 1.14, 4200, 577, 900, 7750, -2.9, 2.73, 7500, 4000, 0.25, 0.34, 1.8, "2.73 1.93 1.43 1.11 0.88", diff_lock=1.1, extra_droop=-0.04)),
    "Valdoro Branchia": ("1984 mid-engine flat twelve (follows the Testarossa): 4.9 flat twelve, five-speed manual", 0.05, 30, R(
        "performance", "rear", 1550, 0.45, -0.12, 1.9, 2.1, 0.48, 30000, 0.55, 1.06, 1.1, 3600, 490, 850, 6800, -2.9, 3.21, 6500, 3500, 0.3, 0.36, 1.9, "3.14 2.08 1.54 1.17 0.88", extra_droop=-0.04)),
    "Ashcombe Vesper Six": ("1961 grand tourer coupe (follows the E-Type 3.8 fixed head): 3.8 twin-cam straight six, triple carburettors, four-speed", 0.047, 30, R(
        "street", "rear", 1230, 0.48, 0.05, 1.35, 1.45, 0.4, 14000, 0.5, 0.95, 0.96, 2600, 353, 700, 5500, -3.37, 3.31, 5200, 2200, 0.4, 0.4, 1.6, "3.38 1.86 1.28 1.00", extra_droop=-0.04)),
    # vvslov's true-to-life cars, group 2 (12-25, catalogue 280-299): the real cars' figures from the handoff's
    # research sheets (weights, torque, gearboxes); bump and lock from check.py --fit.
    "Kazehara Ronin GTR-6 Final": ("2002 four-wheel-drive coupe (follows the R34 Skyline GT-R V-Spec): 2.6 twin-turbo straight six, six-speed", 0.05, 30, R(
        "performance", "all", 1560, 0.5, 0.15, 1.9, 2.0, 0.46, 30000, 0.55, 1.07, 1.08, 3800, 392, 850, 8000, -3.38, 3.55, 7700, 3500, 0.26, 0.34, 1.95, "3.83 2.36 1.69 1.31 1.00 0.79", extra_droop=-0.04, diff_lock=1.1)),
    "Kazehara Tengu VI": ("1999 rally saloon (follows the Lancer Evolution VI GSR): 2.0 turbo four, five-speed, four-wheel drive", 0.05, 30, R(
        "performance", "all", 1360, 0.5, 0.18, 1.9, 2.0, 0.46, 26000, 0.5, 1.05, 1.06, 3400, 373, 850, 7000, -3.42, 4.53, 6800, 3200, 0.26, 0.35, 2.0, "2.75 1.79 1.33 1.05 0.84", extra_droop=-0.04, diff_lock=1.1)),
    "Hartwin Baron 3S mk3": ("2005 sports coupe (follows the E46 M3): 3.2 straight six, six throttle bodies, six-speed", 0.05, 30, R(
        "performance", "rear", 1570, 0.48, 0.03, 1.8, 1.95, 0.45, 26000, 0.5, 1.04, 1.06, 3600, 365, 800, 8000, -3.75, 3.62, 7800, 3500, 0.24, 0.34, 2.0, "4.23 2.53 1.67 1.23 1.00 0.83", extra_droop=-0.04)),
    "Hartwin Kanzler Kompakt 16V": ("1990 homologation saloon (follows the 190 E 2.5-16 Evolution II): 2.5 16-valve four, dog-leg five-speed", 0.05, 30, R(
        "performance", "rear", 1340, 0.48, 0.05, 1.8, 1.9, 0.45, 24000, 0.5, 1.02, 1.04, 3200, 245, 800, 7700, -3.75, 3.27, 7400, 3500, 0.3, 0.3, 1.9, "3.86 2.18 1.38 1.00 0.80", extra_droop=-0.04)),
    "Hartwin Baron 2.0 Turbo": ("1973 turbo two-door (follows the 2002 Turbo): 2.0 turbo four, four-speed", 0.05, 30, R(
        "street", "rear", 1080, 0.5, 0.05, 1.8, 1.9, 0.45, 15000, 0.45, 0.94, 0.95, 2400, 240, 850, 6400, -4.0, 3.36, 6000, 2800, 0.35, 0.4, 1.8, "3.76 2.02 1.32 1.00", extra_droop=0.05)),
    "Minato Zephyr VT-R": ("1997 front-drive coupe (follows the DC2 Integra Type R): 1.8 high-revving twin-cam four, five-speed, limited-slip differential", 0.05, 30, R(
        "performance", "front", 1060, 0.48, 0.25, 1.9, 2.1, 0.45, 20000, 0.6, 1.04, 1.02, 2800, 181, 850, 8600, -3.0, 4.4, 8400, 4500, 0.24, 0.32, 1.85, "3.23 2.11 1.46 1.03 0.79", extra_droop=-0.04, diff_lock=1.1)),
    "Minato Zephyr mk1": ("1990 roadster (follows the NA MX-5): 1.6 twin-cam four, five-speed", 0.05, 30, R(
        "street", "rear", 955, 0.45, 0.02, 1.6, 1.7, 0.42, 15000, 0.45, 0.98, 0.99, 2400, 135, 850, 7200, -3.76, 4.3, 6800, 3200, 0.28, 0.38, 1.6, "3.14 1.89 1.33 1.00 0.81", extra_droop=0.05)),
    "Minato Zephyr R mk1": ("2007 hot hatch (follows the FN2 Civic Type R): 2.0 twin-cam four, six-speed", 0.05, 30, R(
        "performance", "front", 1267, 0.5, 0.25, 1.9, 2.0, 0.45, 20000, 0.6, 1.03, 1.01, 3000, 193, 800, 8000, -3.27, 4.76, 7800, 4500, 0.26, 0.31, 2.2, "3.27 2.13 1.52 1.15 0.92 0.75", extra_droop=-0.04)),
    "Hartwin Baron S5": ("1995 fast saloon (follows the E34 M5 3.8): 3.8 straight six, six throttle bodies, six-speed", 0.05, 30, R(
        "performance", "rear", 1725, 0.5, 0.04, 1.7, 1.85, 0.45, 26000, 0.5, 1.03, 1.05, 3800, 400, 800, 7200, -3.75, 3.15, 6900, 3200, 0.28, 0.33, 2.1, "5.09 2.80 1.76 1.25 1.00 0.81", extra_droop=-0.04)),
    "Nordlund Boreal Turbo Estate": ("1994 fast estate (follows the RS2 Avant): 2.2 turbo five, six-speed, four-wheel drive", 0.05, 30, R(
        "performance", "all", 1595, 0.52, 0.2, 1.8, 1.9, 0.45, 24000, 0.5, 1.04, 1.05, 3700, 410, 850, 7000, -3.5, 4.11, 6700, 3200, 0.28, 0.35, 2.15, "3.50 2.12 1.43 1.03 0.84 0.70", extra_droop=-0.04, diff_lock=1.1)),
    "Nordlund Timmer": ("1991 square estate (follows the 240 estate): 2.3 single-cam four, five-speed", 0.05, 30, R(
        "street", "rear", 1333, 0.55, 0.05, 1.3, 1.4, 0.4, 12000, 0.45, 0.9, 0.9, 2400, 185, 750, 6000, -3.68, 3.73, 5400, 2200, 0.4, 0.43, 2.2, "4.03 2.16 1.37 1.00 0.83", extra_droop=-0.04)),
    "Lindau G1 Sport": ("1983 hot hatch (follows the Mk1 Golf GTI 1.8): 1.8 four, five-speed", 0.05, 30, R(
        "street", "front", 840, 0.48, 0.25, 1.6, 1.8, 0.42, 14000, 0.55, 0.98, 0.96, 2300, 153, 850, 6600, -3.17, 3.94, 6200, 3000, 0.28, 0.42, 1.75, "3.45 2.12 1.44 1.13 0.91", extra_droop=-0.04)),
    "Redfield Mustero 87": ("1987 V8 hatch (follows the Fox-body Mustang GT 5.0): 4.9 V8, five-speed", 0.05, 30, R(
        "street", "rear", 1420, 0.5, 0.08, 1.5, 1.6, 0.42, 18000, 0.45, 0.97, 0.97, 2800, 407, 700, 5800, -3.15, 2.73, 5300, 2200, 0.32, 0.38, 1.95, "3.35 1.93 1.29 1.00 0.68", extra_droop=-0.04)),
    "Corliss Bastille 77": ("1977 coupe (follows the Firebird Trans Am Special Edition): 6.6 V8, four-speed", 0.05, 30, R(
        "street", "rear", 1650, 0.52, 0.1, 1.4, 1.5, 0.4, 18000, 0.45, 0.93, 0.93, 2700, 441, 650, 5000, -2.6, 3.23, 4600, 1800, 0.35, 0.44, 2.0, "2.43 1.61 1.23 1.00", extra_droop=-0.04)),
    "Harlan Stickleback": ("1971 pony car (follows the 'Cuda 426 Hemi): 7.0 V8 with half-round heads, four-speed", 0.05, 30, R(
        "street", "rear", 1750, 0.5, 0.08, 1.5, 1.6, 0.42, 18000, 0.45, 0.94, 0.94, 2900, 664, 700, 6000, -2.6, 3.54, 5600, 2000, 0.35, 0.45, 2.0, "2.44 1.77 1.34 1.00", extra_droop=-0.04)),
    "Corliss Rampart 454": ("1970 big-block hardtop (follows the Chevelle SS 454): 7.4 V8, four-speed", 0.05, 30, R(
        "street", "rear", 1731, 0.52, 0.1, 1.4, 1.5, 0.4, 16000, 0.45, 0.92, 0.92, 2800, 678, 700, 6200, -2.26, 3.7, 5800, 2000, 0.35, 0.47, 2.1, "2.20 1.64 1.28 1.00", extra_droop=-0.04)),
    "Armorique Maree": ("1970 hydraulic saloon (follows the DS 21 ie Pallas): 2.2 four, five-speed, self-levelling gas springs", 0.05, 30, R(
        "street", "front", 1340, 0.55, 0.15, 1.2, 1.25, 0.35, 10000, 0.4, 0.9, 0.9, 2600, 183, 700, 5600, -3.35, 4.38, 5200, 2000, 0.4, 0.37, 2.1, "3.33 1.92 1.33 0.98 0.81", extra_droop=-0.04)),
    "Montresca Pulce": ("1963 rear-engined city car (follows the Fiat 500 D): 479 cc air-cooled twin, four-speed", 0.05, 30, R(
        "street", "rear", 470, 0.45, -0.15, 1.4, 1.5, 0.35, 5000, 0.5, 0.85, 0.86, 1000, 42, 800, 4800, -5.12, 5.12, 4200, 2000, 0.4, 0.38, 1.5, "3.69 2.06 1.30 0.88", extra_droop=-0.04)),
    "Montresca Volpe 1600 Leggera": ("1966 lightweight alloy coupe (follows the Giulia Sprint GTA): 1.6 twin-cam twin-plug four, five-speed", 0.05, 30, R(
        "street", "rear", 745, 0.45, 0.02, 1.6, 1.7, 0.4, 13000, 0.45, 1.0, 1.0, 2200, 142, 850, 7000, -3.01, 4.56, 6600, 3200, 0.28, 0.38, 1.6, "3.30 1.99 1.35 1.00 0.79", extra_droop=0.05)),
    "Harlan Cayuse Wagon": ("1984 two-door compact 4x4 (follows the XJ Cherokee): 2.8 V6, five-speed, part-time four-wheel drive", 0.05, 30, R(
        "mud", "all", 1387, 0.62, 0.08, 1.4, 1.5, 0.4, 12000, 0.45, 0.88, 0.88, 2500, 197, 700, 5200, -3.74, 3.73, 4800, 1800, 0.35, 0.46, 2.4, "3.93 2.33 1.45 1.00 0.85", extra_droop=-0.04)),
    # vvslov's true-to-life cars, group 3 (12-26, catalogue 300-319): weights and engines from the handoff's research
    # sheets; gearboxes are the followed cars' published ratios; bump and lock from check.py --fit.
    "Ashcombe Croft 90": ("1995 short-wheelbase 4x4 (follows the Defender 90 300Tdi): 2.5 turbo-diesel four, five-speed, permanent four-wheel drive", 0.05, 30, R(
        "mud", "all", 1746, 0.68, 0.1, 1.3, 1.4, 0.38, 9000, 0.45, 0.86, 0.86, 2400, 265, 750, 4200, -3.54, 4.32, 3800, 1600, 0.45, 0.55, 3.2, "3.69 2.08 1.38 1.00 0.77", extra_droop=0.02)),
    "Hoshida Tableland": ("1993 big 4x4 wagon (follows the Land Cruiser 80): 4.5 straight six, four-speed automatic, permanent four-wheel drive", 0.05, 30, R(
        "mud", "all", 2260, 0.68, 0.12, 1.3, 1.4, 0.4, 13000, 0.45, 0.88, 0.88, 3000, 373, 700, 5000, -2.7, 4.1, 4600, 1800, 0.3, 0.45, 3.1, "2.95 1.53 1.00 0.71", extra_droop=0.02)),
    "Sorano Treble": ("2004 roadster (follows the S2000 AP2): 2.2 high-revving twin-cam four, six-speed", 0.05, 30, R(
        "performance", "rear", 1250, 0.45, 0.04, 2.0, 2.2, 0.48, 26000, 0.55, 1.05, 1.06, 3200, 221, 850, 8200, -2.8, 4.1, 8000, 4500, 0.24, 0.33, 1.75, "3.13 2.05 1.48 1.16 0.97 0.81", extra_droop=-0.04, diff_lock=1.1)),
    "Kazehara Ronin GTR-6 mk2": ("2009 four-wheel-drive coupe (follows the R35 GT-R): 3.8 twin-turbo V6, six-speed twin-clutch at the back", 0.045, 30, R(
        "performance", "all", 1740, 0.48, 0.1, 2.0, 2.1, 0.5, 34000, 0.55, 1.1, 1.12, 4400, 588, 800, 7000, -3.38, 3.7, 6800, 3500, 0.1, 0.27, 2.05, "4.06 2.30 1.59 1.25 1.00 0.80", extra_droop=-0.04, diff_lock=1.1, launch_rpm=4000)),
    "Corliss Halyard Aft": ("2020 mid-engine sports car (follows the C8 Corvette): 6.2 V8 behind the seats, eight-speed twin-clutch", 0.045, 30, R(
        "performance", "rear", 1735, 0.43, -0.12, 2.0, 2.2, 0.5, 32000, 0.58, 1.08, 1.12, 4200, 637, 700, 6500, -2.9, 5.56, 6300, 3200, 0.1, 0.32, 2.0, "2.91 1.76 1.22 0.88 0.65 0.51 0.40 0.33", extra_droop=-0.03, diff_lock=1.1, launch_rpm=3500)),
    "Kazehara Itachi": ("2021 rally hatch (follows the GR Yaris): 1.6 turbo three, six-speed, four-wheel drive", 0.05, 30, R(
        "performance", "all", 1280, 0.5, 0.2, 2.0, 2.1, 0.48, 26000, 0.5, 1.06, 1.06, 3400, 360, 850, 7000, -3.3, 3.83, 6800, 3500, 0.24, 0.32, 2.1, "3.54 2.24 1.55 1.16 0.86 0.69", extra_droop=-0.04, diff_lock=1.1)),
    "Corliss La Reina SS": ("1996 big rear-drive V8 saloon (follows the Impala SS): 5.7 V8, four-speed automatic", 0.05, 30, R(
        "street", "rear", 1915, 0.54, 0.1, 1.5, 1.6, 0.42, 18000, 0.5, 0.97, 0.98, 3000, 447, 650, 5500, -2.3, 3.08, 5000, 2000, 0.3, 0.33, 2.35, "3.06 1.63 1.00 0.70", extra_droop=-0.03)),
    "Hoshida Sprig": ("2016 hybrid hatch (follows the fourth Prius): 1.8 four and an electric motor, power-split automatic", 0.05, 30, R(
        "street", "front", 1375, 0.52, 0.25, 1.5, 1.65, 0.4, 16000, 0.55, 0.97, 0.97, 2300, 200, 700, 5200, -3.0, 3.27, 4800, 2000, 0.0, 0.24, 2.2, "1.8 1.3 1.0 0.8 0.6", extra_droop=-0.03)),
    "Harlan Cottonmouth": ("2003 V10 roadster (follows the Viper SRT-10): 8.3 V10, six-speed, side pipes", 0.05, 30, R(
        "performance", "rear", 1526, 0.43, 0.08, 2.0, 2.2, 0.48, 30000, 0.58, 1.06, 1.1, 4000, 712, 750, 6000, -2.9, 3.07, 5800, 2800, 0.3, 0.42, 1.9, "2.66 1.78 1.30 1.00 0.74 0.50", extra_droop=-0.04, diff_lock=1.1)),
    "Harlan Cottonmouth II": ("2013 V10 coupe (follows the Viper GTS): 8.4 V10, six-speed", 0.05, 30, R(
        "performance", "rear", 1558, 0.43, 0.08, 2.1, 2.3, 0.5, 32000, 0.58, 1.09, 1.12, 4300, 813, 750, 6200, -2.9, 3.55, 6000, 3000, 0.28, 0.37, 1.9, "2.26 1.58 1.19 1.00 0.77 0.63", extra_droop=-0.04, diff_lock=1.1)),
    "Hartwin Kurier": ("1977 V8 grand tourer (follows the 928): 4.5 V8 in front, five-speed at the back, 2+2", 0.05, 30, R(
        "street", "rear", 1450, 0.48, 0.0, 1.7, 1.85, 0.44, 22000, 0.5, 1.0, 1.02, 3200, 348, 750, 6000, -3.17, 2.75, 5600, 2400, 0.35, 0.39, 1.9, "3.60 2.43 1.67 1.23 1.00", extra_droop=-0.04)),
    "Harlan Hexen Four": ("2006 V8 family saloon (follows the Charger SRT8): 6.1 V8, five-speed automatic", 0.05, 30, R(
        "performance", "rear", 1891, 0.54, 0.12, 1.75, 1.9, 0.44, 26000, 0.55, 1.0, 0.98, 3400, 569, 650, 6200, -3.16, 3.06, 5800, 2600, 0.25, 0.35, 2.35, "3.59 2.19 1.41 1.00 0.83", extra_droop=-0.02)),
    "Corliss Regatta": ("1971 boat-tail personal coupe (follows the Riviera): 7.5 V8, three-speed automatic", 0.07, 30, R(
        "street", "rear", 2012, 0.55, 0.1, 1.2, 1.3, 0.34, 12000, 0.45, 0.9, 0.9, 2600, 691, 600, 4600, -2.08, 2.93, 4200, 1800, 0.4, 0.45, 2.3, "2.48 1.48 1.00", extra_droop=0.05)),
    "Minato Zephyr VT": ("1990 two-seat sport hatch (follows the CR-X 1.6i-VT): 1.6 variable-valve twin-cam four, five-speed", 0.05, 30, R(
        "street", "front", 1010, 0.47, 0.25, 1.8, 2.0, 0.44, 17000, 0.6, 1.0, 0.98, 2500, 143, 850, 8000, -3.0, 4.27, 7700, 4000, 0.26, 0.3, 1.75, "3.23 1.90 1.25 0.97 0.81", extra_droop=-0.04)),
    "Corliss Rampart 400": ("1967 mid-size muscle coupe (follows the GTO 400): 6.6 V8, four-speed", 0.05, 30, R(
        "street", "rear", 1633, 0.53, 0.12, 1.4, 1.5, 0.38, 14000, 0.45, 0.92, 0.92, 2400, 598, 700, 5400, -2.27, 3.55, 5000, 2200, 0.4, 0.45, 2.1, "2.20 1.64 1.28 1.00", extra_droop=0.04)),
    "Pembrey Wren GTi": ("1998 small hot hatch (follows the 106 GTi): 1.6 sixteen-valve four, five-speed", 0.05, 30, R(
        "street", "front", 950, 0.48, 0.25, 1.8, 2.0, 0.44, 16000, 0.6, 1.0, 0.98, 2300, 145, 850, 7000, -3.33, 4.29, 6700, 3500, 0.28, 0.34, 1.8, "3.42 1.81 1.28 0.98 0.77", extra_droop=-0.04)),
    "Kazehara Raijin V10": ("2011 front-engine supercar (follows the LFA): 4.8 V10 behind the front axle, six-speed paddle gearbox at the back", 0.05, 30, R(
        "performance", "rear", 1480, 0.42, 0.02, 2.2, 2.4, 0.5, 34000, 0.55, 1.1, 1.13, 4400, 480, 1000, 9000, -3.0, 4.1, 8800, 4800, 0.15, 0.31, 1.95, "3.23 2.19 1.71 1.39 1.16 0.93", extra_droop=-0.04, diff_lock=1.1, launch_rpm=4500)),
    "Kazehara Tanuki Hopper": ("1978 small 4x4 pickup (follows the BRAT): 1.6 flat four, four-speed, lever-engaged four-wheel drive", 0.05, 30, R(
        "street", "all", 1000, 0.58, 0.15, 1.4, 1.5, 0.36, 8000, 0.45, 0.88, 0.88, 1900, 110, 800, 5600, -3.67, 3.7, 5200, 2000, 0.4, 0.45, 2.1, "3.64 2.06 1.37 0.97", extra_droop=0.03)),
    "Redfield Dustwolf Pup": ("1983 compact pickup (follows the first Ranger short bed): 2.8 V6, five-speed", 0.05, 30, R(
        "street", "rear", 1200, 0.6, 0.15, 1.4, 1.5, 0.38, 10000, 0.4, 0.9, 0.88, 2200, 203, 750, 5000, -3.96, 3.45, 4600, 1800, 0.38, 0.45, 2.5, "3.96 2.08 1.39 1.00 0.84", extra_droop=0.03)),
    "Redfield Coyle 34 Sedan": ("1934 four-door V8 saloon (follows the Model 40 Fordor DeLuxe): 3.6 flathead V8, three-speed, transverse-leaf axles, drum brakes", 0.05, 33, R(
        "street", "rear", 1216, 0.6, 0.1, 1.2, 1.3, 0.3, 5000, 0.4, 0.82, 0.84, 1500, 203, 600, 3800, -3.62, 4.11, 3500, 1500, 0.5, 0.6, 2.3, "2.82 1.60 1.00", extra_droop=0.05, crumple_strength=0.65)),
    # vvslov's airport set (12-26, catalogue 320-324): weights from the handoff, engines and gearboxes of the cars
    # each one was studied from; bump and lock from check.py --fit.
    "Garland Homeward": ("1996 long minivan (studied from the Grand Caravan): 3.3 V6 across the nose, four-speed automatic", 0.05, 32, R(
        "street", "front", 1770, 0.62, 0.22, 1.35, 1.5, 0.38, 14000, 0.5, 0.94, 0.94, 2400, 275, 700, 5800, -2.21, 3.62, 5200, 2000, 0.35, 0.36, 2.75, "2.84 1.57 1.00 0.69", extra_droop=0.0)),
    "Hoshida Fernway": ("2023 minivan (studied from the Odyssey): 3.5 V6 across the nose, ten-speed automatic", 0.05, 32, R(
        "street", "front", 2090, 0.62, 0.22, 1.4, 1.55, 0.4, 17000, 0.55, 0.97, 0.97, 2800, 355, 650, 6500, -3.84, 3.58, 6000, 2200, 0.2, 0.33, 2.9, "4.70 2.99 2.15 1.80 1.52 1.28 1.00 0.85 0.69 0.64", extra_droop=-0.06)),
    "Hoshida Thimble": ("1995 three-door economy hatch (studied from the Civic hatch): 1.5 four, five-speed", 0.05, 32, R(
        "street", "front", 1045, 0.5, 0.25, 1.6, 1.75, 0.4, 14000, 0.55, 0.95, 0.94, 2100, 129, 750, 6500, -3.0, 4.06, 6000, 2600, 0.32, 0.34, 1.9, "3.25 1.90 1.25 0.91 0.75", extra_droop=-0.02)),
    "Pembrey Tuppence": ("2022 five-door city hatch (studied from the Yaris): 1.5 three, six-speed", 0.06, 32, R(
        "street", "front", 1030, 0.52, 0.25, 1.6, 1.75, 0.4, 15000, 0.55, 0.96, 0.95, 2200, 153, 750, 6500, -3.2, 4.06, 6000, 2500, 0.3, 0.32, 2.05, "3.54 2.05 1.36 1.03 0.82 0.69", extra_droop=-0.02)),
    "Garland Trailmaster Pathlight": ("the 2020 Trailmaster as the airport's follow-me car: roof sign, beacons, radios", 0.06, 32, R(
        "street", "rear", 2090, 0.72, 0.18, 1.4, 1.55, 0.42, 21000, 0.55, 0.97, 0.97, 2800, 353, 650, 6500, -4.87, 3.58, 6000, 2300, 0.22, 0.36, 3.0, "4.70 2.99 2.15 1.80 1.52 1.28 1.00 0.85 0.69 0.64", extra_droop=0.0)),
    # vvslov's "any kind" set (12-26): the figures from each research sheet (any-kind/research), gearing worked
    # back from the top speed; bump and lock from check.py --fit.
    "Pip 200": ("1957 two-seat bubble car with its front as the door (studied from the Heinkel Kabine): 200 cc single, four-speed", 0.05, 21, R(
        "street", "rear", 350, 0.45, -0.12, 1.6, 1.8, 0.4, 4000, 0.4, 0.85, 0.85, 600, 13, 900, 5800, -4.2, 5.8, 5000, 2500, 0.45, 0.33, 1.45, "3.6 2.2 1.4 1.0", extra_droop=0.0,
        engine_inertia=0.02, wheel_mass=6)),  # (and its 10 inch scooter wheels: a car's 20 kg would drag it to 60 km/h)  # (a scooter single's flywheel, as the quads': a car's would eat its 13 Nm)
    "Scuderia Volante 67": ("1967 three-litre grand prix car (studied from the Lotus 49): 3.0 V8 of 415 bhp at 9,500, five-speed", 0.04, 20, R(
        "performance", "rear", 585, 0.3, -0.05, 2.5, 2.7, 0.45, 15000, 0.55, 1.05, 1.08, 1800, 330, 1500, 10000, -3.0, 4.0, 9600, 6000, 0.12, 0.65, 0.95, "2.75 1.95 1.55 1.27 1.07", extra_droop=0.0)),
    "Volante Corse Volante 26": ("2026 grand prix car: 1.6 turbo V6 and a motor, about 750 kW in all, eight-speed, moving wings", 0.03, 18, R(
        "performance", "rear", 768, 0.28, -0.05, 3.2, 3.4, 0.5, 30000, 0.55, 1.0, 1.06, 2600, 900, 4000, 12500, -3.0, 5.2, 12000, 8000, 0.05, 1.0, 1.4, "3.0 2.4 2.0 1.7 1.45 1.25 1.08 0.95", extra_droop=0.0, downforce_area=4.0, downforce_front=0.45)),
    "Volante Corse Salt Spear": ("2024 wheel-driven land-speed streamliner (studied from Speed Demon): twin-turbo V8 of 3,155 hp, five-speed, 6 degrees of lock", 0.04, 6, R(
        "street", "rear", 2300, 0.4, 0.0, 3.0, 3.2, 0.5, 20000, 0.5, 0.9, 0.92, 3200, 2700, 2500, 8300, -3.0, 1.5, 8000, 5000, 0.2, 0.12, 0.79, "2.5 1.8 1.4 1.15 1.0", extra_droop=0.0)),
    # vvslov's RVs and campers (12-26): the real figures from each research sheet (rvs/research) and the vehicle it
    # studied; laden for a trip (water, gas, gear). Gearing as the real one's; bump and lock from check.py --fit, the
    # lock no more than the real one's turning circle allows. Centre of mass and roll bars as the Haulmate ambulance's
    # (a box on a van chassis): stiff bars, the heavy tanks and chassis low.
    "Harlan Nomad Hightop": ("1978 high-top camper van (studied from the Econoline 250 conversions): 5.8 V8, three-speed automatic", 0.05, 32, R(
        "street", "rear", 2950, 0.82, 0.1, 1.3, 1.4, 0.38, 38000, 0.5, 0.9, 0.9, 3400, 400, 650, 4400, -2.18, 3.54, 4000, 1800, 0.4, 0.5, 4.6, "2.46 1.46 1.0", extra_droop=0.0)),
    "Hollweg Fernweh 4x4": ("2025 four-wheel-drive camper van (studied from the Sprinter 4x4 Grand Canyon): 3.0 V6 diesel, nine-speed automatic", 0.05, 32, R(
        "street", "all", 3500, 0.85, 0.08, 1.4, 1.5, 0.4, 40000, 0.5, 0.92, 0.92, 4200, 440, 700, 4200, -4.93, 3.92, 3800, 1600, 0.3, 0.42, 4.8, "5.50 3.33 2.31 1.66 1.21 1.00 0.86 0.72 0.60", extra_droop=0.0)),
    "Lindau Wander": ("1963 camper van with a pop-up roof (studied from the split-screen Type 2): 1.5 flat four of 50 hp at the back, four-speed", 0.05, 26, R(
        "street", "rear", 1350, 0.7, -0.15, 1.3, 1.4, 0.35, 14000, 0.5, 0.85, 0.85, 1500, 102, 850, 4600, -3.88, 5.73, 4200, 2000, 0.6, 0.44, 3.1, "3.80 2.06 1.22 0.82", extra_droop=0.0)),
    "Lindau Wander E": ("2022 electric camper van (studied from the ID. Buzz): 150 kW motor on the back axle, one speed, battery in the floor", 0.05, 30, R(
        "street", "rear", 2650, 0.6, 0.0, 1.5, 1.6, 0.42, 26000, 0.55, 0.95, 0.95, 3200, 310, 300, 12000, -1.0, 11.5, 13000, 100, 0.0, 0.29, 3.4, "1.0", extra_droop=0.0)),
    "Minato Hako Camper": ("2016 kei van camper with a pop-up roof (studied from the NV100 Clipper): 658 cc turbo three, four-speed automatic", 0.05, 30, R(
        "street", "rear", 1250, 0.68, 0.05, 1.5, 1.6, 0.38, 22000, 0.5, 0.82, 0.82, 1500, 95, 800, 6500, -2.65, 5.125, 6000, 2500, 0.4, 0.42, 2.9, "2.731 1.526 1.000 0.696", extra_droop=0.0)),
    "Harlan Bandera Camper": ("1986 long-bed pickup with a slide-in camper (studied from the F-250 and a Lance 825): 7.5 V8, three-speed automatic", 0.05, 28, R(
        "street", "rear", 3900, 0.88, 0.0, 1.5, 1.7, 0.42, 62000, 0.55, 0.85, 0.85, 4500, 495, 600, 4500, -2.18, 4.10, 4000, 1800, 0.45, 0.6, 5.8, "2.46 1.46 1.0", extra_droop=0.0)),
    "Halloran Brightwater 74": ("1974 21-foot class A motorhome (studied from the Brave on the Dodge M-300): 318 V8, three-speed automatic, dual rear wheels", 0.05, 32, R(
        "street", "rear", 4800, 0.9, 0.1, 1.3, 1.4, 0.4, 60000, 0.55, 0.88, 0.88, 5500, 350, 650, 4200, -2.2, 4.88, 3800, 1700, 0.5, 0.7, 6.2, "2.45 1.45 1.0", extra_droop=0.0)),
    "Halloran Cresthaven 31": ("2024 31-foot class C motorhome with a slide-out (studied from the Greyhawk on the E-450): 7.3 V8, ten-speed automatic, dual rear wheels", 0.05, 32, R(
        "street", "rear", 6500, 0.95, 0.15, 1.3, 1.4, 0.42, 75000, 0.55, 0.88, 0.88, 7000, 633, 650, 5500, -4.7, 4.56, 5000, 2000, 0.3, 0.65, 7.6, "4.62 2.92 2.14 1.77 1.52 1.28 1.00 0.85 0.69 0.64", extra_droop=0.0)),
    "Redfield House Car": ("1937 streamlined house car (studied from the Hunt Housecar): 3.6 flathead V8 of 85 hp, three-speed", 0.05, 28, R(
        "street", "rear", 2300, 0.78, 0.15, 1.2, 1.3, 0.32, 22000, 0.5, 0.82, 0.82, 1800, 210, 600, 3800, -3.62, 4.11, 3400, 1500, 0.7, 0.45, 4.8, "2.82 1.60 1.0", extra_droop=0.0)),
    # vvslov's city set 3 (01-02): figures of the class each one studied (the handoff's research sheets); lock
    # as the file gives it, bump from check.py --fit.
    "Hoshida Almanac": ("1998 mid-size saloon (studied from the Accord): 2.3 four, four-speed automatic", 0.067, 30, R(
        "street", "front", 1360, 0.52, 0.25, 1.45, 1.6, 0.38, 15000, 0.55, 0.95, 0.95, 2200, 206, 750, 6000, -2.4, 4.36, 5600, 2200, 0.35, 0.33, 2.1, "2.72 1.54 1.0 0.69", extra_droop=-0.02)),
    "Garland Bivouac": ("2012 compact crossover (studied from the Escape): 2.5 four, six-speed automatic", 0.068, 25, R(
        "street", "front", 1560, 0.6, 0.24, 1.45, 1.6, 0.4, 17000, 0.55, 0.95, 0.95, 2400, 234, 700, 6500, -2.9, 3.51, 6000, 2300, 0.3, 0.37, 2.6, "4.58 2.96 1.91 1.45 1.0 0.75", extra_droop=-0.02)),
    "Voltaic Detour": ("2022 electric crossover (the Tucson's size): two motors, 235 kW, one speed, battery in the floor", 0.060, 30, R(
        "street", "all", 1980, 0.55, 0.05, 1.5, 1.65, 0.42, 22000, 0.55, 0.97, 0.97, 2800, 605, 300, 14000, -1.0, 9.0, 15000, 100, 0.0, 0.3, 2.6, "1.0", extra_droop=-0.02)),
    "Hoshida Foothill": ("2021 compact crossover (studied from the RAV4): 2.5 four, eight-speed automatic", 0.070, 28, R(
        "street", "front", 1560, 0.6, 0.24, 1.45, 1.6, 0.4, 17000, 0.55, 0.96, 0.96, 2400, 250, 700, 6600, -4.0, 2.8, 6100, 2300, 0.25, 0.33, 2.6, "5.519 3.184 2.05 1.492 1.235 1.0 0.801 0.673", extra_droop=-0.02)),
    "Garland Jackdaw": ("2018 long small cargo van (studied from the Transit Connect): 2.0 four, eight-speed automatic", 0.055, 29, R(
        "street", "front", 1620, 0.62, 0.2, 1.45, 1.6, 0.4, 15000, 0.5, 0.94, 0.94, 2400, 200, 700, 6500, -4.0, 3.2, 6000, 2200, 0.3, 0.35, 3.0, "5.519 3.184 2.05 1.492 1.235 1.0 0.801 0.673", extra_droop=-0.02)),
    "Garland Midland": ("2009 mid-size saloon (studied from the Camry): 2.5 four, six-speed automatic", 0.072, 30, R(
        "street", "front", 1500, 0.53, 0.26, 1.45, 1.6, 0.38, 16000, 0.55, 0.95, 0.95, 2300, 230, 700, 6200, -3.0, 3.82, 5800, 2200, 0.3, 0.29, 2.2, "3.30 1.90 1.42 1.0 0.71 0.61", extra_droop=-0.02)),
    "Halden Parley": ("2016 mid-size saloon (studied from the Altima): 2.5 four, CVT", 0.072, 30, R(
        "street", "front", 1470, 0.53, 0.26, 1.45, 1.6, 0.38, 16000, 0.55, 0.95, 0.95, 2300, 244, 700, 6500, -3.0, 3.6, 6000, 2200, 0.2, 0.29, 2.2, "2.6 1.7 1.2 0.9 0.7 0.55", extra_droop=-0.02)),
    "Sorano Quaver": ("2018 minivan (studied from the Odyssey): 3.5 V6 across the nose, ten-speed automatic", 0.060, 29, R(
        "street", "front", 2050, 0.62, 0.22, 1.4, 1.55, 0.4, 17000, 0.55, 0.97, 0.97, 2800, 355, 650, 6500, -3.84, 3.58, 6000, 2200, 0.2, 0.33, 2.9, "4.70 2.99 2.15 1.80 1.52 1.28 1.00 0.85 0.69 0.64", extra_droop=-0.06)),
    "Sorano Refrain": ("2024 mid-size saloon (studied from the Accord): 1.5 turbo four, CVT", 0.062, 29, R(
        "street", "front", 1580, 0.53, 0.26, 1.45, 1.6, 0.38, 16000, 0.55, 0.96, 0.96, 2400, 260, 700, 6500, -3.0, 3.6, 6000, 2200, 0.2, 0.28, 2.2, "2.6 1.7 1.2 0.9 0.7 0.55", extra_droop=-0.02)),
    "Halden Roundtrip": ("2009 minivan (studied from the Sienna): 3.5 V6, six-speed automatic", 0.055, 28, R(
        "street", "front", 1960, 0.62, 0.22, 1.4, 1.55, 0.4, 17000, 0.55, 0.96, 0.96, 2700, 336, 650, 6400, -3.0, 3.08, 5900, 2200, 0.3, 0.31, 2.9, "3.30 1.90 1.42 1.0 0.71 0.61", extra_droop=-0.03)),
    "Sorano Skipjack": ("2015 subcompact crossover (studied from the HR-V): 1.8 four, CVT", 0.068, 28, R(
        "street", "front", 1330, 0.58, 0.25, 1.5, 1.65, 0.4, 15000, 0.55, 0.95, 0.95, 2200, 172, 700, 6500, -3.0, 4.0, 6000, 2200, 0.2, 0.34, 2.4, "2.6 1.7 1.2 0.9 0.7 0.55", extra_droop=-0.02)),
}


def sag(hz):
    return 9.81 / ((2 * math.pi * hz) ** 2)


def section(name, bump, lock, v):
    # Travel = bump + the softer end's sag, so both axles keep their full bump travel at rest (with the stiffer
    # end's sag, the softer one sat that much nearer its stop: a pickup's front had 2 cm left).
    travel = bump + sag(min(v["front_spring_hz"], v["rear_spring_hz"]))
    order = ["tyre", "drive", "mass", "center_of_mass_height", "center_of_mass_forward"]
    out = ["[car %s]" % name] + ["%s = %s" % (k, v[k]) for k in order]
    out.append("suspension_travel = %.3f" % travel)
    for k in ("front_spring_hz", "rear_spring_hz", "damping", "anti_roll", "rear_anti_roll_share"):
        out.append("%s = %s" % (k, v[k]))
    out.append("max_steer_degrees = %s" % lock)
    for k in ("front_grip", "rear_grip", "brake_torque", "handbrake_torque", "engine_torque", "idle_rpm", "redline_rpm",
              "reverse_ratio", "final_drive", "shift_up_rpm", "shift_down_rpm", "shift_time", "drag_coefficient", "frontal_area"):
        out.append("%s = %s" % (k, v[k]))
    # How far each car's wheels hang past the spring's free length on the damper (VehicleSettings::extraDroop):
    # up to 5 cm, as much as its arches leave room for; negative = a droop strap short of it (check.py --fit-droop).
    out.append("extra_droop = %s" % v.get("extra_droop", 0.0))
    # Optional keys (only the cars that have them): downforce, locking differential, launch control, a small flywheel.
    for k in ("downforce_area", "downforce_front", "diff_lock", "launch_rpm", "lift_front", "lift_rear", "lift_kmh", "engine_inertia", "wheel_mass"):
        if k in v:
            out.append("%s = %s" % (k, v[k]))
    out += ["crumple_strength = %s" % v.get("crumple_strength", 1), "cabin_strength = 1", "gears = " + v["gears"]]
    return "\n".join(out) + "\n"


def write(path, only=None):
    text = open(path).read()
    for name, (_, bump, lock, v) in CARS.items():
        if only and name not in only:
            continue
        new = section(name, bump, lock, v)
        pat = re.compile(r"^\[car %s\]\n(?:(?!\[).*\n?)*" % re.escape(name), re.M)
        if pat.search(text):
            text = pat.sub(lambda m: new + "\n", text, count=1)
        else:
            text = text.rstrip("\n") + "\n\n" + new
    open(path, "w").write(text)


def table(path, results=None):
    rows = ["| Car | Follows | Mass kg | Drive | Torque Nm | Springs Hz f/r | Damping | Travel mm | Lock deg | Tyre |",
            "|---|---|---|---|---|---|---|---|---|---|"]
    for name, (what, bump, lock, v) in CARS.items():
        travel = bump + sag(min(v["front_spring_hz"], v["rear_spring_hz"]))
        rows.append("| %s | %s | %d | %s | %d | %.2f / %.2f | %.2f | %d (bump %d) | %d | %s |" % (
            name, what, v["mass"], v["drive"], v["engine_torque"], v["front_spring_hz"], v["rear_spring_hz"], v["damping"],
            round(travel * 1000), round(bump * 1000), lock, v["tyre"]))
    open(path, "w").write("\n".join(rows) + "\n" + (results or ""))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--write", action="store_true")
    ap.add_argument("--table")
    ap.add_argument("--cars", nargs="*", help="only these sections (the cars whose packs are in)")
    a = ap.parse_args()
    if a.write:
        write(FILE, a.cars)
    if a.table:
        table(a.table)
