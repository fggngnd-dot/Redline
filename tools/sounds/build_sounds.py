#!/usr/bin/env python3
"""Cuts Redline's recorded sounds (assets/sounds/*.flac) out of real recordings.

Redline's rule: every sound is a real-life recording (voices may be TTS). No
synthesiser, no generated tones. Each sound below names the Freesound
recordings it is cut from (CC0 or CC-BY only, never NC) and where to cut.

    FREESOUND_API_KEY=... python3 tools/sounds/build_sounds.py [--cache DIR]

It downloads each recording's high-quality preview (an OAuth login would be
needed for the original files), cuts, fades, levels and loops them with numpy
and ffmpeg, writes assets/sounds/**.flac plus the engine tables, and rewrites
assets/sounds/CREDITS.md. The game never runs this: the results are committed.
Needs: python3, numpy, ffmpeg.
"""
import argparse, json, os, subprocess, sys, time, urllib.parse, urllib.request
import numpy as np

SR = 48000
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'assets', 'sounds')
UA = {'User-Agent': 'curl/8.5.0'}


class T:
    """One take: a Freesound recording, cut from `a` to `b` seconds (None = auto)."""
    def __init__(self, fs, a=None, b=None, db=0.0, rate=1.0):
        self.fs, self.a, self.b, self.db, self.rate = fs, a, b, db, rate


