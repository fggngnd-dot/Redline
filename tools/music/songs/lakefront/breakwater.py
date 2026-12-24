"""Breakwater Sunset: smooth jazz in F (Lakefront Smooth 101.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
SAX = "karoryfer.bear-sax/Programs/1-solo-mono.sfz"

s = Song('breakwater', 'Breakwater Sunset', 'Delbert Velour', 'lakefront', bpm=92, key='F', seed=10191, energy=1)
A = 'Fmaj7 | Gm7 C9 | Am7 Dm7 | Gm7 C7'
B = 'Bbmaj7 | Am7 | Gm7 | C7sus4 C7'
s.section('intro', 'Bbmaj7 | Am7 | Gm7 | C7sus4')
for n in ('head1', 'bridge1', 'head2', 'solo', 'head3'):
    s.section(n, B, repeat=2) if n.startswith('bridge') else s.section(n, A, repeat=2)
s.section('outro', 'Bbmaj7 | Am7 | Gm7 C7 | Fmaj7')
s.lengthen(175)
s.mark('intro_end', s.find('head1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
smooth = dict(kick='x.....x...x.....', stick='....x.......x...', hat='x.xxx.x.x.xxx.x.')
groove(s, 'Drums', s.sections, smooth, fill_style='none', vel_scale=0.8, crash_on_start=False)
bass_line(s, 'Bass', s.sections, 'soul', octave=36, vel=90)
comp(s, 'Keys', s.sections, 'gospel', center=64, notes=4, vel=70, spread=True)
comp(s, 'Guitar', s.find('head', 'solo'), 'stabs', center=67, notes=3, vel=60)
melody(s, 'Sax', s.find('head', 'bridge'), low=56, high=80, rhythm='swing', vel=92, ornament=0.15)
melody(s, 'Sax', s.find('solo'), low=56, high=84, rhythm='busy', vel=98, repeat_by_name=False)
melody(s, 'Sax', s.find('intro', 'outro'), low=60, high=79, rhythm='ballad', vel=86)
comp(s, 'Pad', s.find('bridge', 'head3', 'outro'), 'pad', center=62, notes=4, vel=50)
for t in ('Bass', 'Keys', 'Guitar', 'Sax', 'Pad'):
    s.humanize(t, timing=0.009, swing=0.25)
s.humanize('Drums', timing=0.004, swing=0.25)
s.play('Drums', program='karoryfer.swirly-drums/Programs/Full_kit.sfz', cc={4: 0}, gain=-5.0, room=0.15)
s.play('Bass', program='karoryfer.fashionbass/fashionbass_clean.sfz', gain=-3.0, compress=[-20.0, 3.0])
s.play('Keys', program='@vcsl_fm_piano', gain=-6.0, room=0.3, width=1.3)
s.play('Guitar', program='karoryfer.black-and-green-guitars/Programs/05-green_staccato.sfz', amp=1.3, tone=5000, gain=-12.0, pan=0.5, room=0.25)
s.play('Sax', program=SAX, gain=-2.0, pan=-0.1, room=0.35)
s.play('Pad', program='@vsco_violins', gain=-15.0, room=0.5, width=1.3)
s.master = {'room': 'hall', 'room_level': 0.4, 'loudness': -17.0}
s.write(HERE)
