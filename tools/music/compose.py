"""Redline's songwriting kit: chords, grooves, bass lines, comping and melodies
written as MIDI, for redline_band.py to play on real instruments (radio R2).

A song script (tools/music/songs/<station>/<id>.py) builds a Song: its form
(sections of bars with chord changes), then each player's part from the
genre vocabularies here, then writes <id>.mid (open it in LMMS, FL Studio or
any DAW to change anything) and <id>.toml (who plays what, the mix).

Everything is seeded: the same script always writes the same song.
"""
import os, re
import numpy as np
import mido

TPB = 480
PC = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}

# chord qualities: intervals above the root
QUALITY = {
    '': (0, 4, 7), 'maj': (0, 4, 7), 'm': (0, 3, 7), 'min': (0, 3, 7), 'dim': (0, 3, 6), 'aug': (0, 4, 8), '+': (0, 4, 8),
    '5': (0, 7), 'sus4': (0, 5, 7), 'sus2': (0, 2, 7), '6': (0, 4, 7, 9), 'm6': (0, 3, 7, 9),
    '7': (0, 4, 7, 10), 'maj7': (0, 4, 7, 11), 'm7': (0, 3, 7, 10), 'm7b5': (0, 3, 6, 10), 'dim7': (0, 3, 6, 9),
    'mmaj7': (0, 3, 7, 11), '7sus4': (0, 5, 7, 10), '9': (0, 4, 7, 10, 14), 'maj9': (0, 4, 7, 11, 14),
    'm9': (0, 3, 7, 10, 14), '7#9': (0, 4, 7, 10, 15), '7b9': (0, 4, 7, 10, 13), '13': (0, 4, 7, 10, 14, 21),
    'm11': (0, 3, 7, 10, 14, 17), '6/9': (0, 4, 7, 9, 14), 'add9': (0, 4, 7, 14), '7#5': (0, 4, 8, 10),
}

SCALES = {
    'major': (0, 2, 4, 5, 7, 9, 11), 'minor': (0, 2, 3, 5, 7, 8, 10), 'dorian': (0, 2, 3, 5, 7, 9, 10),
    'mixolydian': (0, 2, 4, 5, 7, 9, 10), 'harmonic': (0, 2, 3, 5, 7, 8, 11), 'blues': (0, 3, 5, 6, 7, 10),
    'pent_major': (0, 2, 4, 7, 9), 'pent_minor': (0, 3, 5, 7, 10), 'phrygian_dom': (0, 1, 4, 5, 7, 8, 10),
    'lydian': (0, 2, 4, 6, 7, 9, 11),
}


def pitch_class(name):
    n = PC[name[0].upper()]
    for c in name[1:]:
        n += 1 if c == '#' else -1 if c == 'b' else 0
    return n % 12


class Chord:
    def __init__(self, symbol):
        self.symbol = symbol
        m = re.fullmatch(r'([A-G][#b]?)([^/]*)(?:/([A-G][#b]?))?', symbol)
        if not m:
            raise ValueError('chord? ' + symbol)
        self.root = pitch_class(m.group(1))
        q = m.group(2)
        if q not in QUALITY:
            raise ValueError(f'unknown chord quality "{q}" in {symbol}')
        self.quality = q
        self.intervals = QUALITY[q]
        self.bass = pitch_class(m.group(3)) if m.group(3) else self.root
        self.minor = 3 in self.intervals and 4 not in self.intervals

    @property
    def tones(self):
        return [(self.root + i) % 12 for i in self.intervals]

    def scale(self, key_scale=None):
        """The chord's scale for melodies over it."""
        q = self.quality
        if q in ('7', '9', '13', '7sus4', '7#9', '7b9', '7#5'):
            s = SCALES['mixolydian']
        elif q in ('m7', 'm9', 'm11', 'm6'):
            s = SCALES['dorian']
        elif q in ('m', 'min', 'mmaj7'):
            s = SCALES['minor']
        elif q in ('m7b5', 'dim', 'dim7'):
            s = (0, 1, 3, 5, 6, 8, 10)
        else:
            s = SCALES['major']
        return [(self.root + i) % 12 for i in s]

    def fifth(self):
        return (self.root + (6 if 6 in self.intervals and 7 not in self.intervals else 8 if 8 in self.intervals else 7)) % 12


def nearest(pc, around):
    """The pitch of pitch class pc nearest to MIDI note `around`."""
    base = around - ((around - pc) % 12)
    return base if around - base <= 6 else base + 12