# ---- What each sound is made of -------------------------------------------------
# kind: shot (gunshot: keep the whole tail), hit (one-shot), loop (seamless loop),
#       music (stereo loop), amb (stereo loop, quieter), pass (a long one-shot
#       that fades in and out: a train going by), steps (the take is a run of
#       footsteps: each step is found and cut out, see slice_steps), conv (a real
#       impulse response recorded in a space: a close pistol shot is played
#       through it and only the reflections kept, the tail a shot has there),
#       thunder (a crack or roll: kept whole, faded out slowly),
#       calls (an animal recording: its loudest calls are found and cut out,
#       see find_calls; up to 3 per take),
#       ir (a real impulse response for the live reverb, audio A2: a balloon
#       pop, clap or sweep recorded in a space; the direct sound is taken out,
#       the reflections and tail kept, stereo, max 3 s; the game levels the energy)
SOUNDS = [
    # The driver's switches (vehicles/VehicleControls.h, vehicle controls VC1). The flasher relay ticking
    # and tocking under a real dash (hazards on, 88 a minute), the hazard button, a central lock,
    # a key fob's chirp, power windows (motor and end stop), a trunk's latch and slam (from inside),
    # a hood, the key, a starter cranking (a VW Beetle and a Volvo 245), an engine catching, one
    # failing to (the Volvo's starter clacking), an engine switched off.
    ('vehicle/relay_on', 'hit', [T(315731, 1.67, 1.88), T(315731, 2.36, 2.56), T(315731, 3.04, 3.24), T(315731, 3.72, 3.92)]),
    ('vehicle/relay_off', 'hit', [T(315731, 2.03, 2.22), T(315731, 2.70, 2.90), T(315731, 3.38, 3.58), T(315731, 4.06, 4.26)]),
    ('vehicle/switch', 'hit', [T(879619, 0.17, 0.42), T(879619, 1.36, 1.56), T(879619, 2.49, 2.75), T(879619, 3.73, 3.96)]),
    ('vehicle/hazard_button', 'hit', [T(315731, 0.60, 1.00)]),
    ('vehicle/lock', 'hit', [T(609175, 0.04, 0.36)]),
    ('vehicle/unlock', 'hit', [T(479883, 0.24, 0.80)]),
    ('vehicle/fob_chirp', 'hit', [T(151359, 9.06, 9.50), T(151359, 11.27, 11.70)]),
    ('vehicle/window_motor', 'loop', [T(818301, 1.05, 2.60), T(818301, 6.05, 7.90)]),
    ('vehicle/window_stop', 'hit', [T(818301, 2.93, 3.32), T(818301, 8.27, 8.78), T(31460, 3.60, 4.08)]),
    ('vehicle/trunk_open', 'hit', [T(397685, 0.55, 1.45), T(397685, 5.40, 6.35), T(397685, 10.74, 11.62)]),
    ('vehicle/trunk_close', 'hit', [T(397685, 3.70, 4.55), T(397685, 9.10, 9.95), T(397685, 13.72, 14.55)]),
    ('vehicle/hood_open', 'hit', [T(643124, 0.0, 0.9)]),
    ('vehicle/hood_close', 'hit', [T(643124, 2.90, 3.95)]),
    ('vehicle/key', 'hit', [T(629313, 0.80, 1.20), T(629313, 1.95, 2.35)]),
    ('vehicle/crank', 'loop', [T(579213, 0.28, 1.50), T(322974, 25.48, 27.30)]),
    ('vehicle/catch', 'hit', [T(629313, 6.20, 8.70)]),
    ('vehicle/crank_fail', 'hit', [T(322974, 17.62, 19.05)]),
    ('vehicle/engine_off', 'hit', [T(384412, 0.0, 1.45)]),
    # Guns, close (the player's and nearby shooters')
    ('guns/pistol', 'shot', [T(427592, 0.08), T(828786, 0.0)]),
    ('guns/smg', 'shot', [T(427598, 0.0), T(828786, 0.0, db=-1, rate=1.06)]),
    ('guns/rifle', 'shot', [T(427596, 0.04), T(378204, 0.0), T(702225, 0.0, 1.55)]),
    ('guns/shotgun', 'shot', [T(427595, 0.03), T(159710, 0.04, 1.18)]),
    # Far-off gunfire (heard across the city)
    # Explosives (destruction D8): an RPG firing (three real launches), a grenade's pin and spoon, a
    # grenade landing on cement, a radio detonator's button, a charge slapped onto a wall.
    ('guns/rocket_launch', 'shot', [T(249298, 0.0, 3.8), T(249298, 3.85, 7.75), T(249298, 7.75, 11.3)]),
    ('guns/pin_pull', 'hit', [T(93837, 0.35, 1.2)]),
    ('guns/spoon', 'hit', [T(93837, 1.35, 2.0)]),
    ('guns/grenade_bounce', 'hit', [T(93839, 0.5, 1.0), T(93839, 1.0, 1.3), T(93839, 3.0, 3.6), T(93839, 4.65, 5.1), T(93839, 8.3, 8.7)]),
    ('guns/detonator', 'hit', [T(615059), T(841491)]),
    ('guns/sticky_slap', 'hit', [T(696020, 0.2, 1.2), T(696020, 2.5, 3.4), T(696020, 5.45, 6.2), T(696020, 9.0, 9.7)]),
    # Windows blown in by a blast, and the glass coming down after.
    ('city/glass_break', 'hit', [T(613879), T(221528), T(444134), T(452667, 0.2, 1.6), T(452666, 0.1, 1.3), T(452666, 7.7, 9.0)]),
    ('city/glass_shards', 'hit', [T(883996), T(336425, 1.0, 3.7)]),
    # Street furniture snapped off its base by a car (destruction/PropKnocks): the post, then the box hitting the road.
    ('city/prop_knock', 'hit', [T(336000), T(57918), T(321482, 0.1, 1.5)]),
    ('city/prop_clatter', 'hit', [T(178202, 0.0, 1.3), T(178202, 1.25, 2.4), T(178202, 2.3, 5.0)]),
    # A hydrant sheared off its breakaway flange: the main pouring out under pressure, steady.
    ('city/hydrant_gush', 'loop', [T(637125, 9.0, 37.0)]),
    ('guns/distant', 'shot', [T(435407, 0.0, 3.0), T(435407, 5.5, 7.6), T(435407, 7.65, 10.6), T(417345, 0.2, 4.7)]),
    # Handling
    ('guns/dry_click', 'hit', [T(674568), T(467183)]),
    ('guns/mag_out', 'hit', [T(854460, 0.24, 0.56), T(854460, 3.48, 3.76)]),
    ('guns/mag_in', 'hit', [T(854460, 1.70, 2.22), T(854460, 4.35, 4.98)]),
    ('guns/slide_rack', 'hit', [T(442560, 0.88, 1.50), T(674744, 0.06, 0.58), T(674744, 1.84, 2.32), T(674744, 3.84, 4.36)]),
    ('guns/pump', 'hit', [T(159710, 1.20, 1.80), T(387190, 1.40, 1.88), T(387190, 2.82, 3.42)]),
    ('guns/shell_in', 'hit', [T(500293, 0.0, 0.40), T(500293, 0.55, 0.86), T(108793, 0.08, 0.34)]),
    ('guns/holster', 'hit', [T(388819, 0.04, 0.50), T(688765, 0.0, 0.45)]),
    # What bullets hit
    ('guns/ricochet', 'hit', [T(148840, 0.0, 0.40), T(148840, 0.42, 0.82), T(148840, 0.84, 1.30), T(148840, 1.35, 1.78)]),
    ('guns/impact_hard', 'hit', [T(25844, 0.05, 0.40), T(25844, 1.51, 1.90), T(25844, 3.00, 3.36), T(25844, 4.43, 4.80), T(25844, 5.87, 6.24)]),
    ('guns/impact_metal', 'hit', [T(351371), T(399550, 0.0, 0.95)]),
    ('guns/impact_glass', 'hit', [T(587928, 0.05, 1.28)]),
    ('guns/tyre_pop', 'hit', [T(523065, 0.0, 2.0)]),
    ('guns/impact_flesh', 'hit', [T(423301, 1.40, 1.70), T(423301, 1.75, 2.05), T(423301, 2.10, 2.47)]),
    ('guns/casing', 'hit', [T(210102, 0.05, 0.45), T(210102, 2.52, 2.95), T(210102, 4.29, 4.85), T(210102, 5.74, 6.40), T(210102, 7.60, 8.10)]),
    ('guns/shell_casing', 'hit', [T(620929, 0.05, 0.95)]),
    # Fights
    ('fight/whoosh', 'hit', [T(60013), T(60009)]),
    ('fight/big_whoosh', 'hit', [T(216675, 0.0, 0.49)]),
    ('fight/punch', 'hit', [T(460509, 0.36, 0.80), T(460509, 1.66, 2.10), T(503277, 0.30, 0.80), T(503277, 1.88, 2.40), T(503277, 3.40, 3.95)]),
    ('fight/bat_hit', 'hit', [T(257929, 0.28, 1.20)]),
    ('fight/knife', 'hit', [T(179222, 0.12, 0.80)]),
    # Cars
    ('cars/crash_heavy', 'hit', [T(237375, 0.0, 3.4)]),
    ('cars/crash_glass', 'hit', [T(592388, 0.0, 2.2)]),
    ('cars/crash_light', 'hit', [T(329516, 0.12, 1.70), T(321482, 0.08, 1.30)]),
    ('cars/tyre_squeal', 'loop', [T(71739, 5.0, 8.0)]),
    # A bare rim grinding on the road once the tyre has shredded away (vehicle V1): a car body sliding on concrete
    ('cars/rim_scrape', 'loop', [T(675481, 3.0, 11.0)]),
    ('cars/road', 'loop', [T(591079, 30.0, 38.0)]),
    ('cars/horn_hold', 'loop', [T(217138, 0.40, 1.20)]),
    ('cars/horn_start', 'hit', [T(217138, 0.02, 0.42)]),
    # A steam traction engine's chime whistle at a steam rally (jwm-art, CC BY 3.0): the Hartland Traction 8's
    # horn (CarDesign::whistle). Its pitch settles, then holds on its 562 Hz note.
    ('cars/whistle_hold', 'loop', [T(123997, 9.1, 10.4)]),
    ('cars/whistle_start', 'hit', [T(123997, 7.95, 9.1)]),
    ('cars/honk', 'hit', [T(719428, 0.98, 1.30), T(719428, 1.98, 2.48), T(217138, 0.02, 1.50), T(553150, 0.0, 4.4), T(553149, 0.0, 3.0)]),
    ('cars/siren_police', 'loop', [T(159753, 1.0, 13.0)]),
    ('cars/helicopter', 'loop', [T(181071, 1.0, 21.0)]),  # a real police helicopter, hovering
    ('cars/siren_ambulance', 'loop', [T(445344, 14.0, 26.0)]),
    ('cars/siren_fire', 'loop', [T(619087, 13.0, 21.0)]),
    # Front end
    ('ui/move', 'hit', [T(278204, 0.0, 0.14)]),
    ('ui/confirm', 'hit', [T(278205, 0.0, 0.16)]),
    ('ui/back', 'hit', [T(448394, 0.38, 0.84)]),
    ('ui/slider', 'hit', [T(516486, 0.47, 0.60)]),
    ('ui/error', 'hit', [T(25844, 0.05, 0.40, db=-6, rate=0.8)]),
    ('ui/sting_hit', 'hit', [T(329515, 0.0, 2.6)]),
    ('ui/sting_rev', 'hit', [T(162525, 0.0, 8.2)]),
    # Teo's phone (game/src/phone): ringtones are real bells, a music box and a
    # struck wine glass, one ring cycle each (the game repeats them while it rings)
    ('phone/ring_bell', 'hit', [T(456433, 7.05, 12.9)]),      # Western Electric 500, 1950s brass bells
    ('phone/ring_w48', 'hit', [T(332073, 0.0, 5.1)]),         # German W48 desk phone
    ('phone/ring_double', 'hit', [T(38229, 0.25, 3.85)]),     # British 1965 double ring
    ('phone/ring_musicbox', 'hit', [T(195355, 14.6, 20.6)]),  # a small wind-up music box
    ('phone/ring_glass', 'hit', [T(193823, 7.25, 10.4)]),     # a struck wine glass
    ('phone/vibrate', 'hit', [T(529979, 0.0, 1.0)]),           # silent mode: the phone buzzing
    ('phone/notify_glass', 'hit', [T(262958)]),
    ('phone/notify_bell', 'hit', [T(515643)]),
    ('phone/notify_ding', 'hit', [T(127149, 0.0, 1.0)]),
    ('phone/tap', 'hit', [T(704862, 0.55, 0.75), T(704862, 1.05, 1.25), T(704862, 1.75, 1.95), T(704862, 2.25, 2.45)]),
    ('phone/pocket', 'hit', [T(476804, 4.4, 5.7), T(476804, 9.9, 10.8)]),  # out of / into the pocket
    ('phone/lock', 'hit', [T(457458)]),                        # the side button
    ('phone/shutter', 'hit', [T(61059)]),                      # a real camera's shutter
    # music/menu_theme is no longer built here: it is a 64 s loop of tools/music/songs/southside/corner_store
    # (bars 5-28 of the render, 10.667 s to 74.667 s at 90 bpm, -4 dB; see assets/sounds/CREDITS.md).
    # Police radio
    ('radio/key_up', 'hit', [T(522164, 0.0, 0.30)]),
    ('radio/squelch_tail', 'hit', [T(760245), T(47646), T(524205, 0.0, 0.40)]),
    ('radio/static', 'amb', [T(23503, 4.0, 16.0)]),
    # Footsteps (one recording per surface and pace, cut into single steps)
    ('steps/concrete_walk', 'steps', [T(565711, 2.0, 40.0)]),
    ('steps/concrete_run', 'steps', [T(565708, 1.0, 30.0)]),
    ('steps/wood_walk', 'steps', [T(565716, 2.0, 40.0)]),
    ('steps/wood_run', 'steps', [T(565713, 1.0, 21.0)]),
    ('steps/gravel_walk', 'steps', [T(565720, 1.0, 50.0)]),
    ('steps/gravel_run', 'steps', [T(565706, 1.0, 40.0)]),
    ('steps/grass_walk', 'steps', [T(389625, 0.3, 19.0)]),
    ('steps/grass_run', 'steps', [T(575317, 24.0, 35.0)]),
    ('steps/sand_walk', 'steps', [T(383490, 0.0, 70.0)]),
    # The El overhead
    ('amb/el_train', 'pass', [T(413387, 3.0, 47.0)]),
    # Ambience beds
    ('amb/city_day', 'amb', [T(214319, 360.0, 391.0)]),
    ('amb/city_night', 'amb', [T(237329, 1.0, 24.0)]),
    ('amb/night', 'amb', [T(333221, 168.0, 194.0)]),
    ('amb/park', 'amb', [T(345852, 10.0, 41.0)]),
    ('amb/woods', 'amb', [T(816601, 1.0, 32.0)]),
    ('amb/wind', 'amb', [T(165526, 150.0, 176.0)]),
    ('amb/lake', 'amb', [T(326097, 34.0, 60.0)]),
    # Weather (weather overhaul W4): rain by how hard it falls, where you hear it from,
    # storm wind, and thunder (field recordings of real storms: Stratford, Uspallata,
    # the Gran Sabana)
    ('weather/rain_light', 'amb', [T(149240, 40.0, 75.0)]),
    ('weather/rain_heavy', 'amb', [T(171981, 25.0, 60.0)]),
    ('weather/rain_leaves', 'amb', [T(671244, 1.0, 31.0)]),
    ('weather/rain_roof', 'amb', [T(592996, 2.0, 34.0)]),
    ('weather/rain_window', 'amb', [T(158689, 10.0, 42.0)]),
    ('weather/wind_storm', 'amb', [T(656680, 60.0, 100.0)]),
    # Storm damage (SD1): a trunk splitting as the wind takes it, and the tree crashing down
    # (real felled and fallen trees in Oregon forests and on a farm).
    ('weather/tree_crack', 'hit', [T(867699, 0.0, 1.45), T(867720, 0.7, 2.1), T(869103, 2.3, 4.1)]),
    ('weather/tree_fall', 'hit', [T(494071, 0.2, 6.5), T(867699, 2.8, 5.0), T(867720, 3.1, 6.0), T(869103, 6.6, 9.5),
                                  T(139952, 0.0, 4.5)]),
    # Tornadoes (storm damage SD2): Illinois outdoor warning sirens (a monthly test in Streamwood, an American
    # Signal siren turning), a city full of them going off in a real warning (Tulsa), one winding down
    # (Atlanta), a phone's real emergency alert tone, a real small tornado rushing past (South Africa,
    # just before the hail) and a freight train's rumble (the roar survivors describe, heard up close).
    ('weather/siren_near', 'loop', [T(121532, 128.0, 168.0)]),
    ('weather/siren_far', 'loop', [T(825481, 40.0, 80.0)]),
    ('weather/siren_winddown', 'hit', [T(118754, 0.0, 30.0)]),
    ('weather/phone_alert', 'hit', [T(490001, 0.0, 5.1)]),
    ('weather/tornado_rush', 'loop', [T(331129, 1121.5, 1135.5)]),
    ('weather/tornado_roar', 'loop', [T(830061, 6.0, 40.0)]),
    ('weather/hail_car', 'loop', [T(594271, 6.0, 42.0)]),      # hail on a car's roof and windscreen (wipers going)
    ('weather/hail_ground', 'loop', [T(851610, 38.0, 68.0)]),  # a hailstorm outside: stones on roofs, cars, the street
    ('weather/hail_window', 'loop', [T(516087, 8.0, 34.0)]),   # rain and hail against a window (heard indoors)
    # Flash floods (storm damage SD4): a flooded street pouring into a storm drain (Roland R-05 on the
    # sidewalk), a river in flood after a cloudburst, rain water running down a gutter (LA), water
    # surging out under a manhole cover, and a car driving through a burst water main (London).
    ('weather/flood_street', 'loop', [T(258187, 60.0, 100.0)]),
    ('weather/flood_torrent', 'loop', [T(436576, 0.3, 9.7)]),
    ('weather/flood_gutter', 'loop', [T(467181, 2.0, 40.0)]),
    ('weather/manhole_surge', 'loop', [T(583301, 5.0, 45.0)]),
    ('weather/flood_car_splash', 'hit', [T(381698, 2.8, 8.0)]),
    ('weather/thunder_near', 'thunder', [T(572432, 1.5, 15.0), T(572432, 92.5, 110.0), T(796529, 33.5, 47.0),
                                         T(796529, 47.5, 60.0), T(376828, 89.5, 104.0), T(376828, 103.5, 118.0)]),
    ('weather/thunder_far', 'thunder', [T(572432, 69.5, 84.0), T(572432, 116.5, 130.0), T(572432, 167.5, 182.0),
                                        T(376828, 3.0, 19.0), T(796529, 12.5, 30.0), T(796529, 110.5, 125.0)]),
    # Boats and water (water milestone 6): engines recorded on real boats (a river boat's
    # outboard heard from the bank, one aboard at full chat, a fishing boat ticking over,
    # a marine diesel, a jet ski), the water against the hull, splashes, a swimmer,
    # a lake heard from under the surface
    # Bicycles (fleet F1): the freewheel ticking while coasting (a wheel spun up and left to run), the chain and
    # hub under pedalling (an old MTB upside down, cranked by hand), tyres and wind on a fast ride, a skid on
    # concrete, bells, the kickstand going down and coming up, and a bike going down on the road.
    ('bikes/freewheel', 'loop', [T(274481, 0.0, 2.0)]),
    ('bikes/chain', 'loop', [T(380288, 8.0, 24.0)]),
    ('bikes/roll', 'loop', [T(160158, 36.0, 48.0)]),
    ('bikes/skid', 'hit', [T(185346, 0.0, 1.18)]),
    ('bikes/bell', 'hit', [T(383602, 0.0, 2.9), T(328824, 0.3, 3.28), T(546371, 0.08, 2.35)]),
    ('bikes/kickstand', 'hit', [T(78978, 0.75, 2.0)]),
    ('bikes/kickstand_up', 'hit', [T(78978, 4.3, 5.6)]),
    ('bikes/crash', 'hit', [T(534161), T(534157), T(534156), T(78483, 0.1, 3.8)]),
    # Fleet F2: e-scooters and e-bikes.
    ('bikes/ebike_motor', 'loop', [T(523601, 27.0, 32.0)]),
    ('scooters/motor', 'loop', [T(697379, 3.0, 6.0)]),
    # Motorbikes (fleet F3): the starter catching (Suzuki Bandit 1250), an engine dying as the key goes off, a
    # horn (Jawa and Simson klaxons), exhaust pops on the overrun (a big single passing).
    ('motos/start', 'hit', [T(211667, 0.9, 2.7)]),
    ('motos/stop', 'hit', [T(475815, 0.0, 2.4), T(475817, 0.0, 2.4)]),
    ('motos/horn', 'hit', [T(378336, 0.85, 1.75), T(378336, 2.55, 3.4), T(378351, 0.4, 1.2), T(378351, 2.45, 3.3)]),
    ('motos/backfire', 'hit', [T(705363, 10.56, 10.76), T(705363, 10.85, 11.12), T(705363, 11.88, 12.08)]),
    ('scooters/kick', 'hit', [T(461043, 0.0, 0.6)]),
    ('scooters/unlock', 'hit', [T(462934, 0.0, 2.6)]),
    ('boats/outboard', 'loop', [T(690161, 60.0, 100.0)]),
    ('boats/outboard_onboard', 'loop', [T(637744, 10.0, 50.0)]),
    ('boats/idle', 'loop', [T(451396, 3.0, 33.0)]),
    ('boats/diesel', 'loop', [T(264864, 2.0, 32.0)]),
    ('boats/jetski', 'loop', [T(212441, 4.6, 8.6)]),
    ('boats/hull_slap', 'amb', [T(637206, 4.0, 36.0)]),
    ('boats/bow_rush', 'amb', [T(852108, 3.0, 45.0)]),
    ('water/splash_big', 'hit', [T(434978, 0.0, 3.5), T(280220, 0.25, 2.2)]),
    ('water/splash_small', 'hit', [T(280219, 0.0, 1.6), T(9508, 0.0, 2.0)]),
    ('water/sink_gulp', 'hit', [T(173439, 0.0, 5.6)]),
    ('water/swim', 'amb', [T(438845, 2.0, 40.0)]),
    ('water/underwater', 'amb', [T(197751, 14.0, 56.0)]),
    ('water/bubbles', 'amb', [T(16740, 0.0, 12.0)]),
    # How a gunshot rings in each kind of space: reflections from real impulse
    # responses (a clap between five-storey blocks, a clap in an alley, a
    # balloon in a big room, one in a concrete stairwell)
    ('guns/tail_street', 'conv', [T(816877, 0.0, 3.4)]),
    ('guns/tail_alley', 'conv', [T(579190, 0.0, 2.5)]),
    ('guns/tail_room', 'conv', [T(164887, 0.0, 1.4)]),
    ('guns/tail_stairwell', 'conv', [T(128089, 0.0, 6.0)]),
    # The live reverb's spaces (audio A2, acoustics/SceneAcoustics): real recorded impulse responses,
    # blended by what the listener's probe rays find around them.
    ('reverb/street', 'ir', [T(816877, 0.0, 3.4)]),     # between 5-storey blocks of flats
    ('reverb/alley', 'ir', [T(579190, 0.0, 2.5)]),      # a narrow alley
    ('reverb/room', 'ir', [T(164887, 0.0, 1.4)]),       # a large room
    ('reverb/stairwell', 'ir', [T(128089, 0.0, 6.0)]),  # a concrete stairwell
    ('reverb/underpass', 'ir', [T(730531, 0.0, 3.5)]),  # concrete walls under a rail bridge (sweep)
    ('reverb/tunnel', 'ir', [T(846029, 0.0, 7.5)]),     # a 300 m steel tunnel (balloon)
    ('reverb/garage', 'ir', [T(843277, 0.0, 4.5)]),     # one of Finland's biggest parking halls (balloon)
    ('reverb/hall', 'ir', [T(816203, 0.0, 4.4)]),       # a stone church, the middle of the nave (balloon)
    ('reverb/woods', 'ir', [T(779204, 0.0, 3.5)]),      # in a forest, 10 m
    ('reverb/car', 'ir', [T(555786, 0.0, 1.1)]),        # inside a parked estate car
    # Audio A3, the sound gaps. Wet roads: the hiss of tyres through standing water, from
    # inside a car on a wet highway (a 2006 Prius, light traffic) and cars going by on wet roads
    ('cars/road_wet', 'loop', [T(795866, 40.0, 56.0)]),
    ('cars/wet_pass', 'pass', [T(114175, 11.0, 22.0), T(114175, 23.0, 34.0), T(114175, 37.0, 48.0),
                               T(114175, 136.0, 148.0), T(462862, 0.0, 5.7)]),
    # A flat tyre flapping round on its rim (vehicle V1 asked for it; the file was missing):
    # the game plays it faster or slower with the wheel's turning
    ('cars/tyre_flap', 'loop', [T(514586, 5.5, 9.1)]),  # one thump a turn, ~6.7 a second (~13 m/s)
    # Roller shutters and garage doors (DoorSpec::Style::Overhead): an automatic roller
    # door's motor starting, running and stopping
    ('doors/roller_start', 'hit', [T(202666, 1.15, 2.9)]),
    ('doors/roller_run', 'loop', [T(202666, 3.0, 11.0)]),
    ('doors/roller_stop', 'hit', [T(202666, 11.15, 13.0)]),
    # The bank vault (DoorSpec::Style::Vault): the time lock giving, a heavy door swinging
    ('doors/vault_lock', 'hit', [T(678252, 0.4, 2.4), T(678254, 0.0, 2.0)]),
    ('doors/vault_swing', 'hit', [T(637583, 0.2, 6.2)]),
    # Tills: the scanner's beep, the drawer springing open with the receipt printing
    ('shop/scan', 'hit', [T(144418, 0.0, 0.3)]),
    ('shop/till_open', 'hit', [T(202531, 0.7, 2.3)]),
    ('shop/receipt', 'hit', [T(345054, 0.0, 2.6)]),
    # A robbery: the drill on the vault's time lock, a 240 V under-dome alarm bell
    ('shop/vault_drill', 'loop', [T(501176, 7.0, 19.0)]),
    ('shop/alarm_bell', 'loop', [T(323239, 0.5, 6.5)]),
    # Animals that had no voice yet
    ('animals/groundhog', 'calls', [T(754589), T(754588)]),   # a "whistle pig" whistling
    ('animals/porcupine', 'calls', [T(675452)]),              # puffing, grunting, rattling its quills
    ('animals/rhino', 'calls', [T(792852)]),                  # white rhinos fighting at a waterhole
    ('birds/heron', 'calls', [T(645157)]),                    # grey heron at night on a lake
    ('birds/ostrich', 'hit', [T(867550), T(846529)]),       # a male ostrich's snort and boom
    # Explosions (real ones: land mines, a railway cutting, black powder) and fire
    ('fire/explosion', 'shot', [T(165808, 2.0, 12.0), T(73005, 0.08, 3.8), T(35643, 0.0, 5.6)]),
    ('fire/explosion_far', 'shot', [T(82682, 3.7, 6.8), T(82682, 6.85, 12.2)]),
    ('fire/car_fire', 'loop', [T(563765, 1.0, 17.0)]),
    ('fire/large_fire', 'loop', [T(483318, 3.0, 33.0)]),
    # Building fires (destruction M2): a smoke alarm's T3 beeps heard through
    # the walls from next door (one cycle), and windows failing in the heat.
    ('fire/smoke_alarm', 'loop', [T(369847, 4.3, 8.7)]),
    ('fire/window_out', 'hit', [T(613311, 0.0, 2.2), T(378568, 0.25, 2.2)]),
    # Gas stations (fuel/): a propane relief valve blowing off (a real boiler safety
    # valve and a real gas leak), and its jet once lit (real propane burners)
    ('fire/relief_valve', 'loop', [T(493558, 2.0, 5.2), T(615668, 0.3, 7.5)]),
    ('fire/jet_fire', 'loop', [T(778358, 13.0, 19.5), T(243763, 4.0, 9.5)]),
    # Kaskaw Point: outdoor warning sirens (real US rotating sirens) and a real Geiger counter.
    ('nuclear/warning_siren', 'loop', [T(59864, 3.0, 63.0), T(51909, 1.5, 41.0)]),
    ('nuclear/geiger_click', 'hit', [T(555919, t - 0.004, t + 0.07) for t in (0.456, 1.66, 3.055, 3.722, 4.687, 6.394)]),
    ('nuclear/geiger_storm', 'loop', [T(555921, 20.0, 40.0)]),
    # Building sites (construction/): a real site, a real excavator, real nail guns and hammering
    ('construction/site_bed', 'loop', [T(479535, 2.0, 32.0)]),
    ('construction/excavator', 'loop', [T(698210, 50.0, 80.0)]),
    ('construction/framing', 'loop', [T(574283, 0.0, 11.5), T(378684, 2.0, 17.0)]),
    # Buildings coming apart (destruction/): real collapses, timber and brick
    ('collapse/house', 'shot', [T(675967, 0.3, 12.0), T(487142, 0.0, 8.0)]),
    ('collapse/masonry', 'shot', [T(342891, 0.3, 21.0), T(77086, 0.0, 2.8)]),
    ('collapse/far', 'shot', [T(196633, 3.5, 9.5), T(342891, 0.3, 14.0, db=-4, rate=0.92)]),
    ('collapse/creak', 'hit', [T(796507, 0.2, 1.3), T(796507, 2.5, 4.1), T(796507, 8.3, 9.9), T(796507, 10.0, 11.9)]),
    ('collapse/snap', 'hit', [T(98056, 0.0, 0.5), T(400638, 10.0, 10.5), T(400638, 11.0, 11.6), T(400638, 23.1, 23.6)]),
    ('collapse/debris_brick', 'hit', [T(145694), T(145698), T(145693), T(145695), T(77086, 0.0, 1.4, db=-3)]),
    ('collapse/debris_wood', 'hit', [T(400638, 15.4, 16.0), T(400638, 20.3, 21.1), T(487142, 6.5, 8.1, db=-4)]),
    # A water tower's tank bursting on the ground (hero collapses): real large splashes
    ('collapse/water_dump', 'shot', [T(436792), T(442773)]),
    # Bridges and the El (destruction M7): riveted steel straining, letting go and hitting the street.
    ('collapse/steel_groan', 'hit', [T(496836, 0.3, 9.0), T(675486, 0.0, 4.2), T(675486, 10.0, 14.5), T(675486, 30.0, 34.0),
                                     T(556714, 0.0, 3.0, rate=0.8)]),
    ('collapse/steel_snap', 'hit', [T(244983), T(703247, 0.0, 1.3), T(675486, 31.0, 32.5), T(675486, 41.6, 43.1)]),
    ('collapse/steel_land', 'hit', [T(587443, 0.0, 1.6), T(587443, 2.4, 4.3), T(587443, 8.3, 10.6), T(587443, 14.4, 17.0),
                                    T(653294), T(703247)]),
    ('collapse/rubble_slide', 'hit', [T(234360, 12.0, 17.5), T(234360, 26.4, 28.6), T(234360, 100.0, 106.0)]),
    # Streams and rivers (field recordings: a Belgian forest stream, a High Atlas river)
    ('amb/stream', 'amb', [T(197023, 20.0, 50.0)]),
    ('amb/river', 'amb', [T(156014, 10.0, 40.0)]),
    # People: a body hitting wood, carpet and grass; real screams; a crowd
    # recorded panicking (students staging a panic, CC0)
    ('people/body_fall', 'hit', [T(261294, 0.2, 1.5), T(261297, 0.4, 1.3), T(261292, 0.2, 1.2), T(73583, 1.6, 2.8)]),
    ('people/scream', 'hit', [T(220301, 0.0, 3.1), T(220300, 0.0, 1.8), T(445008, 0.0, 2.0), T(445007, 0.0, 2.4)]),
    ('people/crowd_panic', 'pass', [T(491405, 0.2, 11.0), T(491405, 13.2, 22.3), T(491405, 24.3, 35.5)]),
    # Doors: a metal and a wooden door opening and closing; a shop door bell
    ('doors/open', 'hit', [T(457358, 0.35, 1.6), T(457356, 0.75, 1.6)]),
    ('doors/close', 'hit', [T(457358, 6.1, 7.3), T(457356, 7.6, 8.8)]),
    ('doors/shop_bell', 'hit', [T(57743, 0.0, 5.5)]),
    # Power: a real high-voltage discharge, a broken device sparking, and a
    # pedestal transformer humming at night
    # City crews (game/src/city): the packer's blade, carts tipped into the hopper, a mechanical
    # broom sweeper's brooms, a flatbed tow truck's beeper, bed and winch, air brakes
    ('city/packer', 'loop', [T(867199, 36.6, 41.0)]),
    ('city/cart_tip', 'calls', [T(678342, 0.0, 51.0), T(867199, 12.0, 18.0)]),
    ('city/brooms', 'loop', [T(154941, 42.0, 54.0)]),
    ('city/beeper', 'loop', [T(273351, 237.10, 242.24)]),
    ('city/tow_bed', 'hit', [T(273351, 244.5, 254.5)]),
    ('city/winch', 'loop', [T(273351, 300.0, 312.0)]),
    ('city/air_brake', 'hit', [T(504865, 0.0, 2.5), T(273351, 399.6, 403.0), T(192170, 9.0, 11.6)]),
    # Road crews: a car's wheel dropping into a pothole (heard from inside), a shovel of
    # hot patch out of the hot box, raking it into the hole.
    ('city/pothole', 'hit', [T(327712, 4.0, 5.2), T(327712, 6.0, 7.2), T(327712, 9.2, 10.4)]),
    ('city/shovel', 'hit', [T(787858, 4.0, 6.0), T(787858, 7.8, 9.0)]),
    ('city/rake', 'loop', [T(496721, 3.0, 9.0)]),
    ('city/hydraulic', 'loop', [T(877385, 18.0, 20.2)]),
    ('city/rat', 'calls', [T(143125, 0.0, 10.5), T(728086, 2.5, 9.0)]),
    # Building site crews (city/ConstructionCrews.cpp): a ready-mix truck idling with its drum
    # turning, and an excavator's buckets of stone crashing into a truck body.
    ('city/mixer', 'loop', [T(686070, 4.0, 16.0)]),
    ('city/rubble_dump', 'hit', [T(698748, 152.0, 155.0), T(698748, 80.6, 83.6), T(698748, 47.8, 51.0), T(698748, 64.8, 67.6)]),
    # The medical examiner (city/CoronerCrews.cpp): a DSLR's mirror and shutter, a long zip pulled
    # shut (heavy zipper pulls standing in for the body bag's).
    ('city/camera_shutter', 'hit', [T(539134, 0.0, 0.7), T(539131, 0.0, 0.4), T(539137, 0.0, 0.5)]),
    ('city/body_bag_zip', 'hit', [T(536237, 0.0, 0.86), T(536233, 0.0, 1.0)]),
    # Mail carriers (city/MailCarriers.cpp): a house's metal mailbox lid clacking shut.
    ('city/mailbox_lid', 'hit', [T(824996, 1.15, 1.9), T(50736, 0.0, 0.2)]),
    # School buses (city/SchoolBuses.cpp): a school bus's folding front door opening (the air
    # brakes are the garbage truck's city/air_brake).
    ('city/bus_door', 'hit', [T(451696, 0.05, 1.85)]),
    # Landscapers (city/Landscapers.cpp): a 166cc push mower running, a two-stroke grass trimmer
    # at full throttle, a leaf blower blowing.
    ('city/mower', 'loop', [T(807190, 1.0, 8.0)]),
    ('city/trimmer', 'loop', [T(746334, 14.0, 23.0)]),
    ('city/blower', 'loop', [T(594138, 2.0, 10.0)]),
    # Street vendors (city/StreetVendors.cpp): a paleta cart's handlebar bells (a real cart in
    # Cali, and one in another Colombian street), a real neighbourhood ice cream truck's rooftop
    # speaker playing "The Entertainer" (Joplin, 1902) as it passes close, a cart's small wheels
    # rattling over a sidewalk.
    ('city/paletero_bells', 'hit', [T(385765, 0.0, 1.55), T(385765, 1.55, 4.1), T(385765, 4.1, 5.6), T(416729, 5.0, 7.0),
                                    T(416729, 10.0, 12.0)]),
    ('city/ice_cream_tune', 'loop', [T(846364, 7.0, 19.8)]),
    ('city/cart_wheels', 'loop', [T(218329, 15.0, 21.0)]),
    # TV news live trucks: a small generator running (a real one, behind a house's air conditioner),
    # a small air compressor (the mast's) running.
    ('city/generator', 'loop', [T(367175, 1.0, 18.0)]),
    ('city/compressor', 'loop', [T(740331, 1.0, 9.0)]),
    # Excavators you drive (city/Excavators.cpp): a real excavator's diesel working (recorded beside
    # one digging up a road), a bucket biting into sand and stones, a tracked construction
    # machine's shoes clanking round, a real tractor cab's door latch opening and the door shut.
    ('city/excavator_engine', 'loop', [T(737208, 5.0, 20.0)]),
    ('city/excavator_dig', 'loop', [T(606942, 0.0, 10.0)]),
    ('city/excavator_tracks', 'loop', [T(88422, 9.0, 17.5)]),
    ('city/cab_door_open', 'hit', [T(545550, 0.45, 1.75)]),
    ('city/cab_door_shut', 'hit', [T(545550, 5.7, 7.2)]),
    ('power/spark', 'hit', [T(549878, 5.9, 9.8), T(438500, 4.0, 5.6), T(438500, 0.6, 1.6)]),
    ('power/hum', 'loop', [T(641208, 5.0, 17.0)]),
    # The wider roster's calls (animals, birds, snakes): each recording's loudest calls, found automatically
    ('animals/grizzly', 'calls', [T(519599), T(519596)]),
    ('animals/bison', 'calls', [T(640977)]),
    ('animals/raccoon', 'calls', [T(828793), T(571212)]),
    ('animals/squirrel', 'calls', [T(111393), T(195440)]),
    ('animals/horse', 'calls', [T(828384), T(322445), T(439670)]),
    ('animals/burro', 'calls', [T(157763), T(152938)]),
    ('animals/alligator', 'calls', [T(689966), T(272408)]),
    ('animals/tiger', 'calls', [T(263115), T(347258)]),
    ('animals/lion', 'calls', [T(458902), T(458903)]),
    ('animals/hippo', 'calls', [T(194870), T(176103)]),
    ('animals/camel', 'calls', [T(437937), T(675449)]),
    ('animals/elephant', 'calls', [T(819668)]),
    ('animals/bobcat', 'calls', [T(69083)]),
    ('animals/lynx', 'calls', [T(844316), T(243496)]),
    ('animals/guanaco', 'calls', [T(134348)]),
    ('animals/water_buffalo', 'calls', [T(844327)]),
    ('animals/zebra', 'calls', [T(850661)]),
    ('birds/crow', 'calls', [T(741366), T(741365)]),
    ('birds/goose', 'calls', [T(808003), T(859152)]),
    ('birds/hawk', 'calls', [T(616926)]),
    ('birds/eagle', 'calls', [T(832476)]),
    ('birds/mallard', 'calls', [T(792532), T(616827)]),
    ('birds/crane', 'calls', [T(585685)]),
    ('birds/turkey', 'calls', [T(684815), T(768391)]),
    ('birds/pheasant', 'calls', [T(169185), T(273726)]),
    ('birds/owl', 'calls', [T(546237), T(439548)]),
    ('birds/gull', 'calls', [T(741991), T(32330)]),
    ('birds/parakeet', 'calls', [T(845740)]),
    ('birds/cardinal', 'calls', [T(737543), T(799265)]),
    ('birds/macaw', 'calls', [T(875521), T(426274)]),
    ('birds/flamingo', 'calls', [T(852645)]),
    ('birds/peafowl', 'calls', [T(810711), T(397357)]),
    ('snakes/rattle', 'calls', [T(855914), T(268580)]),
    ('snakes/hiss', 'calls', [T(706981)]),
    # Animals
    ('animals/elk_bugle', 'hit', [T(250188), T(250190, 0.3, 4.6), T(250190, 17.8, 23.6), T(250190, 55.8, 64.6)]),
    ('animals/coyote', 'hit', [T(256533, 12.4, 17.6), T(256533, 31.0, 35.4), T(256533, 41.0, 46.2), T(69584, 27.4, 33.0)]),
    ('animals/wolf_howl', 'hit', [T(500646, 1.6, 20.0), T(500646, 28.8, 38.5), T(500646, 40.3, 49.5)]),
    ('animals/boar_grunt', 'hit', [T(492655, 0.4, 3.4), T(492655, 11.5, 14.5), T(492655, 22.8, 25.8), T(492655, 36.5, 39.5),
                                   T(492654, 0.4, 3.4), T(492654, 8.0, 11.0)]),
    ('animals/bear_growl', 'hit', [T(763026, 1.2, 5.8)]),
    ('animals/fox_scream', 'hit', [T(537586, 0.4, 1.6), T(537586, 13.0, 14.4), T(537586, 17.6, 18.9), T(537586, 63.5, 65.0)]),
    # Winter (winter S8): boots in snow (crunch walking: a clean take in boots and a squeakier,
    # colder one; running: wet, crunchy snow), a Montreal plow's blade scraping the street, tyres
    # rolling over packed snow and ice, a frozen lake's shore ice creaking and squeaking, and lake
    # ice cracking and booming as it shifts (15 cm of it).
    ('steps/snow_walk', 'steps', [T(611277, 1.0, 44.0), T(420549, 0.5, 17.0)]),
    ('steps/snow_run', 'steps', [T(263490, 0.5, 67.0)]),
    ('city/plow_scrape', 'loop', [T(454189, 40.5, 47.5)]),
    ('cars/road_snow', 'loop', [T(71099, 1.0, 10.0)]),
    ('amb/lake_ice', 'amb', [T(613572, 3.0, 28.0)]),
    ('ice/boom', 'calls', [T(737896)]),
    # Spring S9: mud season, the melt, the rivers' ice run.
    ('steps/mud_walk', 'steps', [T(548384, 0.0, 5.2), T(349077, 0.5, 22.0)]),
    ('steps/mud_run', 'steps', [T(548384, 5.3, 10.2), T(349077, 12.0, 22.0)]),
    ('amb/ice_run', 'amb', [T(380923, 1.0, 31.0)]),
    ('amb/melt_drip', 'amb', [T(717841, 1.0, 31.0)]),
    # Summer S10: dog-day cicadas in a Toronto street's trees on a hot afternoon
    # (the same Neotibicen species as Chicago's), the chorus swelling and
    # fading; window and wall air conditioners humming outside an apartment;
    # a late-summer Midwest night of crickets and katydids (rural Indiana).
    ('amb/cicadas', 'amb', [T(717894, 45.0, 75.0)]),
    ('amb/ac_units', 'amb', [T(148906, 0.5, 19.5)]),
    ('amb/summer_night', 'amb', [T(825635, 10.0, 40.0)]),
    # Autumn S11: walking through dry fallen leaves (mics at the feet, a Tascam in
    # leaf litter and a woodland floor), and a fan rake's long pulls across a lawn.
    ('steps/leaves_walk', 'steps', [T(398776, 1.0, 16.5), T(419312, 0.3, 17.5)]),
    ('steps/leaves_run', 'steps', [T(787462, 17.0, 24.5), T(419312, 0.3, 17.5)]),
    ('city/leaf_rake', 'loop', [T(421790, 1.0, 19.5)]),
    # Seasons S12: fireworks. Big shells bursting with their echo off the
    # buildings; sharp salute reports; a rocket's whistle and pop; crackle
    # stars; firecrackers; and a Midwest Fourth of July night from a way off.
    ('fireworks/shell', 'thunder', [T(736641), T(736642), T(736643), T(336009)]),
    ('fireworks/burst', 'hit', [T(336010), T(336005), T(336011), T(336006), T(336004)]),
    ('fireworks/rocket', 'hit', [T(336008), T(349818)]),
    ('fireworks/crackle', 'hit', [T(750682), T(376656, 0.0, 8.0)]),
    ('fireworks/firecracker', 'hit', [T(750677), T(750678), T(750679)]),
    ('amb/fireworks_far', 'amb', [T(242507, 2.0, 50.0)]),
]

