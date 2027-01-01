"""Cuts the airliners' sounds (assets/sounds/aircraft/*.flac) out of real recordings on Freesound.

Every sound here is a real recording of a real jet airliner, only cut, faded, levelled and
looped (the game then pitches and mixes them by engine thrust, see game/src/aircraft/AircraftAudio).
Sources (CC0 or CC BY 4.0; the high-quality previews download without an account from
https://cdn.freesound.org/previews/..., see each page):

  jet_idle      393840 "jet_737_landtaxi.wav" by relwin (CC BY 4.0)                          https://freesound.org/s/393840/
                a 737 taxiing past at San Diego: the turbofan whine at idle and taxi thrust
  jet_roar      219466 "Jet Takeoff 1.WAV" by bigpickle51 (CC0)                              https://freesound.org/s/219466/
                an airliner at take-off thrust passing the recordist
  cabin_taxi    268933 "Boeing 767 take-off from Heathrow Airport (internal - business class)"
                by icmusic (CC0)                                                              https://freesound.org/s/268933/
                taxiing (40-92 s), take-off roll at full thrust (113-152 s), climb (204-250 s)
  cabin_thrust  same recording, take-off thrust
  cabin_climb   same recording, climb thrust
  cabin_cruise  188810 "Aircraft (747-400), Interior, Midflight" by anscenic (CC BY 4.0)       https://freesound.org/s/188810/
  touchdown     845955 "Landing - Cabin Ambience" by ElevatorFan2020 (CC0)                     https://freesound.org/s/845955/
                an A321's touchdown and reverse thrust, heard in the cabin (153-170 s)

The propeller airships' (and later the light aircraft's) piston engines:

  prop_idle     437757 "G03-09-Light Plane Cessna Idles.wav" by craigsmith (CC0)              https://freesound.org/s/437757/
                a Cessna L-19's flat-six idling, close by
  prop_power    437756 "G03-08-Light Plane Cessna Lands.wav" by craigsmith (CC0)              https://freesound.org/s/437756/
                the same aircraft's engine run up (38-68 s)
  gondola_cruise 444940 "PLANE_CESSNA152_FLIGHT.wav" by keng-wai-chane-chick-te (CC0)       https://freesound.org/s/444940/
                a Cessna 152's cabin in flight at cruise power (20-110 s)
  gondola_low   same recording, the power back (123-177 s)

Put the previews in one folder named <id>.mp3, then (needs numpy and ffmpeg):

    python3 tools/sounds/build_aircraft_sounds.py PREVIEWS_DIR assets/sounds/aircraft
"""
import os
import subprocess
import sys

import numpy as np

R = 44100

# name: (kind, freesound id, start s, end s). kind loop = seamless loop, shot = a one-shot.
CUTS = {
    'jet_idle': ('loop', 393840, 14.0, 48.0),
    'jet_roar': ('loop', 219466, 7.6, 12.8),
    'cabin_taxi': ('loop', 268933, 40.0, 92.0),
    'cabin_thrust': ('loop', 268933, 113.0, 152.0),
    'cabin_climb': ('loop', 268933, 204.0, 250.0),
    'cabin_cruise': ('loop', 188810, 0.5, 67.5),
    'touchdown': ('shot', 845955, 153.0, 170.0),
    'prop_idle': ('loop', 437757, 4.0, 34.0),
    'prop_power': ('loop', 437756, 40.0, 66.0),
    'gondola_cruise': ('loop', 444940, 20.0, 110.0),
    'gondola_low': ('loop', 444940, 123.0, 177.0),
}
# Only these (when named after the folders): python3 build_aircraft_sounds.py SRC OUT prop_idle prop_power ...
ONLY = set(sys.argv[3:])


def load(sid):
    raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', os.path.join(src, f'{sid}.mp3'), '-ac', '1',
                          '-ar', str(R), '-f', 'f32le', '-'], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def save(name, x):
    path = os.path.join(out, name + '.flac')
    subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(R), '-ac', '1', '-i', '-',
                    '-sample_fmt', 's16', '-compression_level', '12', path],
                   input=np.clip(x, -1, 1).astype(np.float32).tobytes(), check=True)


def make_loop(x, xfade):
    """Seamless loop: the tail is crossfaded (equal power) into the head."""
    n = int(xfade * R)
    body, tail = x[:-n].copy(), x[-n:]
    t = np.linspace(0, 1, n)
    body[:n] = body[:n] * np.sin(t * np.pi / 2) + tail * np.cos(t * np.pi / 2)
    return body


def fade(x, head, tail):
    x = x.copy()
    a, b = int(head * R), int(tail * R)
    if a:
        x[:a] *= np.linspace(0, 1, a)
    if b:
        x[-b:] *= np.linspace(1, 0, b)
    return x


src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
for name, (kind, sid, a, b) in CUTS.items():
    if ONLY and name not in ONLY:
        continue
    x = load(sid)[int(a * R):int(b * R)]
    x = x - x.mean()
    if kind == 'loop':
        x = make_loop(x, min(2.0, (b - a) * 0.25))
        rms = np.sqrt(np.mean(x ** 2)) + 1e-12
        x = x * (10 ** (-18 / 20) / rms)  # loops levelled alike; the game sets each one's loudness
        peak = np.abs(x).max()
        if peak > 0.95:
            x *= 0.95 / peak
    else:
        x = fade(x, 0.3, 1.5)
        x = x * (10 ** (-1 / 20) / (np.abs(x).max() + 1e-12))
    save(name, x)
    print(f'{name}: {len(x) / R:.1f} s from {sid}')
