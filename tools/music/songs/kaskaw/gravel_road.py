"""Gravel Road Two-Step: a bright two-step in G (WKSW Kountry Kaskaw 91.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
ACO = "karoryfer.shinyguitar/Programs/main.sfz"
TWANG = "karoryfer.black-and-green-guitars/Programs/04-green_twang.sfz"

s = Song('gravel_road', 'Gravel Road Two-Step', 'Darlene Fescue', 'kaskaw', bpm=120, key='G', seed=9191, energy=2)
V = 'G | G | C | G | D | D | G | G'
C = 'C | G | D | G | C | G | D G | G'
s.section('intro', 'D | C | G | G')
s.section('verse1', V); s.section('chorus1', C); s.section('verse2', V); s.section('chorus2', C)
s.section('fiddle', V); s.section('chorus3', C); s.section('outro', 'C | D | G | G')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
two = dict(kick='x.......x.......', stick='....x.......x...', hat='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.find('intro', 'verse'), two, fill_style='snare')
groove(s, 'Drums', s.find('chorus', 'fiddle', 'outro'), dict(kick='x.......x.......', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.'), fill_style='toms')
bass_line(s, 'Bass', s.sections, 'root_fifth', octave=36, vel=96)
comp(s, 'Acoustic', s.sections, 'strum_country', center=60, vel=84)
comp(s, 'Piano', s.find('chorus'), 'boom_chick', center=72, notes=3, vel=72)
melody(s, 'Fiddle', s.find('verse', 'chorus'), low=67, high=91, rhythm='pop', vel=94, key_scale='pent_major', ornament=0.3)
melody(s, 'Fiddle', s.find('fiddle'), low=67, high=96, rhythm='busy', vel=100, key_scale='major', ornament=0.2, repeat_by_name=False)
melody(s, 'Twang', s.find('intro', 'outro'), low=55, high=79, rhythm='hook', vel=100, key_scale='pent_major')
blues_lick(s, 'Twang', s.find('verse2', 'chorus3'), low=55, high=79, vel=88, density=0.5, rhythm='pop')
for t in ('Bass', 'Acoustic', 'Piano', 'Fiddle', 'Twang'):
    s.humanize(t, timing=0.008)
s.humanize('Drums', timing=0.004)
s.play('Drums', program='karoryfer.unruly-drums/Programs/01-kit-sticks.sfz', cc={4: 0}, gain=-2.0, room=0.12)
s.play('Bass', program='karoryfer.black-and-blue-basses/Programs/04-babyblue_warm.sfz', gain=-3.0)
s.play('Acoustic', program=ACO, cc={100: 127}, gain=-4.0, pan=-0.35, room=0.15, width=1.2)
s.play('Piano', program=L, gain=-10.0, pan=0.3, room=0.2)
s.play('Fiddle', program='@vsco_violin_solo', gain=-3.5, pan=0.2, room=0.3)
s.play('Twang', program=TWANG, amp=1.8, tone=4500, gain=-4.0, pan=0.4, room=0.25)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.5}
s.write(HERE)
