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
        self.tuning = {}  # path -> cents the recording sits off its named note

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
        # A player's intonation drifts: a sample measured a few cents off its
        # note is played back corrected (see pitched_folder's tune).
        off = self.tuning.get(path, 0.0) / 100.0 if sn is not None else 0.0
        if sn is not None and (sn != note or abs(off) > 0.03):
            r = 2.0 ** ((note - sn - off) / 12.0)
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


DYN = {'ppp': 0, 'pp': 1, 'p': 2, 'mp': 3, 'mf': 4, 'f': 5, 'ff': 6, 'fff': 7}


def _layer(text):
    """A dynamic layer from a file name: a number ('3') or a marking ('mf')."""
    if text is None:
        return 1
    return int(text) if text.isdigit() else DYN.get(text.lower(), 4)


def measured_shift(found):
    """What to add to the names' notes to get the real MIDI notes: the median of a
    few samples' measured pitch against their names, rounded to whole octaves."""
    mids = sorted(found, key=lambda s: s[0])
    picks = mids[len(mids) // 4: len(mids) * 3 // 4 + 1: max(1, len(mids) // 8)][:5] or mids[:1]
    offs = []
    for n, _, path in picks:
        hz = f0(load(path))
        if hz > 0:
            offs.append(69 + 12 * np.log2(hz / 440.0) - n)
    if not offs:
        return 0
    return int(12 * round(float(np.median(offs)) / 12))


def cents_off(x, note):
    """How far (cents) a recording sits from `note`: the first harmonics' peaks,
    each searched within 60 cents of where it should be, weighted by strength.
    None when there is too little energy near the note (a misnamed sample)."""
    m = x.mean(1)[int(0.05 * SR):int(0.6 * SR)]
    if len(m) < 2048:
        m = x.mean(1)
    N = 1 << 18
    S = np.abs(np.fft.rfft(m * np.hanning(len(m)), N))
    f = np.fft.rfftfreq(N, 1 / SR)
    w, c = [], []
    for h in (1, 2, 3, 4):
        t = 440.0 * 2 ** ((note - 69) / 12) * h
        if t > SR / 2 - 100:
            break
        sel = (f > t * 2 ** (-0.6 / 12)) & (f < t * 2 ** (0.6 / 12))
        i = int(np.argmax(S * sel))
        w.append(S[i])
        c.append(1200 * np.log2(f[i] / t))
    if not w or sum(w) < 0.05 * S[(f > 25) & (f < 5000)].max() * len(w):
        return None
    w = np.array(w)
    return float((w * np.array(c)).sum() / w.sum())


_TUNE_FILE = os.path.join(os.path.expanduser('~'), '.cache', 'redline-music', 'tuning.json')


def _tunings(found):
    """cents_off for every sample, cached on disk by path, size and time."""
    import json
    try:
        cache = json.load(open(_TUNE_FILE))
    except (OSError, ValueError):
        cache = {}
    out, dirty = {}, False
    for n, _, p in found:
        st = os.stat(p)
        key = f'{p}|{st.st_size}|{int(st.st_mtime)}|{n}'
        if key not in cache:
            cache[key] = cents_off(load(p), n)
            dirty = True
        out[p] = cache[key]
    if dirty:
        os.makedirs(os.path.dirname(_TUNE_FILE), exist_ok=True)
        json.dump(cache, open(_TUNE_FILE, 'w'))
    return out


def pitched_folder(name, folder, pattern=r'_([A-G]#?)(-?\d)_v[l]?(\d)', octave_shift=0, tune=True, **kw):
    """Files that name their note and dynamic: '..._A#2_v3_rr1.wav'. The pattern's
    groups: note, octave and (optionally) the dynamic, a number or a marking.
    octave_shift: what to add to the named notes (VSCO 2 names its notes an
    octave low: 12); 'auto' measures it from the recordings.
    tune: measure each recording's intonation and play it back corrected (a
    real bass pizzicato can sit 30 cents sharp); a sample with no energy near
    its named note is misnamed and left out. Leave it off for pianos (their
    tuning is stretched on purpose) and bells and mallets (their overtones are
    not harmonics, so the reading means nothing)."""
    rx = re.compile(pattern)
    found = []
    for f in sorted(os.listdir(folder)):
        m = rx.search(f)
        if not m or not f.lower().endswith('.wav'):
            continue
        layer = _layer(m.group(3)) if (m.lastindex or 0) >= 3 else 1
        found.append((note_number(m.group(1), int(m.group(2))), layer, os.path.join(folder, f)))
    if not found:
        raise SystemExit(f'{name}: no samples in {folder}')
    if octave_shift == 'auto':
        octave_shift = measured_shift(found)
        print(f'  {name}: names are {-octave_shift:+d} semitones from the real notes (measured)')
    found = [(n + octave_shift, v, p) for n, v, p in found]
    tuning = {}
    if tune:
        tuning = _tunings(found)
        # No energy near the named note, or the nearest peak more than half way
        # to the next semitone: the file is misnamed (VSCO's contrabass tremolo
        # G0_v1 is really a G#).
        bad = [p for p, c in tuning.items() if c is None or abs(c) > 50]
        if bad and len(bad) < len(found):
            print(f'  {name}: left out {len(bad)} misnamed sample(s): ' + ', '.join(os.path.basename(p) for p in bad))
            found = [s for s in found if s[2] not in bad]
        tuning = {p: c for p, c in tuning.items() if c is not None and 4 <= abs(c) <= 50}
        if tuning:
            worst = max(tuning.values(), key=abs)
            print(f'  {name}: retuned {len(tuning)} of {len(found)} samples (worst {worst:+.0f} cents)')
    vs = sorted({v for _, v, _ in found})
    layer = {v: (i / (len(vs) - 1) if len(vs) > 1 else 0.7) for i, v in enumerate(vs)}
    inst = Instrument(name, [(n, layer[v], p) for n, v, p in found], **kw)
    inst.tuning = tuning
    return inst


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
