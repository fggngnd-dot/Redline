"""Overdue on Everything: a dark trap beat in F minor (Southside Static 96.3). Original Redline instrumental."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
def loop_chords(s, track, sections, center, notes, vel, pattern):
    """A sampled-sounding keys loop: the same voicing rhythm every bar."""
    prev = None
    for sec in sections:
        for b0, ln, ch in sec.chord_spans():
            v = voicing(ch, center, notes, prev); prev = v
            for off, l in pattern:
                if off < ln:
                    for p in v:
                        s.add(track, b0 + off, min(l, ln - off), p, vel)
def hat_rolls(s, track, sections, base="x.x.x.x.x.x.x.x.", roll_every=2, kit=KIT):
    r = s.rng
    for sec in sections:
        for b in range(sec.bars):
            beat = sec.start + b * s.meter
            grid(s, track, beat, base, "hat", 4, kit=kit)
            if b % roll_every == roll_every - 1:
                at = beat + 3 + (0.5 if r.random() < 0.5 else 0)
                n = int(r.choice([3, 4, 6]))
                for k in range(n):
                    s.add(track, at + k * 0.5 / n * (2 if n == 3 else 1), 0.05, kit["hat"], 60 + 30 * k / n, drum=True)

s = Song('overdue', 'Overdue on Everything', 'Lil Late Fee', 'southside', bpm=140, key='Fm', seed=9632, energy=3)
LOOP = 'Fm | Fm | Db | C7'
s.section('intro', LOOP)
for n in ('hook1', 'verse1', 'hook2', 'verse2', 'hook3'):
    s.section(n, LOOP, repeat=2 if n.startswith('hook') else 4)
s.section('outro', LOOP)
s.lengthen(170)
s.mark('intro_end', s.find('hook1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
DM = dict(KIT)
groove(s, 'Drum Machine', s.find('hook', 'verse'), dict(kick='x.........x..x..', clap='........x.......'), fill=False)
hat_rolls(s, 'Hats', s.find('hook', 'verse', 'outro'))  # own track: its own fader
bass_line(s, '808', s.find('hook', 'verse'), 'trap', octave=29, vel=110)
comp(s, 'Pad', s.sections, 'pad', center=60, notes=3, vel=70)
melody(s, 'Bells', s.find('hook', 'intro', 'outro'), low=72, high=91, rhythm='hook', vel=90, key_scale='harmonic')
melody(s, 'Bells', s.find('verse'), low=68, high=84, rhythm='ballad', vel=70, key_scale='harmonic', density=0.5)
for t in ('Pad', 'Bells'):
    s.humanize(t, timing=0.004, velocity=4)
s.humanize('Drum Machine', timing=0.002, velocity=6)
s.humanize('Hats', timing=0.002, velocity=6)
s.play('Drum Machine', program='@rd6_kit', gain=0.0, eq=[['highshelf', 6000, -7.0, 0.7], ['lowpass', 13000, 0, 0.7]], room=0.08, compress=[-22.0, 3.0])
s.play('Hats', program='@rd6_kit', gain=-11.0, eq=[['highshelf', 6000, -4.0, 0.7], ['lowpass', 13000, 0, 0.7]], pan=-0.1, room=0.08)
s.play('808', program='@roland808', gain=0.5, compress=[-18.0, 3.0])
s.play('Pad', program='@juno6_open_pad', gain=-7.0, room=0.3, width=1.3)
s.play('Bells', program='@vsco_glock', gain=-6.0, pan=0.2, room=0.35)
s.master = {'room': 'room', 'room_level': 0.4, 'loudness': -13.5}
s.write(HERE)
