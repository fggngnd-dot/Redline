"""Cuts the equipment's sounds (assets/sounds/gear/*.flac) out of CC0 recordings on Freesound.

Every sound here is a real recording, only cut, faded and levelled (and, in the game,
pitched a little per use). Sources (all CC0, Creative Commons 0; the high-quality previews
download without an account from https://cdn.freesound.org/previews/..., see each page):

  click     690300 "Flashlight Switch Click" by Ralph0o7                         https://freesound.org/s/690300/
            502506 "Small_Flashlight_Click_on_Fast.wav" by Rudmer_Rotteveel      https://freesound.org/s/502506/
            770346 "flashlightClick" by quetum                                   https://freesound.org/s/770346/
  shutter   720702 "Leica_M11_Shutter_burst_dry_sound" by TSP-Talk               https://freesound.org/s/720702/
            157812 "DSLR Camera Click" by akonze                                 https://freesound.org/s/157812/
  zoom      154795 "Zoom Camera" by sheepfilms                                   https://freesound.org/s/154795/
  zipper    412551 "zipper closing.wav" by hmilleo                               https://freesound.org/s/412551/
            829758 "Opening & closing zipper on a bag" by randbsoundbites        https://freesound.org/s/829758/
  cloth     435289 "Cloth Rustle 3.wav" by zazz.sound.design                     https://freesound.org/s/435289/
  latex     569533 "Rubber Mask Stretch, Wet.wav" by bmacphail                   https://freesound.org/s/569533/
  phones    415784 "RemovingHeadphones.wav" by tabiCATcreations                  https://freesound.org/s/415784/
  lighter   838151 "Zippo lighter open & close #2" by RSSC                       https://freesound.org/s/838151/
            700894 "Zippo Strike Close" by magnuscarlssen                        https://freesound.org/s/700894/
  equip     635880 "Tool Belt.wav" by emmanuel_rojas                             https://freesound.org/s/635880/
  raise     481078 "Binoculars and dangling strap - Foley" by khenshom           https://freesound.org/s/481078/
  beep      875010 "Digital watch beep" by cb9382                                https://freesound.org/s/875010/
  switch    556636 "Toggle switch On Off" by cookies+policy                      https://freesound.org/s/556636/
            423957 "Toggle Switch" by pillwave                                   https://freesound.org/s/423957/
  velcro    536231 "Velcro Pull 01" by Rudmer_Rotteveel                          https://freesound.org/s/536231/
  wrapper   590221 "candyWrapper" by MrFossy                                     https://freesound.org/s/590221/
  bag       272484 "Fast_pickup_duffel_bag.wav" by Ferguido                      https://freesound.org/s/272484/
  detector  414366 "Metal Detector Beeping" by Amazing_Brick_Movies              https://freesound.org/s/414366/
  dig_sand  651294 "Digging in wet course sand (raw file)" by f3bbbo             https://freesound.org/s/651294/
  dig_soil  696531 "Digging Into Soft Soil with Small Trowell.wav" by dhallcomposer https://freesound.org/s/696531/
            675977 "S04-30 Digging with shovel; poking ground.wav" by craigsmith https://freesound.org/s/675977/

Put the previews in one folder named <id>.mp3, then (needs numpy and ffmpeg):

    python3 tools/sounds/build_gear_sounds.py PREVIEWS_DIR assets/sounds/gear
"""
import os
import subprocess
import sys

import numpy as np

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
R = 44100
HOP = int(R * 0.005)


def load(sid):
    raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", os.path.join(src, f"{sid}.mp3"), "-ac", "1", "-ar", str(R), "-f", "f32le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).copy()


def save(name, x, peak):
    x = x * (peak / max(1e-6, float(np.abs(x).max())))
    path = os.path.join(out, name + ".flac")
    subprocess.run(["ffmpeg", "-v", "quiet", "-y", "-f", "f32le", "-ar", str(R), "-ac", "1", "-i", "-", "-c:a", "flac", "-sample_fmt", "s16",
                    path], input=x.astype(np.float32).tobytes(), check=True)
    print(f"{name}: {len(x) / R:.2f} s")