def voicing(chord, center=60, n=4, prev=None, spread=False, drop_root=False):
    """A playable voicing: n notes round `center`, moving as little as possible from prev."""
    tones = chord.tones[:]
    if drop_root and len(tones) >= 4:
        tones = tones[1:]
    while len(tones) < n:
        tones.append(tones[len(tones) % len(chord.tones)])
    tones = tones[:n] if len(tones) > n else tones
    best, best_cost = None, 1e9
    for inv in range(len(tones)):
        order = tones[inv:] + tones[:inv]
        lo = nearest(order[0], center - 6)
        v = [lo]
        for pc in order[1:]:
            p = v[-1] + ((pc - v[-1]) % 12 or 12)
            if spread and len(v) == 1:
                p += 12 if p - v[0] < 5 else 0
            v.append(p)
        mid = sum(v) / len(v)
        cost = abs(mid - center) * 0.6
        if prev:
            cost += sum(min(abs(a - b) for b in prev) for a in v) * 0.5
        if cost < best_cost:
            best, best_cost = v, cost
    return best


class Section:
    def __init__(self, name, start, bars, changes, meter):
        self.name, self.start, self.bars, self.meter = name, start, bars, meter
        self.changes = changes  # [(beat within section, Chord)]

    @property
    def beats(self):
        return self.bars * self.meter

    @property
    def end(self):
        return self.start + self.beats

    def chord_at(self, beat):
        """Chord sounding at song beat `beat`."""
        rel = beat - self.start
        c = self.changes[0][1]
        for b, ch in self.changes:
            if b <= rel + 1e-6:
                c = ch
        return c

    def chord_spans(self):
        """[(song beat, length, chord)] for each change in this section."""
        out = []
        for i, (b, ch) in enumerate(self.changes):
            nb = self.changes[i + 1][0] if i + 1 < len(self.changes) else self.beats
            out.append((self.start + b, nb - b, ch))
        return out


