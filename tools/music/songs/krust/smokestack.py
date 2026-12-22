"""Smokestack Sunday: heartland rock in E (K-RUST Rust Belt Rock 93.7). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
RUSTY = "karoryfer.big-rusty-drums/Programs/01-full.sfz"
GTR = "karoryfer.black-and-green-guitars/Programs/02-black_keyswitch.sfz"
STAC = "karoryfer.black-and-green-guitars/Programs/08-black_staccato.sfz"
LEAD = "karoryfer.black-and-green-guitars/Programs/07-black_twang.sfz"

s = Song('smokestack', 'Smokestack Sunday', 'Gary & the Rivets', 'krust', bpm=124, key='E', seed=9371, energy=2)
V = 'E | E | A | E | E | B | A | E'
C = 'A | E | B | C#m | A | E | B | B'
s.section('intro', 'E | A | E | B')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'solo', 'chorus3'):
    s.section(n, C if n.startswith('chorus') else V)
s.section('outro', 'A | B | E | E')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
rock = dict(kick='x.....x.x.......', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.')
big = dict(kick='x.....x.x.....x.', snare='....x.......x...', ride='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.find('intro', 'verse'), rock)
groove(s, 'Drums', s.find('chorus', 'solo', 'outro'), big)
bass_line(s, 'Bass', s.sections, 'rock8', octave=40, vel=96)
comp(s, 'Rhythm L', s.find('verse', 'intro'), 'power', center=52, vel=84)
comp(s, 'Rhythm L', s.find('chorus', 'solo', 'outro'), 'strum', center=58, vel=94)
comp(s, 'Rhythm R', s.find('chorus', 'solo', 'outro'), 'power', center=52, vel=90)
comp(s, 'Piano', s.find('chorus', 'outro'), 'block', center=72, notes=4, vel=78)
melody(s, 'Lead', s.find('intro', 'outro'), low=64, high=88, rhythm='hook', vel=100, key_scale='pent_major')
melody(s, 'Lead', s.find('chorus'), low=64, high=86, rhythm='pop', vel=96, key_scale='major')
melody(s, 'Lead', s.find('solo'), low=64, high=91, rhythm='busy', vel=106, key_scale='pent_minor', blue=0.2, repeat_by_name=False)
for t in ('Bass', 'Rhythm L', 'Rhythm R', 'Piano', 'Lead'):
    s.humanize(t, timing=0.006)
s.humanize('Drums', timing=0.004)
s.play('Drums', program=RUSTY, cc={4: 0}, gain=0.0, room=0.15, compress=[-20.0, 3.0])
s.play('Bass', program='karoryfer.pastabass/spaghetti.sfz', gain=-2.0, compress=[-18.0, 3.0])
s.play('Rhythm L', program=STAC, amp=7.0, tone=3600, gain=-5.0, pan=-0.75, room=0.1)
s.play('Rhythm R', program=STAC, amp=7.5, tone=3400, gain=-6.0, pan=0.75, room=0.1, transpose=0)
s.play('Piano', program=L, gain=-10.0, pan=0.2, room=0.2)
s.play('Lead', program=LEAD, amp=12.0, tone=3800, gain=-3.5, pan=0.1, room=0.3)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -14.5}
s.write(HERE)