# ---- Engines ----------------------------------------------------------------------
# Points: short windows of real engine recordings at a known RPM and load. The
# game plays grains from the two windows around the current RPM, pitched the
# small way to match it. 'steady' = a constant-RPM recording (RPM from its
# label); 'ramp' = a smooth rev, its RPM followed from how far the harmonics
# move (tools/sounds/build_sounds.py: ramp_ratio), anchored by the label.
ENGINES = {
    'inline4': {  # Mercedes-Benz 190E 2.3-16V on a dyno (Chippy569, CC0), one car throughout: its idle, a
                  # full-throttle sweep from idle (4062 mic), a long deceleration sweep back down off the
                  # throttle (D6 mic), and steady takes at 2,500 and 6,500 rpm on and off the throttle for the
                  # top end. Revs from its firing pulses (two a turn: rpm = Hz x 30; in the 4062 sweep the
                  # sweeps the followed line is the second firing harmonic, rpm = Hz x 15, checked against
                  # the harmonic spacing at 1.2, 2, 3 and 4 s, and in the short D6 sweep, 2,200 to 7,000
                  # rpm, at 1, 1.5, 2 and 2.2 s). The two mics are EQ'd toward the idle's tone.
        'idle': (162515, 0.5, 7.5, 1000),
        'match': 1.0,
        'match_limit': 14,
        'points': [
            ('track', 162499, 0.8, 4.2, 60, 15, 1), ('track', 162501, 0.4, 2.3, 150, 15, 1),
            ('track', 162504, 0.2, 6.4, 105, 30, 0),
            ('steady', 162509, 0.2, 4.6, 2500, 1), ('steady', 162512, 0.1, 1.5, 6500, 1),
            ('steady', 162518, 0.2, 3.8, 2500, 0),
        ]},
    'v8': {  # Chrysler V8 idle at the tailpipe (lonemonk, kept: it is the idle people liked); everything off
             # idle is one car, a 1953 Studebaker with an over-bored Chevrolet 350 and a bumpy cam revved slowly
             # from idle to ~5,600 rpm and let fall back (lonemonk), EQ'd toward the Chrysler idle's tone so
             # the two sound like one engine. Revs read off its spectrum: the line followed from 13.5 s is the
             # 5th half-order (rpm = Hz x 24, checked against the harmonic spacing at 15, 20, 25 and 31 s);
             # before 10.4 s it is the 8.5th (rpm = Hz x 14.1).
        'body': (7, -4, 1.8, 0.75),
        'idle': (240671, 6.0, 16.0, 780),
        'match': 1.0,
        'match_limit': 14,
        'denoise': {238847: (0.1, 1.2)},
        'points': [('track', 238847, 3.5, 10.4, 93, 14.1, 1), ('track', 238847, 13.5, 32.4, 102, 24, 1),
                   ('track', 238847, 32.3, 34.6, 236, 24, 'auto')],
    },
    # The six-cylinders: each its own car where real recordings of it driving exist.
    'v6': {  # Honda 3.2 V6 VTEC (EvanBoyerman, one car): its idle, then driven hard up through the gears and
             # left to coast down a long way off the throttle, and pulling away slowly through two gears and
             # coasting (mixed engine and exhaust mics). Revs are read against its idle: the line that is
             # strongest at idle (69 Hz at 700 rpm, rpm = Hz x 10.1) is followed through the gentle takes and
             # the coast, which ends on the idle's own pattern of lines; in the hard pulls the followed line
             # is half that one (rpm = Hz x 20).
        'body': (4, -2, 1.3, 0.6),
        'idle': (754777, 2.0, 12.0, 700),
        'match': 0.7,
        'points': [('track', 754775, 6.2, 11.0, 77, 20, 1), ('track', 754775, 11.7, 15.5, 123, 20, 1),
                   ('track', 754775, 16.3, 22.0, 151, 20, 1), ('track', 754775, 58.2, 77.0, 104, 10.1, 0),
                   ],
    },
    'flat6': {  # Porsche flat six (victormalloy, CC0, one car): its idle, and blipped hard again and again at
                # the tailpipe, each blip up on the throttle and back down off it. Revs from its firing pulses
                # (three a turn: rpm = Hz x 20).
        'body': (5, -3, 1.4, 0.65),
        'idle': (113216, 3.0, 14.0, 1180),
        'match': 0.7,
        'gap': 0.15,  # its blips are windy: fewer, longer changeovers are smoother
        'points': [('track', 113214, 0.4, 29.0, 60, 20, 'auto')],
    },
    'inline6': {  # Toyota 1G-FE straight six idling (qopsinonstudios). No licensed recording of a straight
                  # six driving through its revs has been found yet, so off idle it plays the Honda V6's
                  # grains as they are: a six fires three times a turn however its cylinders are laid out.
        'idle': (768641, 4.5, 8.5, 700), 'borrow': ('v6', 1.0), 'points': [],
        'denoise': {768641: (10.0, 11.4)},  # after the engine is switched off
        'idle_match': (754775, 58.2, 77.0, 0.8),  # toward the Honda's coast, which ends at idle
    },
    'diesel': {  # A big-rig six: Mack idling close (kyles, CC0); a Mack pulling away from a light through
                 # its low gear and on into the next (kyles, CC0), EQ'd toward the idle's tone. Revs from its
                 # firing pulses (three a turn: rpm = Hz x 20; it idles at 32-35 Hz). Its pulls serve off the
                 # throttle too, played quieter.
        'body': (6, -3, 2.0, 0.8),
        'idle': (637916, 2.0, 12.0, 700),
        'match': 0.7,
        'gap': 0.15,  # a narrow rev range: fewer windows, fewer changeovers
        'points': [('steady', 637916, 2.0, 6.0, 700, 0)] + [
            ('track', 451935, a, e, f0, 20, load) for a, e, f0 in ((3.1, 5.6, 55), (6.0, 9.5, 89)) for load in (1, 0)],
    },
    'steam': {  # A steam traction engine: one running steadily on the spot at a steam rally (jwm-art, CC BY 3.0),
                # and two driving past (mike_stranks, CC0), EQ'd toward the first. A compound engine exhausts twice
                # a turn, so rpm = beats a second x 30 (the steady one beats 4.17 a second: 125 rpm). The passing
                # takes are cut where their beat holds, each at its measured beat (the pass's Doppler included).
        'idle': (123996, 1.0, 23.0, 125),
        'match': 0.6,
        'gap': 0.15,
        'points': [('steady', 407392, 16.5, 19.5, 84, load) for load in (1, 0)] + [
            ('steady', 123996, a, a + 3.0, 125, load) for a, load in ((2.0, 0), (8.0, 1), (14.0, 1))] + [
            ('steady', 407391, a, a + 1.5, rpm, load) for a, rpm in (
                (3.0, 111), (6.0, 113), (9.0, 120), (10.5, 122), (13.5, 133), (15.0, 137), (16.5, 140), (18.0, 146),
                (19.5, 154)) for load in (1, 0)],
    },
    'v10': {  # Audi R8 V10 (Jonas_Jocys): idling, held at steady revs, and revved and let fall back to idle,
              # one car and one take throughout. Revs from its bank pulses (each bank of five fires 2.5
              # times a turn): rpm = Hz x 24. Falling revs = off the throttle.
        'body': (6, -4, 1.5, 0.7),
        'idle': (457733, 8.2, 11.4, 840),
        'match': 0.6,
        'points': [('track', 457733, 8.5, 54.2, 36, 24, 'auto'), ('track', 457733, 53.6, 56.4, 176, 24, 'auto'),
                   ('track', 457733, 86.6, 89.6, 157, 24, 'auto'), ('track', 457733, 120.9, 125.3, 104, 24, 'auto')],
    },
    'v12': {  # Aston Martin DB9 V12 idling, then pulling away hard through two gears on a track, and flying
              # by (tall.alex).
               # Bank pulses (each bank of six fires 3 times a turn): rpm = Hz x 20. The pulls serve
               # on and off the throttle (off plays quieter).
        'body': (9, -3, 1.6, 0.75),
        'idle': (73748, 12.5, 18.4, 660),
        'match': 0.7,
        # Each pull's lowest strong line followed through the recording (k = rpm per Hz = 20, from the
        # 33 Hz bank pulse at its 660 rpm idle; its harmonics sit on whole multiples of that line all the
        # way up). The same takes serve off the throttle, played quieter, so coasting is the same car.
        'points': [('track', 73748, a, e, f0, 20, load) for a, e, f0 in (
            (18.6, 21.6, 45), (22.1, 25.2, 110), (25.9, 30.8, 110)) for load in (1, 0)] + [
            # The same car flat out past the mic (73747): its bank pulses hold at 222 Hz going away, which at
            # ~180 km/h (Doppler x0.87) is about 5,000 rpm.
            ('steady', 73747, a, a + 0.3, 5000, load) for a in (5.6, 6.0, 6.4, 6.8, 7.2, 7.6, 8.0, 8.4, 8.8) for load in (1, 0)],
    },
    # ---- Motorbikes (fleet F3). The Hayabusa's clean sweep from idle (its firing note tracked from 1,250 to
    # ~6,300 rpm) is the grain source for every bike; each layout has its own real idle and borrows the four's
    # grains retuned by how often it fires: a twin at N rpm fires like a four at N/2, a four-stroke single like a
    # four at N/4, a two-stroke single like a four-stroke twin (N/2). (Like the cars' sixes.)
    'moto_inline4': {  # Suzuki Hayabusa revved from idle (Heigh-hoo, CC0); Suzuki Bandit 1250 idling (Sclolex, CC0)
        'idle': (211667, 7.0, 19.0, 1250),
        'points': [('ramp', 49327, 7.6, 11.1, 1250, 1, 'start'), ('ramp', 49327, 7.6, 11.1, 1250, 0, 'start')],
    },
    'moto_twin': {  # Yamaha XSR700 (crossplane twin) at tickover (richwise, CC0)
        'idle': (432304, 0.5, 10.0, 1250), 'borrow': ('moto_inline4', 0.5), 'points': [],
    },
    'moto_ltwin': {  # Ducati Monster 821 exhaust at idle (rsn267, CC0)
        'idle': (501550, 1.0, 4.0, 1300), 'borrow': ('moto_inline4', 0.5), 'points': [],
    },
    'moto_vtwin': {  # Harley-Davidson Road King on aftermarket pipes, idling (valeriocn, CC0)
        'idle': (869327, 9.0, 19.0, 950), 'borrow': ('moto_inline4', 0.5), 'points': [],
    },
    'moto_single': {  # Yamaha Tenere 250 enduro idling (Singular_Estudio, CC0)
        'idle': (510231, 2.0, 22.0, 1700), 'borrow': ('moto_inline4', 0.25), 'points': [],
    },
    'moto_twostroke': {  # MZ ETZ 250 two-stroke idling (Silbad, CC BY 4.0)
        'idle': (414263, 0.5, 7.5, 1500), 'borrow': ('moto_inline4', 0.5), 'points': [],
    },
    'moto_mini': {  # Honda Monkey 125 (jonatantevaniemi, CC0)
        'idle': (773003, 0.6, 5.0, 1500), 'borrow': ('moto_inline4', 0.25), 'points': [],
    },
    'moto_scooter': {  # a 50-125 cc moped idling before it pulls away (ahnoj, CC0)
        'idle': (127592, 0.3, 4.8, 1700), 'borrow': ('moto_inline4', 0.25), 'points': [],
    },
    'electric': {  # Tesla Model S Plaid, full-throttle launch (justVova, CC0)
        'idle': None,
        'points': [('ramp', 761685, 0.0, 5.0, 12000, 1, 'end'), ('ramp', 761685, 0.0, 5.0, 12000, 0, 'end')],
    },
}


