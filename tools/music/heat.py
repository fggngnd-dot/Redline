#!/usr/bin/env python3
"""The first cue of Redline's score: "Heat" (audio A5). An original piece by Claude.

D minor, 126 BPM, 16 bars of 4/4 (30.5 s), looping. The game layers it with
the action (game/src/music/GameMusic.cpp):
  1 tension (a star, a cop looking for you): low strings holding, a tremolo
    high up, contrabass pizzicato ticking, a dark grand-piano figure, hats
  2 action (a fight, shots): + cello spiccato ostinato, kick, toms, timpani
  3 chase (police on you): + violins spiccato, snare backbeat; the piano drops out
  4 heat (four stars and up): + horns on the theme, trombone/tuba stabs, trumpets
Stingers: star_up (a star gained), evaded (lost them), wasted.

    python3 tools/music/heat.py SAMPLES_DIR [--preview FILE.mp3]

SAMPLES_DIR holds VSCO-2-CE/ and VCSL/ (tools/music/fetch_samples.py gets them).
"""
import argparse, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from instruments import pitched_folder, hits
from score import Stem, render_cue, ROOT

BPM, BEATS, BARS = 126, 4, 16
# One chord a bar: i, VI, iv, i, bII (Neapolitan colour), V.
CHORDS = ['Dm'] * 4 + ['Bb'] * 2 + ['Gm'] * 2 + ['Dm'] * 4 + ['Eb'] * 2 + ['A'] * 2
TRIAD = {'Dm': (2, 5, 9), 'Bb': (10, 2, 5), 'Gm': (7, 10, 2), 'Eb': (3, 7, 10), 'A': (9, 1, 4)}


