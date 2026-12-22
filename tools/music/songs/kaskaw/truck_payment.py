"""Ninety-Six Payments on a Pickup: a fast honky-tonk shuffle in E (WKSW Kountry Kaskaw 91.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
ACO = "karoryfer.shinyguitar/Programs/main.sfz"
TWANG = "karoryfer.black-and-green-guitars/Programs/04-green_twang.sfz"

s = Song('truck_payment', 'Ninety-Six Payments on a Pickup', 'The Overdraft Brothers', 'kaskaw', bpm=164, key='E', seed=9193, energy=3, swing=0.5)
V = 'E | E | A | E | E | B7 | B7 | E'
C = 'A | A | E | E | B7 | B7 | E | E'
s.section('intro', 'B7 | A | E | B7')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'solo', 'chorus3'):
    s.section(n, C if n.startswith('chorus') else V)
s.section('outro', 'A | B7 | E | E')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
train = dict(kick='x.......x.......', snare='o.x.o.x.o.x.o.x.')
groove(s, 'Drums', s.sections, train, fill_style='snare')
bass_line(s, 'Bass', s.sections, 'root_fifth', octave=40, vel=98)
comp(s, 'Acoustic', s.sections, 'strum', center=60, vel=82)
comp(s, 'Piano', s.sections, 'boom_chick', center=74, notes=3, vel=74)
melody(s, 'Twang', s.find('verse', 'chorus'), low=59, high=83, rhythm='pop', vel=96, key_scale='pent_major', ornament=0.2)
melody(s, 'Twang', s.find('solo'), low=59, high=88, rhythm='busy', vel=104, key_scale='mixolydian', repeat_by_name=False)
melody(s, 'Fiddle', s.find('intro', 'outro', 'chorus3'), low=68, high=93, rhythm='busy', vel=96, key_scale='major', repeat_by_name=False)
for t in ('Bass', 'Acoustic', 'Piano', 'Twang', 'Fiddle'):
    s.humanize(t, timing=0.007)
s.humanize('Drums', timing=0.004, swing=0)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-1.5, room=0.12)
s.play('Bass', program='karoryfer.black-and-blue-basses/Programs/04-babyblue_warm.sfz', gain=-3.0)
s.play('Acoustic', program=ACO, cc={100: 127}, gain=-5.0, pan=-0.4, room=0.15)
s.play('Piano', program=L, gain=-7.0, pan=0.3, room=0.2)
s.play('Twang', program=TWANG, amp=2.2, tone=4200, gain=-3.0, pan=0.25, room=0.22)
s.play('Fiddle', program='@vsco_violin_solo', gain=-4.0, pan=-0.15, room=0.3)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.5}
s.write(HERE)