# ---- Downloading ----------------------------------------------------------------
def api(path, params, key):
    params = dict(params, token=key)
    url = 'https://freesound.org/apiv2/' + path + '?' + urllib.parse.urlencode(params)
    for attempt in range(5):
        try:
            return json.load(urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60))
        except Exception as e:  # rate limits: wait and retry
            print('  retry', e)
            time.sleep(5 + attempt * 5)
    raise RuntimeError('Freesound API failed: ' + path)


def fetch_all(ids, cache, key, meta):
    need = [i for i in sorted(ids) if not (os.path.exists(os.path.join(cache, f'{i}.ogg')) and str(i) in meta)]
    for k in range(0, len(need), 30):
        chunk = [str(i) for i in need[k:k + 30]]
        r = api('search/text/', {'filter': 'id:(' + ' OR '.join(chunk) + ')', 'page_size': 30,
                                 'fields': 'id,name,license,username,url,previews'}, key)
        for s in r['results']:
            path = os.path.join(cache, f"{s['id']}.ogg")
            if not os.path.exists(path):
                data = urllib.request.urlopen(urllib.request.Request(s['previews']['preview-hq-ogg'], headers=UA), timeout=60).read()
                open(path, 'wb').write(data)
            meta[str(s['id'])] = {k2: s[k2] for k2 in ('name', 'license', 'username', 'url')}
            print('  got', s['id'], s['name'])
        time.sleep(2)
    for i in ids:
        lic = meta[str(i)]['license']
        if 'nc' in lic.lower() or not ('zero' in lic or '/by/' in lic):
            raise SystemExit(f'{i}: licence {lic} is not CC0/CC-BY')


