"""A small SFZ player: real recorded instruments, note by note (radio R2).

SFZ is the open text format most free sample libraries ship in (the CC0
Karoryfer Lecolds libraries the radio songs are played on all use it). This
reads a program (.sfz) with its #define / #include lines, header inheritance
(<control> <global> <master> <group> <region>) and <curve> tables, then plays
notes the way a sampler does:

  - key, velocity, CC and keyswitch ranges choose the regions; every matching
    region sounds together (close mic + overhead mic + room of one drum hit);
  - round robins (seq_length/seq_position) and random layers (lorand/hirand);
  - trigger=attack/first/legato/release (release samples: fret and damper
    noises at note-off, fainter the longer the note was held, rt_decay);
  - velocity curves (amp_velcurve_N, amp_veltrack), CC faders and
    crossfades (amplitude_ccN, volume_ccN, pan_ccN, tune_ccN, xfin/xfout_*);
  - pitch (pitch_keycenter, pitch_keytrack, transpose, tune) by cubic
    resampling from the nearest recorded note, sample offsets, sample loops
    (loop_mode, or the loop stored in the WAV), the amp envelope (ampeg_*);
  - chokes (group/off_by/off_mode: an open hi-hat cut by the closed one) and
    note_polyphony (a re-struck piano string stops the one before).

Filters, LFOs and effects are not played: the libraries here are recordings of
acoustic and electric instruments, so leaving them out keeps the real sound.
"""
import os, re, struct
import numpy as np
import soundfile as sf

SR = 48000
_NOTE = {'c': 0, 'd': 2, 'e': 4, 'f': 5, 'g': 7, 'a': 9, 'b': 11}


def num(v, default=0.0):
    """A number from an opcode value, forgiving typos like '-1.6.' or '15P'."""
    m = re.match(r'\s*[-+]?(\d+\.?\d*|\.\d+)', str(v))
    return float(m.group(0)) if m else default


def key_number(v):
    """'60', 'c4', 'F#3', 'eb2' -> MIDI note (C4 = 60)."""
    v = v.strip().lower()
    if re.fullmatch(r'[-+]?\d+(\.\d*)?', v):
        return int(float(v))
    m = re.fullmatch(r'([a-g])([#b]?)(-?\d+)', v)
    if not m:
        raise ValueError('not a key: ' + v)
    n = _NOTE[m.group(1)] + (1 if m.group(2) == '#' else -1 if m.group(2) == 'b' else 0)
    return 12 * (int(m.group(3)) + 1) + n


# ---------------------------------------------------------------- samples

_samples = {}
_resampled = {}
_resampled_bytes = 0


def forget():
    """Drops every cached sample (between tracks that use different instruments)."""
    global _resampled_bytes
    _samples.clear()
    _resampled.clear()
    _resampled_bytes = 0


def _wav_loop(path):
    """The first loop stored in a WAV's 'smpl' chunk (start, end frames), if any."""
    try:
        with open(path, 'rb') as f:
            head = f.read(12)
            if head[:4] != b'RIFF' or head[8:12] != b'WAVE':
                return None
            while True:
                h = f.read(8)
                if len(h) < 8:
                    return None
                cid, size = h[:4], struct.unpack('<I', h[4:])[0]
                if cid == b'smpl':
                    d = f.read(size)
                    if len(d) >= 36 + 24 and struct.unpack('<I', d[28:32])[0] > 0:
                        start, end = struct.unpack('<II', d[36 + 8:36 + 16])
                        return start, end
                    return None
                f.seek(size + (size & 1), 1)
    except OSError:
        return None


def load_sample(path):
    """(frames x 2 float32, sample rate, wav loop or None), cached."""
    s = _samples.get(path)
    if s is None:
        x, sr = sf.read(path, dtype='float32', always_2d=True)
        if x.shape[1] == 1:
            x = np.repeat(x, 2, 1)
        elif x.shape[1] > 2:
            x = x[:, :2]
        s = (np.ascontiguousarray(x), sr, _wav_loop(path) if path.lower().endswith('.wav') else None)
        _samples[path] = s
    return s


