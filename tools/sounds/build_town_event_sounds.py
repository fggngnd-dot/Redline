"""Cuts the sounds of Springfield's dated events (assets/sounds/town/*.flac) out of real recordings.

Every sound is a recording, only cut, filtered, levelled and joined end to start so it loops.

  snake_charmer    520229 "Jamaa El Fna SnakeCharmer Marrakesh 5.1" by blaukreuz: a real snake charmer's
                   ghaita, through the band a 1950s loudspeaker horn passes. CC0  https://freesound.org/s/520229/
  hoedown_1        "Buckin' Mule", Gid Tanner (fiddle), Riley Puckett (guitar), New York, 8 March 1924
  hoedown_2        "Hen Cackle", the same two, the same day. Both from the Library of Congress National Jukebox,
                   and in the public domain in the United States since 1 January 2025 (published 1924).
                   https://www.loc.gov/item/jukebox-673243/  https://www.loc.gov/item/jukebox-673235/
  applause_1       795933 "400 people applauding a theatre show" by Sadiquecat. CC0  https://freesound.org/s/795933/
  applause_2       656691 "applause-30-people-auditorium.wav" by michaelbesaw. CC0   https://freesound.org/s/656691/
  theater_murmur   850562 "Walla Teatro" by Mariayolanda511. CC0                     https://freesound.org/s/850562/

Put the Freesound previews (https://cdn.freesound.org/previews/...-hq.mp3) in one folder as <id>.mp3 and the
Jukebox masters (.wav, linked from the pages above) as 673243.wav and 673235.wav, then (needs numpy and ffmpeg):

    python3 tools/sounds/build_town_event_sounds.py RECORDINGS_DIR assets/sounds/town
"""
import os
import subprocess
import sys

import numpy as np

src, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)


def load(name, rate, filters, start=0.0, length=None):
    cut = ["-ss", str(start)] + (["-t", str(length)] if length else [])
    raw = subprocess.run(["ffmpeg", "-v", "error", *cut, "-i", os.path.join(src, name), "-af", filters, "-ac", "1", "-ar", str(rate),
                          "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).copy()


def save(name, x, rate, rms, peak=0.89):
    x = x * (rms / max(1e-6, float(np.sqrt((x ** 2).mean()))))
    x = np.tanh(x / peak) * peak  # rounds off the odd click or clap, leaves the rest alone
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(rate), "-ac", "1", "-i", "-", "-c:a", "flac", "-sample_fmt",
                    "s16", os.path.join(out, name + ".flac")], input=x.astype(np.float32).tobytes(), check=True)
    print(f"{name}: {len(x) / rate:.1f} s")


def loop(x, rate, seconds):
    """Its end faded into its start, so it goes round without a seam."""
    n = int(rate * seconds)
    k = np.linspace(0.0, 1.0, n)
    return np.concatenate([x[-n:] * np.sqrt(1.0 - k) + x[:n] * np.sqrt(k), x[n:-n]])


def ends(x, rate, head, tail):
    h, t = int(rate * head), int(rate * tail)
    x = x.copy()
    x[:h] *= np.linspace(0.0, 1.0, h)
    x[-t:] *= np.linspace(1.0, 0.0, t) ** 2
    return x


save("snake_charmer", loop(load("520229.mp3", 24000, "highpass=f=320,highpass=f=320,lowpass=f=4200"), 24000, 2.0), 24000, 0.16)
# The old records: rumble and hiss off, the rest as it was cut.
RECORD = "adeclick,highpass=f=110,afftdn=nr=14:nf=-32:tn=1,lowpass=f=6500"
for name, sid, length in (("hoedown_1", "673243.wav", 166), ("hoedown_2", "673235.wav", 178)):
    save(name, ends(load(sid, 22050, RECORD, 2.0, length), 22050, 0.3, 1.5), 22050, 0.14)
save("applause_1", ends(load("795933.mp3", 32000, "highpass=f=90", 0.0, 24), 32000, 0.4, 5.0), 32000, 0.12)
save("applause_2", ends(load("656691.mp3", 32000, "highpass=f=90"), 32000, 0.05, 2.0), 32000, 0.12)
save("theater_murmur", loop(load("850562.mp3", 24000, "highpass=f=90"), 24000, 3.0), 24000, 0.09)