def fade(x, head, tail):
    h, t = max(1, int(head * R)), max(1, int(tail * R))
    x = x.copy()
    h, t = min(h, len(x) // 2), min(t, len(x) // 2)
    x[:h] *= np.linspace(0.0, 1.0, h)
    x[-t:] *= np.linspace(1.0, 0.0, t) ** 2
    return x


def energy(x):
    n = len(x) // HOP
    return np.sqrt((x[:n * HOP].reshape(n, HOP) ** 2).mean(axis=1))


def events(x, count, gap=0.12, before=0.01, length=0.4, threshold=0.25):
    """The `count` strongest separate events (onsets above threshold x the loudest), cut from
    a little before each onset to `length` seconds after (shortened at the next one)."""
    e = energy(x)
    if not len(e):
        return []
    top = e.max()
    onsets = []
    i = 0
    while i < len(e):
        if e[i] > top * threshold and (i == 0 or e[i - 1] <= top * threshold):
            onsets.append(i)
            i += int(gap * R / HOP)
        else:
            i += 1
    # Loudest first, then back in time order.
    onsets = sorted(sorted(onsets, key=lambda k: -e[k:k + 20].max())[:count])
    cuts = []
    for k, o in enumerate(onsets):
        a = max(0, o * HOP - int(before * R))
        b = min(len(x), a + int(length * R))
        if k + 1 < len(onsets):
            b = min(b, onsets[k + 1] * HOP - int(0.005 * R))
        seg = x[a:b]
        if len(seg) > int(0.02 * R):
            cuts.append(fade(seg, 0.002, min(0.05, len(seg) / R * 0.3)))
    return cuts


def trim(x, threshold=0.02, pad=0.01):
    """The recording with the quiet head and tail cut off."""
    e = energy(x)
    loud = np.where(e > e.max() * threshold)[0]
    if not len(loud):
        return x
    a = max(0, loud[0] * HOP - int(pad * R))
    b = min(len(x), (loud[-1] + 1) * HOP + int(pad * 4 * R))
    return fade(x[a:b], 0.003, 0.04)


def window(x, start, length):
    a, b = int(start * R), int((start + length) * R)
    return fade(x[a:b], 0.004, min(0.06, length * 0.3))


def takes(name, clips, peak):
    for k, c in enumerate(clips):
        save(f"{name}_{k + 1}", c, peak)


# The flashlight's tail switch (and the empty click, pitched down in the game).
takes("click", [trim(load(690300)), trim(load(502506))] + events(load(770346), 1, length=0.2), 0.7)
# A mirrorless shutter (dry, mechanical) and a DSLR's.
takes("shutter", events(load(720702), 3, length=0.12, gap=0.06) + events(load(157812), 2, length=0.35), 0.8)
takes("zoom", events(load(154795), 2, length=0.5, threshold=0.2), 0.45)
takes("zipper", [trim(load(412551))] + events(load(829758), 1, length=1.4, threshold=0.3), 0.6)
cloth = load(435289)
takes("cloth", events(cloth, 4, length=0.7, gap=0.5, threshold=0.35), 0.55)
takes("latex", events(load(569533), 3, length=0.9, gap=0.6, threshold=0.3), 0.55)
takes("phones", [trim(load(415784))], 0.5)
takes("lighter_open", events(load(838151), 1, length=0.7, threshold=0.3) + events(load(700894), 1, length=0.8), 0.75)
takes("lighter_close", [x for x in events(load(838151), 2, length=0.5, threshold=0.3)[1:]], 0.7)
takes("equip", events(load(635880), 4, length=0.6, gap=0.4, threshold=0.3), 0.6)
takes("raise", events(load(481078), 4, length=0.6, gap=0.6, threshold=0.35), 0.5)
takes("beep", [trim(load(875010))], 0.35)
takes("switch", [trim(load(423957))] + events(load(556636), 2, length=0.18, threshold=0.3), 0.6)
takes("velcro", [trim(load(536231))], 0.6)
takes("wrapper", [trim(load(590221))], 0.5)
takes("bag", events(load(272484), 2, length=0.9, gap=0.6, threshold=0.3), 0.7)
# The metal detector's tone: a real detector's steady ~680 Hz note (the game pitches it by the
# target's conductivity and cuts it to the length of the pass over the target).
takes("detector", [window(load(414366), 9.36, 0.66), window(load(414366), 5.12, 0.62)], 0.5)
# Digging: a trowel in wet sand and in soft soil, a shovel poking the ground.
takes("dig_sand", events(load(651294), 4, length=0.7, gap=0.5, threshold=0.3), 0.55)
takes("dig_soil", events(load(696531), 3, length=0.8, gap=0.6, threshold=0.3) + events(load(675977), 1, length=0.8, threshold=0.3), 0.55)