class Song:
    def __init__(self, sid, title, artist, station, bpm, key='C', meter=4, seed=1, energy=2, swing=0.0):
        self.id, self.title, self.artist, self.station = sid, title, artist, station
        self.bpm, self.meter, self.energy, self.swing = bpm, meter, energy, swing
        self.key = pitch_class(key[:-1] if key.endswith('m') and len(key) > 1 and key[-2] != 'b' else key.rstrip('m'))
        self.minor = key.endswith('m')
        self.rng = np.random.default_rng(seed)
        self.seed = seed
        self.sections = []
        self.tracks = {}
        self.cc = {}
        self.drum_tracks = set()
        self.markers = {}
        self.config = {}
        self.master = {}
        self._melodies = {}

    # ---- form
    def section(self, name, progression, repeat=1):
        """progression: bars split by '|', each bar one or more chords spread evenly
        ('C7 | F7 | C7 G7'), '%' repeats the last bar's chord."""
        bars = [b.strip() for b in progression.split('|') if b.strip()]
        start = self.sections[-1].end if self.sections else 0
        changes = []
        last = None
        for r in range(repeat):
            for i, bar in enumerate(bars):
                syms = bar.split()
                bi = r * len(bars) + i
                for k, s in enumerate(syms):
                    if s == '%':
                        s = last
                    last = s
                    beat = bi * self.meter + k * self.meter / len(syms)
                    changes.append((beat, Chord(s)))
        sec = Section(name, start, len(bars) * repeat, changes, self.meter)
        self.sections.append(sec)
        return sec

    def lengthen(self, seconds):
        """Radio-length: repeats the song's body (everything between the intro and
        the outro) in order, as verse 3, chorus 4..., until it runs `seconds`. Call
        it after the form, before any parts or markers."""
        if len(self.sections) < 3:
            return
        intro, body, outro = self.sections[0], self.sections[1:-1], self.sections[-1]
        count = {}
        for sec in body:
            base = sec.name.rstrip('0123456789')
            count[base] = count.get(base, 0) + 1
        out, i = list(body), 0
        while (intro.beats + sum(x.beats for x in out) + outro.beats) * 60.0 / self.bpm < seconds:
            src = body[i % len(body)]
            base = src.name.rstrip('0123456789')
            count[base] = count.get(base, 0) + 1
            out.append(Section(f'{base}{count[base]}', 0, src.bars, list(src.changes), self.meter))
            i += 1
        self.sections = [intro] + out + [outro]
        t = 0
        for sec in self.sections:
            sec.start = t
            t += sec.beats

    def find(self, *names):
        return [s for s in self.sections if s.name in names or s.name.rstrip('0123456789') in names] if names else list(self.sections)

    def chord_at(self, beat):
        for s in self.sections:
            if s.start <= beat < s.end:
                return s.chord_at(beat)
        return self.sections[-1].changes[-1][1]

    @property
    def length(self):
        return self.sections[-1].end if self.sections else 0

    # ---- notes
    def add(self, track, beat, length, pitch, vel, drum=False):
        self.tracks.setdefault(track, []).append([float(beat), float(length), int(pitch), int(np.clip(vel, 1, 127))])
        if drum:
            self.drum_tracks.add(track)

    def control(self, track, beat, cc, value):
        self.cc.setdefault(track, []).append((float(beat), int(cc), int(value)))

    def mark(self, name, beat):
        self.markers[name] = beat

    def play(self, track, **cfg):
        """How a track is played and mixed (written to the .toml)."""
        self.config[track] = cfg

    # ---- feel
    def humanize(self, track, timing=0.008, velocity=6, swing=None, swing_unit=0.5, push=0.0):
        """Players aren't machines: swing the off-beats, nudge every note a few ms
        (seconds, sd), shade velocities. push: the whole part early (<0) or late."""
        sw = self.swing if swing is None else swing
        spb = 60.0 / self.bpm
        for n in self.tracks.get(track, []):
            b = n[0]
            if sw:
                pos = (b / swing_unit) % 2
                if abs(pos - 1) < 0.02:  # an off-beat of the swing unit
                    n[0] = b + swing_unit * sw * 0.5
            n[0] += (self.rng.normal(0, timing) + push) / spb
            n[0] = max(0.0, n[0])
            n[3] = int(np.clip(n[3] + self.rng.normal(0, velocity), 1, 127))

    # ---- output
    def write(self, folder):
        os.makedirs(folder, exist_ok=True)
        mid = mido.MidiFile(ticks_per_beat=TPB)
        meta = mido.MidiTrack()
        meta.append(mido.MetaMessage('track_name', name=self.title, time=0))
        meta.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(self.bpm), time=0))
        meta.append(mido.MetaMessage('time_signature', numerator=self.meter, denominator=4, time=0))
        ev = [(int(round(b * TPB)), 'marker', n) for n, b in self.markers.items()]
        ev += [(int(round(s.start * TPB)), 'section', s.name) for s in self.sections]
        now = 0
        for t, kind, n in sorted(ev):
            meta.append(mido.MetaMessage('marker', text=n if kind == 'marker' else f'[{n}]', time=t - now))
            now = t
        mid.tracks.append(meta)
        ch = 0
        for name, notes in self.tracks.items():
            tr = mido.MidiTrack()
            tr.append(mido.MetaMessage('track_name', name=name, time=0))
            c = 9 if name in self.drum_tracks else ch
            if c != 9:
                ch = (ch + 1) % 16
                ch = 10 if ch == 9 else ch
            events = []
            for b, l, p, v in notes:
                t0 = int(round(b * TPB))
                t1 = max(t0 + 1, int(round((b + l) * TPB)))
                events.append((t0, 1, mido.Message('note_on', note=p, velocity=v, channel=c)))
                events.append((t1, 0, mido.Message('note_off', note=p, velocity=0, channel=c)))
            for b, cc, v in self.cc.get(name, []):
                events.append((int(round(b * TPB)), -1, mido.Message('control_change', control=cc, value=v, channel=c)))
            events.sort(key=lambda e: (e[0], e[1]))
            now = 0
            for t, _, m in events:
                m.time = t - now
                tr.append(m)
                now = t
            mid.tracks.append(tr)
        mid.save(os.path.join(folder, self.id + '.mid'))
        print(f'{self.station}/{self.id}: {self.length} beats, {self.length * 60.0 / self.bpm:.0f} s')
        with open(os.path.join(folder, self.id + '.toml'), 'w', encoding='utf-8', newline='\n') as f:
            f.write(f'# {self.title}: written by tools/music/songs/{self.station}/{self.id}.py (an original Redline song).\n')
            f.write('# Change the notes in the .mid (any DAW), the mix here, then: python tools/music/redline_band.py render THIS.toml\n')
            for k, v in (('title', self.title), ('artist', self.artist), ('station', self.station), ('energy', self.energy)):
                f.write(f'{k} = {toml_value(v)}\n')
            if self.master:
                f.write('\n[master]\n')
                for k, v in self.master.items():
                    f.write(f'{k} = {toml_value(v)}\n')
            for name, cfg in self.config.items():
                if name not in self.tracks:
                    continue
                f.write(f'\n[track."{name}"]\n')
                for k, v in cfg.items():
                    f.write(f'{k} = {toml_value(v)}\n')
        return os.path.join(folder, self.id + '.toml')


def toml_value(v):
    if isinstance(v, bool):
        return 'true' if v else 'false'
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return '"' + v.replace('\\', '\\\\').replace('"', '\\"') + '"'
    if isinstance(v, dict):
        return '{ ' + ', '.join(f'{k} = {toml_value(x)}' for k, x in v.items()) + ' }'
    if isinstance(v, (list, tuple)):
        return '[' + ', '.join(toml_value(x) for x in v) + ']'
    raise TypeError(type(v))


# =================================================================== drums

KIT = dict(kick=36, snare=38, stick=37, rim=40, hat=42, pedal=44, open=46, crash=49, ride=51, bell=53,
           tom_hi=47, tom_mid=45, tom_lo=43, floor=41, crash2=57, clap=39)
