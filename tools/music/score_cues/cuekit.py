"""Shared bits for the score's cues (audio A8+): chords, voicing and the players.

Every player is a real recording (VSCO 2 CE and VCSL, CC0). Where a library
names its notes an octave off, the shift was measured from the recordings
(instruments.measured_shift) and is written here so a render doesn't depend
on the measurement.
"""
import os, sys
import numpy as np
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


# ---- Hardware synths and drum machines (A9) ----
# Real recordings of real boxes (Freesound CC0, fetched by tools/music/fetch_band.py
# into REDLINE_INSTRUMENTS), played through the radio's SFZ player (tools/music/sfz.py)
# with the programs in tools/music/programs/.
PROGRAMS = os.path.join(os.path.dirname(HERE), 'programs')


def band_root(given=None):
    return given or os.environ.get('REDLINE_INSTRUMENTS') or os.path.expanduser('~/radio-instruments')


class Program:
    """An SFZ program as a score player: one note at a time, like instruments.Instrument.
    drum: a kit (notes pick the drum, none is pitched); hold: let each hit ring out.
    tune: measure each pitched note as played and correct it, like instruments'
    tuner (some multisampled patches have notes a semitone off, an 808 boom sits
    flat as its pitch falls)."""

    def __init__(self, name, program, root, gain=1.0, drum=False, hold=False, tune=True):
        import sfz
        self.name, self.gain, self.hold, self.drum, self.tune = name, gain, hold, drum, tune and not drum
        self.cents = {}
        self.prog = sfz.Program(os.path.join(PROGRAMS, program + '.sfz'), sample_base=root)
        self.samples = [(None if drum else 60, 1.0, program)]
        self.n = 0

    def render(self, note, vel, seconds):
        import sfz
        p = sfz.Player(self.prog, seed=1 + self.n)  # a new player per note: round robins by the seed
        self.n += 1
        p.note(0.0, int(note), int(vel), 2.0 if seconds is None else max(0.02, seconds))
        x = p.mix().astype(np.float64) * self.gain
        if p.missing:
            raise SystemExit(f'{self.name}: missing samples {sorted(p.missing)[:3]} (run tools/music/fetch_band.py)')
        if self.tune:
            key = (int(note), int(vel) // 16)
            if key not in self.cents:
                self.cents[key] = played_cents(x, int(note))
            c = self.cents[key]
            if abs(c) >= 6:
                r = 2.0 ** (-c / 1200.0)  # play it back slower when it sits sharp
                t = np.arange(int(len(x) / r)) * r
                x = np.stack([np.interp(t, np.arange(len(x)), x[:, k]) for k in range(2)], 1)
        return x


def played_cents(x, note):
    """How far (cents, within 1.5 semitones) a played note sits from `note`: the
    pitch whose first three harmonics carry the most energy."""
    from instruments import SR
    m = x.mean(1)[int(0.03 * SR):int(0.6 * SR)]
    if len(m) < 2048:
        return 0.0
    n = 1 << 18
    S = np.abs(np.fft.rfft(m * np.hanning(len(m)), n))
    t0 = 440.0 * 2 ** ((note - 69) / 12)
    best, at = -1.0, 0.0
    for c in np.linspace(-150, 150, 151):
        t = t0 * 2 ** (c / 1200)
        e = 0.0
        for h in (1, 2, 3):
            i = int(round(t * h * n / SR))
            if i + 3 < len(S):
                e += S[max(0, i - 2):i + 3].max()
        if e > best:
            best, at = e, c
    return float(at)
