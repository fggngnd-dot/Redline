"""Redline's adaptive score: from Claude-written notes to the stems the game plays (audio A5).

A cue is a loop of bars at one tempo, split into stems (drone, pulse, drums,
strings, brass...). The game layers the stems up and down with the action
(game/src/music: calm -> tension -> action -> chase -> heat), always in time,
so each stem is rendered as an exactly bar-long loop: notes that ring past the
end wrap round to the start, so the loop is seamless.

Every note is a real recording of a real instrument (instruments.py: the CC0
libraries VSCO 2 CE and VCSL). Nothing is synthesised.

Each cue also writes one multi-track MIDI file (assets/sounds/score/<cue>/<cue>.mid)
with every stem as a track, so the score can be opened, played and changed in
LMMS, FL Studio or any DAW, then rendered again here.
"""
import os, subprocess
import numpy as np
import mido

from instruments import SR, load

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, 'assets', 'sounds', 'score')  # copied next to the game with the other sounds
TPB = 480  # MIDI ticks per beat


class Note:
    __slots__ = ('beat', 'length', 'pitch', 'vel', 'inst')

    def __init__(self, beat, length, pitch, vel, inst):
        self.beat, self.length, self.pitch, self.vel, self.inst = beat, length, pitch, vel, inst


class Stem:
    """One layer: its notes (on any of its instruments), how loud each instrument
    sits, how much of the hall it gets, and where it sits left-right."""

    def __init__(self, name, wet=0.2, pan=0.0, gain=1.0, levels=(0, 0, 0, 0, 0)):
        self.name, self.wet, self.pan, self.gain = name, wet, pan, gain
        self.levels = levels  # gain at intensity 0 (calm) .. 4 (heat)
        self.notes = []

    def add(self, beat, length, pitch, vel, inst):
        self.notes.append(Note(beat, length, pitch, vel, inst))


def write_midi(path, cue_name, bpm, beats_per_bar, stems, stingers):
    """Every stem (and stinger) as a track: open it in a DAW to hear or change the score."""
    mid = mido.MidiFile(ticks_per_beat=TPB)
    tempo = mido.MidiTrack()
    tempo.append(mido.MetaMessage('track_name', name=cue_name, time=0))
    tempo.append(mido.MetaMessage('set_tempo', tempo=mido.bpm2tempo(bpm), time=0))
    tempo.append(mido.MetaMessage('time_signature', numerator=beats_per_bar, denominator=4, time=0))
    mid.tracks.append(tempo)
    channel = 0
    for label, stem in [(s.name, s) for s in stems] + [('stinger ' + k, s) for k, s in stingers.items()]:
        tr = mido.MidiTrack()
        tr.append(mido.MetaMessage('track_name', name=label, time=0))
        insts = sorted({n.inst.name for n in stem.notes})
        tr.append(mido.MetaMessage('text', text='played by: ' + ', '.join(insts), time=0))
        ch = 9 if all(n.inst.samples and n.inst.samples[0][0] is None for n in stem.notes) else channel
        ev = []
        for n in stem.notes:
            pitch = int(np.clip(n.pitch if n.pitch is not None else 38, 0, 127))
            ev.append((int(round(n.beat * TPB)), 1, pitch, int(n.vel)))
            ev.append((int(round((n.beat + max(n.length, 0.05)) * TPB)), 0, pitch, 0))
        ev.sort(key=lambda e: (e[0], e[1]))
        now = 0
        for t, on, p, v in ev:
            tr.append(mido.Message('note_on' if on else 'note_off', note=p, velocity=v, channel=ch, time=t - now))
            now = t
        mid.tracks.append(tr)
        if ch != 9:
            channel = (channel + 1) % 16
            if channel == 9:
                channel = 10
    mid.save(path)


def render_notes(notes, bpm, length_frames, loop):
    """The notes as stereo audio. loop: wrap what rings past the end back to the start."""
    spb = 60.0 / bpm
    total = length_frames if loop else length_frames + int(12 * SR)
    out = np.zeros((total, 2))
    for n in notes:
        x = n.inst.render(n.pitch if n.pitch is not None else 60, n.vel, None if n.inst.hold else n.length * spb)
        at = int(round(n.beat * spb * SR))
        if loop:
            at %= length_frames
            k = 0
            while k < len(x):
                pos = (at + k) % length_frames
                take = min(len(x) - k, length_frames - pos)
                out[pos:pos + take] += x[k:k + take]
                k += take
        else:
            end = min(total, at + len(x))
            out[at:end] += x[:end - at]
    if not loop:
        m = np.abs(out).max(1)
        last = np.nonzero(m > m.max() * 1e-3)[0]
        out = out[:last[-1] + int(0.3 * SR)] if len(last) else out[:length_frames]
    return out


