"""Divertimento in Rush-Hour Traffic: wind quintet in Bb (WPRT Pretentious Classics 105.1). Original Redline piece."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
def parts(s, sections, names, centers, vel=70, legato=1.0):
    """Four-part harmony that moves as little as it can, one voice per player."""
    prev = None
    for sec in sections:
        for b0, ln, ch in sec.chord_spans():
            v = sorted(voicing(ch, centers, len(names), prev, spread=True))
            prev = v
            for name, p in zip(names, v):
                s.add(name, b0, ln * legato, p, vel)

s = Song('divertimento_traffic', 'Divertimento in Rush-Hour Traffic', 'Ignaz Pfefferkorn (1791)', 'wprt', bpm=112, key='Bb', seed=10513, energy=2)
A = 'Bb | F7 | Bb | F7 | Bb | Eb | F7 | Bb'
B = 'Gm | D7 | Gm | D7 | Eb | Bb | C7 | F7'
s.section('intro', 'Bb | F7 | Bb | F7')
s.section('a1', A); s.section('a2', A); s.section('b1', B); s.section('a3', A); s.section('coda', 'Eb | F7 | Bb | Bb')
s.lengthen(160)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('coda')[0].start)
for sec in s.sections:
    for b0, ln, ch in sec.chord_spans():
        r = nearest(ch.bass, 41)
        for k in range(int(ln)):  # bassoon: bouncing root/fifth crotchets
            s.add('Bassoon', b0 + k, 0.5, r if k % 2 == 0 else r + 7, 78)
        v = sorted(voicing(ch, 62, 3))
        for k in range(int(ln) * 2):  # clarinet: Alberti-style broken chord
            s.add('Clarinet', b0 + k * 0.5, 0.45, v[[0, 2, 1, 2][k % 4]], 66)
        s.add('Horn', b0, ln * 0.95, sorted(voicing(ch, 58, 3))[1], 60)
melody(s, 'Flute', s.find('a', 'intro', 'coda'), low=72, high=93, rhythm='polka', vel=86)
melody(s, 'Oboe', s.find('b'), low=67, high=86, rhythm='pop', vel=84, key_scale='minor')
melody(s, 'Oboe', s.find('a3'), low=65, high=82, rhythm='ballad', vel=72, repeat_by_name=False)
for t in ('Bassoon', 'Clarinet', 'Horn', 'Flute', 'Oboe'):
    s.humanize(t, timing=0.01)
s.play('Flute', program='@vsco_flute_stac', gain=-2.0, pan=-0.35, room=0.35)
s.play('Oboe', program='@vsco_oboe', gain=-3.0, pan=-0.1, room=0.35)
s.play('Clarinet', program='@vsco_clarinet_stac', gain=-6.0, pan=0.15, room=0.35)
s.play('Horn', program='@vsco_horn', gain=-9.0, pan=0.35, room=0.45)
s.play('Bassoon', program='@vsco_bassoon', gain=-4.0, pan=0.5, room=0.35)
s.master = {'room': 'hall', 'room_level': 0.5, 'loudness': -18.0}
s.write(HERE)
