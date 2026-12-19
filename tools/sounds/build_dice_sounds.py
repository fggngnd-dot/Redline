"""Cuts the street dice sounds (assets/sounds/dice/*.flac) out of two CC0 packs.

Both download without an account or an API key:
  * "2 dice roll (29 throws)" by RPG     https://opengameart.org/content/2-dice-roll-29-throws
  * "Casino Audio" by Kenney             https://opengameart.org/content/54-casino-sound-effects-cards-dice-chips
Unpack them into two folders, then (Blender is used only for its Python, which
brings numpy and the `aud` sound reader/writer):

  blender -b --factory-startup --python tools/sounds/build_dice_sounds.py -- THROWS_DIR CASINO_DIR assets/sounds/dice

The game plays one clack for every bounce the physics reports, so the throws are
cut into their single knocks; nothing is synthesised, only cut, faded and levelled.
"""
import glob
import os
import sys

import aud
import numpy as np

throws, casino, out = sys.argv[sys.argv.index('--') + 1:][:3]
os.makedirs(out, exist_ok=True)
RATE = 44100


def load(path):
    s = aud.Sound(path)
    assert s.specs[0] == RATE, path
    return s.data().mean(axis=1).astype(np.float32)


def save(name, x, peak):
    x = x * (peak / max(1e-6, float(np.abs(x).max())))
    snd = aud.Sound.buffer(x.reshape(-1, 1).astype(np.float32), RATE)
    path = os.path.join(out, name + '.flac')
    if os.path.exists(path):
        os.remove(path)
    snd.write(path, RATE, aud.CHANNELS_MONO, aud.FORMAT_S16, aud.CONTAINER_FLAC, aud.CODEC_FLAC)


def fade(x, head, tail):
    h, t = int(head * RATE), int(tail * RATE)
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

# Two dice rattled in a closed hand, picked up, and paper sliding on paper (bills put down).
for src, name, count, peak in (('dice-shake', 'shake', 3, 0.8), ('dice-grab', 'grab', 2, 0.7), ('card-slide', 'bills', 8, 0.6)):
    for i in range(1, count + 1):
        x = load(os.path.join(casino, 'Audio', f'{src}-{i}.ogg'))
        loud = np.nonzero(np.abs(x) > 0.01)[0]
        x = x[max(0, loud[0] - 200):loud[-1] + 1]
        save(f'{name}_{i}', fade(x, 0.003, 0.03), peak)
print(f'{len(knocks)} clean knocks found, {min(14, len(knocks))} kept')
