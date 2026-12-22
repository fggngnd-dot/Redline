"""Lake Effect Warning: fast garage punk in A (K-RUST Rust Belt Rock 93.7). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
RUSTY = "karoryfer.big-rusty-drums/Programs/01-full.sfz"
GTR = "karoryfer.black-and-green-guitars/Programs/02-black_keyswitch.sfz"
STAC = "karoryfer.black-and-green-guitars/Programs/08-black_staccato.sfz"
LEAD = "karoryfer.black-and-green-guitars/Programs/07-black_twang.sfz"

s = Song('lake_effect', 'Lake Effect Warning', 'The Salt Trucks', 'krust', bpm=176, key='A', seed=9373, energy=3)
V = 'A | A | D | E | A | A | D E | A'
C = 'D | E | A | F#m | D | E | A | A'
s.section('intro', 'A | D | E | E')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'break', 'chorus3'):
    s.section(n, C if n.startswith('chorus') else ('F#m | D | A | E' if n == 'break' else V))
s.section('outro', 'D | E | A | A')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
punk = dict(kick='x.x.x.x.x.x.x.x.', snare='....x.......x...', hat='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.sections, punk, fill_style='snare')
bass_line(s, 'Bass', s.sections, 'rock8', octave=40, vel=104, approach=False)
comp(s, 'Rhythm L', s.sections, 'power', center=52, vel=100)
comp(s, 'Rhythm R', s.find('chorus', 'break', 'outro'), 'power', center=59, vel=96)
melody(s, 'Lead', s.find('chorus', 'intro'), low=64, high=86, rhythm='pop', vel=102, key_scale='pent_major')
for t in ('Bass', 'Rhythm L', 'Rhythm R', 'Lead'):
    s.humanize(t, timing=0.004)
s.humanize('Drums', timing=0.003)
s.play('Drums', program='karoryfer.swirly-drums/Programs/Full_kit.sfz', cc={4: 0}, gain=0.5, room=0.15, compress=[-22.0, 4.0])
s.play('Bass', program='karoryfer.pastabass/spaghetti.sfz', amp=1.8, tone=3000, gain=-2.0, compress=[-18.0, 4.0])
s.play('Rhythm L', program=STAC, amp=12.0, tone=3400, gain=-4.0, pan=-0.8, room=0.08)
s.play('Rhythm R', program=STAC, amp=12.0, tone=3600, gain=-6.0, pan=0.8, room=0.08)
s.play('Lead', program=LEAD, amp=10.0, tone=3800, gain=-4.0, room=0.25)
s.master = {'room': 'garage', 'room_level': 0.4, 'loudness': -14.0}
s.write(HERE)
