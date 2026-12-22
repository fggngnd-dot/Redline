"""Marina Pity Bossa: a light bossa nova in A minor (Lakefront Smooth 101.9). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
SAX = "karoryfer.bear-sax/Programs/1-solo-mono.sfz"

s = Song('marina_bossa', 'Marina Pity Bossa', 'Brisa del Lago Quartet', 'lakefront', bpm=136, key='Am', seed=10193, energy=2)
A = 'Am7 | Am7 | Bm7b5 | E7 | Am7 | Am7 | Dm7 | G7 | Cmaj7 | Fmaj7 | Bm7b5 | E7'
s.section('intro', 'Dm7 | E7 | Am7 | E7')
for n in ('head1', 'vibes', 'flute', 'head2'):
    s.section(n, A)
s.section('outro', 'Dm7 | E7 | Am7 | Am7')
s.lengthen(175)
s.mark('intro_end', s.find('head1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
bossa = dict(kick='x..x x..x x..x x..x'.replace(' ', '')[:16], stick='x..x..x...x..x..', hat='x.x.x.x.x.x.x.x.')
groove(s, 'Drums', s.sections, bossa, fill_style='none', vel_scale=0.7, crash_on_start=False)
for sec in s.sections:  # bossa bass: root on 1, fifth on the 'and' of 2
    for b0, ln, ch in sec.chord_spans():
        r = nearest(ch.root, 40)
        s.add('Bass', b0, 1.4, r, 88); s.add('Bass', b0 + 1.5, 0.4, r + 7, 76); s.add('Bass', b0 + 2, 1.4, r + 7, 84); s.add('Bass', b0 + 3.5, 0.4, r, 76)
for sec in s.sections:  # the guitar: syncopated chord comping
    for b0, ln, ch in sec.chord_spans():
        v = voicing(ch, 60, 4)
        for off in (0, 1.5, 3.0 if (int(b0) // 4) % 2 == 0 else 2.5):
            for j, p in enumerate(v):
                s.add('Guitar', b0 + off + j * 0.01, 0.5, p, 70)
melody(s, 'Flute', s.find('head', 'flute'), low=67, high=91, rhythm='pop', vel=88)
melody(s, 'Vibes', s.find('vibes', 'intro', 'outro'), low=60, high=86, rhythm='swing', vel=86, repeat_by_name=False)
for t in ('Bass', 'Guitar', 'Flute', 'Vibes'):
    s.humanize(t, timing=0.008)
s.humanize('Drums', timing=0.004)
s.play('Drums', program='karoryfer.unruly-drums/Programs/02-kit-brushes.sfz', cc={4: 0}, gain=-6.0, room=0.2)
s.play('Bass', program='@vsco_contrabass_pizz', gain=-2.0, room=0.1)
s.play('Guitar', program='karoryfer.shinyguitar/Programs/main.sfz', cc={100: 127}, gain=-4.0, pan=-0.3, room=0.25)
s.play('Flute', program='@vsco_flute', gain=-3.0, pan=0.15, room=0.4)
s.play('Vibes', program='@vcsl_vibes', gain=-4.0, pan=0.3, room=0.35)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -17.0}
s.write(HERE)
