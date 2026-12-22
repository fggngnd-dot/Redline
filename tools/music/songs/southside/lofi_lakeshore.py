"""Lo-Fi on the Lakeshore: a jazzy lo-fi beat in Eb (Southside Static 96.3). Original Redline instrumental."""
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

s = Song('lofi_lakeshore', 'Lo-Fi on the Lakeshore', 'Bedroom Budget Beats', 'southside', bpm=82, key='Eb', seed=9633, energy=1)
LOOP = 'Ebmaj9 | Cm9 | Fm9 | Bb13'
s.section('intro', LOOP)
for n in ('a1', 'b1', 'a2', 'b2'):
    s.section(n, LOOP, repeat=4)
s.section('outro', LOOP)
s.lengthen(170)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
groove(s, 'Drum Machine', s.find('a', 'b'), dict(kick='x.......x.x.....', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.'), fill=False)
loop_chords(s, 'Keys', s.sections, 63, 4, 66, [(0, 1.5), (2.5, 1.5)])
bass_line(s, 'Bass', s.find('a', 'b', 'outro'), 'slow_ballad', octave=36, vel=88)
melody(s, 'Vibes', s.find('b'), low=63, high=84, rhythm='ballad', vel=82)
for t in ('Keys', 'Bass', 'Vibes'):
    s.humanize(t, timing=0.015, swing=0.3, swing_unit=0.25)
s.humanize('Drum Machine', timing=0.01, swing=0.45, swing_unit=0.25, velocity=8)
s.play('Drum Machine', program='@minipops_kit', gain=0.0, room=0.1, compress=[-22.0, 3.0], eq=[['lowpass', 8000, 0, 0.7]])
s.play('Keys', program='@polaris_gentlekeys', gain=-3.0, room=0.2, width=1.2, eq=[['lowpass', 6000, 0, 0.7]])
s.play('Bass', program='@vsco_contrabass_pizz', gain=-2.0, eq=[['lowpass', 1200, 0, 0.7]])
s.play('Vibes', program='@vcsl_vibes', gain=-6.0, pan=-0.25, room=0.35)
s.master = {'room': 'room', 'room_level': 0.45, 'loudness': -15.0}
s.write(HERE)