_audio = {}
def load(fs, cache, stereo=False):
    k = (fs, stereo)
    if k not in _audio:
        raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', os.path.join(cache, f'{fs}.ogg'), '-ac', '2' if stereo else '1',
                              '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
        x = np.frombuffer(raw, np.float32).astype(np.float64)
        _audio[k] = x.reshape(-1, 2) if stereo else x
    return _audio[k]


# ---- Processing -------------------------------------------------------------------
def highpass(x, hz):
    a = np.exp(-2 * np.pi * hz / SR); y = np.zeros_like(x); prev_x = 0.0; prev_y = 0.0
    for i in range(len(x)):  # one-pole high-pass (removes rumble/DC)
        prev_y = a * (prev_y + x[i] - prev_x); prev_x = x[i]; y[i] = prev_y
    return y


def fade(x, fin, fout):
    n = len(x); fi = min(int(fin * SR), n // 2); fo = min(int(fout * SR), n // 2)
    env = np.ones(n)
    if fi: env[:fi] = np.linspace(0, 1, fi)
    if fo: env[n - fo:] = np.linspace(1, 0, fo) ** 2
    return x * (env[:, None] if x.ndim == 2 else env)


def trim_tail(x, floor_db):
    m = np.abs(x) if x.ndim == 1 else np.abs(x).max(1)
    peak = m.max() + 1e-12
    h = int(0.01 * SR)
    blocks = [m[i:i + h].max() for i in range(0, len(m), h)]
    last = 0
    for i, b in enumerate(blocks):
        if 20 * np.log10(b / peak + 1e-12) > floor_db:
            last = i
    return x[:min(len(x), (last + 2) * h)]


def resample(x, rate):
    if abs(rate - 1.0) < 1e-6:
        return x
    n = int(len(x) / rate); t = np.arange(n) * rate
    if x.ndim == 1:
        return np.interp(t, np.arange(len(x)), x)
    return np.stack([np.interp(t, np.arange(len(x)), x[:, c]) for c in range(x.shape[1])], 1)


def make_loop(x, xfade):
    """Seamless loop: the tail is crossfaded (equal power) into the head."""
    n = int(xfade * SR)
    body, tail = x[:-n], x[-n:]
    t = np.linspace(0, 1, n)
    fin, fout = np.sin(t * np.pi / 2), np.cos(t * np.pi / 2)
    if x.ndim == 2:
        fin, fout = fin[:, None], fout[:, None]
    body = body.copy()
    body[:n] = body[:n] * fin + tail * fout
    return body


def level(x, kind):
    if kind in ('shot', 'hit'):
        return x * (10 ** (-1 / 20) / (np.abs(x).max() + 1e-12))
    rms = np.sqrt(np.mean(x ** 2)) + 1e-12
    target = {'loop': -18, 'music': -20, 'amb': -24}[kind]
    y = x * (10 ** (target / 20) / rms)
    peak = np.abs(y).max()
    return y * (0.95 / peak) if peak > 0.95 else y


def write(name, x):
    path = os.path.join(OUT, name + '.flac')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    ch = 2 if x.ndim == 2 else 1
    subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', str(ch), '-i', '-',
                    '-sample_fmt', 's16', '-compression_level', '12', path],
                   input=np.clip(x, -1, 1).astype(np.float32).tobytes(), check=True)
    return path


