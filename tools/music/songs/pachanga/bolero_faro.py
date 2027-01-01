"""Bolero del Faro: a slow romantic bolero in D minor (La Pachanga 103.5). Original Redline song."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
LATIN = dict(conga=63, conga_mute=62, tumba=64, quinto=61, bongo=66, bongo_mute=67, bongo_lo=68, clave=75, guiro=73,
             guiro_long=74, bell=56, bell_mute=57, shaker=70, shaker_up=71, clap=39, tamb=54, wood=76)
def latin(s, sec, lines, steps_per_beat=4):
    for b in range(0, sec.bars, 2):
        for piece, pat in lines.items():
            grid(s, "Percussion", sec.start + b * s.meter, pat, piece, steps_per_beat, kit=LATIN)
def montuno(s, sections, center=67, vel=80):
    """The piano guajeo: chord tones in octaves on a syncopated 2-bar 8th pattern."""
    pattern = [1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1]
    for sec in sections:
        for k in range(sec.bars * 2 * 4 // 4 * 2):
            beat = sec.start + k * 0.5
            if beat >= sec.end or not pattern[k % 16]:
                continue
            ch = s.chord_at(beat + 0.01)
            v = sorted(voicing(ch, center, 3))
            p = v[(k * 2 + (k // 4)) % len(v)]
            s.add("Piano", beat, 0.42, p, vel); s.add("Piano", beat, 0.42, p + 12, vel - 6)

s = Song('bolero_faro', 'Bolero del Faro', 'Amparo Lunares', 'pachanga', bpm=74, key='Dm', seed=10353, energy=1)
V = 'Dm | Dm | Gm | A7 | Gm | A7 | Dm | A7'
C = 'F | C7 | F | Dm | Gm | A7 | Dm | Dm'
s.section('intro', 'Gm | A7 | Dm | A7')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2'):
    s.section(n, C if n.startswith('chorus') else V)
s.section('outro', 'Gm | A7 | Dm | Dm')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
for sec in s.sections:
    latin(s, sec, dict(bongo='x..o..x.x.o.x...x..o..x.x.o.x...', bongo_lo='......x.......x.......x.......x.',
                       clave='....x..x........x..x............', shaker='x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.'))
bass_line(s, 'Bass', s.sections, 'slow_ballad', octave=38, vel=86)
comp(s, 'Guitar', s.sections, 'arp', center=60, notes=4, vel=70)
comp(s, 'Strings', s.find('chorus', 'outro'), 'pad', center=64, notes=4, vel=56)
melody(s, 'Trumpet', s.find('verse', 'chorus', 'intro'), low=62, high=84, rhythm='ballad', vel=88, key_scale='harmonic', ornament=0.2)
for t in ('Bass', 'Guitar', 'Strings', 'Trumpet', 'Percussion'):
    s.humanize(t, timing=0.012)
s.play('Percussion', program='@vcsl_latin', gain=-6.0, room=0.25, width=1.3)
s.play('Bass', program='@vsco_contrabass_pizz', gain=-2.0, room=0.1)
s.play('Guitar', program='karoryfer.shinyguitar/Programs/main.sfz', cc={100: 127}, gain=-2.5, pan=-0.2, room=0.3)
s.play('Strings', program='@vsco_violins', gain=-10.0, room=0.5, width=1.3)
s.play('Trumpet', program='@vsco_trumpet_mute', gain=-2.5, pan=0.15, room=0.4)
s.master = {'room': 'hall', 'room_level': 0.45, 'loudness': -17.0}
s.write(HERE)
