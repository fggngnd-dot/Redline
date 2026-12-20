#!/usr/bin/env python3
"""Car chases: "Wheelman" (audio A9). An original piece by Claude.

G minor, 132 BPM, 16 bars of 4/4 (29 s), looping. Night-drive chase music on
real hardware: a Behringer RD-6 drum machine, a Roland TR-808 boom, a Juno-6
saw bass running sixteenths, a Juno-6 pluck arpeggio, Jupiter-4 strings and
lead (every one a recording of the box itself, Freesound CC0, multisampled by
Modular Samples), with a real string section and brass on top when the heat
is on. The director plays it for a chase in a car (MusicDirector:
Mood::CarChase), unless the car radio is carrying one or two stars:
  1 tension (searching, not seen): Jupiter-4 strings, the pluck arpeggio,
    closed hats, the bass quietly
  2 action: + the bass full, the RD-6 kick, snare and claps, the 808
  3 chase (seen, chased): + cello and violin spiccato, the Jupiter-4 lead
  4 heat (four stars): + brass stabs and horns on the lead's line
Stingers: in (808, crash and a brass hit), star_up, evaded, wasted.

    python3 tools/music/score_cues/wheelman.py SAMPLES_DIR [--band DIR] [--preview FILE.mp3]

SAMPLES_DIR: VSCO-2-CE and VCSL (fetch_samples.py). --band: the radio's
instruments (fetch_band.py with a Freesound key; REDLINE_INSTRUMENTS).
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR, Program, band_root

BPM, BEATS, BARS = 132, 4, 16
CHORDS = ['Gm', 'Gm', 'Eb', 'Eb', 'Cm', 'Cm', 'D', 'D',
          'Gm', 'Gm', 'Bb', 'Bb', 'Eb', 'Cm', 'D', 'D7']
# RD-6 keys (tools/music/programs/rd6_kit.sfz, General MIDI drum keys).
KICK, SNARE, CLAP, HAT, OPEN_HAT, LOW_TOM, HIGH_TOM, CYMBAL = 36, 38, 39, 42, 46, 43, 47, 49
# The lead (Jupiter-4, later doubled by horns): bar -> [(beat, length, pitch)].
LEAD = {8: [(0, 1.5, 74), (1.5, 0.5, 72), (2, 2, 70)], 9: [(0, 1, 69), (1, 1, 70), (2, 2, 67)],
        10: [(0, 1.5, 74), (1.5, 0.5, 77), (2, 2, 74)], 11: [(0, 3, 72), (3, 1, 70)],
        12: [(0, 1.5, 70), (1.5, 0.5, 67), (2, 2, 70)], 13: [(0, 2, 72), (2, 2, 75)],
        14: [(0, 1.5, 74), (1.5, 0.5, 72), (2, 2, 69)], 15: [(0, 2, 66), (2, 2, 69)]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--band', default='')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    band = band_root(a.band)
    rd6 = Program('Behringer RD-6 drum machine', 'rd6_kit', band, drum=True, hold=True)
    boom = Program('Roland TR-808 boom', 'roland808', band, hold=False)
    saw = Program('Roland Juno-6, saw bass', 'juno6_saw_bass', band)
    pluck = Program('Roland Juno-6, rich pluck', 'juno6_rich_pluck', band)
    strings = Program('Roland Jupiter-4, PWM strings', 'jupiter4_pwm_strings', band)
    lead = Program('Roland Jupiter-4, lead', 'jupiter4_lead', band)
    spic = pitched_folder('cello section, spiccato', vs('Strings', 'Cello Section', 'spic'), octave_shift=12, release=0.12)
    vln_spic = pitched_folder('violin section, spiccato', vs('Strings', 'Violin Section', 'Spic'), octave_shift=12, release=0.15)
    tbn = pitched_folder('tenor trombone, staccato', vs('Brass', 'Tenor Trombone', 'stac'), octave_shift=12, release=0.1)
    tuba = pitched_folder('tuba, staccato', vs('Brass', 'Tuba', 'stac'), octave_shift=12, release=0.1)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.4)
    cb_sus = pitched_folder('contrabass, sustained', vs('Strings', 'Solo Contrabass', 'SusVib'), octave_shift=12, release=1.0)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=2.0, dyn=2.0, tune=False)
    crash = hits('crash cymbals', vc('Idiophones', 'Struck Idiophones', 'Clash Cymbals 1'), 'cymbal_crash1_ff', hold=True)
    gong = hits('gong', vc('Idiophones', 'Struck Idiophones', 'Gong 1'), 'gong_f', hold=True)

    #                                         calm tension action chase heat
    pad = Stem('strings', wet=0.45, pan=-0.1, levels=(0.0, 0.85, 0.65, 0.55, 0.5))
    arp = Stem('arp', wet=0.3, pan=0.3, levels=(0.0, 0.6, 0.75, 0.8, 0.8))
    hats = Stem('hats', wet=0.12, pan=0.2, levels=(0.0, 0.55, 0.8, 0.85, 0.9))
    bass = Stem('bass', wet=0.08, levels=(0.0, 0.5, 0.95, 1.0, 1.0))
    drums = Stem('drums', wet=0.15, levels=(0.0, 0.0, 0.9, 1.0, 1.0))
    sub = Stem('808', wet=0.05, levels=(0.0, 0.0, 0.8, 0.9, 0.95))
    bows = Stem('spiccato', wet=0.2, pan=-0.3, levels=(0.0, 0.0, 0.0, 0.9, 1.0))
    top = Stem('lead', wet=0.35, pan=0.1, levels=(0.0, 0.0, 0.0, 0.8, 0.85))
    brass = Stem('brass', wet=0.3, levels=(0.0, 0.0, 0.0, 0.0, 1.0))
    for s, db in ((pad, -27), (arp, -28), (hats, -31), (bass, -24), (drums, -23), (sub, -26), (bows, -27), (top, -27),
                  (brass, -25)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        tri = chord(ch.rstrip('7'))[1]
        # Jupiter-4 strings: the chord held, a fresh bow each bar.
        for p in voicing(ch.rstrip('7'), 55, 4):
            pad.add(b0, 3.9, p, 76, strings)
        # Juno-6 pluck: sixteenths up and down the chord, two octaves.
        up = voicing(ch.rstrip('7'), 67, 6)
        order = [0, 1, 2, 3, 4, 5, 4, 3, 2, 1, 2, 3, 4, 3, 2, 1]
        for k, i in enumerate(order):
            arp.add(b0 + k * 0.25, 0.2, up[i], 92 if k % 4 == 0 else 70, pluck)
        # Closed hats on every sixteenth (accents on the offbeat), an open hat into each bar.
        for k in range(16):
            hats.add(b0 + k * 0.25, 0.1, HAT, (64, 44, 92, 48)[k % 4], rd6)
        hats.add(b0 + 3.5, 0.4, OPEN_HAT, 80, rd6)
        # Juno-6 saw bass: driving sixteenths on the root, the octave and fifth kicking.
        low = near(root, 31)
        for k in range(16):
            p = low + (0, 0, 12, 0, 0, 0, 7, 0, 0, 0, 12, 0, 0, 7, 0, 12)[k]
            bass.add(b0 + k * 0.25, 0.2, p, (112, 70, 90, 74, 100, 70, 90, 74)[k % 8], saw)
        # RD-6: four on the floor broken up, snare and clap on two and four, tom fills.
        for beat in (0, 1.0, 2.0, 2.75, 3.0):
            drums.add(b0 + beat, 0.2, KICK, 118 if beat in (0, 2.0) else 96, rd6)
        for beat in (1, 3):
            drums.add(b0 + beat, 0.2, SNARE, 112, rd6)
            drums.add(b0 + beat, 0.2, CLAP, 96, rd6)
        if bar % 4 == 3:
            for k, t in enumerate((HIGH_TOM, HIGH_TOM, LOW_TOM, LOW_TOM)):
                drums.add(b0 + 3 + k * 0.25, 0.2, t, 90 + k * 8, rd6)
        if bar % 8 == 0:
            drums.add(b0, 1.0, CYMBAL, 100, rd6)
        # The 808: a long boom on one, a short one pushing the and-of-two.
        sub.add(b0, 1.4, near(root, 31), 120, boom)
        sub.add(b0 + 2.5, 0.6, near(root, 31), 96, boom)
        # Strings: cello and violin spiccato eighths, root and fifth.
        for k in range(8):
            bows.add(b0 + k * 0.5, 0.3, near(root + (0, 0, tri[2], 0)[k % 4], 43), (100, 64, 80, 64)[k % 4], spic)
            bows.add(b0 + k * 0.5 + 0.25, 0.2, near(root + tri[2], 74), 70 if k % 2 else 84, vln_spic)
        # The lead's tune (second half), and in the first half a held answer.
        for beat, length, p in LEAD.get(bar, []):
            top.add(b0 + beat, length - 0.05, p, 90, lead)
            brass.add(b0 + beat, length - 0.05, p - 12, 92, horn)
        if bar < 8 and bar % 2 == 0:
            top.add(b0 + 2, 2.0, near(root + tri[2], 74), 80, lead)
        # Brass stabs: trombones on the triad, tuba on the root, on one and the and-of-two.
        for beat in (0, 2.5):
            for p in voicing(ch.rstrip('7'), 50, 3):
                brass.add(b0 + beat, 0.3, p, 116 if beat == 0 else 100, tbn)
            brass.add(b0 + beat, 0.3, near(root, 34), 116, tuba)

    # ---- Stingers ----
    hit = Stem('in', wet=0.3)
    hit.add(0, 1.6, 31, 124, boom)
    hit.add(0, 3.0, None, 116, crash)
    for p in voicing('Gm', 50, 3):
        hit.add(0, 0.35, p, 120, tbn)
    hit.add(0, 0.35, 31, 120, tuba)
    hit.add(0, 0.2, KICK, 124, rd6)
    star_up = Stem('star_up', wet=0.35)
    for beat, vel in ((0, 127), (0.5, 112)):
        for p in voicing('D', 50, 3):
            star_up.add(beat, 0.35, p, vel, tbn)
        star_up.add(beat, 0.35, 38, vel, tuba)
        star_up.add(beat, 0.2, KICK, vel, rd6)
        star_up.add(beat, 0.2, CLAP, vel - 10, rd6)
    star_up.add(0, 1.6, 38, 120, boom)
    star_up.add(0, 4, None, 120, crash)
    evaded = Stem('evaded', wet=0.5)
    for p in voicing('Bb', 55, 4):
        evaded.add(0, 5.0, p, 70, strings)
    for k, p in enumerate((70, 74, 77, 82)):
        evaded.add(k * 0.5, 2.0, p, 70 - 4 * k, pluck)
    evaded.add(0, 6.0, 34, 60, cb_sus)
    wasted = Stem('wasted', wet=0.5)
    for p in (31, 43, 44, 50):
        wasted.add(0, 8, p, 118, piano)
    wasted.add(0, 2.0, 31, 120, boom)
    wasted.add(0, 8, None, 90, gong)

    stems = [pad, arp, hats, bass, drums, sub, bows, top, brass]
    render_cue('wheelman', BPM, BEATS, BARS, stems, {'in': hit, 'star_up': star_up, 'evaded': evaded, 'wasted': wasted}, IR,
               preview=a.preview, script='score_cues/wheelman.py', preview_levels=(1, 2, 3, 4))


if __name__ == '__main__':
    main()
