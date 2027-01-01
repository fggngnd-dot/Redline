"""Deep Dish Afterhours: a late-night deep house track in F minor (Deep Dish 99). Original Redline track."""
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

s = Song('afterhours', 'Deep Dish Afterhours', 'Marisa Velvet presents Lowercase', 'deepdish', bpm=120, key='Fm', seed=9903, energy=1)
LOOP = 'Fm9 | Fm9 | Dbmaj9 | Ebsus4'
s.section('intro', LOOP, repeat=2)
for n in ('a1', 'b1', 'break1', 'a2', 'b2'):
    s.section(n, LOOP, repeat=2 if n.startswith('break') else 4)
s.section('outro', LOOP, repeat=2)
s.lengthen(190)
s.mark('intro_end', s.find('a1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
four_floor(s, [x for x in s.sections if not x.name.startswith('break')])
for sec in s.sections:
    for b in range(sec.bars):
        at = sec.start + b * 4
        grid(s, 'Drum Machine', at, '..x...x...x...x.', 'open', vel_scale=0.7)
        grid(s, 'Drum Machine', at, '....x.......x...', 'clap', vel_scale=0.8)
        grid(s, 'Drum Machine', at, 'x.ox.ox.x.ox.oxo', 'hat', vel_scale=0.5)
bass_line(s, 'Bass', [x for x in s.sections if not x.name.startswith(('intro', 'break'))], 'soul', octave=29, vel=96)
comp(s, 'Pad', s.sections, 'pad', center=60, notes=4, vel=72)
loop_ = [(0, 0.5), (0.75, 0.5), (2.5, 0.75)]
prev = None
for sec in s.find('b', 'break', 'outro'):
    for b0, ln, ch in sec.chord_spans():
        v = voicing(ch, 65, 4, prev); prev = v
        for off, l in loop_:
            for p in v:
                s.add('Keys', b0 + off, l, p, 80)
melody(s, 'Lead', s.find('b'), low=65, high=84, rhythm='ballad', vel=80, key_scale='dorian', density=0.7)
house_perc(s, s.find('a', 'b'), conga=False)
s.humanize('Drum Machine', timing=0.003, swing=0.2, swing_unit=0.25, velocity=6)
s.humanize('Keys', timing=0.006, swing=0.2, swing_unit=0.25)
s.play('Kick', program=RUSTY, gain=0.0, compress=[-20.0, 4.0], eq=[['highpass', 35, 0, 0.7], ['lowshelf', 70, 6.0, 0.7], ['peak', 400, -6.0, 1.0], ['lowpass', 5000, 0, 0.7]])
s.play('Drum Machine', program='@minipops_kit', gain=-10.0, room=0.15)
s.play('Bass', program='@sh2_two_finger_bass', gain=-1.5, eq=[['lowpass', 1200, 0, 0.7]], compress=[-18.0, 3.0])
s.play('Pad', program='@jx8p_dark_pad', gain=-6.0, room=0.35, width=1.3)
s.play('Keys', program='@polaris_gentlekeys', gain=-5.0, room=0.3, width=1.2)
s.play('Lead', program='@monopoly_sweet_lead', gain=-7.0, room=0.4, pan=0.2)
s.play('Percussion', program='@vcsl_latin', gain=-12.0, room=0.15, width=1.4)
s.master = {'room': 'hall', 'room_level': 0.35, 'loudness': -14.0}
s.write(HERE)
