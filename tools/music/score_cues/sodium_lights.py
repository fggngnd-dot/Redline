#!/usr/bin/env python3
"""Exploring by night: "Sodium Lights" (audio A8). An original piece by Claude.

A minor (Dorian colour), 84 BPM, 16 bars of 4/4 (45.7 s), looping. Late
streets under orange lamps: a walking upright bass, soft vibes, a 1980s FM
electric piano (a real Yamaha TX81Z, recorded), a tenor sax line that takes
its time.
  0 calm (on foot): bass, vibes, electric piano, the sax
  1 moving (driving, radio off): + side-stick and hats, a high string bed

    python3 tools/music/score_cues/sodium_lights.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR

BPM, BEATS, BARS = 84, 4, 16
CHORDS = ['Am9', 'Am9', 'Fmaj7#11', 'Fmaj7#11', 'Dm9', 'Dm9', 'E7b9', 'E7',
          'Am9', 'Am9', 'Cmaj7', 'Bm7b5', 'Fmaj7', 'Dm9', 'Bm7b5', 'E7b9']
# The sax: (beat, length, pitch), with room to breathe.
SAX = [
    [(1, 1, 64), (2, 2, 67)], [(0, 1.5, 69), (1.5, 0.5, 67), (2, 2, 64)], [(0.5, 1.5, 65), (2, 2, 69)], [(0, 3, 71)],
    [(1, 1, 72), (2, 1.5, 69), (3.5, 0.5, 65)], [(0, 3, 64)], [(0.5, 1, 68), (1.5, 1, 65), (2.5, 1.5, 62)], [(0, 4, 64)],
    [], [(1, 1, 76), (2, 1, 74), (3, 1, 72)], [(0, 2, 71), (2, 2, 67)], [(0, 1.5, 69), (1.5, 0.5, 65), (2, 2, 62)],
    [(0, 3, 64)], [(1, 1, 65), (2, 1, 69), (3, 1, 72)], [(0, 2, 71), (2, 1, 69), (3, 1, 65)], [(0, 2, 68), (2, 2, 64)],
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    bass = pitched_folder('contrabass, pizzicato', vs('Strings', 'Solo Contrabass', 'Pizz'), octave_shift=12, release=0.35)
    vibes = pitched_folder('vibraphone, soft mallets', vc('Idiophones', 'Struck Idiophones', 'Vibraphone', 'Soft Mallets'),
                           octave_shift=12, release=1.6, hold=True, tune=False)
    ep = pitched_folder('Yamaha TX81Z FM piano', vc('Electrophones', 'TX81Z', 'FM Piano'), octave_shift=0, release=1.0, dyn=1.6)
    sax = pitched_folder('tenor saxophone, vibrato', vc('Aerophones', 'Reed Aerophones', 'Tenor Saxophone', 'Vibrato'),
                         r'_([A-G]#?)(\d)_()', octave_shift=12, release=0.35)
    violins = pitched_folder('violin section, sustained', vs('Strings', 'Violin Section', 'susVib'), octave_shift=12, release=1.4)
    stick = hits('rope snare, side-stick', vc('Membranophones', 'Struck Membranophones', 'Snare Drum, Rope Tension'),
                 'sidestick', layer_rx=r'_vl(\d)', hold=True)
    hat = hits('hi-hat, closed', vc('Idiophones', 'Struck Idiophones', 'Hi-Hat Cymbal'), 'HiHat_HitC', hold=True)

    #                                       calm  moving
    walk = Stem('bass', wet=0.25, pan=0.0, levels=(1.0, 1.0, 1.0, 1.0, 1.0))
    mallets = Stem('vibes', wet=0.45, pan=0.3, levels=(0.85, 0.75, 0.75, 0.75, 0.75))
    keys = Stem('epiano', wet=0.35, pan=-0.3, levels=(0.75, 0.7, 0.7, 0.7, 0.7))
    horn = Stem('sax', wet=0.4, pan=0.08, levels=(0.85, 0.75, 0.75, 0.75, 0.75))
    kit = Stem('kit', wet=0.25, pan=-0.05, levels=(0.0, 0.85, 0.85, 0.85, 0.85))
    bed = Stem('strings', wet=0.6, pan=0.15, levels=(0.0, 0.6, 0.6, 0.6, 0.6))
    for s, db in ((walk, -24), (mallets, -29), (keys, -28), (horn, -25), (kit, -31), (bed, -33)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        nxt_root, _ = chord(CHORDS[(bar + 1) % BARS])
        # Walking bass: root, a chord tone, another, then a step into the next chord.
        line = [near(root, 40), near(root + iv[2], 43), near(root + iv[1], 45), near(nxt_root + 1, 41)]
        if bar % 4 == 3:
            line[3] = near(nxt_root - 1, 41)
        for k, p in enumerate(line):
            walk.add(b0 + k, 0.95, p, (96, 74, 82, 70)[k], bass)
        # Vibes: comping on the and-of-two and on four, upper chord tones.
        v = voicing(ch, 60, 4)
        for beat, vel in ((1.5, 62), (3.0, 52)):
            for p in v[1:]:
                mallets.add(b0 + beat, 1.4, p, vel, vibes)
        # Electric piano: the chord held, re-struck every two bars, rootless.
        if bar % 2 == 0:
            for p in voicing(ch, 52, 4)[1:]:
                keys.add(b0, 7.6, p, 64, ep)
        else:
            for p in voicing(ch, 55, 3):
                keys.add(b0 + 2.5, 1.4, p, 52, ep)
        for beat, length, p in SAX[bar]:
            horn.add(b0 + beat, length - 0.08, p, 82, sax)
        # Moving: side-stick on two and four, swung hats, a high string bed.
        kit.add(b0 + 1, 0.5, None, 76, stick)
        kit.add(b0 + 3, 0.5, None, 82, stick)
        for k in range(4):
            kit.add(b0 + k, 0.3, None, 70, hat)
            kit.add(b0 + k + 0.66, 0.3, None, 46, hat)
        bed.add(b0, 4, near(root + iv[-1], 81), 46, violins)
        bed.add(b0, 4, near(root + iv[1], 76), 42, violins)

    render_cue('sodium_lights', BPM, BEATS, BARS, [walk, mallets, keys, horn, kit, bed], {}, IR, preview=a.preview,
               script='score_cues/sodium_lights.py', preview_levels=(0, 1))


if __name__ == '__main__':
    main()
