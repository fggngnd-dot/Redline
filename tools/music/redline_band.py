#!/usr/bin/env python3
"""Redline Band: turns a MIDI file into a finished song played on real recorded
instruments (radio R2). Free, no DAW needed.

A song is two files side by side in tools/music/songs/<station>/:

  <id>.mid   the notes: one track per player. Write it here, or in LMMS,
             FL Studio or any DAW, and save it as MIDI. Markers (MIDI marker
             or cue events) named "intro_end" and "outro_start" tell the radio
             where its DJ may talk over the song; "fade" starts a fade-out.
  <id>.toml  who plays what and how it is mixed:

      title = "Night Shift at the Rail Yard"
      artist = "Rusty Hinge & the Third Shift"
      station = "blueline"
      energy = 2                      # 1 calm .. 3 driving (the radio alternates)
      [track.Drums]                   # the MIDI track's name
      program = "karoryfer.unruly-drums/Programs/02-kit-brushes.sfz"
      gain = -3                       # dB
      pan = -0.1                      # -1 left .. 1 right
      room = 0.2                      # send to the room
      cc = { 4 = 127 }                # the program's controls (mic levels...)
      [master]
      room = "room"                   # a real recorded space: assets/sounds/reverb/<name>.flac
      loudness = -16                  # LUFS, integrated

Every program is an SFZ instrument in the sample folder (fetch_band.py
downloads the free CC0 libraries). A track can also name a VSCO 2 / VCSL
instrument folder (`folder = "VSCO-2-CE/Woodwinds/Clarinet/..."`) whose file
names carry their notes.

    python tools/music/redline_band.py render tools/music/songs/blueline/night_shift.toml
    python tools/music/redline_band.py render-all            # every song
    python tools/music/redline_band.py preview SONG.toml     # an MP3 next to it, game files untouched

Writes assets/sounds/stations/<station>/<id>.mp3 and the song's line in that
station's station.txt (length, the DJ's talk-over window, tempo, energy, licence).
"""
import argparse, glob, json, os, re, subprocess, sys, tomllib
import numpy as np
import mido

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sfz  # noqa: E402

SR = sfz.SR
ROOT = os.path.dirname(os.path.dirname(HERE))
SONGS = os.path.join(HERE, 'songs')
STATIONS = os.path.join(ROOT, 'assets', 'sounds', 'stations')
REVERB = os.path.join(ROOT, 'assets', 'sounds', 'reverb')


def sample_root():
    env = os.environ.get('REDLINE_INSTRUMENTS')
    if env:
        return env
    for p in (os.path.expanduser('~/radio-instruments'), os.path.join(ROOT, 'out', 'instruments'),
              os.path.expanduser('~/.cache/redline-instruments')):
        if os.path.isdir(p):
            return p
    return os.path.join(ROOT, 'out', 'instruments')


# ---------------------------------------------------------------- MIDI

class Track:
    def __init__(self, name):
        self.name = name
        self.notes = []   # (start s, length s, note, velocity)
        self.cc = []      # (time s, cc, value)


def read_midi(path):
    """Tracks (by name) with notes in seconds through the tempo map, and the markers."""
    mid = mido.MidiFile(path)
    tempo = []  # (tick, us per beat)
    for tr in mid.tracks:
        t = 0
        for m in tr:
            t += m.time
            if m.type == 'set_tempo':
                tempo.append((t, m.tempo))
    tempo.sort()
    if not tempo or tempo[0][0] != 0:
        tempo.insert(0, (0, 500000))
    tpb = mid.ticks_per_beat
    marks = [0.0]
    for i in range(1, len(tempo)):
        marks.append(marks[-1] + (tempo[i][0] - tempo[i - 1][0]) * tempo[i - 1][1] / 1e6 / tpb)

    def sec(tick):
        i = max(k for k in range(len(tempo)) if tempo[k][0] <= tick)
        return marks[i] + (tick - tempo[i][0]) * tempo[i][1] / 1e6 / tpb

    tracks, markers = {}, {}
    for n, tr in enumerate(mid.tracks):
        name = None
        t = 0
        on = {}
        out = Track(None)
        for m in tr:
            t += m.time
            if m.type == 'track_name' and name is None:
                name = m.name.strip()
            elif m.type in ('marker', 'cue_marker', 'text') and m.text.strip().lower() in ('intro_end', 'outro_start', 'fade', 'end'):
                markers[m.text.strip().lower()] = sec(t)
            elif m.type == 'note_on' and m.velocity > 0:
                on.setdefault((m.channel, m.note), []).append((t, m.velocity))
            elif m.type in ('note_off', 'note_on'):
                q = on.get((m.channel, m.note))
                if q:
                    t0, v = q.pop(0)
                    out.notes.append((sec(t0), max(0.01, sec(t) - sec(t0)), m.note, v))
            elif m.type == 'control_change':
                out.cc.append((sec(t), m.control, m.value))
        if out.notes:
            out.name = name or f'Track {n}'
            out.notes.sort()
            tracks[out.name] = out
    first_tempo = 60e6 / tempo[0][1]
    return tracks, markers, first_tempo


