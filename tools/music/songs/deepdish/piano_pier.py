"""Piano on the Pier: an uplifting piano house track in A minor (Deep Dish 99). Original Redline track."""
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

s = Song('piano_pier', 'Piano on the Pier', 'Navy Pierre & Velvet Rope', 'deepdish', bpm=122, key='Am', seed=9902, energy=2)
LOOP = 'Am7 | Fmaj7 | C | G'
s.section('intro', LOOP, repeat=2)
for n in ('groove1', 'piano1', 'break1', 'piano2', 'groove2', 'piano3'):
    s.section(n, LOOP, repeat=2 if n.startswith('break') else 4)
s.section('outro', LOOP, repeat=2)
s.lengthen(190)
s.mark('intro_end', s.find('groove1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
four_floor(s, [x for x in s.sections if not x.name.startswith('break')])
for sec in s.sections:
    for b in range(sec.bars):
        at = sec.start + b * 4
        grid(s, 'Drum Machine', at, '..x...x...x...x.', 'open', vel_scale=0.8)
        if not sec.name.startswith('break'):
            grid(s, 'Drum Machine', at, '....x.......x...', 'clap')
bass_line(s, 'Bass', [x for x in s.sections if not x.name.startswith(('intro', 'break'))], 'offbeat', octave=33, vel=100)
comp(s, 'Piano', s.find('piano', 'break', 'outro'), 'house_piano', center=67, notes=4, vel=94)
melody(s, 'Piano', s.find('piano'), low=76, high=93, rhythm='hook', vel=96, key_scale='minor')
comp(s, 'Pad', s.find('break', 'groove', 'intro'), 'pad', center=60, notes=4, vel=70)
house_perc(s, s.find('groove', 'piano', 'outro'))
s.humanize('Drum Machine', timing=0.002, velocity=4)
s.humanize('Piano', timing=0.004)
s.play('Kick', program=RUSTY, gain=1.0, compress=[-20.0, 4.0], eq=[['highpass', 35, 0, 0.7], ['lowshelf', 70, 6.0, 0.7], ['peak', 400, -6.0, 1.0]])
s.play('Drum Machine', program='@rd6_kit', gain=-11.0, eq=[['highshelf', 6000, -7.0, 0.7], ['lowpass', 13000, 0, 0.7]], room=0.1)
s.play('Bass', program='@minitaur_saw', gain=-2.5, eq=[['lowpass', 1800, 0, 0.7]], compress=[-18.0, 3.0])
s.play('Piano', program=L, gain=-1.5, room=0.25, compress=[-18.0, 2.5])
s.play('Pad', program='@jupiter4_pwm_strings', gain=-8.0, room=0.35, width=1.3)
s.play('Percussion', program='@vcsl_latin', gain=-9.0, room=0.15, width=1.4)
s.master = {'room': 'hall', 'room_level': 0.3, 'loudness': -13.5}
s.write(HERE)