def cut(t, cache, stereo=False):
    x = load(t.fs, cache, stereo)
    a = int((t.a or 0.0) * SR); b = int(t.b * SR) if t.b else len(x)
    return resample(x[a:b] * (10 ** (t.db / 20)), t.rate)


def onsets(x, gap):
    """Where each footstep lands: the energy jumps by > 3 dB in 5 ms, at most every `gap` s."""
    h = int(0.005 * SR); n = len(x) // h
    e = np.sqrt(np.mean(x[:n * h].reshape(n, h) ** 2, 1)) + 1e-9
    db = 20 * np.log10(e / e.max())
    rise = np.maximum(0, np.diff(db, prepend=db[0]))
    out, last = [], -1e9
    for i in range(2, n - 2):
        if db[i] > -18 and rise[i] > 3 and i * h / SR - last > gap:
            out.append(i * h); last = i * h / SR
    return out


def find_calls(x, count=3, min_len=0.25, max_len=6.0):
    """The loudest separate calls in an animal recording: regions within 16 dB
    of its loudest moment, joined across gaps under 0.35 s, that stand at
    least 12 dB over the background."""
    h = int(0.02 * SR); n = len(x) // h
    if n < 4:
        return [x]
    e = 20 * np.log10(np.sqrt(np.mean(x[:n * h].reshape(n, h) ** 2, 1)) + 1e-9)
    floor = np.percentile(e, 15)
    on = e > max(e.max() - 16, floor + 12)
    regions, i = [], 0
    while i < n:
        if not on[i]:
            i += 1; continue
        j = i
        while j < n and (on[j] or (j + 17 < n and on[j:j + 17].any())):
            j += 1
        regions.append((i, j)); i = j
    out = []
    for a, b in regions:
        if (b - a) * h < min_len * SR:
            continue
        b = min(b, a + int(max_len * SR / h))
        a0 = max(0, a * h - int(0.06 * SR)); b0 = min(len(x), b * h + int(0.25 * SR))
        out.append((e[a:b].max(), x[a0:b0]))
    out.sort(key=lambda r: -r[0])
    return [y for _, y in out[:count]]


def slice_steps(x, running, count=8):
    """Cuts single footsteps out of a run of them, and keeps `count` of the most
    typical ones (loudness near the median), spread over the recording."""
    on = onsets(x, 0.2 if running else 0.3)
    steps = []
    for k, a in enumerate(on):
        b = on[k + 1] if k + 1 < len(on) else len(x)
        a0 = max(0, a - int(0.012 * SR)); b0 = min(b - int(0.02 * SR), a + int(0.42 * SR))
        if b0 - a0 < int(0.12 * SR):
            continue
        y = x[a0:b0].copy()
        steps.append((np.abs(y).max(), y))
    if not steps:
        raise SystemExit('no footsteps found')
    med = np.median([p for p, _ in steps])
    typical = [s for s in steps if abs(20 * np.log10(s[0] / med)) < 3.0] or steps
    pick = [typical[int(i * len(typical) / count)] for i in range(min(count, len(typical)))]
    return [y for _, y in pick]


CONV_SOURCE = T(427592, 0.08, 0.30)  # the close pistol shot the space tails are made from


def space_tail(t, cache):
    """A gunshot's reflections in a recorded space (stereo)."""
    ir = cut(t, cache, stereo=True)
    ir = ir / (np.abs(ir).max() + 1e-12)
    onset = int(np.argmax(np.abs(ir).max(1) > 0.5))
    ir = ir[onset:]
    keep = int(0.012 * SR)  # the clap itself is the direct sound: the shot already has it
    ramp = np.linspace(0, 1, keep)[:, None]
    ir = np.concatenate([np.zeros((keep, 2)), ir[keep:]]) * 1.0
    ir[keep:2 * keep] *= ramp
    src = cut(CONV_SOURCE, cache)
    n = len(src) + len(ir) - 1
    m = 1 << int(np.ceil(np.log2(n)))
    S = np.fft.rfft(src, m)
    y = np.stack([np.fft.irfft(S * np.fft.rfft(ir[:, c], m), m)[:n] for c in range(2)], 1)
    y = trim_tail(fade(y, 0.0, 0.3), -60)
    return y * (10 ** (-6 / 20) / (np.abs(y).max() + 1e-12))


