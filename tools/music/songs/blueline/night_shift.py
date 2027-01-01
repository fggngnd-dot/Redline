"""Night Shift at the Rail Yard: a medium Chicago-style shuffle in A (Blue Line Blues 88.5).
An original Redline song. Run it to write the .mid and .toml, then render with redline_band.py."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
from compose import *  # noqa

s = Song('night_shift', 'Night Shift at the Rail Yard', 'Rusty Hinge & the Third Shift', 'blueline',
         bpm=112, key='A', seed=8851, energy=2, swing=0.667)
TWELVE = 'A7 | D7 | A7 | A7 | D7 | D7 | A7 | A7 | E7 | D7 | A7 D7 | A7 E7'
s.section('intro', 'E7 | D7 | A7 D7 | A7 E7')
s.section('head1', TWELVE)
s.section('head2', TWELVE)
s.section('guitar', TWELVE)
s.section('harp', TWELVE)
s.section('head3', TWELVE)
s.section('outro', 'E7 | D7 | A7 D7 | A7 | A7')
s.lengthen(175)
s.mark('intro_end', s.find('head1')[0].start)
s.mark('outro_start', s.find('outro')[0].start)

# drums: a triplet shuffle on the hat, the ride for the solos
shuffle = dict(kick='x.....x.....', snare='...x.....x..', hat='x.ox.ox.ox.o')
ride = dict(kick='x.....x..o..', snare='...x.....x.g', ride='x.ox.ox.ox.o', pedal='...x.....x..')
groove(s, 'Drums', s.find('intro', 'head', 'outro'), shuffle, steps_per_beat=3, fill_style='snare')
groove(s, 'Drums', s.find('guitar', 'harp'), ride, steps_per_beat=3, fill_style='toms')
end = s.length
s.add('Drums', end - 4, 2, KIT['crash'], 120, drum=True)
s.add('Drums', end - 4, 0.2, KIT['kick'], 120, drum=True)

bass_line(s, 'Bass', s.sections[:-1], 'boogie', octave=33, vel=96)
bass_line(s, 'Bass', s.sections[-1:], 'long', octave=33, vel=96)
s.humanize('Bass', timing=0.006)

comp(s, 'Piano', s.find('intro', 'head', 'guitar', 'outro'), 'shuffle', center=66, notes=3, vel=70)
comp(s, 'Piano', s.find('harp'), 'charleston', center=68, notes=4, vel=74)
s.humanize('Piano', timing=0.008)

# rhythm guitar: the two-string boogie figure (root+5th, root+6th) on each chord
for sec in s.find('intro', 'head', 'harp'):
    for b0, ln, ch in sec.chord_spans():
        root = nearest(ch.root, 45)
        for k in range(int(ln) * 2):
            top = root + (7 if (k // 2) % 2 == 0 else 9)
            for p in (root, top):
                s.add('Rhythm Guitar', b0 + k * 0.5, 0.42, p, 84 - (14 if k % 2 else 0))
s.humanize('Rhythm Guitar', timing=0.007)

melody(s, 'Harmonica', s.find('head'), low=69, high=93, rhythm='swing', vel=96, key_scale='pent_minor', blue=0.25, ornament=0.15)
blues_lick(s, 'Harmonica', s.find('harp'), low=69, high=93, vel=100, density=0.95)
s.humanize('Harmonica', timing=0.012)
blues_lick(s, 'Lead Guitar', s.find('guitar'), low=57, high=81, vel=104, density=1.0, rhythm='busy')
blues_lick(s, 'Lead Guitar', s.find('head2', 'head3'), low=57, high=76, vel=88, density=0.5)
s.humanize('Lead Guitar', timing=0.01)
s.humanize('Drums', timing=0.004, velocity=5, swing=0)

s.play('Drums', program='karoryfer.unruly-drums/Programs/01-kit-sticks.sfz', cc={4: 0}, gain=-1.0, room=0.12)
s.play('Bass', program='karoryfer.ergo/ergo_pizz.sfz', gain=-2.5, room=0.04)
s.play('Piano', program='SplendidGrandPiano/Splendid Grand Piano.sfz', gain=-7.0, pan=0.25, room=0.18)
s.play('Rhythm Guitar', program='karoryfer.black-and-green-guitars/Programs/05-green_staccato.sfz', amp=2.5, tone=3000,
       gain=-8.0, pan=-0.45, room=0.15)
s.play('Lead Guitar', program='karoryfer.black-and-green-guitars/Programs/04-green_twang.sfz', amp=5.0, tone=3600,
       gain=-4.5, pan=0.2, room=0.25)
s.play('Harmonica', program='@vcsl_harmonica', amp=1.6, tone=4200, gain=-4.0, pan=-0.1, room=0.22)
s.master = {'room': 'room', 'room_level': 0.55, 'loudness': -16.0}
s.write(os.path.dirname(os.path.abspath(__file__)))
