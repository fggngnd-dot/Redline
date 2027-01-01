"""The Kielbasa Waltz: a sweet dance-hall waltz in Bb (Polka Dots 1450 AM). Original Redline song."""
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

s = Song('kielbasa_waltz', 'The Kielbasa Waltz', 'Wanda & the Dyngus Day Five', 'polkadots', bpm=104, key='Bb', meter=3, seed=14503, energy=1)
A = 'Bb | Bb | F7 | F7 | F7 | F7 | Bb | Bb | Bb | Bb7 | Eb | Eb | Bb | F7 | Bb | Bb'
s.section('intro', 'Eb | F7 | Bb | F7')
for n in ('a1', 'a2', 'a3'):
    s.section(n, A)
s.section('outro', 'Eb | F7 | Bb | Bb')
s.lengthen(175)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
groove(s, 'Drums', s.sections, dict(kick='x...........', stick='....x...x...', hat='x...x...x...'), fill_style='brush', vel_scale=0.8)
bass_line(s, 'Tuba', s.sections, 'oompah', octave=34, vel=92)
comp(s, 'Piano', s.sections, 'waltz', center=67, notes=3, vel=66)
melody(s, 'Trumpet', s.find('a', 'intro', 'outro'), low=62, high=84, rhythm='waltz', vel=88, ornament=0.2)
brass_band(s, 'Trumpet', 'Clarinet')
for t in ('Tuba', 'Piano', 'Trumpet', 'Clarinet'):
    s.humanize(t, timing=0.009)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-6.0, room=0.2)
s.play('Tuba', program='@vsco_tuba', gain=-3.0, room=0.2)
s.play('Piano', program=L, gain=-5.0, pan=0.3, room=0.25)
s.play('Trumpet', program='@vsco_trumpet', gain=-1.5, pan=-0.15, room=0.3)
s.play('Clarinet', program='@vsco_clarinet', gain=-5.0, pan=0.25, room=0.3)
s.master = {'room': 'hall', 'room_level': 0.45, 'loudness': -16.0}
s.write(HERE)