def resample(x, step, frames=None):
    """x read at `step` source frames per output frame (cubic Hermite)."""
    n = int(len(x) / step) - 2 if frames is None else frames
    if n <= 0:
        return np.zeros((0, 2), np.float32)
    if abs(step - 1.0) < 1e-6:
        return x[:n].copy()
    t = np.arange(n) * step
    i = t.astype(np.int64)
    f = (t - i)[:, None].astype(np.float32)
    xp = np.concatenate([x[:1], x, x[-1:], x[-1:], x[-1:]])  # pad: index i+1 is x[i]
    y0, y1, y2, y3 = xp[i], xp[i + 1], xp[i + 2], xp[i + 3]
    c1 = 0.5 * (y2 - y0)
    c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3
    c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2)
    return ((c3 * f + c2) * f + c1) * f + y1


# ---------------------------------------------------------------- parsing

def _strip_comments(text):
    text = re.sub(r'/\*.*?\*/', ' ', text, flags=re.S)
    return re.sub(r'//[^\n]*', '', text)


class Program:
    """One .sfz instrument: its regions with every inherited opcode resolved."""

    def __init__(self, path, cc=None, keyswitch=None, sample_base=None):
        self.path = os.path.abspath(path)
        self.root = os.path.dirname(self.path)
        self.sample_base = sample_base  # where sample paths start, if not next to the program
        self.defines = {}
        self.control = {}
        self.curves = {}
        self.regions = []
        self.cc_default = {}
        self._parse(self._expand(self.path, 0))
        self.cc = dict(self.cc_default)
        if cc:
            self.cc.update({int(k): float(v) for k, v in cc.items()})
        self.keyswitch = keyswitch
        if self.keyswitch is None:
            ds = [int(key_number(r.o['sw_default'])) for r in self.regions if 'sw_default' in r.o]
            self.keyswitch = ds[0] if ds else None
        self._files = {}

    # #include / #define, recursively, includes relative to the program's folder
    def _expand(self, path, depth):
        if depth > 16:
            raise ValueError('includes too deep: ' + path)
        with open(path, encoding='utf-8', errors='replace') as f:
            text = _strip_comments(f.read())
        out = []
        for line in text.split('\n'):
            s = line.strip()
            m = re.match(r'#define\s+(\$\w+)\s+(.*)', s)
            if m:
                self.defines[m.group(1)] = self._sub(m.group(2).strip())
                continue
            m = re.match(r'#include\s+"([^"]+)"', s)
            if m:
                inc = os.path.join(self.root, self._sub(m.group(1)).replace('\\', '/'))
                if os.path.exists(inc):
                    out.append(self._expand(inc, depth + 1))
                continue
            out.append(self._sub(line))
        return '\n'.join(out)

    def _sub(self, s):
        if '$' not in s:
            return s
        for k in sorted(self.defines, key=len, reverse=True):
            s = s.replace(k, self.defines[k])
        return s

    def _parse(self, text):
        levels = {'global': {}, 'master': {}, 'group': {}}
        current, kind = None, None
        tokens = re.split(r'(<\w+>)', text)
        for tok in tokens:
            m = re.fullmatch(r'<(\w+)>', tok)
            if m:
                if kind == 'region':
                    self._add_region(levels, current)
                elif kind == 'curve':
                    self._add_curve(current)
                kind, current = m.group(1).lower(), {}
                if kind == 'global':
                    levels = {'global': current, 'master': {}, 'group': {}}
                elif kind == 'master':
                    levels['master'], levels['group'] = current, {}
                elif kind == 'group':
                    levels['group'] = current
                elif kind == 'control':
                    current = self.control
                continue
            if current is None:
                continue
            for line in tok.split('\n'):
                for k, v in re.findall(r'([A-Za-z_][\w]*)=(.*?)(?=\s+[A-Za-z_][\w]*=|$)', line.strip()):
                    current[k.lower()] = v.strip()
        if kind == 'region':
            self._add_region(levels, current)
        elif kind == 'curve':
            self._add_curve(current)
        for k, v in self.control.items():
            m = re.fullmatch(r'set_(hd)?cc(\d+)', k)
            if m:
                self.cc_default[int(m.group(2))] = num(v) * (127.0 if m.group(1) else 1.0)

    def _add_region(self, levels, region):
        r = {}
        for d in (levels['global'], levels['master'], levels['group'], region):
            r.update(d)
        if 'sample' not in r:
            return
        if 'key' in r:
            k = key_number(r['key'])
            r.setdefault('lokey', str(k)); r.setdefault('hikey', str(k)); r.setdefault('pitch_keycenter', str(k))
            if 'lokey' in region or 'hikey' in region:
                pass
        self.regions.append(Region(r, self))

    def _add_curve(self, c):
        if 'curve_index' not in c:
            return
        pts = sorted((int(k[1:]), num(v)) for k, v in c.items() if re.fullmatch(r'v\d+', k))
        if pts:
            xs = np.arange(128)
            self.curves[int(num(c['curve_index']))] = np.interp(xs, [p[0] for p in pts], [p[1] for p in pts])

    def curve(self, index, cc_value):
        """A CC value 0..127 through curve `index` (0 = linear 0..1, 1 = bipolar)."""
        c = self.curves.get(index)
        v = int(np.clip(round(cc_value), 0, 127))
        if c is not None:
            return float(c[v])
        if index == 1:
            return v / 63.5 - 1.0
        return v / 127.0

    def file(self, sample):
        """A region's sample path, found whatever its letter case on this disk."""
        f = self._files.get(sample)
        if f is None:
            base = self.control.get('default_path', '')
            rel = (base + sample).replace('\\', '/')
            start = self.sample_base or self.root
            f = os.path.normpath(os.path.join(start, rel))
            if not os.path.exists(f):
                f = _case_insensitive(start, rel) or (None if self.sample_base else self._search(sample)) or f
            self._files[sample] = f
        return f

    def _search(self, sample):
        """A sample whose folder path didn't resolve (an undefined $variable in
        default_path): the library file whose path ends the same way."""
        if not hasattr(self, '_index'):
            self._index = {}
            lib = os.path.dirname(self.root) if os.path.basename(self.root).lower() == 'programs' else self.root
            for d, _, files in os.walk(lib):
                for n in files:
                    if n.lower().endswith(('.wav', '.flac', '.ogg', '.aif', '.aiff')):
                        self._index.setdefault(n.lower(), []).append(os.path.join(d, n))
        tail = [p.lower() for p in sample.replace('\\', '/').split('/') if p and p != '..']
        cands = self._index.get(tail[-1], []) if tail else []
        for c in cands:
            parts = [p.lower() for p in c.replace('\\', '/').split('/')]
            if parts[-len(tail):] == tail:
                return c
        return cands[0] if cands else None


