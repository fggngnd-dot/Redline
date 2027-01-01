"""Corner Store Philosophy: dusty boom bap in D minor (Southside Static 96.3). Original Redline instrumental."""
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

s = Song('corner_store', 'Corner Store Philosophy', 'Professor Loosie', 'southside', bpm=90, key='Dm', seed=9631, energy=2)
LOOP = 'Dm9 | Gm7 | Bbmaj7 | A7'
s.section('intro', LOOP)
for n in ('verse1', 'hook1', 'verse2', 'hook2', 'verse3', 'hook3'):
    s.section(n, LOOP, repeat=2 if n.startswith('hook') else 4)
s.section('outro', LOOP)
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
bap = dict(kick='x.....x...x..x..', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.find('verse', 'hook'), bap, fill=False)
grid(s, 'Drums', 0, 'x.x.x.x.x.x.x.x.' * 4, 'hat')
loop_chords(s, 'Piano', s.sections, 62, 4, 70, [(0, 0.75), (1.5, 0.5), (2.75, 1.0)])
bass_line(s, 'Bass', s.find('verse', 'hook', 'outro'), 'soul', octave=33, vel=92)
melody(s, 'Vibes', s.find('hook', 'intro', 'outro'), low=62, high=86, rhythm='hook', vel=90)
comp(s, 'Strings', s.find('hook'), 'pad', center=67, notes=3, vel=60)
for t in ('Piano', 'Bass', 'Vibes', 'Strings'):
    s.humanize(t, timing=0.012, swing=0.35, swing_unit=0.25)
s.humanize('Drums', timing=0.008, swing=0.4, swing_unit=0.25, velocity=8)
s.play('Drums', program='karoryfer.gogodze-phu-vol-ii/Programs/Kit.sfz', cc={4: 0}, gain=1.0, room=0.08, compress=[-24.0, 4.0], eq=[['lowpass', 9000, 0, 0.7]])
s.play('Piano', program=L, gain=-4.0, room=0.15, eq=[['highpass', 180, 0, 0.7], ['lowpass', 5500, 0, 0.7]], width=0.8)
s.play('Bass', program='karoryfer.fashionbass/fashionbass_clean.sfz', gain=-1.0, eq=[['lowpass', 900, 0, 0.7]], compress=[-20.0, 4.0])
s.play('Vibes', program='@vcsl_vibes', gain=-5.0, pan=0.25, room=0.3, eq=[['lowpass', 7000, 0, 0.7]])
s.play('Strings', program='@vsco_violins', gain=-12.0, room=0.35, width=1.3, eq=[['lowpass', 6000, 0, 0.7]])
s.master = {'room': 'room', 'room_level': 0.4, 'loudness': -14.0}
s.write(HERE)
