"""Real recorded instruments for Redline's score (audio A5).

Every note of the score is played by a real recording of a real instrument:
the CC0 sample libraries VSCO 2 Community Edition and VCSL (Versilian
Community Sample Library), both by Versilian Studios / Sam Gossner, public
domain (CC0 1.0). Fetch them once (only the folders the score uses):

    python3 tools/music/fetch_samples.py DIR

An Instrument maps MIDI notes and velocities to sample files, picks the
nearest recorded note (pitched the small way to match), the nearest dynamic
layer, and alternates round robins so repeated notes don't machine-gun.
"""
import os, re, subprocess
import numpy as np

SR = 48000
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}


def note_number(name, octave):
    """'A#', 2 -> MIDI number (C4 = 60)."""
    n = NOTE[name[0]] + (1 if '#' in name else 0) - (1 if name.endswith('b') and len(name) > 1 else 0)
    return 12 * (octave + 1) + n


_cache = {}
def load(path):
    """A sample as stereo float (frames x 2) at 48 kHz."""
    if path not in _cache:
        raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', path, '-ac', '2', '-ar', str(SR), '-f', 'f32le', '-'],
                             capture_output=True, check=True).stdout
        x = np.frombuffer(raw, np.float32).astype(np.float64).reshape(-1, 2)
        # Trim the silence before the attack (the recordings start a little early).
        m = np.abs(x).max(1)
        if m.max() > 0:
            start = int(np.argmax(m > m.max() * 0.02))
            x = x[max(0, start - int(0.002 * SR)):]
        _cache[path] = x
    return _cache[path]


def f0(x):
    """The fundamental of a pitched hit (Hz), by the harmonic product spectrum."""
    m = x.mean(1)[int(0.05 * SR):int(0.8 * SR)]
    if len(m) < 4096:
        m = x.mean(1)
    n = 1 << 16
    S = np.abs(np.fft.rfft(m * np.hanning(len(m)), n))
    hps = S.copy()
    for k in (2, 3):
        d = S[::k]
        hps[:len(d)] *= d
    lo, hi = int(30 * n / SR), int(1000 * n / SR)
    i = lo + int(np.argmax(hps[lo:hi]))
    return i * SR / n


class Instrument:
    """samples: list of (midi_note, layer 0..1, path). Pitched instruments name the
    note in the file; a drum just has its hits (note None: played as recorded)."""

    def __init__(self, name, samples, release=0.12, gain=1.0, hold=False, max_shift=4, dyn=1.0):
        self.name, self.release, self.gain, self.hold, self.max_shift, self.dyn = name, release, gain, hold, max_shift, dyn
        self.samples = samples
        self.rr = {}

    def pick(self, note, vel):
        layer = vel / 127.0
        pitched = [s for s in self.samples if s[0] is not None]
        if pitched:
            best = min(abs(s[0] - note) for s in pitched)
            cands = [s for s in pitched if abs(s[0] - note) == best]
        else:
            cands = self.samples
        lbest = min(abs(s[1] - layer) for s in cands)
        cands = sorted([s for s in cands if abs(s[1] - layer) == lbest], key=lambda s: s[2])
        k = (note, cands[0][1])
        i = self.rr.get(k, 0)
        self.rr[k] = i + 1
        s = cands[i % len(cands)]
        return s

    def render(self, note, vel, seconds):
        """One note: the sample, pitched to the note, held `seconds` (then released)."""
        sn, _, path = self.pick(note, vel)
        x = load(path)
        if sn is not None and sn != note:
            r = 2.0 ** ((note - sn) / 12.0)
            n = int(len(x) / r)
            t = np.arange(n) * r
            x = np.stack([np.interp(t, np.arange(len(x)), x[:, c]) for c in range(2)], 1)
        # Within a dynamic layer, the velocity still shades the level.
        x = x * self.gain * (0.35 + 0.65 * (vel / 127.0) ** 1.6) ** self.dyn
        if self.hold or seconds is None:
            return x
        end = int((seconds + self.release) * SR)
        if end < len(x):
            fade = int(self.release * SR)
            x = x[:end].copy()
            x[end - fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
        return x


def pitched_folder(name, folder, pattern=r'_([A-G]#?)(-?\d)_v[l]?(\d)', octave_shift=0, **kw):
    """Files that name their note and dynamic: '..._A#2_v3_rr1.wav'. octave_shift:
    VSCO 2 names its notes an octave low (its C3 is MIDI 60): pass 12."""
    rx = re.compile(pattern)
    found = []
    for f in sorted(os.listdir(folder)):
        m = rx.search(f)
        if not m or not f.lower().endswith('.wav'):
            continue
        found.append((note_number(m.group(1), int(m.group(2))) + octave_shift, int(m.group(3)), os.path.join(folder, f)))
    if not found:
        raise SystemExit(f'{name}: no samples in {folder}')
    vs = sorted({v for _, v, _ in found})
    layer = {v: (i / (len(vs) - 1) if len(vs) > 1 else 0.7) for i, v in enumerate(vs)}
    return Instrument(name, [(n, layer[v], p) for n, v, p in found], **kw)


def hits(name, folder, match, layer_rx=r'_v(\d)', tuned_to=None, keep=None, **kw):
    """Unpitched hits (drums, cymbals): files whose name contains `match`.
    tuned_to: estimate each hit's pitch so a timpani can be played as notes."""
    rx = re.compile(layer_rx)
    found = []
    for f in sorted(os.listdir(folder)):
        if match not in f or not f.lower().endswith('.wav'):
            continue
        m = rx.search(f)
        found.append((int(m.group(1)) if m else 1, os.path.join(folder, f)))
    if not found:
        raise SystemExit(f'{name}: no "{match}" in {folder}')
    vs = sorted({v for v, _ in found})
    layer = {v: (i / (len(vs) - 1) if len(vs) > 1 else 0.7) for i, v in enumerate(vs)}
    samples = []
    for v, p in found:
        note = None
        if tuned_to:
            note = int(round(69 + 12 * np.log2(f0(load(p)) / 440.0)))
        if keep and note is not None and not (keep[0] <= note <= keep[1]):
            continue  # a misheard pitch (an octave out): leave that hit out
        samples.append((note, layer[v], p))
    return Instrument(name, samples, **kw)
