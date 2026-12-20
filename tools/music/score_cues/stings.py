#!/usr/bin/env python3
"""Story moments: the shared stingers (audio A10). Original, by Claude.

Not a cue that loops: a bank of one-shots the score plays over whatever cue
is on, or on their own (engine ScoreVoice::setStingerBank). They share one
four-note signature, D A F G (a rising fifth that falls back and can't
settle), so a mission's start, success and failure sound like one story.
  mission_start   horns call the motif over a timpani roll, a brass hit
  mission_passed  the motif lands in D major: brass, strings, piano, cymbal
  mission_failed  the motif sinks in D minor: low horns, contrabass, gong
  reveal          a twist in the story: high strings tremolo, a tubular bell

    python3 tools/music/score_cues/stings.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, libs, IR

BPM = 96
MOTIF = [(0, 62), (0.5, 69), (1.0, 65), (1.5, 67)]  # D A F G, eighths


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.6)
    tbn = pitched_folder('tenor trombone, staccato', vs('Brass', 'Tenor Trombone', 'stac'), octave_shift=12, release=0.1)
    tuba = pitched_folder('tuba, staccato', vs('Brass', 'Tuba', 'stac'), octave_shift=12, release=0.1)
    tpt = pitched_folder('trumpet, staccato', vs('Brass', 'Trumpet', 'stac'), octave_shift=12, release=0.1)
    violins = pitched_folder('violin section, sustained', vs('Strings', 'Violin Section', 'susVib'), octave_shift=12, release=1.6)
    vln_trem = pitched_folder('violin section, tremolo', vs('Strings', 'Violin Section', 'Trem'), octave_shift=12, release=1.2)
    cello = pitched_folder('cello section, sustained', vs('Strings', 'Cello Section', 'susvib'), octave_shift=12, release=1.6)
    cb_sus = pitched_folder('contrabass, sustained', vs('Strings', 'Solo Contrabass', 'SusVib'), octave_shift=12, release=1.2)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=2.5, dyn=2.0, tune=False)
    bells = pitched_folder('tubular bells', vc('Idiophones', 'Struck Idiophones', 'Tubular Bells 1'),
                           r'_([A-G]#?)(\d)_([a-z]+)_rr', octave_shift=12, release=3.0, hold=True, tune=False)
    timp = hits('timpani', vs('Percussion', 'Timpani'), '_Hit_', tuned_to=True, keep=(36, 57), hold=True)
    roll = hits('timpani roll', vs('Percussion', 'Timpani', 'Rolls'), '_Roll_', tuned_to=True, keep=(36, 57), hold=True)
    crash = hits('crash cymbals', vc('Idiophones', 'Struck Idiophones', 'Clash Cymbals 1'), 'cymbal_crash1_ff', hold=True)
    swell = hits('suspended cymbal swell', vc('Idiophones', 'Struck Idiophones', 'Suspended Cymbal 1'), 'cresc_2s', hold=True)
    gong = hits('gong', vc('Idiophones', 'Struck Idiophones', 'Gong 1'), 'gong_f', hold=True)
    boom = hits('bass drum, big', vc('Membranophones', 'Struck Membranophones', 'Bass Drum 2'), 'bassdrum_hit_f', hold=True)

    start = Stem('mission_start', wet=0.5)
    start.add(0, 2.0, 38, 84, roll)
    start.add(0, 2.0, None, 70, swell)
    for beat, p in MOTIF:
        start.add(beat, 0.55, p, 92, horn)
        start.add(beat, 0.55, p - 12, 80, horn)
    hit = 2.0  # the brass hit, on D minor with an added G (unsettled)
    for p in (50, 55, 57, 62):
        start.add(hit, 0.4, p, 118, tbn)
    start.add(hit, 0.4, 38, 118, tuba)
    start.add(hit, 0.4, 74, 104, tpt)
    start.add(hit, 1.0, 38, 120, timp)
    start.add(hit, 1.0, None, 112, boom)
    start.add(hit, 3.0, 50, 70, cello)
    start.add(hit, 3.0, 38, 70, cb_sus)

    passed = Stem('mission_passed', wet=0.5)
    for beat, p in MOTIF[:3]:
        passed.add(beat, 0.5, p + 12, 100, tpt)
    land = 1.5  # the motif's last note turns up to the tonic, in D major
    for p in voicing('D', 50, 4):
        passed.add(land, 3.5, p, 96, horn)
    passed.add(land, 0.5, 74, 118, tpt)
    passed.add(land, 0.5, 78, 110, tpt)
    passed.add(land, 0.4, 38, 118, tuba)
    passed.add(land, 1.0, 38, 120, timp)
    passed.add(land, 6.0, None, 120, crash)
    for p in (74, 78, 81):
        passed.add(land, 5.0, p, 76, violins)
    passed.add(land, 5.0, 50, 80, cello)
    passed.add(land, 5.0, 38, 80, cb_sus)
    for k, p in enumerate((62, 66, 69, 74, 78)):
        passed.add(land + 0.5 + k * 0.25, 4.0, p, 70 - 3 * k, piano)

    failed = Stem('mission_failed', wet=0.6)
    for beat, p in ((0, 62), (0.75, 60), (1.5, 58), (2.5, 57)):  # D C Bb A: the motif inverted, sinking
        failed.add(beat, 0.8 if beat < 2.5 else 3.5, p - 12, 88, horn)
    failed.add(0, 6.0, 26, 110, piano)
    failed.add(0, 6.0, 38, 100, piano)
    failed.add(0, 6.0, 38, 84, cb_sus)
    failed.add(0, 8.0, None, 96, gong)
    failed.add(2.5, 4.0, 46, 70, cello)
    failed.add(2.5, 4.0, 53, 62, cello)
    failed.add(2.5, 1.0, 33, 100, timp)

    reveal = Stem('reveal', wet=0.65)
    for p in (81, 82, 86):  # A Bb D: a semitone rubbing against the open fifth
        reveal.add(0, 5.0, p, 60, vln_trem)
    reveal.add(0, 5.0, 38, 70, cb_sus)
    reveal.add(0.5, 4.0, 62, 80, bells)
    reveal.add(0, 2.0, None, 60, swell)

    render_cue('stings', BPM, 4, 1, [], {'mission_start': start, 'mission_passed': passed, 'mission_failed': failed,
                                         'reveal': reveal}, IR, preview=a.preview, script='score_cues/stings.py',
               preview_levels=())


if __name__ == '__main__':
    main()
