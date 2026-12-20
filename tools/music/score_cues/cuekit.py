"""Shared bits for the score's cues (audio A8+): chords, voicing and the players.

Every player is a real recording (VSCO 2 CE and VCSL, CC0). Where a library
names its notes an octave off, the shift was measured from the recordings
(instruments.measured_shift) and is written here so a render doesn't depend
on the measurement.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from instruments import pitched_folder, hits  # noqa: E402
from score import Stem, render_cue, ROOT  # noqa: E402

PC = {'C': 0, 'C#': 1, 'Db': 1, 'D': 2, 'D#': 3, 'Eb': 3, 'E': 4, 'F': 5, 'F#': 6, 'Gb': 6, 'G': 7, 'G#': 8,
      'Ab': 8, 'A': 9, 'A#': 10, 'Bb': 10, 'B': 11}
QUALITY = {'': (0, 4, 7), 'm': (0, 3, 7), 'maj7': (0, 4, 7, 11), 'm7': (0, 3, 7, 10), '7': (0, 4, 7, 10),
           'm9': (0, 3, 7, 10, 14), 'maj9': (0, 4, 7, 11, 14), 'sus4': (0, 5, 7), 'sus2': (0, 2, 7),
           'm7b5': (0, 3, 6, 10), '7b9': (0, 4, 7, 10, 13), 'maj7#11': (0, 4, 7, 11, 18), 'add9': (0, 4, 7, 14),
           'madd9': (0, 3, 7, 14), '5': (0, 7)}


def chord(name):
    """'Bbmaj7' -> (root pitch class, intervals)."""
    root = name[:2] if len(name) > 1 and name[1] in '#b' else name[:1]
    return PC[root], QUALITY[name[len(root):]]


def near(pc, around):
    """The pitch of pitch class `pc` closest to MIDI note `around`."""
    pc %= 12
    base = around - ((around - pc) % 12)
    return base if around - base <= 6 else base + 12


def voicing(name, low, count):
    """`count` chord tones stacked upward from near `low` (closed position)."""
    root, iv = chord(name)
    tones = [near(root + iv[0], low)]
    k = 1
    while len(tones) < count:
        t = root + iv[k % len(iv)] + 12 * (k // len(iv))
        p = near(t, tones[-1] + 3)
        while p <= tones[-1]:
            p += 12
        tones.append(p)
        k += 1
    return tones


def libs(samples):
    V = os.path.join(samples, 'VSCO-2-CE')
    C = os.path.join(samples, 'VCSL')
    return (lambda *p: os.path.join(V, *p)), (lambda *p: os.path.join(C, *p))


IR = os.path.join(ROOT, 'assets', 'sounds', 'reverb', 'hall.flac')
DYNNAME = r'_([A-G]#?)(\d)_(\w+?)\.wav'  # '..._A4_mf.wav'