def room_ir(t, cache):
    """A space's reflections for the live reverb: no direct sound, stereo, at most 3 s."""
    ir = cut(t, cache, stereo=True)
    ir = ir - ir.mean(0)
    ir = ir / (np.abs(ir).max() + 1e-12)
    onset = max(0, int(np.argmax(np.abs(ir).max(1) > 0.5)) - int(0.0005 * SR))
    ir = ir[onset:]
    gap = int(0.0025 * SR)  # the pop itself reached the mic first: that's the dry sound, which the game already plays
    ramp = np.linspace(0, 1, gap)[:, None]
    ir = np.concatenate([np.zeros((gap, 2)), ir[gap:2 * gap] * ramp, ir[2 * gap:]])
    ir = np.stack([highpass(ir[:, c], 30.0) for c in range(2)], 1)
    ir = trim_tail(ir, -60)[:int(3.0 * SR)]
    ir = fade(ir, 0.0, min(0.4, len(ir) / SR * 0.3))
    return ir * (0.89 / (np.abs(ir).max() + 1e-12))  # full scale in the file (16 bit keeps the tail); the game levels the energy


def build_sound(name, kind, takes, cache):
    stereo = kind in ('music', 'amb')
    outs = []
    if kind == 'calls':
        for t in takes:
            for y in find_calls(cut(t, cache)):
                y = highpass(y - np.mean(y), 60.0)
                outs.append(f'{name}_{len(outs) + 1}')
                write(outs[-1], level(fade(y, 0.02, 0.15), 'hit'))
        return outs
    if kind == 'conv':
        for i, t in enumerate(takes):
            outs.append(name if len(takes) == 1 else f'{name}_{i + 1}')
            write(outs[-1], space_tail(t, cache))
        return outs
    if kind == 'ir':
        for i, t in enumerate(takes):
            outs.append(name if len(takes) == 1 else f'{name}_{i + 1}')
            write(outs[-1], room_ir(t, cache))
        return outs
    if kind == 'steps':
        for t in takes:
            for y in slice_steps(cut(t, cache), name.endswith('_run')):
                y = highpass(y - np.mean(y[:200]), 40.0)
                y = fade(y, 0.002, 0.05)
                outs.append(f'{name}_{len(outs) + 1}')
                write(outs[-1], level(y, 'hit'))
        return outs
    for i, t in enumerate(takes):
        x = cut(t, cache, stereo)
        if kind == 'pass':
            x = fade(highpass(x, 25.0), 1.5, 3.0)
            x = x * (10 ** (-1 / 20) / (np.abs(x).max() + 1e-12))
        elif kind == 'thunder':  # a crack or roll over the storm's rain: sharp start, long fade
            x = fade(highpass(x - np.mean(x), 20.0), 0.01, 3.0)
            x = x * (10 ** (-1 / 20) / (np.abs(x).max() + 1e-12))
        elif kind in ('shot', 'hit'):
            x = x - np.mean(x[:min(len(x), 2400)])
            x = highpass(x, 25.0)
            x = trim_tail(x, -60 if kind == 'shot' else -48)
            x = fade(x, 0.001, 0.03 if kind == 'hit' else 0.08)
        else:
            x = make_loop(x, {'loop': 0.35, 'music': 2.5, 'amb': 1.0}[kind])
        if kind not in ('pass', 'thunder'):
            x = level(x, kind)
        fname = name if len(takes) == 1 else f'{name}_{i + 1}'
        write(fname, x)
        outs.append(fname)
    return outs


# ---- Engines ----------------------------------------------------------------------
def logspec(x, hop=0.02, win=4096, f0=60, f1=4000, bpo=96):
    nb = int(np.log2(f1 / f0) * bpo); edges = f0 * 2 ** (np.arange(nb + 1) / bpo)
    idx = np.searchsorted(np.fft.rfftfreq(win, 1 / SR), edges); w = np.hanning(win); out = []
    for i in range(0, max(1, len(x) - win), int(hop * SR)):
        S = np.abs(np.fft.rfft(x[i:i + win] * w)) ** 2
        b = np.array([S[idx[k]:max(idx[k + 1], idx[k] + 1)].mean() for k in range(nb)])
        l = np.log10(b + 1e-12); out.append(l - np.convolve(l, np.ones(48) / 48, 'same'))
    return np.array(out)


def rel_shift(a, b, maxs):
    cs = []
    for s in range(-maxs, maxs + 1):
        cs.append(np.dot(a[s:], b[:len(b) - s]) / (len(b) - s) if s >= 0 else np.dot(a[:s], b[-s:]) / (len(b) + s))
    cs = np.array(cs); i = int(np.argmax(cs)); off = 0.0
    if 0 < i < len(cs) - 1:
        d = cs[i - 1] - 2 * cs[i] + cs[i + 1]
        off = 0.5 * (cs[i - 1] - cs[i + 1]) / d if d < 0 else 0.0
    return i - maxs + off


def ramp_ratio(x, hop=0.02, k=5):
    """How far the engine's harmonics move over a rev, as a pitch ratio per hop (1 = start)."""
    L = logspec(x, hop); cum = np.zeros(len(L))
    for t in range(k, len(L)):
        cum[t] = cum[t - k] + rel_shift(L[t], L[t - k], 16) / 96.0
    r = 2 ** cum
    r = np.convolve(np.pad(r, 5, mode='edge'), np.ones(11) / 11, 'valid')  # smooth out wobble
    return r, hop


def follow_line(x, a, e, f0, hop=0.02, n=8192, tol=0.08):
    """Follow one harmonic line of an engine through a recording, from f0 Hz at `a` s to `e` s: each
    20 ms the strongest peak within 8% of the last one (zero-padded FFT, parabolic peak). Stops where
    the line breaks off (a jump, or it fades under the noise). Returns times, Hz and level (dB)."""
    N = 1 << 16
    f = np.fft.rfftfreq(N, 1 / SR); w = np.hanning(n); cur = f0
    T, F, P = [], [], []
    t = a
    while t < e:
        i = int(t * SR) - n // 2
        if i < 0 or i + n > len(x):
            t += hop; continue
        S = np.abs(np.fft.rfft(x[i:i + n] * w, N))
        m = np.where((f > cur * (1 - tol)) & (f < cur * (1 + tol)) & (f > 15) & (f < 4000))[0]
        if len(m) < 3:
            break
        k = m[int(np.argmax(S[m]))]
        fk = f[k]
        if 0 < k < len(S) - 1:
            y0, y1, y2 = np.log(S[k - 1:k + 2] + 1e-12); d = y0 - 2 * y1 + y2
            if d < 0:
                fk = f[k] + float(np.clip(0.5 * (y0 - y2) / d, -0.5, 0.5)) * (f[1] - f[0])
        T.append(t); F.append(fk); P.append(20 * np.log10(S[k] + 1e-12)); cur = fk; t += hop
    return np.array(T), np.array(F), np.array(P)


def track_points(x, a, e, f0, k, load_mode, win=0.4, step=0.05, wobble=0.2):
    """Windows cut along a followed line: rpm = k x the line's Hz. A window may sweep (up to `wobble`)
    because flatten() takes the slide out of it; it is kept only where the line stands above the noise.
    load_mode: 1 or 0 for every window, 'auto' = falling revs are off the throttle (overrun), the rest on.
    Returns rows (start, end, rpm, load) and the followed line (T, F) for flatten()."""
    T, F, P = follow_line(x, a, e, f0)
    rows = []
    if len(T) < 4:
        return rows, (T, F)
    floor = np.percentile(P, 90) - 18
    for w in sorted({win, win * 0.6, win * 0.35, 0.14}, reverse=True):  # long windows where the revs allow, shorter in fast sweeps
        t = a
        while t + w <= e:
            m = (T >= t) & (T <= t + w)
            if m.sum() >= 5 and P[m].min() > floor and T[m][-1] - T[m][0] >= w * 0.8:
                fr = F[m]
                d = np.abs(np.diff(x[int(t * SR):int((t + w) * SR)]))
                pops = d.max() > 20 * (np.median(d) + 1e-9)  # a backfire, a knock on the mic: no grains from it
                if fr.max() / fr.min() <= 1 + wobble and not pops:
                    slope = (fr[-1] - fr[0]) / fr.mean() / w  # per second
                    which = load_mode if load_mode in (0, 1) else (0 if slope < -0.3 else 1)
                    rows.append((t, t + w, float(k * np.exp(np.mean(np.log(fr)))), which))
            t += step
    return rows, (T, F)


def flatten(x, t0, t1, line):
    """The window t0-t1 replayed at one steady pitch (the window's mean), by reading it faster where
    the engine was slower and slower where it was faster: a rev sweep becomes a held note, real sound
    throughout, so a grain cut from it never slides. Time stretches with it."""
    T, F = line
    m = (T >= t0 - 0.05) & (T <= t1 + 0.05)
    tt, ff = T[m], F[m]
    ref = np.exp(np.mean(np.log(ff[(tt >= t0) & (tt <= t1)])))
    out = []
    p = t0 * SR
    end = t1 * SR
    while p < end and len(out) < int(3 * (t1 - t0) * SR):
        out.append(p)
        p += ref / np.interp(p / SR, tt, ff)
    pos = np.array(out)
    i = pos.astype(int); frac = pos - i
    return x[i] * (1 - frac) + x[np.minimum(i + 1, len(x) - 1)] * frac


def thin(rows, gap=0.1):
    """Few, long windows per load: the longest windows first, each one kept only if no kept window is
    within `gap` of its rpm (10%). Every changeover from one window to the next as the revs sweep is
    a blend of two takes that never quite match, heard as a flutter when they come many times a
    second; a long window also wraps less often. Short windows only fill revs nothing longer covers."""
    out = []
    for which in (1, 0):
        kept = []
        for r in sorted((r for r in rows if r[3] == which), key=lambda r: -(r[1] - r[0])):
            if all(abs(np.log(r[2] / k[2])) >= np.log(1 + gap) for k in kept):
                kept.append(r)
        out += sorted(kept, key=lambda r: r[2])
    return out


