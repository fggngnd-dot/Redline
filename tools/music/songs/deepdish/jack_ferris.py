"""Jack the Ferris Wheel: a raw Shy Town jack track in G minor (Deep Dish 99). Original Redline track."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
from compose import *  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
L = "SplendidGrandPiano/Splendid Grand Piano.sfz"
RUSTY = "karoryfer.big-rusty-drums/Programs/03-kick.sfz"
PERC = dict(conga=63, conga_mute=62, tumba=64, shaker=70, shaker_up=71, clap=39, tamb=54)
def four_floor(s, sections, kick_track="Kick"):
    for sec in sections:
        for b in range(sec.bars):
            for k in range(4):
                s.add(kick_track, sec.start + b * 4 + k, 0.2, 36, 112 if k % 2 == 0 else 104, drum=True)
def house_perc(s, sections, conga=True):
    for sec in sections:
        for b in range(sec.bars):
            at = sec.start + b * 4
            grid(s, "Percussion", at, "x.x.x.x.x.x.x.x.", "shaker", kit=PERC, vel_scale=0.7)
            if conga:
                grid(s, "Percussion", at, "......x...x...x." if b % 2 else "...x..x.......x.", "conga", kit=PERC, vel_scale=0.8)
                grid(s, "Percussion", at, "x.........x.....", "tumba", kit=PERC, vel_scale=0.8)

s = Song('jack_ferris', 'Jack the Ferris Wheel', 'DJ Pier Pressure', 'deepdish', bpm=124, key='Gm', seed=9901, energy=3)
LOOP = 'Gm7 | Gm7 | Cm7 | Dm7'
s.section('intro', LOOP, repeat=2)
for n in ('groove1', 'organ1', 'break1', 'groove2', 'organ2'):
    s.section(n, LOOP, repeat=1 if n.startswith('break') else 4)
s.section('outro', LOOP, repeat=2)
s.lengthen(190)
s.mark('intro_end', s.find('groove1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
four_floor(s, [x for x in s.sections if not x.name.startswith('break')])
for sec in s.sections:
    for b in range(sec.bars):
        at = sec.start + b * 4
        if not sec.name.startswith('intro') or b >= 4:
            grid(s, 'Drum Machine', at, '....x.......x...', 'clap')
        grid(s, 'Drum Machine', at, '..x...x...x...x.', 'open')
        grid(s, 'Drum Machine', at, 'x.xxx.xxx.xxx.xx' if not sec.name.startswith('break') else 'x.x.x.x.x.x.x.x.', 'hat', vel_scale=0.7)
bass_line(s, 'Bass', [x for x in s.sections if not x.name.startswith(('intro', 'break'))], 'offbeat', octave=31, vel=104)
comp(s, 'Organ', s.find('organ', 'break', 'outro'), 'stabs', center=64, notes=4, vel=92)
melody(s, 'Organ', s.find('organ'), low=67, high=86, rhythm='hook', vel=96, key_scale='dorian')
house_perc(s, s.find('groove', 'organ'))
s.humanize('Drum Machine', timing=0.002, velocity=5, swing=0.12, swing_unit=0.25)
s.humanize('Percussion', timing=0.004, swing=0.15, swing_unit=0.25)
s.play('Kick', program=RUSTY, gain=1.0, compress=[-20.0, 4.0], eq=[['highpass', 35, 0, 0.7], ['lowshelf', 70, 6.0, 0.7], ['peak', 400, -6.0, 1.0]])
s.play('Drum Machine', program='@rd6_kit', gain=-10.0, eq=[['highshelf', 6000, -7.0, 0.7], ['lowpass', 13000, 0, 0.7]], room=0.1)
s.play('Bass', program='@juno6_pulse_bass', gain=-1.5, compress=[-18.0, 3.0])
s.play('Organ', program='@jupiter4_mellow_organ', gain=-4.0, room=0.2, width=1.2)
s.play('Percussion', program='@vcsl_latin', gain=-9.0, room=0.15, width=1.4)
s.master = {'room': 'room', 'room_level': 0.35, 'loudness': -13.5}
s.write(HERE)
