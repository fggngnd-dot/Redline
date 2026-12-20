#!/usr/bin/env python3
"""Exploring in a storm: "Squall" (audio A8). An original piece by Claude.

C minor, 66 BPM, 16 bars of 4/4 (58 s), looping. The lake turning grey and
the wind coming off it sideways: low strings shivering in tremolo, timpani
rolling like far thunder, a gong under it, tubular bells tolling through the
rain, an ocean drum for the surf. A horn takes the tune in the second half.
The director picks it over the day or night piece when the weather where
Teo stands is a storm (game/src/music/MusicDirector.h, MusicInput::storm).
  0 calm (on foot): low strings (cellos and violins in tremolo), piano low octaves, the bells, the surf,
    timpani rolls and the gong, the horn
  1 moving (driving, radio off): + a timpani pulse and cello spiccato pushing
    eighths underneath

    python3 tools/music/score_cues/squall.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR

BPM, BEATS, BARS = 66, 4, 16
CHORDS = ['Cm', 'Cm', 'Ab', 'Ab', 'Fm', 'Fm', 'G', 'G',
          'Cm', 'Eb', 'Ab', 'Fm', 'Db', 'Db', 'G', 'G']
# The bells toll where their overtones sit inside the chord (a tubular bell's
# strike tone carries a strong fifth or fourth above it, so a bell on C clashes
# with C minor's E flat and stays out of those bars): (beat, pitch).
BELLS = {2: [(0, 68)], 3: [(2, 63)], 4: [(0, 65)], 5: [(2, 65)], 6: [(0, 67)], 7: [(2, 67)],
         9: [(0, 63)], 10: [(0, 68)], 11: [(2, 65)], 12: [(0, 68)], 14: [(0, 67)]}
# The horn's tune, second half: (beat, length, pitch).
HORN = {8: [(0, 2, 67), (2, 2, 63)], 9: [(0, 3, 70), (3, 1, 67)], 10: [(0, 4, 68)], 11: [(0, 2, 65), (2, 2, 68)],
        12: [(0, 3, 65), (3, 1, 68)], 13: [(0, 4, 65)], 14: [(0, 2, 67), (2, 2, 62)], 15: [(0, 4, 67)]}
SECONDS_PER_BEAT = 60.0 / BPM


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    # The solo contrabass tremolo set drifts a semitone within its notes: the bass holds sustained under the cellos' tremolo.
    cb_sus = pitched_folder('contrabass, sustained', vs('Strings', 'Solo Contrabass', 'SusVib'), octave_shift=12, release=0.8)
    cello_trem = pitched_folder('cello section, tremolo', vs('Strings', 'Cello Section', 'trem'), octave_shift=12, release=0.8)
    vln_trem = pitched_folder('violin section, tremolo', vs('Strings', 'Violin Section', 'Trem'), octave_shift=12, release=1.0)
    spic = pitched_folder('cello section, spiccato', vs('Strings', 'Cello Section', 'spic'), octave_shift=12, release=0.15)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=2.0, dyn=2.0, tune=False)
    bells = pitched_folder('tubular bells', vc('Idiophones', 'Struck Idiophones', 'Tubular Bells 1'),
                           r'_([A-G]#?)(\d)_([a-z]+)_rr', octave_shift=12, release=3.0, hold=True, tune=False)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.7)
    timp = hits('timpani', vs('Percussion', 'Timpani'), '_Hit_', tuned_to=True, keep=(36, 57), hold=True)
    roll = hits('timpani roll', vs('Percussion', 'Timpani', 'Rolls'), '_Roll_', tuned_to=True, keep=(36, 57), hold=True)
    gong = hits('gong', vc('Idiophones', 'Struck Idiophones', 'Gong 1'), 'gong_mf', hold=True)
    swell = hits('suspended cymbal swell', vc('Idiophones', 'Struck Idiophones', 'Suspended Cymbal 1'), 'cresc_4s', hold=True)
    surf = hits('ocean drum', vc('Membranophones', 'Other Membranophones', 'Ocean Drum'), 'OceanDrum_Sus', hold=True)

    #                                 calm  moving
    low = Stem('low', wet=0.45, levels=(0.95, 0.9, 0.9, 0.9, 0.9))
    high = Stem('swell', wet=0.6, pan=0.15, levels=(0.8, 0.8, 0.8, 0.8, 0.8))
    keys = Stem('piano', wet=0.5, pan=-0.2, levels=(0.85, 0.8, 0.8, 0.8, 0.8))
    toll = Stem('bells', wet=0.65, pan=0.35, levels=(0.7, 0.65, 0.65, 0.65, 0.65))
    tune = Stem('horn', wet=0.55, pan=-0.25, levels=(0.75, 0.7, 0.7, 0.7, 0.7))
    thunder = Stem('thunder', wet=0.55, levels=(0.85, 0.85, 0.85, 0.85, 0.85))
    wind = Stem('wind', wet=0.5, pan=-0.1, levels=(0.7, 0.6, 0.6, 0.6, 0.6))
    drive = Stem('pulse', wet=0.3, pan=0.1, levels=(0.0, 0.9, 0.9, 0.9, 0.9))
    for s, db in ((low, -24), (high, -29), (keys, -27), (toll, -30), (tune, -26), (thunder, -27), (wind, -32),
                  (drive, -26)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        changes = bar == 0 or CHORDS[bar - 1] != ch
        # Low strings: the contrabass holding the root, cellos shivering on root and fifth.
        low.add(b0, 4, near(root, 40), 70 if changes else 60, cb_sus)
        low.add(b0, 4, near(root, 48), 62, cello_trem)
        low.add(b0, 4, near(root + iv[2], 55), 54, cello_trem)
        # Violins high on the third (and the fifth in the second half), swelling in.
        high.add(b0, 4, near(root + iv[1], 75), 50 if bar < 8 else 58, vln_trem)
        if bar >= 8:
            high.add(b0, 4, near(root + iv[2], 79), 50, vln_trem)
        # Piano: low octaves on one, and a softer one on the and-of-two.
        p = near(root, 38)
        for beat, vel in ((0, 74), (2.5, 52)):
            keys.add(b0 + beat, 3.0, p, vel, piano)
            keys.add(b0 + beat, 3.0, p + 12, vel - 8, piano)
        for beat, pitch in BELLS.get(bar, []):
            toll.add(b0 + beat, 4.0, pitch, 70, bells)
        for beat, length, pitch in HORN.get(bar, []):
            tune.add(b0 + beat, length - 0.05, pitch, 68, horn)
        # Thunder: a timpani roll where the harmony moves, the gong at each half,
        # a cymbal swelling into the half and into the loop.
        if changes:
            thunder.add(b0, 4.0, near(root, 43), 62 if bar % 8 else 96, roll)
        if bar in (0, 8):
            thunder.add(b0, 8.0, None, 80, gong)
        if bar in (7, 15):
            thunder.add(b0 + 4 - 4.0 / SECONDS_PER_BEAT, 6.0, None, 80, swell)
        # Surf: the ocean drum's long washes, one every two bars, overlapping.
        if bar % 2 == 0:
            wind.add(b0 + 0.5, 8.0, None, 70, surf)
        # Moving: timpani on one and the and-of-two, cello spiccato eighths on root/fifth.
        for beat, vel in ((0, 90), (2.5, 70)):
            drive.add(b0 + beat, 1.0, near(root, 43), vel, timp)
        for k in range(8):
            pitch = near(root + (0, 0, iv[2], 0, 0, iv[2], 0, iv[1])[k], 43)
            drive.add(b0 + k * 0.5, 0.4, pitch, (88, 60, 70, 60, 80, 60, 70, 64)[k], spic)

    stems = [low, high, keys, toll, tune, thunder, wind, drive]
    render_cue('squall', BPM, BEATS, BARS, stems, {}, IR, preview=a.preview, script='score_cues/squall.py',
               preview_levels=(0, 1))


if __name__ == '__main__':
    main()
