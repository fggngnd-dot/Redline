"""Velvet Rope: a slow soul ballad in Eb (Lakefront Smooth 101.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
SAX = "karoryfer.bear-sax/Programs/1-solo-mono.sfz"

s = Song('velvet_rope', 'Velvet Rope', 'Lorraine Satinwood', 'lakefront', bpm=70, key='Eb', seed=10192, energy=1, swing=0.667)
V = 'Ebmaj7 | Cm7 | Fm7 | Bb7 | Ebmaj7 | Cm7 | Fm7 Bb7 | Ebmaj7'
C = 'Abmaj7 | Bb7 | Gm7 | Cm7 | Abmaj7 | Bb7 | Ebmaj7 | Ebmaj7'
s.section('intro', 'Abmaj7 | Bb7 | Ebmaj7 | Bb7')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'chorus3'):
    s.section(n, C if n.startswith('chorus') else V)
s.section('outro', 'Abmaj7 | Bb7 | Ebmaj7 | Ebmaj7')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
ballad = dict(kick='x.....o.....', snare='......x.....', hat='x.ox.ox.ox.o')
groove(s, 'Drums', s.sections, ballad, steps_per_beat=3, fill_style='brush', vel_scale=0.75)
bass_line(s, 'Bass', s.sections, 'slow_ballad', octave=36, vel=88)
for sec in s.sections:
    for b0, ln, ch in sec.chord_spans():
        v = voicing(ch, 64, 4)
        for k in range(int(ln) * 3):
            for p in v:
                s.add('Piano', b0 + k / 3, 0.32, p, 56 + (12 if k % 3 == 0 else 0))
comp(s, 'Strings', s.find('chorus', 'outro'), 'pad', center=64, notes=4, vel=58)
melody(s, 'Sax', s.find('verse', 'chorus', 'intro'), low=58, high=82, rhythm='ballad', vel=90, ornament=0.25)
for t in ('Bass', 'Piano', 'Strings', 'Sax'):
    s.humanize(t, timing=0.012, swing=0)
s.humanize('Drums', timing=0.005, swing=0)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-5.0, room=0.25)
s.play('Bass', program='karoryfer.black-and-blue-basses/Programs/04-babyblue_warm.sfz', gain=-3.0)
s.play('Piano', program=L, gain=-5.0, pan=0.15, room=0.35)
s.play('Strings', program='@vsco_violins', gain=-11.0, room=0.5, width=1.3)
s.play('Sax', program='@vcsl_tenor_sax', gain=-1.5, pan=-0.1, room=0.4)
s.master = {'room': 'hall', 'room_level': 0.45, 'loudness': -17.0}
s.write(HERE)