def near(pc, around):
    """The pitch of pitch class `pc` closest to MIDI note `around`."""
    base = around - ((around - pc) % 12)
    return base if around - base <= 6 else base + 12


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    V = os.path.join(a.samples, 'VSCO-2-CE')
    C = os.path.join(a.samples, 'VCSL')
    vs = lambda *p: os.path.join(V, *p)
    vc = lambda *p: os.path.join(C, *p)

    # ---- The players (real recordings; VSCO 2 names its notes an octave low) ----
    cello_sus = pitched_folder('cello section, sustained', vs('Strings', 'Cello Section', 'susvib'), octave_shift=12, release=0.5)
    cb_sus = pitched_folder('contrabass, sustained', vs('Strings', 'Solo Contrabass', 'SusVib'), octave_shift=12, release=0.5)
    cb_pizz = pitched_folder('contrabass, pizzicato', vs('Strings', 'Solo Contrabass', 'Pizz'), octave_shift=12, release=0.25)
    cello_spic = pitched_folder('cello section, spiccato', vs('Strings', 'Cello Section', 'spic'), octave_shift=12, release=0.06)
    vln_spic = pitched_folder('violin section, spiccato', vs('Strings', 'Violin Section', 'Spic'), octave_shift=12, release=0.06)
    vln_trem = pitched_folder('violin section, tremolo', vs('Strings', 'Violin Section', 'Trem'), octave_shift=12, release=0.6)
    vln_sus = pitched_folder('violin section, sustained', vs('Strings', 'Violin Section', 'susVib'), octave_shift=12, release=1.2)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.25)
    tbn = pitched_folder('tenor trombone, staccato', vs('Brass', 'Tenor Trombone', 'stac'), octave_shift=12, release=0.1)
    tuba = pitched_folder('tuba, staccato', vs('Brass', 'Tuba', 'stac'), octave_shift=12, release=0.1)
    tpt = pitched_folder('trumpet, staccato', vs('Brass', 'Trumpet', 'stac'), octave_shift=12, release=0.08)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=1.0, dyn=2.0, tune=False)
    timp = hits('timpani', vs('Percussion', 'Timpani'), '_Hit_', tuned_to=True, keep=(36, 57), hold=True)
    timp_roll = hits('timpani roll', vs('Percussion', 'Timpani', 'Rolls'), '_Roll_', hold=True)
    kick = hits('bass drum', vc('Membranophones', 'Struck Membranophones', 'Bass Drum 1'), 'BDrumNew_hit', hold=True)
    tom_hi = hits('high tom', vc('Membranophones', 'Struck Membranophones', 'Tom 1', 'Stick'), 'TomH_HitS', hold=True)
    tom_lo = hits('low tom', vc('Membranophones', 'Struck Membranophones', 'Tom 2', 'Stick'), 'TomL_HitS', hold=True)
    snare = hits('snare', vc('Membranophones', 'Struck Membranophones', 'Snare Drum, Modern 1'), 'Snare2_HitSN', hold=True)
    ghost = hits('snare taps', vc('Membranophones', 'Struck Membranophones', 'Snare Drum, Modern 1'), 'Snare2_taps', hold=True)
    hat = hits('hi-hat, closed', vc('Idiophones', 'Struck Idiophones', 'Hi-Hat Cymbal'), 'HiHat_HitC', hold=True)
    hat_open = hits('hi-hat, open', vc('Idiophones', 'Struck Idiophones', 'Hi-Hat Cymbal'), 'HiHat_HitO_', hold=True)
    crash = hits('crash cymbals', vc('Idiophones', 'Struck Idiophones', 'Clash Cymbals 1'), 'cymbal_crash1_ff', hold=True)
    swell = hits('suspended cymbal swell', vc('Idiophones', 'Struck Idiophones', 'Suspended Cymbal 1'), 'susCymb1_cresc_2s', hold=True)

    #                         calm tension action chase heat
    drone = Stem('drone', wet=0.35, levels=(0, 0.85, 0.75, 0.7, 0.7))
    tremolo = Stem('tremolo', wet=0.45, pan=0.25, levels=(0, 0.5, 0.4, 0.0, 0.35))
    pulse = Stem('pulse', wet=0.15, pan=-0.1, levels=(0, 0.5, 0.85, 0.9, 0.9))
    keys = Stem('piano', wet=0.35, pan=-0.2, levels=(0, 0.85, 0.45, 0.0, 0.0))
    hats = Stem('hats', wet=0.12, pan=0.3, levels=(0, 0.4, 0.7, 0.85, 0.9))
    ostinato = Stem('ostinato', wet=0.2, pan=-0.25, levels=(0, 0, 0.9, 1.0, 1.0))
    drums = Stem('drums', wet=0.2, levels=(0, 0, 0.85, 1.0, 1.0))
    high = Stem('violins', wet=0.25, pan=0.35, levels=(0, 0, 0, 0.9, 1.0))
    snares = Stem('snare', wet=0.18, pan=0.05, levels=(0, 0, 0, 0.9, 1.0))
    brass = Stem('brass', wet=0.3, levels=(0, 0, 0, 0, 1.0))
    # The faders: each stem's own loudness (RMS, dB below full scale) before the cue's one gain.
    target = {'drone': -25, 'tremolo': -33, 'pulse': -27, 'piano': -26, 'hats': -32, 'ostinato': -24,
              'drums': -23, 'violins': -26, 'snare': -27, 'brass': -21}

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        r, t3, f5 = TRIAD[ch]
        # Drone: contrabass on the root, cellos on root and fifth, re-bowed every bar.
        drone.add(b0, 4, near(r, 38), 72, cb_sus)
        drone.add(b0, 4, near(r, 50), 64, cello_sus)
        drone.add(b0, 4, near(f5, 55), 56, cello_sus)
        # High tremolo: the fifth and root way up, barely there.
        tremolo.add(b0, 4, near(f5, 81), 50, vln_trem)
        if bar % 2 == 0:
            tremolo.add(b0, 8, near(r, 86), 40, vln_trem)
        # Pulse: pizzicato eighths on the root, the octave on the last one.
        for k, v in enumerate((104, 58, 78, 58, 92, 58, 78, 64)):
            pulse.add(b0 + k * 0.5, 0.45, near(r, 38) + (12 if k == 7 else 0), v, cb_pizz)
        # Ostinato: cello sixteenths, root-root-fifth below-root-third-root-fifth below-root.
        pat = (0, 0, -1, 0, 1, 0, -1, 0)
        vels = (112, 56, 72, 60, 96, 56, 72, 62)
        for k in range(16):
            step = pat[k % 8]
            p = near(r, 50) if step == 0 else (near(f5, 50) - (12 if near(f5, 50) > near(r, 50) else 0) if step < 0 else near(t3, 54))
            ostinato.add(b0 + k * 0.25, 0.22, p, vels[k % 8], cello_spic)
        # Violins: an eighth-note arpeggio high up (chase and heat).
        arp = (f5, r, t3, r, f5, r, (r + 5) % 12, t3)
        for k, pc in enumerate(arp):
            violin = near(pc, 76 if k else 72)
            high.add(b0 + k * 0.5, 0.45, violin, 100 if k % 2 == 0 else 74, vln_spic)
        # Hats: eighths, an open hat on the last eighth of every other bar.
        for k in range(8):
            if bar % 2 == 1 and k == 7:
                hats.add(b0 + 3.5, 0.5, None, 90, hat_open)
            else:
                hats.add(b0 + k * 0.5, 0.25, None, (100, 50, 75, 50, 90, 50, 75, 55)[k], hat)
        # Drums: a syncopated kick, toms answering on four, a fill every fourth bar.
        for beat, v in ((0, 120), (1.5, 88), (2.5, 104)):
            drums.add(b0 + beat, 0.5, None, v, kick)
        if bar % 4 == 3:
            for k in range(8):
                drums.add(b0 + 2 + k * 0.25, 0.25, None, 70 + k * 7, tom_hi if k % 2 == 0 else tom_lo)
        else:
            drums.add(b0 + 3.0, 0.5, None, 96, tom_lo)
            drums.add(b0 + 3.5, 0.25, None, 74, tom_lo)
            drums.add(b0 + 3.75, 0.25, None, 88, tom_hi)
        if bar in (0, 4, 6, 8, 12, 14):
            drums.add(b0, 2, near(r, 43), 116, timp)
        # Snare: backbeat on two and four, ghost taps, a roll and a cymbal swell into the top.
        snares.add(b0 + 1, 0.5, None, 116, snare)
        snares.add(b0 + 3, 0.5, None, 120, snare)
        for g in (0.75, 2.25, 2.75):
            snares.add(b0 + g, 0.25, None, 40, ghost)
        if bar == 15:
            for k in range(8):
                snares.add(b0 + 2 + k * 0.25, 0.25, None, 60 + k * 8, snare)
        if bar == 14:
            snares.add(b0 + 3.75, 4.25, None, 100, swell)
        # Brass (heat): trombone and tuba stabs with the kick, trumpets rattling at the end of the bar.
        for beat, v in ((0, 118), (1.5, 96)):
            for pc in (r, t3, f5):
                brass.add(b0 + beat, 0.4, near(pc, 52), v, tbn)
            brass.add(b0 + beat, 0.4, near(r, 38), v, tuba)
        for beat in (3.0, 3.5):
            brass.add(b0 + beat, 0.3, near(f5, 72), 96, tpt)
            brass.add(b0 + beat, 0.3, near(r, 69), 90, tpt)
        if bar in (0, 8):
            brass.add(b0, 4, None, 110, crash)

    # The theme on the horns (heat), and the piano's dark figure (tension), bar by bar.
    theme = [
        [(0, 2, 62), (2, 1, 65), (3, 1, 64)], [(0, 3, 62), (3, 1, 57)], [(0, 2, 65), (2, 1, 67), (3, 1, 69)], [(0, 4, 69)],
        [(0, 2, 70), (2, 1, 69), (3, 1, 65)], [(0, 4, 62)], [(0, 2, 67), (2, 1, 69), (3, 1, 70)], [(0, 2, 69), (2, 2, 67)],
        [(0, 2, 69), (2, 1, 72), (3, 1, 69)], [(0, 4, 74)], [(0, 2, 65), (2, 1, 64), (3, 1, 62)], [(0, 4, 69)],
        [(0, 2, 70), (2, 1, 67), (3, 1, 63)], [(0, 4, 67)], [(0, 2, 69), (2, 1, 70), (3, 1, 69)], [(0, 2, 64), (2, 2, 69)],
    ]
    for bar, notes in enumerate(theme):
        for beat, length, p in notes:
            brass.add(bar * BEATS + beat, length - 0.05, p, 104, horn)
            brass.add(bar * BEATS + beat, length - 0.05, p - 12, 92, horn)
    figure = [
        [(0, 1, 62, 84), (1, 3, 57, 66), (0, 4, 38, 60)], [(0, 2, 65, 78), (2, 2, 64, 70)],
        [(0, 1.5, 62, 80), (1.5, 0.5, 61, 62), (2, 2, 62, 72)], [(2, 2, 45, 52)],
        [(0, 1, 62, 84), (1, 3, 58, 66), (0, 4, 34, 60)], [(0, 2, 65, 78), (2, 2, 62, 70)],
        [(0, 1, 67, 84), (1, 3, 62, 66), (0, 4, 31, 60)], [(0, 2, 70, 78), (2, 2, 69, 70)],
        [(0, 1, 62, 84), (1, 3, 57, 66), (0, 4, 38, 60)], [(0, 2, 65, 78), (2, 1, 67, 70), (3, 1, 64, 66)],
        [(0, 1.5, 62, 80), (1.5, 0.5, 61, 62), (2, 2, 62, 72)], [(2, 2, 45, 52)],
        [(0, 1, 63, 84), (1, 3, 58, 66), (0, 4, 39, 60)], [(0, 2, 67, 78), (2, 2, 65, 70)],
        [(0, 1, 64, 84), (1, 3, 61, 66), (0, 4, 33, 60)], [(0, 2, 57, 70), (2, 1, 61, 66), (3, 1, 64, 72)],
    ]
    for bar, notes in enumerate(figure):
        for beat, length, p, v in notes:
            keys.add(bar * BEATS + beat, length, p, v, piano)

    # ---- Stingers ----
    star_up = Stem('star_up', wet=0.35)
    for beat, v in ((0, 127), (0.5, 108)):
        for p in (50, 53, 57):
            star_up.add(beat, 0.45, p, v, tbn)
        star_up.add(beat, 0.45, 38, v, tuba)
        star_up.add(beat, 0.4, 69, v - 6, tpt)
        star_up.add(beat, 0.4, 74, v - 10, tpt)
        star_up.add(beat, 0.5, None, v, kick)
    star_up.add(0, 2, 38, 127, timp)
    star_up.add(0, 4, None, 120, crash)
    evaded = Stem('evaded', wet=0.5)
    for p, v in ((38, 70), (50, 64), (57, 58)):
        evaded.add(0, 7, p, v, cb_sus if p < 45 else cello_sus)
    for p in (66, 69, 74):
        evaded.add(0, 7, p, 58, vln_sus)
    for k, p in enumerate((62, 66, 69, 74)):
        evaded.add(k * 0.5, 6, p, 62 - 4 * k, piano)
    wasted = Stem('wasted', wet=0.5)
    for p in (26, 38, 39, 45):
        wasted.add(0, 8, p, 120, piano)
    wasted.add(0, 8, 38, 96, cb_sus)
    wasted.add(0, 8, None, 80, timp_roll)
    wasted.add(0, 8, None, 70, crash)

    stems = [drone, tremolo, pulse, keys, hats, ostinato, drums, high, snares, brass]
    for s in stems:
        s.target_db = target[s.name]
    render_cue('heat', BPM, BEATS, BARS, stems, {'star_up': star_up, 'evaded': evaded, 'wasted': wasted},
               os.path.join(ROOT, 'assets', 'sounds', 'reverb', 'hall.flac'), preview=a.preview or None)


if __name__ == '__main__':
    main()