def hall(ir_path):
    """A real recorded hall (the game's own reverb/hall impulse response) to glue the players."""
    return load(ir_path)


def add_room(x, ir, wet, loop):
    """x through the room: the dry sound plus `wet` of the reverberation (circular when looping)."""
    if wet <= 0:
        return x
    n = len(x) + len(ir)
    size = 1 << int(np.ceil(np.log2(n)))
    y = np.zeros_like(x)
    for c in range(2):
        r = np.fft.irfft(np.fft.rfft(x[:, c], size) * np.fft.rfft(ir[:, c] / np.sqrt(np.sum(ir[:, c] ** 2)) * 0.25, size), size)
        if loop:
            folded = np.zeros(len(x))
            for k in range(0, len(r), len(x)):
                seg = r[k:k + len(x)]
                folded[:len(seg)] += seg
            y[:, c] = folded
        else:
            y[:, c] = r[:len(x)]
    return x + wet * y


def pan(x, p):
    """Equal-power placement, p -1 (left) .. 1 (right)."""
    a = (p + 1) * np.pi / 4
    return np.stack([x[:, 0] * np.cos(a) * np.sqrt(2), x[:, 1] * np.sin(a) * np.sqrt(2)], 1)


def write_flac(path, x):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    pcm = np.clip(x, -1, 1).astype(np.float32).tobytes()
    subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-',
                    '-sample_fmt', 's16', '-compression_level', '8', path], input=pcm, check=True)


def render_cue(name, bpm, beats_per_bar, bars, stems, stingers, ir_path, preview=None, script=None, preview_levels=(1, 2, 3, 4)):
    """Renders every stem as a seamless loop and every stinger as a one-shot into
    assets/sounds/score/<name>/, writes cue.txt (what the game reads) and the MIDI."""
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    length = int(round(bars * beats_per_bar * 60.0 / bpm * SR))
    ir = hall(ir_path)
    audio = {}
    for s in stems:
        x = render_notes(s.notes, bpm, length, True) * s.gain
        y = pan(add_room(x, ir, s.wet, True), s.pan)
        if getattr(s, 'target_db', None) is not None:  # the stem's fader
            y *= 10 ** (s.target_db / 20) / max(np.sqrt(np.mean(y ** 2)), 1e-9)
        audio[s.name] = y
        print(f'  {name}/{s.name}: {len(s.notes)} notes')
    stinger_audio = {}
    for k, s in stingers.items():
        x = render_notes(s.notes, bpm, int(4 * 60.0 / bpm * SR), False) * s.gain
        y = pan(add_room(x, ir, s.wet, False), s.pan)
        # A stinger lands as loud as the cue at its busiest moment (peak -3 dB from it).
        stinger_audio[k] = y / max(np.abs(y).max(), 1e-9)
    # One gain for everything (the balance between stems is the mix): the loudest
    # level of the cue, every stem up, peaks at -1 dBFS.
    full = sum(audio[s.name] * max(s.levels) for s in stems)
    g = 10 ** (-1 / 20) / max(np.abs(full).max(), 1e-9)
    for k in stinger_audio:
        stinger_audio[k] *= 10 ** (-3 / 20) / g
    for s in stems:
        write_flac(os.path.join(folder, s.name + '.flac'), audio[s.name] * g)
    for k, v in stinger_audio.items():
        write_flac(os.path.join(folder, 'stinger_' + k + '.flac'), v * g)
    with open(os.path.join(folder, 'cue.txt'), 'w') as f:
        f.write(f'# {name}: rendered by tools/music/{script or name + ".py"} from real recorded instruments (VSCO 2 CE, VCSL; CC0)\n')
        f.write('# stem NAME gain at intensity 0 (calm) 1 (tension) 2 (action) 3 (chase) 4 (heat)\n')
        f.write(f'bpm {bpm:g}\nbeats {beats_per_bar}\nbars {bars}\n')
        for s in stems:
            f.write(f'stem {s.name} ' + ' '.join(f'{v:g}' for v in s.levels) + '\n')
        for k in stingers:
            f.write(f'stinger {k}\n')
    write_midi(os.path.join(folder, name + '.mid'), name, bpm, beats_per_bar, stems, stingers)
    if preview:
        # A listening preview: each intensity in turn, two passes each, then the stingers.
        parts = []
        for lvl in preview_levels:
            mix = sum(audio[s.name] * s.levels[lvl] for s in stems) * g
            parts += [mix, mix]
        for v in stinger_audio.values():
            parts += [v * g, np.zeros((int(0.6 * SR), 2))]
        x = np.concatenate(parts)
        pcm = np.clip(x, -1, 1).astype(np.float32).tobytes()
        subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-', '-b:a', '192k', preview],
                       input=pcm, check=True)
    return audio
