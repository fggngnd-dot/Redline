"""Cumbia del Lago: a rolling cumbia in G minor (La Pachanga 103.5). Original Redline song."""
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

s = Song('cumbia_lago', 'Cumbia del Lago', 'Los Primos del Muelle', 'pachanga', bpm=96, key='Gm', seed=10352, energy=2)
V = 'Gm | Gm | D7 | D7 | D7 | D7 | Gm | Gm'
C = 'Cm | Cm | Gm | Gm | D7 | D7 | Gm | Gm'
s.section('intro', 'Cm | D7 | Gm | Gm')
for n in ('verse1', 'chorus1', 'verse2', 'chorus2', 'solo', 'chorus3'):
    s.section(n, C if n.startswith('chorus') else V)
s.section('outro', 'Cm | D7 | Gm | Gm')
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
for sec in s.sections:
    latin(s, sec, dict(guiro='x.xxx.xxx.xxx.xxx.xxx.xxx.xxx.xx', conga='......x.......x.......x.......x.',
                       conga_mute='..x.......x.......x.......x.....', tumba='x.......x.......x.......x.......',
                       shaker='x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.x.'))
groove(s, 'Drums', s.sections, dict(kick='x.......x.......', snare='....x.......x...'), fill_style='snare', vel_scale=0.7)
bass_line(s, 'Bass', s.sections, 'cumbia', octave=38, vel=96)
comp(s, 'Guitar', s.sections, 'stabs', center=62, notes=3, vel=76)
melody(s, 'Clarinet', s.find('verse', 'chorus', 'intro', 'outro'), low=62, high=86, rhythm='pop', vel=92, key_scale='harmonic', ornament=0.25)
melody(s, 'Clarinet', s.find('solo'), low=62, high=89, rhythm='busy', vel=98, key_scale='harmonic', repeat_by_name=False)
comp(s, 'Organ', s.find('chorus', 'solo'), 'pad', center=64, notes=3, vel=60)
for t in ('Bass', 'Guitar', 'Clarinet', 'Percussion', 'Organ'):
    s.humanize(t, timing=0.008)
s.play('Percussion', program='@vcsl_latin', gain=-2.0, room=0.2, width=1.4)
s.play('Drums', program='karoryfer.unruly-drums/Programs/01-kit-sticks.sfz', cc={4: 0}, gain=-6.0, room=0.15)
s.play('Bass', program='karoryfer.black-and-blue-basses/Programs/04-babyblue_warm.sfz', gain=-2.0)
s.play('Guitar', program='karoryfer.black-and-green-guitars/Programs/05-green_staccato.sfz', amp=1.6, tone=4500, gain=-7.0, pan=-0.4, room=0.2)
s.play('Clarinet', program='@vsco_clarinet', gain=-2.0, pan=0.15, room=0.3)
s.play('Organ', program='@jupiter4_mellow_organ', gain=-14.0, pan=0.4, room=0.4)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.5}
s.write(HERE)
