"""Boogie at the Bait Shop: an up-tempo boogie-woogie in C (Blue Line Blues 88.5). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"

s = Song('bait_shop', 'Boogie at the Bait Shop', 'Lefty Two-Hands & the Minnows', 'blueline', bpm=148, key='C', seed=8853, energy=3, swing=0.667)
TW = 'C7 | F7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7'
s.section('intro', 'G7 | F7 | C7 | G7')
for n in ('head1', 'piano', 'harp', 'head2', 'shout'):
    s.section(n, TW)
s.section('outro', 'G7 | F7 | C7 | C7')
s.lengthen(175)
s.mark('intro_end', s.find('head1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
train = dict(kick='x...x...x...x...', snare='..x...x...x...x.', hat='x.xxx.xxx.xxx.xx')
groove(s, 'Drums', s.sections, train, steps_per_beat=4, fill_style='snare')
# the boogie left hand: rolling 8ths on the piano, doubled by the bass
bass_line(s, 'Piano', s.sections, 'boogie', octave=36, vel=92)
bass_line(s, 'Bass', s.sections, 'boogie', octave=36, vel=96)
comp(s, 'Piano', s.find('head', 'harp', 'shout', 'intro', 'outro'), 'charleston', center=70, notes=3, vel=82)
melody(s, 'Piano', s.find('piano'), low=67, high=91, rhythm='busy', vel=98, key_scale='blues', blue=0.3)
melody(s, 'Harmonica', s.find('head'), low=69, high=93, rhythm='swing', vel=100, key_scale='pent_major', blue=0.3, ornament=0.2)
blues_lick(s, 'Harmonica', s.find('harp', 'shout'), low=69, high=93, vel=104, density=1.0, rhythm='busy')
comp(s, 'Rhythm Guitar', s.sections, 'stabs', center=60, notes=3, vel=80)
for t in ('Piano', 'Bass', 'Harmonica', 'Rhythm Guitar'):
    s.humanize(t, timing=0.007)
s.humanize('Drums', timing=0.004)
s.play('Drums', program='karoryfer.big-rusty-drums/Programs/01-full.sfz', cc={4: 0}, gain=-1.5, room=0.12)
s.play('Bass', program='karoryfer.ergo/ergo_pizz.sfz', gain=-6.0, room=0.04)
s.play('Piano', program=L, gain=-1.5, pan=0.1, room=0.15)
s.play('Harmonica', program='@vcsl_harmonica', amp=1.8, tone=4000, gain=-3.5, pan=-0.2, room=0.2)
s.play('Rhythm Guitar', program='karoryfer.black-and-green-guitars/Programs/05-green_staccato.sfz', amp=2.0, gain=-10.0, pan=-0.5, room=0.12)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.5}
s.write(HERE)
