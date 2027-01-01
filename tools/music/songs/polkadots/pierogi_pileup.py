"""Pierogi Pile-Up Polka: a fast Chicago-style polka in F (Polka Dots 1450 AM). Original Redline song."""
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

s = Song('pierogi_pileup', 'Pierogi Pile-Up Polka', 'Stosh Kapusta & the Concertina Kings', 'polkadots', bpm=126, key='F', meter=2, seed=14501, energy=3)
A = 'F | F | C7 | C7 | C7 | C7 | F | F | F | F | Bb | Bb | C7 | C7 | F | F'
T = 'Bb | Bb | F | F | C7 | C7 | F | F | Bb | Bb | F | Dm | G7 | C7 | F | C7'
s.section('intro', 'C7 | C7 | F | C7')
for n in ('a1', 'a2', 'trio1', 'a3', 'trio2', 'a4'):
    s.section(n, T if n.startswith('trio') else A)
s.section('outro', 'C7 | C7 | F | F')
s.lengthen(175)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
polka = dict(kick='x...x...', snare='..x...x.', hat='..x...x.')
groove(s, 'Drums', s.sections, polka, steps_per_beat=4, fill_style='snare', bars_per_pattern=1)
bass_line(s, 'Tuba', s.sections, 'oompah', octave=34, vel=100)
comp(s, 'Piano', s.sections, 'polka', center=66, notes=3, vel=80)
melody(s, 'Clarinet', s.find('a', 'intro', 'outro'), low=65, high=91, rhythm='polka', vel=98, ornament=0.25)
melody(s, 'Clarinet', s.find('trio'), low=65, high=89, rhythm='pop', vel=94)
brass_band(s, 'Clarinet', 'Trumpet')
for t in ('Tuba', 'Piano', 'Clarinet', 'Trumpet'):
    s.humanize(t, timing=0.006)
s.humanize('Drums', timing=0.004)
s.play('Drums', program=KIT_U, cc={4: 0}, gain=-4.0, room=0.15)
s.play('Tuba', program='@vsco_tuba_stac', gain=-1.0, room=0.15)
s.play('Piano', program=L, gain=-6.0, pan=0.3, room=0.2)
s.play('Clarinet', program='@vsco_clarinet', gain=-1.5, pan=-0.2, room=0.25)
s.play('Trumpet', program='@vsco_trumpet', gain=-5.0, pan=0.25, room=0.25)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.0}
s.write(HERE)