def _case_insensitive(root, rel):
    cur = root
    for part in [p for p in rel.split('/') if p]:
        if part == '..':
            cur = os.path.dirname(cur)
            continue
        try:
            names = os.listdir(cur)
        except OSError:
            return None
        hit = [n for n in names if n.lower() == part.lower()]
        if not hit:
            return None
        cur = os.path.join(cur, hit[0])
    return cur


class Region:
    """One sample and the conditions it sounds under."""

    def __init__(self, o, prog):
        self.o, self.prog = o, prog
        g = lambda k, d: num(o[k], d) if k in o else d
        gk = lambda k, d: key_number(o[k]) if k in o else d
        self.sample = o['sample']
        self.lokey, self.hikey = gk('lokey', 0), gk('hikey', 127)
        self.lovel, self.hivel = int(g('lovel', 1)), int(g('hivel', 127))
        self.lorand, self.hirand = g('lorand', 0.0), g('hirand', 1.0)
        self.seq_length, self.seq_position = int(g('seq_length', 1)), int(g('seq_position', 1))
        self.trigger = o.get('trigger', 'attack')
        self.keycenter = gk('pitch_keycenter', 60)
        self.keytrack = g('pitch_keytrack', 100.0)
        self.transpose, self.tune = g('transpose', 0.0), g('tune', 0.0)
        self.volume, self.amplitude, self.pan = g('volume', 0.0), g('amplitude', 100.0), g('pan', 0.0)
        self.veltrack = g('amp_veltrack', 100.0)
        self.offset, self.offset_random = int(g('offset', 0)), int(g('offset_random', 0))
        self.end = int(num(o['end'])) if 'end' in o else None
        self.loop_mode = o.get('loop_mode')
        self.loop = (int(num(o['loop_start'])), int(num(o['loop_end']))) if 'loop_start' in o and 'loop_end' in o else None
        self.group, self.off_by = int(g('group', 0)), int(g('off_by', 0)) if 'off_by' in o else None
        self.off_mode, self.off_time = o.get('off_mode', 'fast'), g('off_time', 0.006)
        self.rt_decay = g('rt_decay', 0.0)
        self.note_polyphony = int(g('note_polyphony', 0)) or None
        self.sw_last = gk('sw_last', None)
        self.sw_lo, self.sw_hi = gk('sw_lokey', None), gk('sw_hikey', None)
        self.env = {k: g('ampeg_' + k, d) for k, d in
                    (('delay', 0.0), ('attack', 0.0), ('hold', 0.0), ('decay', 0.0), ('sustain', 100.0), ('release', 0.0))}
        # CC conditions and modulations
        self.cc_range = {}
        self.cc_mods = []  # (target, cc, depth, curve)
        self.xf = []  # (in/out, source 'vel'|'key'|cc number, lo, hi)
        for k, v in o.items():
            m = re.fullmatch(r'(lo|hi)cc(\d+)', k)
            if m:
                lo, hi = self.cc_range.get(int(m.group(2)), (0, 127))
                self.cc_range[int(m.group(2))] = (num(v), hi) if m.group(1) == 'lo' else (lo, num(v))
                continue
            m = re.fullmatch(r'(amplitude|volume|gain|pan|tune|pitch)(?:_on)?cc(\d+)', k)
            if m:
                cc = int(m.group(2))
                curve = int(num(o.get(f'{m.group(1)}_curvecc{cc}', 0)))
                t = {'gain': 'volume', 'pitch': 'tune'}.get(m.group(1), m.group(1))
                self.cc_mods.append((t, cc, num(v), curve))
                continue
            m = re.fullmatch(r'ampeg_(delay|attack|hold|decay|sustain|release)(?:_on)?cc(\d+)', k)
            if m:
                self.cc_mods.append(('env_' + m.group(1), int(m.group(2)), num(v), 0))
                continue
            m = re.fullmatch(r'xf(in|out)_(lo|hi)(vel|key|cc(\d+))', k)
            if m:
                src = m.group(3) if m.group(4) is None else int(m.group(4))
                self.xf.append((m.group(1), m.group(2), src, key_number(v) if src == 'key' else num(v)))
        self.velcurve = None
        pts = sorted((int(k[13:]), num(v)) for k, v in o.items() if re.fullmatch(r'amp_velcurve_\d+', k))
        if pts:
            xs, ys = [0] + [p[0] for p in pts], [0.0] + [p[1] for p in pts]
            if xs[-1] != 127:
                xs.append(127); ys.append(1.0)
            self.velcurve = np.interp(np.arange(128), xs, ys)

    def matches(self, note, vel, rand, cc, keyswitch, trigger, held):
        if not (self.lokey <= note <= self.hikey and self.lovel <= vel <= self.hivel):
            return False
        if self.sw_last is not None and keyswitch is not None and self.sw_last != keyswitch:
            return False
        if not (self.lorand <= rand < self.hirand or (self.hirand >= 1.0 and rand >= self.lorand)):
            return False
        for n, (lo, hi) in self.cc_range.items():
            if not lo <= cc.get(n, 0.0) <= hi:
                return False
        t = self.trigger
        if trigger == 'release':
            return t in ('release', 'release_key')
        if t in ('release', 'release_key'):
            return False
        if t == 'first' and held:
            return False
        if t == 'legato' and not held:
            return False
        return True

    def gain(self, vel, note, cc):
        if self.velcurve is not None:
            c = self.velcurve[int(np.clip(vel, 0, 127))]
        else:
            c = (vel / 127.0) ** 2
        vt = self.veltrack / 100.0
        a = (1.0 - vt) + vt * c if vt >= 0 else 1.0 + vt * c
        a *= self.amplitude / 100.0
        db = self.volume
        for t, n, depth, curve in self.cc_mods:
            x = self.prog.curve(curve, cc.get(n, 0.0))
            if t == 'amplitude':
                a *= x * depth / 100.0
            elif t == 'volume':
                db += x * depth
        return a * 10 ** (db / 20.0) * self._xfade(vel, note, cc)

    def _xfade(self, vel, note, cc):
        g = 1.0
        ends = {}
        for io, lohi, src, val in self.xf:
            ends.setdefault((io, src), {})[lohi] = val
        for (io, src), e in ends.items():
            v = vel if src == 'vel' else note if src == 'key' else cc.get(src, 0.0)
            lo, hi = e.get('lo', 0.0), e.get('hi', 127.0)
            if hi <= lo:
                x = 1.0 if v >= hi else 0.0
            else:
                x = float(np.clip((v - lo) / (hi - lo), 0.0, 1.0))
            g *= np.sqrt(x) if io == 'in' else np.sqrt(1.0 - x)
        return g

    def pan_of(self, cc):
        p = self.pan
        for t, n, depth, curve in self.cc_mods:
            if t == 'pan':
                p += self.prog.curve(curve, cc.get(n, 0.0)) * depth
        return float(np.clip(p, -100, 100)) / 100.0

    def cents(self, note, cc):
        c = (note - self.keycenter) * self.keytrack + self.transpose * 100 + self.tune
        for t, n, depth, curve in self.cc_mods:
            if t == 'tune':
                c += self.prog.curve(curve, cc.get(n, 0.0)) * depth
        return c

    def envelope(self, cc):
        e = dict(self.env)
        for t, n, depth, curve in self.cc_mods:
            if t.startswith('env_'):
                e[t[4:]] += self.prog.curve(curve, cc.get(n, 0.0)) * depth
        for k in e:
            e[k] = max(0.0, e[k])
        return e


