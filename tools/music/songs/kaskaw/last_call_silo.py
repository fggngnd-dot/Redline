"""Last Call at the Silo: a slow country waltz in D (WKSW Kountry Kaskaw 91.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
ACO = "karoryfer.shinyguitar/Programs/main.sfz"
TWANG = "karoryfer.black-and-green-guitars/Programs/04-green_twang.sfz"

s = Song('last_call_silo', 'Last Call at the Silo', 'Earl Wainscott Jr. Jr.', 'kaskaw', bpm=96, key='D', meter=3, seed=9192, energy=1)
V = 'D | D | G | D | D | A | A | D'
C = 'G | G | D | D | A | A | D | D'
s.section('intro', 'G | A | D | D')
s.section('verse1', V); s.section('chorus1', C); s.section('verse2', V); s.section('chorus2', C); s.section('outro', 'G | A | D | D')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
waltz = dict(kick='x...........', stick='....x...x...', hat='x...x...x...')
groove(s, 'Drums', s.sections, waltz, fill_style='brush', vel_scale=0.8)
bass_line(s, 'Bass', s.sections, 'oompah', octave=38, vel=92)
comp(s, 'Piano', s.sections, 'waltz', center=67, notes=3, vel=66)
comp(s, 'Acoustic', s.sections, 'arp', center=60, notes=4, vel=70)
melody(s, 'Fiddle', s.find('verse', 'chorus', 'intro'), low=62, high=86, rhythm='waltz', vel=90, ornament=0.3)
melody(s, 'Steel', s.find('chorus2', 'outro'), low=62, high=84, rhythm='waltz', vel=80, repeat_by_name=False)
for t in ('Bass', 'Piano', 'Acoustic', 'Fiddle', 'Steel'):
    s.humanize(t, timing=0.01)
s.humanize('Drums', timing=0.005)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-5.0, room=0.2)
s.play('Bass', program='karoryfer.black-and-blue-basses/Programs/04-babyblue_warm.sfz', gain=-3.0)
s.play('Piano', program=L, gain=-6.0, pan=0.25, room=0.3)
s.play('Acoustic', program=ACO, cc={100: 127}, gain=-6.0, pan=-0.35, room=0.25)
s.play('Fiddle', program='@vsco_violin_solo', gain=-2.5, pan=0.15, room=0.4)
s.play('Steel', program=TWANG, amp=1.4, tone=3800, gain=-5.0, pan=-0.2, room=0.45)
s.master = {'room': 'hall', 'room_level': 0.4, 'loudness': -17.0}
s.write(HERE)
