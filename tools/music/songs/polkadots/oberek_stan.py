"""Oberek for Uncle Stan: a whirling oberek in D (Polka Dots 1450 AM). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
KIT_U = "karoryfer.unruly-drums/Programs/01-kit-sticks.sfz"
def brass_band(s, lead="Clarinet", second="Trumpet"):
    for n in list(s.tracks.get(lead, [])):  # the second voice a third below, Polish-American style
        ch = s.chord_at(n[0] + 0.01)
        cands = [p for p in range(n[2] - 5, n[2] - 2) if p % 12 in ch.tones]
        if cands:
            s.add(second, n[0], n[1], cands[-1], n[3] - 8)

s = Song('oberek_stan', 'Oberek for Uncle Stan', 'The Wawel Street Wanderers', 'polkadots', bpm=176, key='D', meter=3, seed=14502, energy=3)
A = 'D | D | A7 | A7 | A7 | A7 | D | D'
B = 'G | G | D | D | A7 | A7 | D | D'
s.section('intro', 'A7 | A7 | D | D')
for n in ('a1', 'b1', 'a2', 'b2', 'a3', 'b3'):
    s.section(n, B if n.startswith('b') else A, repeat=2)
s.section('outro', 'A7 | A7 | D | D')
s.lengthen(175)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
groove(s, 'Drums', s.sections, dict(kick='x...........', snare='....x...x...', hat='....x...x...'), fill_style='snare')
bass_line(s, 'Tuba', s.sections, 'oompah', octave=38, vel=98)
comp(s, 'Piano', s.sections, 'afterbeat', center=67, notes=3, vel=78)
melody(s, 'Violin', s.find('a', 'b', 'intro', 'outro'), low=67, high=93, rhythm='waltz', vel=96, ornament=0.35)
melody(s, 'Clarinet', s.find('b'), low=62, high=86, rhythm='waltz', vel=88, repeat_by_name=False)
for t in ('Tuba', 'Piano', 'Violin', 'Clarinet'):
    s.humanize(t, timing=0.006)
s.play('Drums', program=KIT_U, cc={4: 0}, gain=-5.0, room=0.15)
s.play('Tuba', program='@vsco_tuba_stac', gain=-2.0, room=0.15)
s.play('Piano', program=L, gain=-6.0, pan=0.3, room=0.2)
s.play('Violin', program='@vsco_violin_solo', gain=-1.5, pan=-0.2, room=0.25)
s.play('Clarinet', program='@vsco_clarinet', gain=-5.0, pan=0.25, room=0.25)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.0}
s.write(HERE)