# ---------------------------------------------------------------- playing

class Voice:
    __slots__ = ('start', 'audio', 'region', 'note', 'stopped')

    def __init__(self, start, audio, region, note):
        self.start, self.audio, self.region, self.note, self.stopped = start, audio, region, note, None


class Player:
    """Plays notes on a Program into voices; mix() renders them. Events must come in
    time order (start times in seconds)."""

    def __init__(self, program, seed=1):
        self.p = program
        self.rng = np.random.default_rng(seed)
        self.seq = {}
        self.held = {}
        self.voices = []      # still sounding (a later note may choke them)
        self._done = None     # voices already finished, summed (frames x 2), grown as needed
        self.played = 0       # voices played in all
        self.keyswitch = program.keyswitch
        self.cc = dict(program.cc)
        self.missing = set()

    def set_cc(self, n, v):
        self.cc[int(n)] = float(v)

    def note(self, t, note, vel, length):
        """A note at t seconds, held `length` seconds."""
        p = self.p
        if self._is_switch(note):
            self.keyswitch = note
            return
        held = any(end > t for end in self.held.values())
        rand = self.rng.random()
        count = self.seq.get(note, 0)
        self.seq[note] = count + 1
        start = int(round(t * SR))
        self._flush(start)
        for r in p.regions:
            if r.seq_length > 1 and (count % r.seq_length) + 1 != r.seq_position:
                continue
            if not r.matches(note, vel, rand, self.cc, self.keyswitch, 'attack', held):
                continue
            self._choke(r, start, note)
            a = self._render(r, note, vel, length, 1.0)
            if a is not None:
                self.voices.append(Voice(start, a, r, note))
                self.played += 1
        self.held[note] = t + length
        # release samples (fret buzz, damper) at note-off, fainter the longer it was held
        end = int(round((t + length) * SR))
        for r in p.regions:
            if r.trigger not in ('release', 'release_key'):
                continue
            if r.seq_length > 1 and (count % r.seq_length) + 1 != r.seq_position:
                continue
            if not r.matches(note, vel, rand, self.cc, self.keyswitch, 'release', held):
                continue
            g = 10 ** (-r.rt_decay * length / 20.0)
            a = self._render(r, note, vel, None, g)
            if a is not None:
                self.voices.append(Voice(end, a, r, note))
                self.played += 1

    def _finish(self, v):
        """Cuts a choked voice down to its fade."""
        if v.stopped is not None:
            at, fade = v.stopped
            keep = at - v.start
            f = int(fade * SR)
            a = v.audio[:keep + f].copy()
            tail = a[keep:]
            tail *= np.linspace(1, 0, len(tail), dtype=np.float32)[:, None] ** 2
            v.audio, v.stopped = a, None

    def _add(self, v):
        need = v.start + len(v.audio)
        if self._done is None or len(self._done) < need:
            grown = np.zeros((max(need, int(len(self._done) * 1.5) if self._done is not None else need), 2), np.float32)
            if self._done is not None:
                grown[:len(self._done)] = self._done
            self._done = grown
        self._done[v.start:need] += v.audio

    def _flush(self, now):
        """Voices that ended before `now` can no longer be choked (notes come in time order):
        sum them away, so a long song never holds every note's audio at once."""
        if len(self.voices) < 64:
            return
        keep = []
        for v in self.voices:
            end = v.start + len(v.audio) if v.stopped is None else v.stopped[0] + int(v.stopped[1] * SR) + 1
            if end <= now:
                self._finish(v)
                self._add(v)
            else:
                keep.append(v)
        self.voices = keep

    def _is_switch(self, note):
        if not hasattr(self, '_switches'):
            self._switches = {(r.sw_lo, r.sw_hi) for r in self.p.regions if r.sw_lo is not None and r.sw_hi is not None}
        return any(lo <= note <= hi for lo, hi in self._switches)

    def _choke(self, r, start, note):
        """A new voice stops the ones it chokes (off_by its group) and its own string."""
        for v in self.voices:
            if v.stopped is not None or v.start >= start:
                continue
            if v.start + len(v.audio) <= start:
                continue
            hit = (r.group and v.region.off_by == r.group and v.region is not r) or \
                  (r.note_polyphony and v.note == note and v.region.group == r.group and v.region.trigger == 'attack')
            if hit:
                fade = v.region.envelope(self.cc)['release'] if v.region.off_mode == 'normal' else v.region.off_time
                v.stopped = (start, max(0.004, fade))

    def _render(self, r, note, vel, length, extra_gain):
        path = self.p.file(r.sample)
        if r.sample.startswith('*'):
            return None
        if not os.path.exists(path):
            self.missing.add(path)
            return None
        x, sr, wav_loop = load_sample(path)
        g = r.gain(vel, note, self.cc) * extra_gain
        if g < 1e-5:
            return None
        off = r.offset + (int(self.rng.integers(0, r.offset_random + 1)) if r.offset_random else 0)
        end = len(x) if r.end is None else min(len(x), r.end + 1)
        step = 2.0 ** (r.cents(note, self.cc) / 1200.0) * sr / SR
        env = r.envelope(self.cc)
        loop = r.loop or wav_loop
        looping = loop is not None and r.loop_mode in ('loop_continuous', 'loop_sustain', None) and r.loop_mode != 'no_loop' \
            and (r.loop_mode is not None or wav_loop is not None) and length is not None
        one_shot = r.loop_mode == 'one_shot' or length is None
        if looping:
            ls, le = loop
            le = min(le, end - 1)
            need = int((length + env['release'] + env['delay']) * SR * step) + 8
            src = x[off:le + 1]
            body = x[ls:le + 1]
            if len(body) > 16:
                reps = max(0, int(np.ceil((need - len(src)) / len(body))))
                src = np.concatenate([src] + [body] * reps) if reps else src
            y = resample(src, step)
        else:
            # one-shots and plain notes: the same sample at the same pitch is
            # resampled once (a drum kit hits the same few hundred files all song)
            ck = (path, off, end, round(step, 9))
            y = _resampled.get(ck)
            if y is None:
                y = resample(x[off:end], step)
                global _resampled_bytes
                if _resampled_bytes > 600e6:
                    _resampled.clear()
                    _resampled_bytes = 0
                _resampled[ck] = y
                _resampled_bytes += y.nbytes
            y = y.copy()
        n = len(y)
        if n == 0:
            return None
        # amp envelope
        t = np.arange(n) / SR
        e = np.ones(n, np.float32)
        d, a, h, dc, s = env['delay'], env['attack'], env['hold'], env['decay'], env['sustain'] / 100.0
        if a > 0:
            e *= np.clip((t - d) / a, 0, 1)
        elif d > 0:
            e *= (t >= d)
        if dc > 0 and s < 1.0:
            u = np.clip((t - d - a - h) / dc, 0, None)
            e *= np.where(t > d + a + h, s + (1 - s) * np.exp(-u * 4.6), 1.0).astype(np.float32)
        elif s < 1.0:
            e *= np.where(t > d + a + h, s, 1.0).astype(np.float32)
        if not one_shot:
            rel = max(env['release'], 0.005)
            off_at = int((d + length) * SR)
            if off_at < n:
                cut = min(n, off_at + int(rel * SR))
                k = np.linspace(1, 0, cut - off_at, dtype=np.float32) ** 3
                e[off_at:cut] *= k
                e[cut:] = 0
                n = cut
        y = y[:n] * (e[:n, None] * g)
        # balance (stereo samples) / placement (mono): pan -1..1
        pn = r.pan_of(self.cc)
        if pn:
            ang = (pn + 1) * np.pi / 4
            y = y * np.array([np.cos(ang), np.sin(ang)], np.float32) * np.sqrt(2)
        # drop the tail once it is 70 dB under the peak (cymbals ring for 10 s+)
        env_abs = np.abs(y).max(1)
        pk = env_abs.max() if len(env_abs) else 0.0
        if pk > 0:
            alive = np.nonzero(env_abs > pk * 3e-4)[0]
            if len(alive):
                y = y[:alive[-1] + 1]
        return y.astype(np.float32)

    def mix(self, frames=None):
        """All the voices as one stereo buffer (frames x 2)."""
        for v in self.voices:
            self._finish(v)
        last = max([v.start + len(v.audio) for v in self.voices] + [len(self._done) if self._done is not None else 0])
        n = frames or last
        out = np.zeros((n, 2), np.float32)
        if self._done is not None:
            k = min(n, len(self._done))
            out[:k] += self._done[:k]
        for v in self.voices:
            if v.start >= n:
                continue
            k = min(len(v.audio), n - v.start)
            out[v.start:v.start + k] += v.audio[:k]
        return out
