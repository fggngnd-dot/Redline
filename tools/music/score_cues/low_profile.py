#!/usr/bin/env python3
"""Stealth: "Low Profile" (audio A9). An original piece by Claude.

E minor, 92 BPM, 16 bars of 4/4 (42 s), looping. Tip-toe music: plucked
strings stepping carefully, a clock of claves and a woodblock, a few marimba
notes like someone holding their breath. It plays while Teo sneaks
(crouched or hidden) and rises with the highest stealth meter
(game/src/music/MusicDirector.h, MusicInput::detection).
  0 calm (unseen): cello and viola pizzicato, contrabass, claves, woodblock,
    marimba
  1 tension (someone grows suspicious): + violins and cellos in tremolo
  2 action (nearly seen): + log drums, frame drum, cello spiccato
Stingers: in (pizzicato stepping up as the cue takes over), spotted (a cold string stab
and an anvil when a meter fills), star_up, evaded, wasted.

    python3 tools/music/score_cues/low_profile.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR

BPM, BEATS, BARS = 92, 4, 16
CHORDS = ['Em', 'Em', 'Cmaj7', 'Cmaj7', 'Am7', 'Am7', 'B7', 'B7',
          'Em', 'Em', 'G', 'G', 'Am7', 'Cmaj7', 'B7', 'B7']
# The pizzicato step: (beat, chord-tone index, velocity). Root, fifth, third...
STEP = [(0, 0, 84), (0.5, 2, 52), (1.5, 1, 64), (2, 0, 72), (2.75, 2, 50), (3.5, 1, 58)]
# The marimba's held-breath figures: bar -> [(beat, pitch)].
MARIMBA = {1: [(2.5, 79), (3, 78)], 3: [(2.5, 76), (3, 74)], 5: [(2.5, 72), (3, 76)], 7: [(2, 78), (2.5, 75), (3, 71)],
           9: [(2.5, 79), (3, 83)], 11: [(2.5, 79), (3, 78)], 13: [(2.5, 76), (3, 79)], 15: [(2, 78), (2.5, 75), (3, 71)]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    cello_pizz = pitched_folder('cello section, pizzicato', vs('Strings', 'Cello Section', 'pizzT'), octave_shift=12, release=0.3)
    viola_pizz = pitched_folder('viola section, pizzicato', vs('Strings', 'Viola Section', 'pizz'), octave_shift=12, release=0.3)
    cb_pizz = pitched_folder('contrabass, pizzicato', vs('Strings', 'Solo Contrabass', 'Pizz'), octave_shift=12, release=0.4)
    vln_trem = pitched_folder('violin section, tremolo', vs('Strings', 'Violin Section', 'Trem'), octave_shift=12, release=0.8)
    cello_trem = pitched_folder('cello section, tremolo', vs('Strings', 'Cello Section', 'trem'), octave_shift=12, release=0.8)
    spic = pitched_folder('cello section, spiccato', vs('Strings', 'Cello Section', 'spic'), octave_shift=12, release=0.15)
    vln_spic = pitched_folder('violin section, spiccato', vs('Strings', 'Violin Section', 'Spic'), octave_shift=12, release=0.2)
    marimba = pitched_folder('marimba', vs('Percussion', 'Marimba'), r'_([A-G]#?)(\d)_()', octave_shift=12, release=0.8,
                             hold=True, tune=False)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=2.0, dyn=2.0, tune=False)
    claves = hits('claves', vc('Idiophones', 'Struck Idiophones', 'Claves'), 'Claves1_Hit', hold=True)
    block = hits('woodblock', vc('Idiophones', 'Struck Idiophones', 'Woodblock'), 'wood_click_pp', hold=True)
    # The log drums are tuned (A and D# as cut): played as B and E, a pedal under every chord.
    log_lo = hits('log drum, low', vc('Idiophones', 'Struck Idiophones', 'Slit Drum'), 'LogDrumLo', tuned_to=True, hold=True)
    log_hi = hits('log drum, high', vc('Idiophones', 'Struck Idiophones', 'Slit Drum'), 'LogDrumHi', tuned_to=True, keep=(44, 56),
                  hold=True)
    frame = hits('frame drum', vc('Membranophones', 'Struck Membranophones', 'Frame Drum'), 'HDrumL_Hit_', hold=True)
    anvil = hits('anvil', vc('Idiophones', 'Struck Idiophones', 'Anvil'), 'Anvil_Hit2', hold=True)
    gong = hits('gong', vc('Idiophones', 'Struck Idiophones', 'Gong 1'), 'gong_mf', hold=True)
    kick = hits('bass drum', vc('Membranophones', 'Struck Membranophones', 'Bass Drum 1'), 'BDrumNew_hit', hold=True)

    #                                        calm tension action chase heat
    pizz = Stem('pizz', wet=0.3, pan=-0.15, levels=(1.0, 0.95, 0.9, 0.9, 0.9))
    answer = Stem('answer', wet=0.35, pan=0.3, levels=(0.8, 0.75, 0.7, 0.7, 0.7))
    bass = Stem('bass', wet=0.25, levels=(0.9, 0.9, 0.9, 0.9, 0.9))
    clock = Stem('clock', wet=0.25, pan=0.2, levels=(0.75, 0.8, 0.7, 0.7, 0.7))
    breath = Stem('marimba', wet=0.5, pan=0.35, levels=(0.7, 0.6, 0.4, 0.4, 0.4))
    nerves = Stem('tremolo', wet=0.5, pan=-0.1, levels=(0.0, 0.85, 0.85, 0.85, 0.85))
    drums = Stem('drums', wet=0.25, levels=(0.0, 0.0, 0.9, 0.95, 0.95))
    drive = Stem('spiccato', wet=0.2, pan=-0.3, levels=(0.0, 0.0, 0.85, 0.9, 0.9))
    for s, db in ((pizz, -24), (answer, -29), (bass, -27), (clock, -31), (breath, -30), (nerves, -28), (drums, -25),
                  (drive, -27)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        tones = [near(root + iv[0], 45), near(root + iv[min(1, len(iv) - 1)], 50), near(root + iv[2], 52)]
        for beat, k, vel in STEP:
            pizz.add(b0 + beat, 0.4, tones[k], vel, cello_pizz)
        # Violas answer an octave up on the offbeats of two and four.
        v = voicing(ch, 62, 3)
        for beat, k in ((1, 1), (3, 2), (3.25, 0)):
            answer.add(b0 + beat, 0.3, v[k], 58 if beat != 3.25 else 46, viola_pizz)
        bass.add(b0, 1.0, near(root, 40), 86, cb_pizz)
        bass.add(b0 + 2, 0.8, near(root + iv[2], 40), 62, cb_pizz)
        # The clock: claves on every beat, a woodblock in the gaps.
        for beat in range(4):
            clock.add(b0 + beat, 0.2, None, 64 if beat == 0 else 44, claves)
        for beat in (1.75, 3.75):
            clock.add(b0 + beat, 0.2, None, 50, block)
        for beat, p in MARIMBA.get(bar, []):
            breath.add(b0 + beat, 1.0, p, 50, marimba)
        # Tension: violins high on the fifth and the third above it, cellos low.
        nerves.add(b0, 4, near(root + iv[2], 79), 54, vln_trem)
        nerves.add(b0, 4, near(root + iv[1], 84), 46, vln_trem)
        nerves.add(b0, 4, near(root, 43), 56, cello_trem)
        # Action: log drums and a frame drum, cello spiccato eighths.
        for beat, inst, vel in ((0, log_lo, 96), (0.75, log_hi, 60), (1.5, log_lo, 72), (2, log_hi, 66), (2.5, log_lo, 84),
                                (3.25, log_hi, 58), (3.5, log_hi, 70)):
            drums.add(b0 + beat, 0.3, 47 if inst is log_lo else 52, vel, inst)
        for beat in (0, 2.5):
            drums.add(b0 + beat, 0.5, None, 90, frame)
        for k in range(8):
            p = near(root + (0, 0, iv[2], 0, iv[1], 0, iv[2], 0)[k], 45)
            drive.add(b0 + k * 0.5, 0.35, p, (92, 58, 70, 58, 84, 58, 70, 62)[k], spic)

    # ---- Stingers ----
    root, iv = chord('Em')
    pick_up = Stem('in', wet=0.4)
    for k, p in enumerate((47, 52, 55, 59)):  # B E G B, pizzicato, stepping up as the cue takes over
        pick_up.add(k * 0.5, 0.4, p, 56 + 6 * k, cello_pizz if p < 55 else viola_pizz)
    pick_up.add(1.5, 0.2, None, 52, block)
    spotted = Stem('spotted', wet=0.45)
    for p in (76, 77, 83):  # a cold cluster: E, F, B
        spotted.add(0, 0.4, p, 118, vln_spic)
        spotted.add(0.25, 0.4, p, 96, vln_spic)
    spotted.add(0, 3, 40, 110, cb_pizz)
    spotted.add(0, 1.5, None, 110, anvil)
    spotted.add(0, 1.5, 47, 115, log_lo)
    spotted.add(0, 4, near(root, 43), 80, cello_trem)
    star_up = Stem('star_up', wet=0.4)
    for beat, vel in ((0, 124), (0.5, 104)):
        for p in voicing('Em', 64, 3):
            star_up.add(beat, 0.35, p, vel, vln_spic)
        star_up.add(beat, 0.35, 40, vel, spic)
        star_up.add(beat, 0.5, None, vel, kick)
    star_up.add(0, 1.5, None, 120, anvil)
    star_up.add(0, 2, None, 120, frame)
    evaded = Stem('evaded', wet=0.55)
    for k, p in enumerate((52, 59, 64, 67, 71)):
        evaded.add(k * 0.33, 0.6, p, 60 - 3 * k, cello_pizz if p < 60 else viola_pizz)
    evaded.add(1.5, 2.0, 76, 46, marimba)
    evaded.add(0, 6, 40, 52, cb_pizz)
    wasted = Stem('wasted', wet=0.55)
    for p in (28, 40, 41, 47):
        wasted.add(0, 8, p, 116, piano)
    wasted.add(0, 8, None, 80, gong)
    wasted.add(0, 1.5, None, 100, anvil)

    stems = [pizz, answer, bass, clock, breath, nerves, drums, drive]
    render_cue('low_profile', BPM, BEATS, BARS, stems,
               {'in': pick_up, 'spotted': spotted, 'star_up': star_up, 'evaded': evaded, 'wasted': wasted}, IR,
               preview=a.preview, script='score_cues/low_profile.py', preview_levels=(0, 1, 2))


if __name__ == '__main__':
    main()