# ---------------------------------------------------------------- DSP

def biquad(x, kind, f, q=0.707, gain_db=0.0):
    """RBJ cookbook filter on a stereo buffer: lowpass, highpass, lowshelf, highshelf, peak."""
    from scipy.signal import lfilter
    A = 10 ** (gain_db / 40)
    w = 2 * np.pi * f / SR
    c, s = np.cos(w), np.sin(w)
    al = s / (2 * q)
    if kind == 'lowpass':
        b = [(1 - c) / 2, 1 - c, (1 - c) / 2]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'highpass':
        b = [(1 + c) / 2, -(1 + c), (1 + c) / 2]; a = [1 + al, -2 * c, 1 - al]
    elif kind == 'peak':
        b = [1 + al * A, -2 * c, 1 - al * A]; a = [1 + al / A, -2 * c, 1 - al / A]
    elif kind in ('lowshelf', 'highshelf'):
        sq = 2 * np.sqrt(A) * al
        if kind == 'lowshelf':
            b = [A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq)]
            a = [(A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq]
        else:
            b = [A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq)]
            a = [(A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq]
    else:
        raise ValueError(kind)
    b, a = np.array(b) / a[0], np.array(a) / a[0]
    return lfilter(b, a, x, axis=0).astype(np.float32)


def amp(x, drive, tone=3200.0):
    """A guitar amp and cabinet: the real DI'd guitar through a tube-like
    asymmetric waveshaper (4x oversampled) and a speaker-cab response."""
    from scipy.signal import resample_poly
    y = biquad(x, 'highpass', 110) * drive
    up = resample_poly(y, 4, 1, axis=0)
    up = np.tanh(up + 0.12) - np.tanh(0.12)
    up = np.tanh(1.6 * up) / np.tanh(1.6)
    y = resample_poly(up, 1, 4, axis=0).astype(np.float32)
    y = biquad(y, 'peak', 110, 0.9, 3.0)
    y = biquad(y, 'peak', 1600, 1.2, 2.0)
    y = biquad(y, 'lowpass', tone, 0.8)
    y = biquad(y, 'lowpass', tone * 1.6, 0.6)
    return y / max(1.0, drive ** 0.5)


def compress(x, threshold_db=-18.0, ratio=3.0, attack=0.01, release=0.15, knee=6.0):
    """A feed-forward RMS compressor (stereo-linked)."""
    from scipy.signal import lfilter
    p = np.mean(x.astype(np.float64) ** 2, 1)
    a = np.exp(-1 / (0.01 * SR))
    p = lfilter([1 - a], [1, -a], p)
    lv = 10 * np.log10(p + 1e-12)
    over = lv - threshold_db
    g = np.where(over <= -knee / 2, 0.0,
                 np.where(over >= knee / 2, -over * (1 - 1 / ratio), -(over + knee / 2) ** 2 / (2 * knee) * (1 - 1 / ratio)))
    # smooth the gain: fast attack, slow release
    out = np.empty_like(g)
    aa, ar = np.exp(-1 / (attack * SR)), np.exp(-1 / (release * SR))
    cur = 0.0
    # vectorised enough in chunks: a python loop over 10M samples is slow, so decimate
    step = 32
    gs = g[::step]
    sm = np.empty_like(gs)
    aa, ar = np.exp(-step / (attack * SR)), np.exp(-step / (release * SR))
    for i, v in enumerate(gs):
        k = aa if v < cur else ar
        cur = k * cur + (1 - k) * v
        sm[i] = cur
    out = np.interp(np.arange(len(g)), np.arange(len(gs)) * step, sm)
    return (x * (10 ** (out / 20))[:, None]).astype(np.float32)


def limit(x, ceiling_db=-1.0, release=0.08):
    """A look-ahead brickwall limiter on true peaks (4x oversampled detection)."""
    from scipy.signal import resample_poly
    from scipy.ndimage import maximum_filter1d
    ceil = 10 ** (ceiling_db / 20)
    up = resample_poly(x, 4, 1, axis=0)
    pk = np.abs(up).max(1).reshape(-1, 4).max(1) if len(up) >= 4 * len(x) else np.abs(x).max(1)
    pk = pk[:len(x)]
    need = np.minimum(1.0, ceil / np.maximum(pk, 1e-9))
    look = int(0.005 * SR)
    need = -maximum_filter1d(-need, size=2 * look + 1)  # hold the lowest gain around each peak
    step = 16
    gs = need[::step]
    sm = np.empty_like(gs)
    cur = 1.0
    ar = np.exp(-step / (release * SR))
    for i, v in enumerate(gs):
        cur = v if v < cur else ar * cur + (1 - ar) * v
        sm[i] = cur
    g = np.interp(np.arange(len(x)), np.arange(len(gs)) * step, sm)
    g = np.minimum(g, need)
    return (x * g[:, None]).astype(np.float32)


def loudness(x):
    import pyloudnorm
    return pyloudnorm.Meter(SR).integrated_loudness(x.astype(np.float64))


_irs = {}


def room(name):
    if name not in _irs:
        x, sr = sfz.sf.read(os.path.join(REVERB, name + '.flac'), dtype='float32', always_2d=True)
        if x.shape[1] == 1:
            x = np.repeat(x, 2, 1)
        if sr != SR:
            x = sfz.resample(x, sr / SR)
        x = x / np.sqrt(np.sum(x ** 2) / 2)
        _irs[name] = x
    return _irs[name]


def convolve(x, ir):
    from scipy.signal import fftconvolve
    y = np.stack([fftconvolve(x[:, c], ir[:, c]) for c in range(2)], 1)[:len(x)]
    return y.astype(np.float32)


def balance(x, p):
    if not p:
        return x
    a = (p + 1) * np.pi / 4
    return x * np.array([np.cos(a), np.sin(a)], np.float32) * np.sqrt(2)


# ---------------------------------------------------------------- render

def load_program(name, lib, cc=None, keyswitch=None):
    """'@vsco_clarinet' = one of tools/music/programs/*.sfz (samples in the sample
    folder); anything else is a path to an .sfz inside the sample folder."""
    if name.startswith('@'):
        return sfz.Program(os.path.join(HERE, 'programs', name[1:] + '.sfz'), cc=cc, keyswitch=keyswitch, sample_base=lib)
    return sfz.Program(os.path.join(lib, name), cc=cc, keyswitch=keyswitch)


def song_paths(toml_path):
    base = os.path.splitext(toml_path)[0]
    return base + '.mid', os.path.basename(base)


def render(toml_path, out=None, verbose=True):
    """The song as a mastered stereo buffer and its cue info."""
    with open(toml_path, 'rb') as f:
        cfg = tomllib.load(f)
    mid_path, sid = song_paths(toml_path)
    tracks, markers, bpm = read_midi(mid_path)
    lib = sample_root()
    master = cfg.get('master', {})
    end = max(n[0] + n[1] for t in tracks.values() for n in t.notes) + 6.0
    if 'end' in markers:
        end = markers['end']
    frames = int(end * SR)
    mix = np.zeros((frames, 2), np.float32)
    send = {}
    missing = []
    for name, tcfg in cfg.get('track', {}).items():
        tr = tracks.get(name)
        if tr is None:
            print(f'  ! {sid}: no MIDI track "{name}"')
            continue
        if 'program' in tcfg:
            prog = load_program(tcfg['program'], lib, cc=tcfg.get('cc'), keyswitch=tcfg.get('keyswitch'))
            pl = sfz.Player(prog, seed=abs(hash((sid, name))) % 2 ** 31)
        else:
            pl = FolderPlayer(os.path.join(lib, tcfg['folder']), tcfg, seed=abs(hash((sid, name))) % 2 ** 31)
        transpose = int(tcfg.get('transpose', 0))
        # sustain pedal: note-offs wait for the pedal to come up
        pedal = sorted((t, v >= 64) for t, c, v in tr.cc if c == 64)
        cc_events = sorted((t, c, v) for t, c, v in tr.cc if c != 64)
        ci = 0
        for st, ln, note, vel in tr.notes:
            while ci < len(cc_events) and cc_events[ci][0] <= st:
                pl.set_cc(cc_events[ci][1], cc_events[ci][2]); ci += 1
            off = st + ln
            down = False
            for pt, pv in pedal:  # is the pedal down when the key comes up?
                if pt > off:
                    break
                down = pv
            if down:
                ups = [pt for pt, pv in pedal if pt > off and not pv]
                off = ups[0] if ups else end - 1.0
            pl.note(st, note + transpose, vel, max(0.02, off - st))
        x = pl.mix(frames)
        played = getattr(pl, 'played', len(getattr(pl, 'voices', [])))
        if getattr(pl, 'missing', None):
            missing += sorted(pl.missing)[:3]
        pl = None
        sfz.forget()  # the next track most likely plays another library
        for spec in tcfg.get('eq', []):  # [kind, freq, (gain), (q)]
            kind, f = spec[0], spec[1]
            g = spec[2] if len(spec) > 2 else 0.0
            q = spec[3] if len(spec) > 3 else 0.707
            x = biquad(x, kind, f, q, g)
        if tcfg.get('amp'):
            x = amp(x, float(tcfg['amp']), float(tcfg.get('tone', 3200)))
        if tcfg.get('compress'):
            c = tcfg['compress']
            x = compress(x, c[0], c[1]) if isinstance(c, list) else compress(x)
        # every track is leveled by its loudness before its fader, so a fader
        # means the same whatever the sample library's own level
        rms = np.sqrt(np.mean(x[np.abs(x).max(1) > 1e-4] ** 2)) if np.any(np.abs(x) > 1e-4) else 0
        if rms > 0:
            x *= 0.1 / rms
        x = balance(x * 10 ** (tcfg.get('gain', 0.0) / 20), float(tcfg.get('pan', 0.0)))
        if 'width' in tcfg:  # mid/side width 0 (mono) .. 1 (as recorded) .. 1.5
            m, s = (x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2 * float(tcfg['width'])
            x = np.stack([m + s, m - s], 1)
        mix += x
        r = float(tcfg.get('room', 0.0))
        if r > 0:
            rn = tcfg.get('room_name', master.get('room', 'room'))
            send[rn] = send.get(rn, 0) + x * r
        if verbose:
            print(f'  {sid}/{name}: {len(tr.notes)} notes, {played} samples')
    for rn, s in send.items():
        mix += convolve(s, room(rn)) * float(master.get('room_level', 0.5))
    # master bus: tone, glue, loudness, true-peak ceiling
    mix = biquad(mix, 'highpass', 28, 0.7)
    for spec in master.get('eq', []):
        mix = biquad(mix, spec[0], spec[1], spec[3] if len(spec) > 3 else 0.707, spec[2] if len(spec) > 2 else 0.0)
    if 'fade' in markers:
        f0 = int(markers['fade'] * SR)
        fl = max(1, frames - f0 - int(0.5 * SR))
        g = np.ones(frames, np.float32)
        g[f0:f0 + fl] = np.linspace(1, 0, fl) ** 1.5
        g[f0 + fl:] = 0
        mix *= g[:, None]
    glue = master.get('glue', [-20.0, 2.0])
    mix = compress(mix / max(np.abs(mix).max(), 1e-9) * 0.5, glue[0], glue[1], 0.02, 0.25)
    target = float(master.get('loudness', -16.0))
    for _ in range(3):  # the limiter takes a little loudness: settle on the target
        lu = loudness(mix)
        mix = limit(mix * 10 ** ((target - lu) / 20), -1.0)
    # trim the silence at the end
    m = np.abs(mix).max(1)
    last = np.nonzero(m > 10 ** (-70 / 20))[0]
    if len(last):
        mix = mix[:min(len(mix), last[-1] + int(0.25 * SR))]
    length = len(mix) / SR
    intro = markers.get('intro_end', float(cfg.get('intro', 0.0)))
    outro = markers.get('outro_start', markers.get('fade', float(cfg.get('outro', max(0.0, length - 12.0)))))
    info = dict(id=sid, title=cfg['title'], artist=cfg['artist'], station=cfg['station'],
                length=round(length, 2), intro=round(intro, 2), outro=round(outro, 2), bpm=round(bpm),
                energy=int(cfg.get('energy', 2)), loudness=round(loudness(mix), 1),
                licence=cfg.get('licence', LICENCE))
    if missing:
        print('  ! missing samples:', missing[:5])
    return mix, info


class FolderPlayer:
    """A VSCO 2 / VCSL instrument (file names carry the note and dynamic) as a player."""

    def __init__(self, folder, cfg, seed=1):
        import instruments
        self.inst = instruments.pitched_folder(os.path.basename(folder), folder,
                                               pattern=cfg.get('pattern', r'_([A-G]#?)(-?\d)_v[l]?(\d)'),
                                               octave_shift=int(cfg.get('octave_shift', 0)),
                                               release=float(cfg.get('release', 0.15)),
                                               hold=bool(cfg.get('hold', False)))
        self.voices = []

    def set_cc(self, n, v):
        pass

    def note(self, t, note, vel, length):
        x = self.inst.render(note, vel, length).astype(np.float32)
        self.voices.append((int(round(t * SR)), x))

    def mix(self, frames):
        out = np.zeros((frames, 2), np.float32)
        for at, x in self.voices:
            k = min(len(x), frames - at)
            if k > 0:
                out[at:at + k] += x[:k]
        return out


def write_audio(path, x, kbps=160):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = np.clip(x, -1, 1).astype(np.float32).tobytes()
    cmd = ['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-']
    if path.endswith('.mp3'):
        cmd += ['-c:a', 'libmp3lame', '-b:a', f'{kbps}k', '-cutoff', '17000', path]
    else:
        cmd += ['-sample_fmt', 's16', path]
    subprocess.run(cmd, input=pcm, check=True)


LICENCE = 'Original (Redline). Played on CC0 and public-domain recordings of real instruments (stations/CREDITS.md)'


def song_line(info):
    return (f"song | file=stations/{info['station']}/{info['id']}.mp3 | title={info['title']} | artist={info['artist']} | length={info['length']:g} | "
            f"intro={info['intro']:g} | outro={info['outro']:g} | bpm={info['bpm']} | energy={info['energy']} | "
            f"licence={info['licence']}")


def update_station(info):
    """Puts the song's line into its station's station.txt (replacing an older one)."""
    path = os.path.join(STATIONS, info['station'], 'station.txt')
    lines = open(path, encoding='utf-8').read().splitlines() if os.path.exists(path) else []
    key = f"file=stations/{info['station']}/{info['id']}.mp3"
    lines = [l for l in lines if not (l.startswith('song') and key in l)]
    # songs go after the last song (or after the header)
    at = max([i for i, l in enumerate(lines) if l.startswith('song')] + [i for i, l in enumerate(lines) if l.startswith('station')] + [-1]) + 1
    lines.insert(at, song_line(info))
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = ap.add_subparsers(dest='cmd', required=True)
    r = sub.add_parser('render'); r.add_argument('songs', nargs='+')
    ra = sub.add_parser('render-all')
    ra.add_argument('--station', default=None)
    ra.add_argument('--jobs', type=int, default=1)
    ra.add_argument('--missing', action='store_true', help='only songs not rendered yet')
    sub.add_parser('stations', help='rewrite every station.txt song line from the last renders')
    p = sub.add_parser('preview'); p.add_argument('song'); p.add_argument('--out', default=None)
    a = ap.parse_args()
    if a.cmd == 'preview':
        x, info = render(a.song)
        out = a.out or os.path.splitext(a.song)[0] + '_preview.mp3'
        write_audio(out, x, 192)
        print(out, info)
        return
    if a.cmd == 'stations':
        for path in sorted(glob.glob(os.path.join(SONGS, '*', '*.info.json'))):
            info = json.load(open(path, encoding='utf-8'))
            if info.get('licence', '').startswith('Original (Redline)'):
                info['licence'] = LICENCE
            update_station(info)
        return
    songs = a.songs if a.cmd == 'render' else sorted(glob.glob(os.path.join(SONGS, a.station or '*', '*.toml')))
    if getattr(a, 'missing', False):
        songs = [s for s in songs if not os.path.exists(os.path.splitext(s)[0] + '.info.json')]
    jobs = getattr(a, 'jobs', 1)
    if jobs > 1:
        from concurrent.futures import ProcessPoolExecutor
        with ProcessPoolExecutor(jobs) as ex:
            infos = list(ex.map(render_to_disk, songs))
    else:
        infos = [render_to_disk(s) for s in songs]
    for info in infos:
        update_station(info)  # again, in order, from this one process
        print(f"{info['station']}/{info['id']}: {info['length']:.0f} s, {info['loudness']} LUFS, intro {info['intro']} s")


def render_to_disk(song):
    x, info = render(song, verbose=False)
    write_audio(os.path.join(STATIONS, info['station'], info['id'] + '.mp3'), x)
    info['loudness'] = float(info['loudness'])
    # Kept beside the song so a station file can be rebuilt without rendering again.
    with open(os.path.splitext(song)[0] + '.info.json', 'w', encoding='utf-8', newline='\n') as f:
        json.dump(info, f, indent=1, default=str)
    update_station(info)
    return info


if __name__ == '__main__':
    main()
