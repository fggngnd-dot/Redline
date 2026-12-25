"""Adagio for Overdue Library Books: string orchestra in G minor (WPRT Pretentious Classics 105.1). Original Redline piece."""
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

s = Song('adagio_library', 'Adagio for Overdue Library Books', 'Casimir Wendeltreppe (1902)', 'wprt', bpm=54, key='Gm', seed=10512, energy=1)
A = 'Gm | Cm/G | D7/F# | Gm | Eb | Cm | D7sus4 | D7'
B = 'Bb | F/A | Gm | Dm/F | Eb | Bb/D | Cm | D7'
s.section('intro', 'Gm | Eb | Cm | D7')
s.section('a1', A); s.section('b1', B); s.section('a2', A); s.section('coda', 'Eb | Cm | D7 | Gm')
s.lengthen(160)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('coda')[0].start)
parts(s, s.sections, ['Cellos', 'Violas', 'Violins II'], 57, vel=62)
for sec in s.sections:
    for b0, ln, ch in sec.chord_spans():
        s.add('Basses', b0, ln, nearest(ch.bass, 38), 66)
melody(s, 'Violins I', s.find('a', 'b', 'coda', 'intro'), low=67, high=91, rhythm='ballad', vel=78, legato=1.0)
for t in ('Cellos', 'Violas', 'Violins II', 'Basses', 'Violins I'):
    s.humanize(t, timing=0.02, velocity=5)
s.play('Violins I', program='@vsco_violins', gain=-2.0, pan=-0.45, room=0.45)
s.play('Violins II', program='@vsco_violins', gain=-6.0, pan=-0.15, room=0.45, transpose=0)
s.play('Violas', program='@vsco_violas', gain=-6.0, pan=0.2, room=0.45)
s.play('Cellos', program='@vsco_cellos', gain=-4.0, pan=0.45, room=0.45)
s.play('Basses', program='@vsco_contrabass', gain=-6.0, pan=0.6, room=0.45)
s.master = {'room': 'hall', 'room_level': 0.6, 'loudness': -19.0}
s.write(HERE)
