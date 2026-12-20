#!/usr/bin/env python3
"""Exploring by day: "Lake Effect" (audio A8). An original piece by Claude.

F major, 72 BPM, 16 bars of 4/4 (53 s), looping. Open and a little wistful:
a lake wind, the El going over, a long way to see. It plays now and then
while you wander (game/src/music/MusicDirector.h), then leaves the city to
itself for a while.
  0 calm (on foot): piano broken chords, a harp, a low string pad, the solo
    violin's tune, a soft horn answering it
  1 moving (driving, radio off): + marimba and cello pizzicato walking under
    it, a shaker

    python3 tools/music/score_cues/lake_effect.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR, DYNNAME

BPM, BEATS, BARS = 72, 4, 16
CHORDS = ['Fmaj7', 'Fmaj7', 'Dm7', 'Dm7', 'Bbmaj7', 'Bbmaj7', 'Csus4', 'C',
          'Fmaj7', 'Am7', 'Bbmaj7', 'Gm7', 'Dm7', 'Bbmaj7', 'Gm7', 'Csus4']
# The tune (solo violin), bar by bar: (beat, length, pitch).
TUNE = [
    [], [], [], [],
    [(0, 1.5, 69), (1.5, 0.5, 70), (2, 2, 72)], [(0, 3, 74), (3, 1, 72)], [(0, 2, 70), (2, 1, 69), (3, 1, 67)], [(0, 4, 67)],
    [(0, 1.5, 69), (1.5, 0.5, 72), (2, 2, 77)], [(0, 2, 76), (2, 2, 72)], [(0, 1, 74), (1, 1, 72), (2, 2, 70)], [(0, 3, 70), (3, 1, 69)],
    [(0, 2, 69), (2, 1, 65), (3, 1, 67)], [(0, 3, 69), (3, 1, 70)], [(0, 2, 67), (2, 2, 65)], [(0, 4, 67)],
]
# The horn's answer, under the second half.
HORN = {9: [(2, 2, 60)], 10: [(0, 4, 62)], 11: [(0, 2, 58), (2, 2, 60)], 13: [(0, 4, 57)], 14: [(0, 2, 58), (2, 2, 55)],
        15: [(0, 4, 60)]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=1.4, dyn=2.0, tune=False)
    harp = pitched_folder('concert harp', vs('Strings', 'Harp'), DYNNAME, octave_shift=0, release=1.5, hold=True)
    viola = pitched_folder('viola section, sustained', vs('Strings', 'Viola Section', 'susvib'), octave_shift=12, release=1.2)
    cello = pitched_folder('cello section, sustained', vs('Strings', 'Cello Section', 'susvib'), octave_shift=12, release=1.2)
    violins = pitched_folder('violin section, sustained', vs('Strings', 'Violin Section', 'susVib'), octave_shift=12, release=1.4)
    solo = pitched_folder('solo violin', vs('Strings', 'Solo Violin', 'Arco Vib'), DYNNAME, octave_shift=0, release=0.6)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.5)
    marimba = pitched_folder('marimba', vs('Percussion', 'Marimba'), r'_([A-G]#?)(\d)_()', octave_shift=12, release=0.8, hold=True, tune=False)
    pizz = pitched_folder('cello section, pizzicato', vs('Strings', 'Cello Section', 'pizzT'), octave_shift=12, release=0.3)
    shaker = hits('small shaker', vc('Idiophones', 'Struck Idiophones', 'Shaker, Small'), 'Mid_ShakerDouble', hold=True)

    #                                 calm  moving
    keys = Stem('piano', wet=0.4, pan=-0.15, levels=(1.0, 0.85, 0.85, 0.85, 0.85))
    strum = Stem('harp', wet=0.5, pan=0.3, levels=(0.8, 0.7, 0.7, 0.7, 0.7))
    pad = Stem('strings', wet=0.55, levels=(0.85, 0.8, 0.8, 0.8, 0.8))
    tune = Stem('tune', wet=0.45, pan=0.1, levels=(0.9, 0.75, 0.75, 0.75, 0.75))
    answer = Stem('horn', wet=0.55, pan=-0.3, levels=(0.6, 0.6, 0.6, 0.6, 0.6))
    motion = Stem('motion', wet=0.3, pan=0.2, levels=(0.0, 0.9, 0.9, 0.9, 0.9))
    for s, db in ((keys, -24), (strum, -30), (pad, -27), (tune, -25), (answer, -31), (motion, -27)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        v = voicing(ch, 53, 4)
        # Piano: bass note, then the chord broken in eighths, rising and turning back.
        keys.add(b0, 4, near(root, 41), 70, piano)
        order = [v[0], v[2], v[3], v[1] + 12, v[3], v[2], v[1], v[2]]
        for k, p in enumerate(order):
            keys.add(b0 + k * 0.5, 0.9, p, (66, 48, 56, 60, 52, 46, 50, 44)[k], piano)
        # Harp: a rolled chord on one, and on the second half a ripple up on three.
        for k, p in enumerate(voicing(ch, 48, 5)):
            strum.add(b0 + k * 0.06, 3.0, p, 70 - 4 * k, harp)
        if bar >= 8 and bar % 2 == 1:
            for k, p in enumerate(voicing(ch, 65, 4)):
                strum.add(b0 + 2 + k * 0.25, 1.5, p, 58, harp)
        # Strings: cello on the root, violas on the third and seventh, violins a fifth high (second half).
        pad.add(b0, 4, near(root, 43), 58, cello)
        for p in v[1:3]:
            pad.add(b0, 4, p, 52, viola)
        if bar >= 8:
            pad.add(b0, 4, near(root + iv[2], 76), 44, violins)
        for beat, length, p in TUNE[bar]:
            tune.add(b0 + beat, length - 0.05, p, 76, solo)
        for beat, length, p in HORN.get(bar, []):
            answer.add(b0 + beat, length - 0.05, p, 66, horn)
        # Moving: marimba eighths on the chord, cello pizzicato walking the bass, a shaker.
        for k in range(8):
            p = v[(0, 2, 1, 3, 2, 1, 3, 2)[k]] + 12
            motion.add(b0 + k * 0.5, 0.5, p, (80, 54, 64, 54, 74, 54, 64, 56)[k], marimba)
            motion.add(b0 + k * 0.5 + 0.25, 0.25, None, 40 if k % 2 else 58, shaker)
        for beat, step in ((0, 0), (1, 2), (2, 1), (3, 3)):
            p = near(root + iv[min(step, len(iv) - 1)], 45)
            motion.add(b0 + beat, 0.8, p, 86 if beat == 0 else 70, pizz)

    stems = [keys, strum, pad, tune, answer, motion]
    render_cue('lake_effect', BPM, BEATS, BARS, stems, {}, IR, preview=a.preview, script='score_cues/lake_effect.py',
               preview_levels=(0, 1))


if __name__ == '__main__':
    main()