VEL = {'X': 118, 'x': 96, 'o': 62, '.': 0, '-': 0, 'g': 40}


def grid(song, track, beat, pattern, piece, steps_per_beat=4, vel_scale=1.0, kit=KIT, length=0.1):
    """A drum line on a step grid: 'X' accent, 'x' hit, 'o' soft, 'g' ghost, '.' rest."""
    pattern = pattern.replace(' ', '')
    for i, ch in enumerate(pattern):
        v = VEL.get(ch, 0)
        if v:
            song.add(track, beat + i / steps_per_beat, length, kit[piece], v * vel_scale, drum=True)


def groove(song, track, sections, lines, steps_per_beat=4, bars_per_pattern=1, vel_scale=1.0, fill=True,
           crash_on_start=True, fill_style='toms', kit=KIT, skip_last_bar_for_fill=True):
    """Repeats a groove (dict piece -> pattern string, one or more bars) over sections,
    with a fill into each next section and a crash where a section starts."""
    for sec in sections:
        n_steps = None
        for b in range(0, sec.bars, bars_per_pattern):
            beat = sec.start + b * song.meter
            last = b + bars_per_pattern >= sec.bars
            for piece, pat in lines.items():
                p = pat.replace(' ', '')
                n_steps = len(p)
                if last and fill and skip_last_bar_for_fill and piece in ('snare', 'hat', 'ride', 'open', 'stick'):
                    # leave the last half bar for the fill
                    cut = int(len(p) - steps_per_beat * song.meter / 2)
                    p = p[:cut]
                grid(song, track, beat, p, piece, steps_per_beat, vel_scale, kit)
            if b == 0 and crash_on_start and sec.start > 0:
                song.add(track, beat, 1.0, kit['crash'], 110 * vel_scale, drum=True)
        if fill:
            drum_fill(song, track, sec.end - song.meter / 2, song.meter / 2, fill_style, vel_scale, kit)


def drum_fill(song, track, beat, beats, style='toms', vel_scale=1.0, kit=KIT):
    r = song.rng
    n = int(beats * 4)
    if style == 'snare':
        for i in range(n):
            song.add(track, beat + i / 4, 0.1, kit['snare'], (70 + 40 * i / n) * vel_scale, drum=True)
    elif style == 'brush':
        for i in range(0, n, 2):
            song.add(track, beat + i / 4, 0.2, kit['snare'], (55 + 25 * i / n) * vel_scale, drum=True)
        song.add(track, beat + (n - 1) / 4, 0.1, kit['snare'], 90 * vel_scale, drum=True)
    elif style == 'none':
        pass
    else:  # down the toms
        toms = ['snare', 'tom_hi', 'tom_mid', 'floor']
        for i in range(n):
            t = toms[min(len(toms) - 1, int(i / n * len(toms)))]
            if r.random() < 0.85 or i == n - 1:
                song.add(track, beat + i / 4, 0.1, kit[t], (80 + 35 * i / n) * vel_scale, drum=True)
        song.add(track, beat + beats - 0.25, 0.1, kit['kick'], 100 * vel_scale, drum=True)


# =================================================================== bass