def envelope(x, n=8192):
    """Long-term spectrum in dB on a third-octave grid (40 Hz - 12.8 kHz), for matching tone."""
    hop = n // 2
    S = np.zeros(n // 2 + 1)
    for i in range(0, max(1, len(x) - n), hop):
        S += np.abs(np.fft.rfft(x[i:i + n] * np.hanning(n))) ** 2
    f = np.fft.rfftfreq(n, 1 / SR)
    centres = 40 * 2 ** (np.arange(26) / 3)
    env = np.array([10 * np.log10(S[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].mean() + 1e-12) for c in centres])
    return centres, env


def denoise(x, noise, amount=1.5, floor=0.15, n=4096):
    """Spectral subtraction: the steady hiss of a quiet take (its profile measured from `noise`, a stretch
    with no engine or only a faint one) taken out of every frame, never below `floor` of the frame."""
    hop = n // 4; w = np.hanning(n)
    prof = np.zeros(n // 2 + 1); cnt = 0
    for i in range(0, len(noise) - n, hop):
        prof += np.abs(np.fft.rfft(noise[i:i + n] * w)); cnt += 1
    prof /= max(cnt, 1)
    out = np.zeros(len(x) + n); norm = np.zeros(len(x) + n)
    xp = np.concatenate([x, np.zeros(n)])
    for i in range(0, len(x), hop):
        X = np.fft.rfft(xp[i:i + n] * w)
        mag = np.abs(X)
        g = np.maximum(1 - amount * prof / (mag + 1e-12), floor)
        out[i:i + n] += np.fft.irfft(X * g, n) * w; norm[i:i + n] += w * w
    return out[:len(x)] / np.maximum(norm[:len(x)], 1e-6)


def match_tone(x, target, strength=0.7, limit=9.0):
    """EQ a recording toward another's tone (third-octave long-term spectra, smooth, +-limit dB), so an
    engine's idle, pulling and coasting layers sound like one engine. Zero-phase, by FFT over the take."""
    c, ex = envelope(x)
    _, et = target
    d = (et - et.mean()) - (ex - ex.mean())
    d = np.convolve(np.pad(d, 1, mode='edge'), np.ones(3) / 3, 'valid')
    d = np.clip(d * strength, -limit, limit)
    X = np.fft.rfft(x)
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = np.interp(np.log2(np.maximum(f, 20)), np.log2(c), d)
    return np.fft.irfft(X * 10 ** (g / 20), len(x))



def build_engine(name, spec, cache):
    pieces, rows = [], []
    pos = 0
    win = 0.16
    tone = None
    if spec['idle']:
        fs, a, b, rpm = spec['idle']
        x = highpass(load(fs, cache), 20.0)
        if fs in spec.get('denoise', {}):  # hiss profile from a stretch of the same take with no engine
            na, nb = spec['denoise'][fs]
            x = denoise(x, x[int(na * SR):int(nb * SR)])
        x = x[int(a * SR):int(b * SR)]
        if spec.get('idle_match'):  # an idle EQ'd toward the take its revs borrow, so the two join
            rfs, ra, rb, strength = spec['idle_match']
            ref = highpass(load(rfs, cache), 20.0)[int(ra * SR):int(rb * SR)]
            x = match_tone(x, envelope(ref), strength, 14)
        write(f'engines/{name}_idle', level(make_loop(x, 0.3), 'loop'))
        if spec.get('match'):  # the other takes are EQ'd toward the idle's tone
            tone = envelope(x)
    sources = {}  # each take loaded (and tone-matched) once
    if spec.get('borrow'):
        src, ratio = spec['borrow']
        with open(os.path.join(OUT, 'engines', f'{name}.txt'), 'w') as f:
            f.write(f'# {name}: real idle in engines/{name}_idle.flac; grains borrowed from {src}, retuned x{ratio}\n')
            f.write(f"idle {spec['idle'][3]}\nborrow {src} {ratio}\n")
        return [(0, 0, spec['idle'][3], 0)]
    for p in spec['points']:
        if p[0] == 'track':  # ('track', fs, a, e, f0 Hz at a, rpm per Hz, load 1/0/'auto')
            _, fs, a, b, f0, k, load_mode = p
            if fs not in sources:
                src = highpass(load(fs, cache), 20.0)
                if fs in spec.get('denoise', {}):  # (start, end) of a stretch that is only hiss
                    na, nb = spec['denoise'][fs]
                    src = denoise(src, src[int(na * SR):int(nb * SR)])
                if tone is not None and fs != spec['idle'][0]:
                    src = match_tone(src, tone, spec['match'], spec.get('match_limit', 9))
                sources[fs] = src
            src = sources[fs]
            found, line = track_points(src, a, b, f0, k, load_mode, win=float(os.environ.get('ENGINE_WIN', spec.get('win', 0.8))), wobble=float(os.environ.get('ENGINE_WOBBLE', spec.get('wobble', 0.2))))
            for (t0, t1, rpm, lf) in thin(found, float(os.environ.get('ENGINE_GAP', spec.get('gap', 0.1)))):
                seg = flatten(src, t0, t1, line)
                rows.append((pos / SR, len(seg) / SR, rpm, lf))
                pieces.append(seg); pos += len(seg)
            continue
        mode, fs, a, b, rpm, loadflag = p[:6]
        x = load(fs, cache)[int(a * SR):int(b * SR)]
        x = highpass(x, 20.0)
        if mode == 'steady':
            seg = x
            rows.append((pos / SR, len(seg) / SR, rpm, loadflag))
            pieces.append(seg); pos += len(seg)
            continue
        r, hop = ramp_ratio(x)
        anchor = p[6]
        # Only the rising part (from the lowest point to the highest after it).
        lo = int(np.argmin(r[:max(1, int(np.argmax(r)))])) if np.argmax(r) > 0 else 0
        hi = lo + int(np.argmax(r[lo:]))
        scale = rpm / (r[hi] if anchor == 'end' else r[lo])
        grid = r[lo] * scale
        while grid <= r[hi] * scale * 1.001:
            j = lo + int(np.argmax(r[lo:hi + 1] * scale >= grid))
            c = int(j * hop * SR + 2048)  # the spectrum frame's middle
            s0 = max(0, min(len(x) - int(win * SR), c - int(win * SR / 2)))
            seg = x[s0:s0 + int(win * SR)]
            rows.append((pos / SR, len(seg) / SR, float(r[j] * scale), loadflag))
            pieces.append(seg); pos += len(seg)
            grid *= 1.06
    # Where one load's recordings stop short of the other's, borrow the other's windows (same audio)
    # rather than pitch one window up too far.
    for which in (1, 0):
        mine = [r[2] for r in rows if r[3] == which]
        if not mine:
            continue
        lo, hi = min(mine), max(mine)
        rows += [(st, ln, rpm, which) for (st, ln, rpm, lf) in list(rows)
                 if lf != which and (rpm > hi * 1.03 or rpm < lo / 1.03)]
    allx = np.concatenate(pieces)
    allx = allx * (10 ** (-3 / 20) / (np.abs(allx).max() + 1e-12))
    # level each point to the same loudness, so the crossfades don't pump
    for (st, ln) in sorted({(r[0], r[1]) for r in rows}):
        s0, s1 = int(st * SR), int((st + ln) * SR)
        rms = np.sqrt(np.mean(allx[s0:s1] ** 2)) + 1e-9
        allx[s0:s1] *= min(0.12 / rms, 16.0)
    allx = np.clip(allx, -1, 1)
    write(f'engines/{name}', allx)
    with open(os.path.join(OUT, 'engines', f'{name}.txt'), 'w') as f:
        f.write(f'# {name}: grain windows in engines/{name}.flac. start_s length_s rpm load(1 on, 0 off)\n')
        if spec['idle']:
            f.write(f"idle {spec['idle'][3]}\n")
        if spec.get('body'):  # low dB, high dB, drive, idle loudness (CarAudio's weight for big engines)
            f.write('body ' + ' '.join(f'{v:g}' for v in spec['body']) + '\n')
        for st, ln, rpm, lf in sorted(rows, key=lambda r: (r[3], r[2])):
            f.write(f'point {st:.4f} {ln:.4f} {rpm:.0f} {lf}\n')
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--cache', default=os.path.expanduser('~/.cache/redline-sounds'))
    ap.add_argument('--only', default='')
    args = ap.parse_args()
    key = os.environ.get('FREESOUND_API_KEY', '')
    os.makedirs(args.cache, exist_ok=True)
    meta_path = os.path.join(args.cache, 'meta.json')
    meta = json.load(open(meta_path)) if os.path.exists(meta_path) else {}
    only = tuple(o for o in args.only.split(',') if o) or ('',)
    ids = {t.fs for n, _, takes in SOUNDS for t in takes if n.startswith(only)}
    if not args.only or any(n.startswith(only) and k == 'conv' for n, k, _ in SOUNDS):
        ids.add(CONV_SOURCE.fs)
    for n, e in ENGINES.items():
        if args.only and not ('engines/' + n).startswith(only):
            continue
        ids |= {p[1] for p in e['points']}
        if e['idle']:
            ids.add(e['idle'][0])
    missing = [i for i in ids if str(i) not in meta or not os.path.exists(os.path.join(args.cache, f'{i}.ogg'))]
    if missing:
        if not key:
            raise SystemExit('Set FREESOUND_API_KEY (https://freesound.org/apiv2/apply) to download the recordings')
        fetch_all(ids, args.cache, key, meta)
        json.dump(meta, open(meta_path, 'w'), indent=1)
    used = {}
    for name, kind, takes in SOUNDS:
        if args.only and not name.startswith(only):
            continue
        files = build_sound(name, kind, takes, args.cache)
        for t in takes:
            used.setdefault(t.fs, set()).add(name)
        if kind == 'conv':
            used.setdefault(CONV_SOURCE.fs, set()).add(name)
        print(f'{name}: {len(files)} file(s)')
    for name, spec in ENGINES.items():
        if args.only and not ('engines/' + name).startswith(only):
            continue
        rows = build_engine(name, spec, args.cache)
        if spec.get('borrow'):
            used.setdefault(spec['idle'][0], set()).add('engines/' + name)
            print(f'engines/{name}: idle + borrowed {spec["borrow"][0]}')
            continue
        for p in spec['points']:
            used.setdefault(p[1], set()).add('engines/' + name)
        if spec['idle']:
            used.setdefault(spec['idle'][0], set()).add('engines/' + name)
        print(f'engines/{name}: {len(rows)} points, rpm {min(r[2] for r in rows):.0f}-{max(r[2] for r in rows):.0f}')
    if not args.only:
        write_credits(used, meta)


# The street dice sounds: cut by build_dice_sounds.py from packs that aren't on Freesound, so kept here.
DICE_CREDITS = [
    '| dice/clack, dice/shake, dice/grab | [2 dice roll (29 throws)](https://opengameart.org/content/2-dice-roll-29-throws) | RPG | [CC0](http://creativecommons.org/publicdomain/zero/1.0/) |',
    '| dice/bills | [Counting Money faster (bills).wav](https://freesound.org/people/contadordehistoriascast/sounds/407137/) | contadordehistoriascast | [CC0](http://creativecommons.org/publicdomain/zero/1.0/) |',
]


def write_credits(used, meta):
    lines = ['# Sound credits', '',
             'Every sound in Redline is cut from a **real recording** (no synthesiser, no generated tones;',
             'only the police radio voices are text-to-speech). The recordings come from',
             '[Freesound](https://freesound.org) under **CC0** (public domain) or **CC BY** (free for',
             'commercial use, with credit). Never NC. They were cut, levelled and looped by',
             '`tools/sounds/build_sounds.py` from the Freesound high-quality previews.',
             'The street dice sounds are the exception: the dice come from two CC0 packs (the last rows) and the',
             'banknotes from a Freesound preview; all cut by `tools/sounds/build_dice_sounds.py`.', '',
             '| Used for | Recording | By | Licence |', '|---|---|---|---|']
    for fs in sorted(used, key=lambda i: sorted(used[i])[0]):
        m = meta[str(fs)]
        lic = 'CC0' if 'zero' in m['license'] else ('CC BY 4.0' if '4.0' in m['license'] else 'CC BY 3.0')
        lic = f"[{lic}]({m['license']})"
        name = m['name'].replace('|', '/')
        lines.append(f"| {', '.join(sorted(used[fs]))} | [{name}]({m['url']}) | {m['username']} | {lic} |")
    lines += DICE_CREDITS
    open(os.path.join(OUT, 'CREDITS.md'), 'w').write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
