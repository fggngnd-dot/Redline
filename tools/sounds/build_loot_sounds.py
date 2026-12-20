"""Cuts the valuables' sounds (assets/sounds/loot/*.flac) out of CC0 recordings on Freesound.

Every sound here is a real recording, only cut, faded and levelled (and, in the game,
pitched a little per hit). Sources (all CC0; the high-quality previews download without an
account from https://cdn.freesound.org/previews/..., see each sound's page):

  coin    17502  "Coin dropping.wav" by Jace                         https://freesound.org/s/17502/
          510735 "Coin dropped on table 5" by HoseNoseSounds          https://freesound.org/s/510735/
  coins   363090 "Coins Being Dropped-Assorted" by TheWoodlandNomad   https://freesound.org/s/363090/
  bar     829195 "dumbell" by j1987 (iron set down hard)              https://freesound.org/s/829195/
          213124 "Iron Bar Drop onto Wood & Straw Floor" by dkudos    https://freesound.org/s/213124/
  ring    453329 "metal bar drop on pile.flac" by kyles               https://freesound.org/s/453329/
  chain   516917 "chain bounce.wav" by mariethompson                  https://freesound.org/s/516917/
          431156 "Rattling_chain_necklace_01.wav" by _Stregone_       https://freesound.org/s/431156/
  bead    345511 "Beads Falling Onto Wood.wav" by juliansmart         https://freesound.org/s/345511/
  paper   205911 "Papers falling.wav" by EmiLeigh                     https://freesound.org/s/205911/
          46625  "dropping and sliding paper.wav" by 123jorre456      https://freesound.org/s/46625/
  bag     438988 "Large duffel bag drop" by vintage2005               https://freesound.org/s/438988/
          213912 "DropBagOnWoodenFloor.wav" by jakobhandersen         https://freesound.org/s/213912/

Put the previews in one folder named <id>.mp3, then (needs numpy and ffmpeg):

    python3 tools/sounds/build_loot_sounds.py PREVIEWS_DIR assets/sounds/loot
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


def fade(x, head, tail):
    h, t = max(1, int(head * R)), max(1, int(tail * R))
    x = x.copy()
    x[:h] *= np.linspace(0.0, 1.0, h)
    x[-t:] *= np.linspace(1.0, 0.0, t) ** 2
    return x


def energy(x):
    n = len(x) // HOP
    return np.sqrt((x[:n * HOP].reshape(n, HOP) ** 2).mean(axis=1))


def hits(x, min_gap=0.06, rise=2.0, floor_k=6.0, least=0.01):
    """Onsets: a jump in loudness over the recording's own floor, merged within min_gap."""
    e = energy(x)
    floor = np.percentile(e, 20)
    on = [i for i in range(6, len(e)) if e[i] > max(floor_k * floor, least) and e[i] > rise * e[i - 6:i].max()]
    merged = []
    for i in on:
        if not merged or (i - merged[-1]) * 0.005 > min_gap:
            merged.append(i)
    return [(i * HOP, float(e[i:i + 8].max())) for i in merged]


def cut(x, start, length, until=None):
    """From just before an onset, for `length` s or until the next one (less a little)."""
    a = max(0, start - int(0.003 * R))
    b = min(len(x), a + int(length * R))
    if until is not None:
        b = min(b, until - int(0.004 * R))
    return x[a:b]


def singles(sid, length, count, skip=(), min_gap=0.06, least=0.01, clean=0.12):
    """The cleanest separate hits of a recording: those with `clean` s of quiet before the next."""
    x = load(sid)
    hs = hits(x, min_gap=min_gap, least=least)
    found = []
    for k, (at, pk) in enumerate(hs):
        nxt = hs[k + 1][0] if k + 1 < len(hs) else len(x)
        if round(at / R, 2) in skip or (nxt - at) / R < clean:
            continue
        c = cut(x, at, length, nxt)
        if len(c) < int(0.04 * R):
            continue
        found.append((pk, c))
    found.sort(key=lambda f: -f[0])
    return [c for _, c in found[:count]]


made = {}


def keep(name, clips, peak, head=0.001, tail=0.03):
    for i, c in enumerate(clips):
        save(f"{name}_{i + 1}", fade(c, head, min(tail, len(c) / R * 0.4)), peak)
    made[name] = len(clips)


# A coin landing: one strike and its ring.
keep("coin", singles(17502, 0.45, 5) + singles(510735, 0.4, 3, least=0.02), 0.7)
# A handful of coins at once (bright, many small strikes).
keep("coins", singles(363090, 0.9, 5, clean=0.4), 0.6, tail=0.15)
# Bullion: a dull, heavy knock (dense metal on stone), short ring.
keep("bar", singles(829195, 0.5, 5, least=0.05, clean=0.3) + singles(213124, 0.6, 1, least=0.05), 0.85, tail=0.08)
# Silver and steel ringing on metal.
keep("ring", singles(453329, 0.7, 4, least=0.1, clean=0.25), 0.7, tail=0.12)
# Chains: a heavy curb chain bouncing, and a fine necklace rattling.
keep("chain", singles(516917, 0.45, 5, least=0.05, clean=0.2), 0.65, tail=0.1)
keep("necklace", singles(431156, 0.35, 4, least=0.05, clean=0.18), 0.55, tail=0.08)
# Beads (pearls, stones, small hard bits) clicking down on wood.
keep("bead", singles(345511, 0.18, 8, least=0.005, min_gap=0.04, clean=0.1), 0.5, tail=0.04)
# Paper: sheets landing and sliding.
paper = singles(205911, 0.5, 2, least=0.05, clean=0.15)
x = load(46625)
x = x / max(1e-6, float(np.abs(x).max()))
pk = int(np.argmax(np.abs(x)))  # the sheet landing, after its slide
paper.append(x[max(0, pk - int(0.12 * R)):min(len(x), pk + int(0.45 * R))])
keep("paper", paper, 0.45, head=0.004, tail=0.1)
# Bags dropped: a full duffel thumping down.
keep("bag", singles(438988, 0.8, 1, least=0.05) + singles(213912, 0.7, 3, least=0.1, clean=0.4), 0.8, tail=0.15)
for k, n in made.items():
    print(f"{k}: {n}")
