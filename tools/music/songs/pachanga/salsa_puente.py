"""Salsa del Puente Levadizo: salsa dura in C minor (La Pachanga 103.5). Original Redline song."""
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

s = Song('salsa_puente', 'Salsa del Puente Levadizo', 'Orquesta Aguacero', 'pachanga', bpm=184, key='Cm', seed=10351, energy=3)
V = 'Cm | G7 | G7 | Cm | Cm | G7 | G7 | Cm'
M = 'Fm | G7 | Cm | Cm'
s.section('intro', M, repeat=2)
for n in ('verse1', 'coro1', 'mambo', 'verse2', 'coro2', 'piano'):
    s.section(n, M, repeat=4) if n in ('mambo', 'piano') else s.section(n, V)
s.section('outro', M)
s.lengthen(175)
s.mark('intro_end', s.find('verse1')[0].start); s.mark('outro_start', s.find('outro')[0].start)
CLAVE = 'x.....x.....x.......x...x.......'
TUMBAO = '....x.o.....x.x.....x.o.....x.x.'
for sec in s.sections:
    lines = dict(clave=CLAVE, conga='......x.....x.x.......x.....x.x.', conga_mute='....x.......g.......x.......g...',
                 tumba='..............x...............x.', guiro='x.xxx.xxx.xxx.xxx.xxx.xxx.xxx.xx')
    if sec.name in ('mambo', 'coro1', 'coro2', 'piano', 'outro'):
        lines.update(bell='x...x...x...x...x...x...x...x...', guiro='')
        lines.pop('guiro')
    else:
        lines.update(bongo='x.o.x.o.x.o.x.ox x.o.x.o.x.o.x.o.'.replace(' ', ''))
    latin(s, sec, lines)
groove(s, 'Drums', s.sections, dict(kick='........x.......', stick='............x...'), fill=True, fill_style='snare', vel_scale=0.6)
bass_line(s, 'Bass', s.sections, 'tumbao', octave=36, vel=96)
montuno(s, s.find('verse', 'coro', 'piano', 'intro', 'outro'), center=67)
# brass: the mambo riffs and coro answers, trumpets in 3rds over trombone
melody(s, 'Trumpets', s.find('mambo', 'intro', 'coro'), low=67, high=86, rhythm='hook', vel=104, key_scale='harmonic')
for n in list(s.tracks['Trumpets']):
    s.add('Trombones', n[0], n[1], n[2] - 12, n[3] - 6)
melody(s, 'Flute', s.find('verse'), low=72, high=93, rhythm='busy', vel=90, key_scale='harmonic')
melody(s, 'Piano', s.find('piano'), low=67, high=91, rhythm='busy', vel=98, key_scale='harmonic', repeat_by_name=False)
for t in ('Bass', 'Piano', 'Trumpets', 'Trombones', 'Flute', 'Percussion'):
    s.humanize(t, timing=0.006)
s.humanize('Drums', timing=0.004)
s.play('Percussion', program='@vcsl_latin', gain=-1.0, room=0.18, width=1.4)
s.play('Drums', program='karoryfer.unruly-drums/Programs/01-kit-sticks.sfz', cc={4: 0}, gain=-8.0, room=0.15)
s.play('Bass', program='@vsco_contrabass_pizz', gain=-2.0, room=0.05)
s.play('Piano', program=L, gain=-3.0, pan=-0.25, room=0.2)
s.play('Trumpets', program='@vsco_trumpet_stac', gain=-3.0, pan=0.3, room=0.3)
s.play('Trombones', program='@vsco_trombone_stac', gain=-6.0, pan=-0.35, room=0.3)
s.play('Flute', program='@vsco_flute', gain=-6.0, pan=0.1, room=0.3)
s.master = {'room': 'room', 'room_level': 0.5, 'loudness': -15.0}
s.write(HERE)
