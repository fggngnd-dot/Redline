"""Slow Train to Ironback: a slow 12/8 minor blues in G (Blue Line Blues 88.5). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"

s = Song('slow_train', 'Slow Train to Ironback', 'Odessa "Hard Luck" Pruitt', 'blueline', bpm=58, key='Gm', seed=8852, energy=1)
TW = 'Gm7 | Cm7 | Gm7 | Gm7 | Cm7 | Cm7 | Gm7 | Gm7 | Eb7 | D7 | Gm7 Cm7 | Gm7 D7'
s.section('intro', 'Eb7 | D7 | Gm7 Cm7 | Gm7 D7')
s.section('verse1', TW); s.section('guitar', TW); s.section('verse2', TW)
s.section('outro', 'Eb7 | D7 | Gm7 | Gm7')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
slow = dict(kick='x.....o.....', snare='......x.....', hat='x.ox.ox.ox.o')
groove(s, 'Drums', s.sections, slow, steps_per_beat=3, fill_style='brush', vel_scale=0.8)
bass_line(s, 'Bass', s.sections, 'slow_ballad', octave=31, vel=90)
# piano: triplet chords, the slow-blues heartbeat
for sec in s.sections:
    for b0, ln, ch in sec.chord_spans():
        v = voicing(ch, 64, 4)
        for k in range(int(ln) * 3):
            for p in v:
                s.add('Piano', b0 + k / 3, 0.3, p, 60 + (12 if k % 3 == 0 else 0))
melody(s, 'Lead Guitar', s.find('verse'), low=58, high=82, rhythm='ballad', vel=96, key_scale='blues', blue=0.3, ornament=0.25)
blues_lick(s, 'Lead Guitar', s.find('guitar', 'intro', 'outro'), low=58, high=86, vel=104, density=1.0, rhythm='swing')
comp(s, 'Strings', s.find('guitar', 'verse2'), 'pad', center=62, notes=4, vel=55)
for t in ('Piano', 'Bass', 'Lead Guitar', 'Strings'):
    s.humanize(t, timing=0.012)
s.humanize('Drums', timing=0.005)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-2.0, room=0.2)
s.play('Bass', program='karoryfer.ergo/ergo_pizz.sfz', gain=-3.0, room=0.05)
s.play('Piano', program=L, gain=-5.0, pan=0.2, room=0.25)
s.play('Lead Guitar', program='karoryfer.black-and-green-guitars/Programs/04-green_twang.sfz', amp=6.0, tone=4000, gain=-2.5, pan=-0.15, room=0.35)
s.play('Strings', program='@vsco_violins', gain=-14.0, room=0.4, width=1.2)
s.master = {'room': 'hall', 'room_level': 0.45, 'loudness': -17.0}
s.write(HERE)
