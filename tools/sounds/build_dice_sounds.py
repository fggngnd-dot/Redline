"""Cuts the street dice sounds (assets/sounds/dice/*.flac) out of three CC0 recordings.

All download without an account or an API key:
  * "2 dice roll (29 throws)" by RPG     https://opengameart.org/content/2-dice-roll-29-throws
  * "Casino Audio" by Kenney             https://opengameart.org/content/54-casino-sound-effects-cards-dice-chips
  * "Counting Money faster (bills).wav" by contadordehistoriascast, real notes counted by hand in a studio:
    the high-quality preview, https://cdn.freesound.org/previews/407/407137_7939334-hq.mp3
    (the sound's page: https://freesound.org/people/contadordehistoriascast/sounds/407137/)
Unpack the packs into two folders, then (Blender is used only for its Python, which
brings numpy and the `aud` sound reader/writer):

  blender -b --factory-startup --python tools/sounds/build_dice_sounds.py -- THROWS_DIR CASINO_DIR BILLS_MP3 assets/sounds/dice

The game plays one clack for every bounce the physics reports, so the throws are
cut into their single knocks; nothing is synthesised, only cut, faded and levelled.
"""
import glob
import os
import sys

import aud
import numpy as np

throws, casino, bills, out = sys.argv[sys.argv.index('--') + 1:][:4]
os.makedirs(out, exist_ok=True)
RATE = 44100


def load(path, rate=RATE):
    s = aud.Sound(path)
    assert s.specs[0] == rate, path
    x = s.data()
    return (x.mean(axis=1) if x.ndim > 1 else x).astype(np.float32)


def save(name, x, peak, rate=RATE):
    x = x * (peak / max(1e-6, float(np.abs(x).max())))
    snd = aud.Sound.buffer(x.reshape(-1, 1).astype(np.float32), rate)
    path = os.path.join(out, name + '.flac')
    if os.path.exists(path):
        os.remove(path)
    snd.write(path, rate, aud.CHANNELS_MONO, aud.FORMAT_S16, aud.CONTAINER_FLAC, aud.CODEC_FLAC)


def fade(x, head, tail, rate=RATE):
    h, t = int(head * rate), int(tail * rate)
    x = x.copy()
    x[:h] *= np.linspace(0.0, 1.0, h)
    x[-t:] *= np.linspace(1.0, 0.0, t) ** 2
    return x


# Single knocks: an onset with clear air before it and at least 75 ms before the next.
knocks = []
for path in sorted(glob.glob(os.path.join(throws, '*.wav'))):
    x = load(path)
    hop = int(RATE * 0.002)
    n = len(x) // hop
    e = np.sqrt((x[:n * hop].reshape(n, hop) ** 2).mean(axis=1))
    onsets = [i for i in range(4, n) if e[i] > 0.02 and e[i] > 2.2 * e[i - 4:i].max()]
    for k, i in enumerate(onsets):
        end = onsets[k + 1] if k + 1 < len(onsets) else n
        if (end - i) * 0.002 < 0.075:
            continue
        a = max(0, i * hop - int(0.002 * RATE))
        b = min(len(x), min(end * hop - int(0.004 * RATE), a + int(0.16 * RATE)))
        cut = x[a:b]
        tail = float(np.sqrt((cut[-hop * 4:] ** 2).mean()))
        knocks.append((float(np.abs(cut).max()) / (tail + 1e-4), cut))
knocks.sort(key=lambda k: -k[0])  # cleanest (most decayed) first
for i, (_, cut) in enumerate(knocks[:14]):
    save(f'clack_{i + 1}', fade(cut, 0.001, 0.02), 0.8)

# Two dice rattled in a closed hand, and picked up.
for src, name, count, peak in (('dice-shake', 'shake', 3, 0.8), ('dice-grab', 'grab', 2, 0.7)):
    for i in range(1, count + 1):
        x = load(os.path.join(casino, 'Audio', f'{src}-{i}.ogg'))
        loud = np.nonzero(np.abs(x) > 0.01)[0]
        x = x[max(0, loud[0] - 200):loud[-1] + 1]
        save(f'{name}_{i}', fade(x, 0.003, 0.03), peak)
print(f'{len(knocks)} clean knocks found, {min(14, len(knocks))} kept')

# Banknotes put down: one to three notes flicked off a wad, cut from nine seconds of
# money being counted (48 kHz; the game resamples as it loads). A quiet recording,
# so onsets are found against its own floor.
BR = 48000
x = load(bills, BR)
hop = int(BR * 0.005)
n = len(x) // hop
e = np.sqrt((x[:n * hop].reshape(n, hop) ** 2).mean(axis=1))
floor = np.percentile(e, 20)
on = [i for i in range(6, n) if e[i] > 6 * floor and e[i] > 1.8 * e[i - 6:i].max()]
groups, cur = [], [on[0]]
for a, b in zip(on, on[1:]):
    if (b - a) * hop / BR > 0.12:
        groups.append(cur)
        cur = []
    cur.append(b)
groups.append(cur)
clips = []  # (start s, end s, flicks), cut: a run of flicks, ending in quiet or before the next
for g in groups:
    for k in (1, 2, 3, 4):
        for st in range(0, len(g) - k + 1, k):
            i0, i1 = g[st], g[st + k - 1]
            a = max(0, i0 * hop - int(0.012 * BR))
            nxt = (g[st + k] * hop - int(0.01 * BR)) if st + k < len(g) else min(len(x), i1 * hop + int(0.25 * BR))
            b = min(nxt, i1 * hop + int(0.30 * BR))
            if b - a >= int(0.08 * BR):
                clips.append((a / BR, b / BR, k, x[a:b]))
# Eight of them: mostly one or two notes, one handful; no two from the same moment.
picks, used = [], []
for want in (1, 2, 1, 3, 1, 2, 1, 1):
    for a, b, k, c in clips:
        if k == want and all(abs(a - u) > 0.2 for u in used) and (k > 1 or (b - a) > 0.15):
            picks.append(c)
            used.append(a)
            break
for i, c in enumerate(picks):
    save(f'bills_{i + 1}', fade(c, 0.004, 0.04, BR), 0.6, BR)
print(f'{len(on)} flicks of notes found, {len(picks)} bill sounds cut')
