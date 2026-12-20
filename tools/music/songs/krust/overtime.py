"""Third Shift Overtime: a heavy riff rocker in D (K-RUST Rust Belt Rock 93.7). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
RUSTY = "karoryfer.big-rusty-drums/Programs/01-full.sfz"
GTR = "karoryfer.black-and-green-guitars/Programs/02-black_keyswitch.sfz"
STAC = "karoryfer.black-and-green-guitars/Programs/08-black_staccato.sfz"
LEAD = "karoryfer.black-and-green-guitars/Programs/07-black_twang.sfz"

s = Song('overtime', 'Third Shift Overtime', 'Forklift Certified', 'krust', bpm=100, key='Dm', seed=9372, energy=3)
R = 'D5 | D5 F5 | G5 | F5 C5'
C = 'Bb5 | C5 | D5 | D5 | Bb5 | C5 | A5 | A5'
s.section('intro', R, repeat=2)
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'solo', 'chorus3'):
    s.section(n, C) if n.startswith('chorus') else s.section(n, R, repeat=2)
s.section('outro', R)
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
heavy = dict(kick='x.x...x.x.x.....', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.')
crash = dict(kick='x.x...x.x.x...x.', snare='....x.......x...', crash='x...............', ride='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.find('intro', 'verse', 'outro'), heavy)
groove(s, 'Drums', s.find('chorus', 'solo'), crash)
bass_line(s, 'Bass', s.sections, 'rock8', octave=38, vel=100, approach=False)
comp(s, 'Rhythm L', s.sections, 'power', center=50, vel=96)
comp(s, 'Rhythm R', s.sections, 'power', center=50, vel=94)
melody(s, 'Lead', s.find('chorus'), low=62, high=86, rhythm='hook', vel=100, key_scale='minor')
melody(s, 'Lead', s.find('solo'), low=62, high=93, rhythm='busy', vel=110, key_scale='pent_minor', blue=0.3, repeat_by_name=False)
for t in ('Bass', 'Rhythm L', 'Rhythm R', 'Lead'):
    s.humanize(t, timing=0.005)
s.humanize('Drums', timing=0.003)
s.play('Drums', program=RUSTY, cc={4: 0}, gain=0.5, room=0.18, compress=[-20.0, 3.0])
s.play('Bass', program='karoryfer.growlybass/growlybass_clean.sfz', amp=1.5, tone=2500, gain=-2.0, compress=[-18.0, 4.0])
s.play('Rhythm L', program=STAC, amp=14.0, tone=3200, gain=-4.5, pan=-0.85, room=0.08)
s.play('Rhythm R', program=STAC, amp=15.0, tone=3000, gain=-4.5, pan=0.85, room=0.08)
s.play('Lead', program=LEAD, amp=16.0, tone=3600, gain=-3.0, room=0.3)
s.master = {'room': 'garage', 'room_level': 0.45, 'loudness': -14.0}
s.write(HERE)