def bass_line(song, track, sections, style='root_fifth', octave=36, vel=96, length=None, approach=True, tumbao=False):
    """Bass for each chord: root_fifth, walking, boogie, rock8, oompah, offbeat (house),
    soul (syncopated with chromatic pick-ups), long (one long note), tumbao (latin)."""
    r = song.rng
    for sec in sections:
        spans = sec.chord_spans()
        for i, (b0, ln, ch) in enumerate(spans):
            nxt = spans[i + 1][2] if i + 1 < len(spans) else song.chord_at(sec.end + 0.01) if sec.end < song.length else ch
            root = nearest(ch.bass, octave + 4)
            fifth = root + 7 if root + 7 <= octave + 16 else root - 5
            beats = int(round(ln))
            if style == 'long':
                song.add(track, b0, ln * 0.97, root, vel)
            elif style == 'root_fifth':  # country/polka two-beat
                for k in range(beats):
                    p = root if k % 2 == 0 else fifth
                    if approach and k == beats - 1 and beats >= 4 and r.random() < 0.5:
                        p = nearest(nxt.root, root) + (-1 if r.random() < 0.5 else 2)
                    song.add(track, b0 + k, 0.6 if length is None else length, p, vel - (10 if k % 2 else 0))
            elif style == 'oompah':
                for k in range(0, beats, 2 if song.meter != 3 else 3):
                    song.add(track, b0 + k, 0.45, root if (k // 2) % 2 == 0 else fifth, vel)
            elif style == 'walking':
                tones = ch.scale()
                cur = root
                for k in range(beats):
                    if k == 0:
                        p = root
                    elif k == beats - 1:
                        tgt = nearest(nxt.root, cur)
                        p = tgt + (1 if r.random() < 0.5 else -1)
                    else:
                        step = r.choice([-2, -1, 1, 2, 3, -3], p=[0.15, 0.2, 0.25, 0.2, 0.1, 0.1])
                        p = cur + step
                        while p % 12 not in tones and p % 12 not in ch.tones:
                            p += 1 if step > 0 else -1
                    p = int(np.clip(p, octave - 5, octave + 19))
                    song.add(track, b0 + k, 0.9, p, vel - (8 if k % 2 else 0))
                    cur = p
            elif style == 'boogie':  # R 3 5 6 b7 6 5 3 in 8ths
                seq = [0, 4, 7, 9, 10, 9, 7, 4] if not ch.minor else [0, 3, 7, 9, 10, 9, 7, 3]
                for k in range(beats * 2):
                    song.add(track, b0 + k * 0.5, 0.45, root + seq[k % 8], vel - (12 if k % 2 else 0))
            elif style == 'rock8':
                for k in range(beats * 2):
                    p = root
                    if k == beats * 2 - 1 and approach and r.random() < 0.4:
                        p = fifth
                    song.add(track, b0 + k * 0.5, 0.42, p, vel - (10 if k % 2 else 0))
            elif style == 'offbeat':  # house: the off-beat, octave jumps
                for k in range(beats):
                    song.add(track, b0 + k + 0.5, 0.35, root + (12 if (k % 4 == 3 and r.random() < 0.5) else 0), vel)
                    if r.random() < 0.3:
                        song.add(track, b0 + k + 0.75, 0.2, root, vel - 25)
            elif style == 'soul':
                pat = [(0, 0.75, 0), (0.75, 0.25, 0), (1.5, 0.5, 7), (2.5, 0.5, 12), (3.0, 0.5, 10), (3.5, 0.5, 7)]
                for k in range(0, beats, 4):
                    for off, l, iv in pat:
                        if off + k < beats:
                            iv2 = iv if iv != 10 or not ch.minor else 10
                            song.add(track, b0 + k + off, l * 0.9, root + iv2, vel - (14 if off % 1 else 0))
                if approach and beats >= 2:
                    song.add(track, b0 + beats - 0.25, 0.2, nearest(nxt.root, root) - 1, vel - 20)
            elif style == 'tumbao':  # anticipated: 'and' of 2 and beat 4
                for k in range(0, beats, 4):
                    if k == 0 and i == 0 and sec.start == 0:
                        song.add(track, b0, 1.4, root, vel)
                    song.add(track, b0 + k + 1.5, 1.4, nearest(nxt.root if k + 4 >= beats else ch.root, root), vel)
                    song.add(track, b0 + k + 3.0, 0.9, fifth, vel - 8)
            elif style == 'cumbia':
                for k in range(0, beats, 2):
                    song.add(track, b0 + k, 0.8, root, vel)
                    song.add(track, b0 + k + 1, 0.6, fifth, vel - 10)
                    song.add(track, b0 + k + 1.5, 0.4, fifth, vel - 18)
            elif style == 'slow_ballad':
                song.add(track, b0, min(ln, 2) * 0.95, root, vel)
                if ln >= 3:
                    song.add(track, b0 + 2, 1.0, fifth, vel - 12)
                    song.add(track, b0 + 3, 0.9, root + (12 if r.random() < 0.3 else 0), vel - 14)
            elif style == 'trap':  # long sub notes with slides
                song.add(track, b0, ln * 0.6, root, vel)
                if ln >= 4:
                    song.add(track, b0 + ln * 0.625, ln * 0.12, root, vel - 15)
                    song.add(track, b0 + ln * 0.8125, ln * 0.18, root + 12 if r.random() < 0.4 else root + 7, vel - 10)
            else:
                raise ValueError(style)


# =================================================================== chords

def comp(song, track, sections, style='block', center=60, notes=4, vel=78, prev=None, spread=False):
    """Chord parts: block (one per change), pad (held), stabs (house off-beats), shuffle
    (piano, swung 8th triplets feel), afterbeat (polka/waltz chick), strum (guitar),
    power (rock power chords in 8ths), montuno (latin piano figure), arp (broken chord),
    charleston, gospel (half-note pushes)."""
    r = song.rng
    v_prev = prev
    for sec in sections:
        for b0, ln, ch in sec.chord_spans():
            v = voicing(ch, center, notes, v_prev, spread)
            v_prev = v
            beats = int(round(ln))
            if style == 'block':
                for p in v:
                    song.add(track, b0, ln * 0.95, p, vel)
            elif style == 'pad':
                for p in v:
                    song.add(track, b0, ln, p, vel)
            elif style == 'stabs':
                for k in range(beats):
                    for p in v:
                        song.add(track, b0 + k + 0.5, 0.22, p, vel + (8 if k % 2 else 0))
            elif style == 'house_piano':  # the classic: syncopated 8th/16th pushes
                hits = [0, 0.75, 1.5, 2.5, 3.25]
                for k in range(0, beats, 4):
                    for h in hits:
                        if k + h < beats:
                            for p in v:
                                song.add(track, b0 + k + h, 0.3, p, vel + (10 if h in (0, 1.5) else 0))
            elif style == 'shuffle':
                bass_note = nearest(ch.root, center - 17)
                for k in range(beats):
                    for p in v:
                        song.add(track, b0 + k + 0.5, 0.28, p, vel - 6)
                    if k % 2 == 0:
                        song.add(track, b0 + k, 0.4, bass_note, vel)
            elif style == 'afterbeat':
                step = 1
                for k in range(beats):
                    if song.meter == 3:
                        if k % 3 == 0:
                            continue
                    elif k % 2 == 0:
                        continue
                    for p in v:
                        song.add(track, b0 + k, 0.35, p, vel)
            elif style == 'polka':  # chords on every off-beat ('and')
                for k in range(beats):
                    for p in v:
                        song.add(track, b0 + k + 0.5, 0.25, p, vel)
            elif style in ('strum', 'strum_soft', 'strum_country', 'strum_ballad'):
                # down-strums on beats, up on the 'ands', the strings 12-25 ms apart
                g = guitar_shape(ch, center)
                pat = {'strum': 'D.DU.UDU', 'strum_soft': 'D...D.DU', 'strum_country': 'D.DUD.DU',
                       'strum_ballad': 'D..UD.D.'}[style]
                for k in range(0, beats * 2):
                    s = pat[k % len(pat)]
                    if s == '.':
                        continue
                    strings = g if s == 'D' else list(reversed(g[2:]))
                    for j, p in enumerate(strings):
                        song.add(track, b0 + k * 0.5 + j * 0.018 * song.bpm / 60, 0.48 if k % 2 == 0 else 0.4, p,
                                 (vel if s == 'D' else vel - 14) - j * 2)
            elif style == 'arp':
                pat = [0, 1, 2, 3, 2, 1] if len(v) >= 4 else [0, 1, 2, 1]
                for k in range(beats * 2):
                    song.add(track, b0 + k * 0.5, 0.9, v[pat[k % len(pat)] % len(v)], vel - (8 if k % 2 else 0))
            elif style == 'arp16':
                pat = [0, 1, 2, 3, 2, 1, 0, 2]
                for k in range(beats * 4):
                    song.add(track, b0 + k * 0.25, 0.3, v[pat[k % len(pat)] % len(v)], vel - (10 if k % 2 else 0))
            elif style == 'power':
                root = nearest(ch.bass, center - 12)
                for k in range(beats * 2):
                    for p in (root, root + 7, root + 12):
                        song.add(track, b0 + k * 0.5, 0.45, p, vel - (6 if k % 2 else 0))
            elif style == 'power_long':
                root = nearest(ch.bass, center - 12)
                for p in (root, root + 7, root + 12):
                    song.add(track, b0, ln * 0.98, p, vel)
            elif style == 'montuno':
                # the piano guajeo: octave-doubled chord tones in syncopated 8ths
                tones = sorted(v)
                fig = [0, 2, 1, 2, 0, 2, 1, 3]
                for k in range(beats * 2):
                    if k % 8 in (0, 3, 5) and k % 8 != 0 or k % 8 in (2, 4, 6, 7):
                        p = tones[fig[k % 8] % len(tones)]
                        song.add(track, b0 + k * 0.5, 0.4, p, vel)
                        song.add(track, b0 + k * 0.5, 0.4, p + 12, vel - 6)
            elif style == 'charleston':
                for p in v:
                    song.add(track, b0, 0.5, p, vel)
                    if beats >= 2:
                        song.add(track, b0 + 1.5, 0.5, p, vel - 6)
            elif style == 'gospel':
                for k in range(0, beats, 2):
                    for p in v:
                        song.add(track, b0 + k - (0.5 if k > 0 else 0), 1.4, p, vel + (6 if k == 0 else 0))
            elif style == 'boom_chick':  # piano left-hand bass, right-hand chord
                bass_note = nearest(ch.root, center - 19)
                for k in range(beats):
                    if k % 2 == 0:
                        song.add(track, b0 + k, 0.8, bass_note if (k // 2) % 2 == 0 else bass_note + 7, vel)
                    else:
                        for p in v:
                            song.add(track, b0 + k, 0.5, p, vel - 8)
            elif style == 'waltz':
                bass_note = nearest(ch.root, center - 19)
                for k in range(0, beats, 3):
                    song.add(track, b0 + k, 0.9, bass_note if (k // 3) % 2 == 0 else bass_note + 7, vel)
                    for j in (1, 2):
                        if k + j < beats:
                            for p in v:
                                song.add(track, b0 + k + j, 0.6, p, vel - 10)
            else:
                raise ValueError(style)
    return v_prev


def guitar_shape(ch, center=55):
    """Six-string-ish voicing: root low, then chord tones stacked like an open/barre chord."""
    root = nearest(ch.bass, center - 12)
    out = [root]
    order = [7, 12, 16 if not ch.minor else 15, 19, 24]
    tones = set(ch.tones)
    for iv in order:
        p = root + iv
        if p % 12 in tones:
            out.append(p)
        else:
            # move to the nearest chord tone
            for d in (1, -1, 2, -2):
                if (p + d) % 12 in tones:
                    out.append(p + d)
                    break
    for t in ch.tones:  # make sure the 7th / colour is there
        if all(p % 12 != t for p in out):
            out.append(nearest(t, out[-2]))
    return sorted(set(out))[:6]


# =================================================================== melody

RHYTHMS = {
    # each: list of (start, length) in beats within a 2-bar (8 beat) cell
    'ballad': [[(0, 1.5), (1.5, 0.5), (2, 2), (4, 1), (5, 1), (6, 2)],
               [(0.5, 0.5), (1, 1), (2, 1), (3, 1), (4, 3)],
               [(0, 1), (1, 0.5), (1.5, 2.5), (4.5, 0.5), (5, 1), (6, 1.5)]],
    'swing': [[(0, 0.5), (0.5, 0.5), (1, 1), (2, 0.5), (2.5, 1.5), (4.5, 0.5), (5, 0.5), (5.5, 2.5)],
              [(0.5, 0.5), (1, 0.5), (1.5, 1), (3, 1), (4, 0.5), (4.5, 0.5), (5, 1), (6, 2)],
              [(0, 1.5), (2, 0.5), (2.5, 0.5), (3, 1), (4, 2), (6.5, 0.5), (7, 1)]],
    'pop': [[(0, 0.5), (0.5, 0.5), (1, 0.5), (1.5, 1.5), (3, 1), (4, 0.5), (4.5, 0.5), (5, 1), (6, 2)],
            [(0.5, 0.5), (1, 1), (2, 0.5), (2.5, 0.5), (3, 1), (4, 1.5), (5.5, 0.5), (6, 2)],
            [(0, 1), (1, 1), (2, 1.5), (3.5, 0.5), (4, 1), (5, 1), (6, 1), (7, 1)]],
    'busy': [[(0, 0.25), (0.25, 0.25), (0.5, 0.5), (1, 0.5), (1.5, 0.5), (2, 1), (3, 0.5), (3.5, 0.5),
              (4, 0.5), (4.5, 0.25), (4.75, 0.25), (5, 1), (6, 0.5), (6.5, 0.5), (7, 1)],
             [(0, 0.5), (0.5, 0.25), (0.75, 0.75), (1.5, 0.5), (2, 0.5), (2.5, 1.5), (4, 0.5), (4.5, 0.5),
              (5, 0.5), (5.5, 0.5), (6, 2)]],
    'waltz': [[(0, 2), (2, 1), (3, 1), (4, 1), (5, 1)], [(0, 1), (1, 1), (2, 1), (3, 3)],
              [(0, 1.5), (1.5, 0.5), (2, 1), (3, 2), (5, 1)]],  # 6-beat cells (2 bars of 3)
    'polka': [[(0, 0.5), (0.5, 0.5), (1, 0.5), (1.5, 0.5), (2, 1), (3, 1), (4, 0.5), (4.5, 0.5), (5, 0.5), (5.5, 0.5), (6, 2)],
              [(0, 0.25), (0.25, 0.25), (0.5, 0.5), (1, 0.5), (1.5, 0.5), (2, 0.5), (2.5, 0.5), (3, 1), (4, 1), (5, 1), (6, 1), (7, 1)]],
    'hook': [[(0, 0.75), (0.75, 0.75), (1.5, 1), (2.5, 0.5), (3, 1), (4, 0.75), (4.75, 0.75), (5.5, 2.5)],
             [(0, 0.5), (0.5, 0.5), (1, 0.5), (1.5, 0.5), (2, 2), (4, 0.5), (4.5, 0.5), (5, 0.5), (5.5, 0.5), (6, 2)]],
}


def melody(song, track, sections, low=60, high=84, rhythm='pop', vel=92, scale=None, key_scale=None,
           density=1.0, legato=0.92, repeat_by_name=True, ornament=0.0, blue=0.0, contour='arch'):
    """A tune over the sections: 2-bar cells of a rhythm, chord tones on the strong
    beats and scale steps between, an arch over each 4 bars, the answer phrase
    ending home. Sections with the same name get the same tune (a chorus comes back
    as a chorus), so a song has its hook."""
    r = song.rng
    cell_beats = 2 * song.meter
    if key_scale is None:
        key_scale = 'minor' if song.minor else 'major'
    ks = [(song.key + i) % 12 for i in SCALES[key_scale]]
    for sec in sections:
        name = sec.name.rstrip('0123456789')
        cached = song._melodies.get((track, name)) if repeat_by_name else None
        if cached is not None and len(cached[0]) and cached[1] == sec.bars:
            for b, l, p, v in cached[0]:
                song.add(track, sec.start + b, l, p, v)
            continue
        notes = []
        cells = int(np.ceil(sec.beats / cell_beats))
        motif = RHYTHMS[rhythm][int(r.integers(len(RHYTHMS[rhythm])))]
        alt = RHYTHMS[rhythm][int(r.integers(len(RHYTHMS[rhythm])))]
        prev = int(np.clip(nearest(song.key, (low + high) // 2), low, high))
        mid = (low + high) / 2
        for c in range(cells):
            cell_start = sec.start + c * cell_beats
            # phrase shape: A A' B A'' over each 4 cells; the last cell resolves
            role = c % 4
            rh = motif if role in (0, 1, 3) else alt
            if density < 1.0:
                rh = [n for k, n in enumerate(rh) if k == 0 or r.random() < density]
            target_hi = mid + (4 if role == 2 else 2 if role == 1 else 0) + (3 if contour == 'rise' and c > cells / 2 else 0)
            for k, (off, ln) in enumerate(rh):
                if off >= cell_beats - 0.01:
                    break
                ln = min(ln, cell_beats - off)
                b = cell_start + off
                if b >= sec.end - 0.01:
                    break
                ch = song.chord_at(b + 0.01)
                strong = (off % 2 == 0) if song.meter == 4 else (off % 3 == 0)
                pcs = ch.tones if strong else (scale or ch.scale())
                if not strong and r.random() < 0.6:
                    pcs = [p for p in pcs if p in ks] or pcs
                # move by a step mostly, leap sometimes, towards the phrase target
                pull = target_hi - prev
                cands = [p for p in range(low, high + 1) if p % 12 in pcs]
                if not cands:
                    continue
                w = []
                for p in cands:
                    d = p - prev
                    wgt = np.exp(-abs(d) / (2.2 if strong else 1.6))
                    wgt *= np.exp(-abs((p - target_hi) - 0) / 9.0)
                    if d == 0:
                        wgt *= 0.35
                    if np.sign(d) == np.sign(pull) and pull != 0:
                        wgt *= 1.4
                    w.append(wgt)
                w = np.array(w) / sum(w)
                p = int(r.choice(cands, p=w))
                last_of_phrase = role == 3 and k == len(rh) - 1
                if last_of_phrase or (c == cells - 1 and k == len(rh) - 1):
                    home = [q for q in range(low, high + 1) if q % 12 in (song.key, (song.key + (3 if song.minor else 4)) % 12)]
                    p = min(home, key=lambda q: abs(q - prev)) if home else p
                if blue and r.random() < blue and strong is False:
                    bn = [q for q in range(p - 2, p + 3) if q % 12 == (song.key + 3) % 12]
                    if bn:
                        p = bn[0]
                notes.append((b - sec.start, ln * legato, p, vel + (8 if strong else 0) - (6 if ln < 0.5 else 0)))
                if ornament and r.random() < ornament and ln >= 1:
                    notes.append((b - sec.start - 0.12, 0.1, p + (2 if p + 2 <= high else -1), vel - 20))  # a grace note
                prev = p
        song._melodies[(track, name)] = (notes, sec.bars)
        for b, l, p, v in notes:
            song.add(track, sec.start + b, l, p, v)


def blues_lick(song, track, sections, low=55, high=79, vel=92, density=0.8, rhythm='swing'):
    """Improvised blues answers: blues scale, call phrases in the first half of each
    4 bars, rests in the second (so a voice or another player answers)."""
    r = song.rng
    bs = [(song.key + i) % 12 for i in SCALES['blues']]
    for sec in sections:
        for c in range(0, sec.bars, 2):
            if r.random() > density:
                continue
            cell = sec.start + c * song.meter
            rh = RHYTHMS[rhythm][int(r.integers(len(RHYTHMS[rhythm])))]
            prev = nearest(song.key, (low + high) // 2 + 5)
            for off, ln in rh:
                if off >= song.meter * 1.5:  # leave space
                    break
                cands = [p for p in range(low, high + 1) if p % 12 in bs]
                d = np.array([abs(p - prev) for p in cands], float)
                w = np.exp(-d / 2.0) * (1 + 0.5 * (np.array(cands) < prev))
                p = int(r.choice(cands, p=w / w.sum()))
                song.add(track, cell + off, ln * 0.9, p, vel + int(r.integers(-8, 9)))
                prev = p
            # end on the root, or the 5th, held
            end = [p for p in range(low, high + 1) if p % 12 in (song.key, (song.key + 7) % 12)]
            song.add(track, cell + song.meter * 1.5, song.meter * 0.4, min(end, key=lambda q: abs(q - prev)), vel)
