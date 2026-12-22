"""Nocturne for a Parking Garage, Op. 9: piano solo in Db (WPRT Pretentious Classics 105.1). Original Redline piece."""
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

s = Song('nocturne_garage', 'Nocturne for a Parking Garage, Op. 9', 'Ottilie Brandvogt (1838)', 'wprt', bpm=62, key='Db', seed=10511, energy=1)
A = 'Db | Bbm | Gbmaj7 | Ab7 | Db | Fm | Gb Ab7 | Db'
B = 'Bbm | Fm | Gb | Db | Ebm7 | Ab7 | Db | Ab7'
s.section('intro', 'Db | Gb | Db | Ab7')
s.section('a1', A); s.section('b1', B); s.section('a2', A); s.section('b2', B); s.section('a3', A); s.section('coda', 'Gb | Ab7 | Db | Db')
s.lengthen(160)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('coda')[0].start)
for sec in s.sections:  # left hand: wide broken chords, pedal down with each change
    for b0, ln, ch in sec.chord_spans():
        r = nearest(ch.bass, 37)
        fig = [r, r + 7, r + 12 + (ch.tones[1] - ch.root) % 12, r + 19, r + 24, r + 19]
        s.control('Piano', b0, 64, 0); s.control('Piano', b0 + 0.05, 64, 127)
        for k in range(int(ln * 2)):
            s.add('Piano', b0 + k * 0.5, 0.45, fig[k % 6], 58 - (6 if k % 2 else 0))
melody(s, 'Piano', s.find('a', 'b', 'intro', 'coda'), low=65, high=92, rhythm='ballad', vel=82, ornament=0.35)
s.humanize('Piano', timing=0.018, velocity=7)
s.play('Piano', program=L, gain=0.0, room=0.35, width=1.1)
s.master = {'room': 'hall', 'room_level': 0.55, 'loudness': -19.0}
s.write(HERE)
