#!/usr/bin/env python3
"""Fist fights: "Knuckles" (audio A9). An original piece by Claude.

F# minor, 112 BPM, 16 bars of 4/4 (34 s), looping. Bare-hands music: drums
you can feel in the ribs (frame drum, toms, a big bass drum, a cajon), a
low string riff that won't let go, and when the blows land, metal (an anvil
and a car's brake drum, both recorded) and brass stabs.
The director plays it for a brawl (MusicDirector: Mood::Fight):
  1 tension (squaring up): a low drone, the riff quietly, frame drum
  2 action (the fight): + the full riff, toms, bass drum, cajon
  3 chase (trading blows right now): + anvil and brake drum, brass stabs,
    violins hammering off-beats
Stingers: in (a hit to start), star_up, evaded, wasted.

    python3 tools/music/score_cues/knuckles.py SAMPLES_DIR [--preview FILE.mp3]
"""
import argparse
from cuekit import Stem, render_cue, pitched_folder, hits, voicing, chord, near, libs, IR

BPM, BEATS, BARS = 112, 4, 16
CHORDS = ['F#m', 'F#m', 'D', 'D', 'Bm', 'Bm', 'C#', 'C#',
          'F#m', 'F#m', 'A', 'A', 'D', 'Bm', 'C#7', 'C#7']
# The riff, in sixteenths: (step 0..15, offset from the root, velocity). Root
# pounding, a fifth kicking back, the flat second to bite on the turnaround.
RIFF = [(0, 0, 100), (2, 0, 66), (3, 12, 72), (4, 0, 88), (6, 7, 74), (7, 0, 62), (8, 0, 96), (10, 0, 66), (11, 12, 70),
        (12, 7, 84), (13, 5, 66), (14, 3, 74), (15, 1, 70)]
# Brass stabs (trombones and tuba): beats.
STABS = [0, 1.5, 3.5]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('samples')
    ap.add_argument('--preview', default='')
    a = ap.parse_args()
    vs, vc = libs(a.samples)
    spic = pitched_folder('cello section, spiccato', vs('Strings', 'Cello Section', 'spic'), octave_shift=12, release=0.12)
    vln_spic = pitched_folder('violin section, spiccato', vs('Strings', 'Violin Section', 'Spic'), octave_shift=12, release=0.15)
    cello_trem = pitched_folder('cello section, tremolo', vs('Strings', 'Cello Section', 'trem'), octave_shift=12, release=0.6)
    cb_sus = pitched_folder('contrabass, sustained', vs('Strings', 'Solo Contrabass', 'SusVib'), octave_shift=12, release=0.6)
    tbn = pitched_folder('tenor trombone, staccato', vs('Brass', 'Tenor Trombone', 'stac'), octave_shift=12, release=0.1)
    tuba = pitched_folder('tuba, staccato', vs('Brass', 'Tuba', 'stac'), octave_shift=12, release=0.1)
    horn = pitched_folder('French horn, sustained', vs('Brass', 'F Horn', 'sus'), octave_shift=12, release=0.5)
    piano = pitched_folder('Steinway B grand, pedal down', vc('Chordophones', 'Zithers', 'Grand Piano, Steinway B', 'Sus'),
                           release=2.0, dyn=2.0, tune=False)
    frame = hits('frame drum', vc('Membranophones', 'Struck Membranophones', 'Frame Drum'), 'HDrumL_Hit_', hold=True)
    frame_mute = hits('frame drum, muted', vc('Membranophones', 'Struck Membranophones', 'Frame Drum'), 'HDrumS_HitMuted', hold=True)
    tom_hi = hits('high tom', vc('Membranophones', 'Struck Membranophones', 'Tom 1', 'Stick'), 'TomH_HitS', hold=True)
    tom_lo = hits('low tom', vc('Membranophones', 'Struck Membranophones', 'Tom 2', 'Stick'), 'TomL_HitS', hold=True)
    boom = hits('bass drum, big', vc('Membranophones', 'Struck Membranophones', 'Bass Drum 2'), 'bassdrum_hit_f', hold=True)
    cajon = hits('cajon', vc('Idiophones', 'Struck Idiophones', 'Cajon'), 'Cajon_hit3_f', hold=True)
    cajon_bass = hits('cajon, bass', vc('Idiophones', 'Struck Idiophones', 'Cajon'), 'Cajon_hit1_f', hold=True)
    anvil = hits('anvil', vc('Idiophones', 'Struck Idiophones', 'Anvil'), 'Anvil_Hit1', hold=True)
    brake = hits('brake drum', vc('Idiophones', 'Struck Idiophones', 'Brake Drum'), 'BrakeDrum2_Hammer3', hold=True)
    crash = hits('crash cymbals', vc('Idiophones', 'Struck Idiophones', 'Clash Cymbals 1'), 'cymbal_crash1_ff', hold=True)
    gong = hits('gong', vc('Idiophones', 'Struck Idiophones', 'Gong 1'), 'gong_f', hold=True)

    #                                        calm tension action chase heat
    drone = Stem('drone', wet=0.4, levels=(0.0, 0.85, 0.6, 0.5, 0.5))
    riff = Stem('riff', wet=0.18, pan=-0.2, levels=(0.0, 0.65, 0.95, 1.0, 1.0))
    skins = Stem('frame', wet=0.25, pan=0.15, levels=(0.0, 0.75, 0.8, 0.85, 0.85))
    drums = Stem('drums', wet=0.22, levels=(0.0, 0.0, 0.9, 1.0, 1.0))
    metal = Stem('metal', wet=0.3, pan=0.25, levels=(0.0, 0.0, 0.0, 0.9, 1.0))
    brass = Stem('brass', wet=0.3, pan=-0.05, levels=(0.0, 0.0, 0.35, 0.95, 1.0))
    high = Stem('violins', wet=0.25, pan=0.35, levels=(0.0, 0.0, 0.0, 0.85, 1.0))
    for s, db in ((drone, -27), (riff, -23), (skins, -26), (drums, -23), (metal, -29), (brass, -25), (high, -28)):
        s.target_db = db

    for bar, ch in enumerate(CHORDS):
        b0 = bar * BEATS
        root, iv = chord(ch)
        low = near(root, 40)
        drone.add(b0, 4, low, 66, cb_sus)
        drone.add(b0, 4, low + 12, 58, cello_trem)
        # The riff on the cellos: the flat second and minor third bite only on the
        # turnaround bars (the dominant), elsewhere it stays on root and fifth.
        turn = ch.startswith('C#')
        for step, off, vel in RIFF:
            if not turn and step >= 13:
                off = (0, 7, 12)[step - 13]
            elif turn and off in (3, 1):
                off = (4, 1)[off == 1]  # over C#: the major third and the flat ninth
            riff.add(b0 + step * 0.25, 0.22, low + off, vel, spic)
        # Frame drum: the heartbeat, open on one and three, muted in between.
        for beat, inst, vel in ((0, frame, 104), (0.75, frame_mute, 62), (1.5, frame_mute, 70), (2, frame, 96),
                                (2.75, frame_mute, 64), (3.5, frame_mute, 76)):
            skins.add(b0 + beat, 0.3, None, vel, inst)
        # Drums: big bass drum on one and the and-of-two, cajon backbeat, toms answering.
        drums.add(b0, 1.0, None, 118, boom)
        drums.add(b0 + 2.5, 1.0, None, 96, boom)
        for beat in (1, 3):
            drums.add(b0 + beat, 0.3, None, 104, cajon)
        for beat in (0.5, 2.0, 3.5):
            drums.add(b0 + beat, 0.3, None, 72, cajon_bass)
        if bar % 4 == 3:
            for k in range(8):
                drums.add(b0 + 2 + k * 0.25, 0.25, None, 74 + k * 6, tom_hi if k % 2 == 0 else tom_lo)
        else:
            drums.add(b0 + 1.75, 0.25, None, 78, tom_lo)
            drums.add(b0 + 3.75, 0.25, None, 82, tom_hi)
        # Metal on the backbeat: anvil on two, brake drum on four.
        metal.add(b0 + 1, 0.5, None, 100, anvil)
        metal.add(b0 + 3, 0.5, None, 96, brake)
        metal.add(b0 + 3.75, 0.25, None, 64, brake)
        # Brass stabs on the chord: trombones on the triad, tuba on the root.
        tri = voicing(ch.rstrip('7'), 50, 3)
        for beat in STABS:
            vel = 118 if beat == 0 else 100
            for p in tri:
                brass.add(b0 + beat, 0.3, p, vel, tbn)
            brass.add(b0 + beat, 0.3, near(root, 34), vel, tuba)
        # Violins hammering the off-beats high on the fifth and the octave.
        for k in range(4):
            for p in (near(root + iv[2], 76), near(root, 81)):
                high.add(b0 + k + 0.5, 0.2, p, 96 if k % 2 else 84, vln_spic)

    # ---- Stingers ----
    root, iv = chord('F#m')
    hit = Stem('in', wet=0.35)
    hit.add(0, 1.5, None, 124, boom)
    hit.add(0, 0.8, None, 116, anvil)
    for p in voicing('F#m', 50, 3):
        hit.add(0, 0.35, p, 120, tbn)
    hit.add(0, 0.35, 30, 120, tuba)
    hit.add(0, 0.3, 42, 120, spic)
    star_up = Stem('star_up', wet=0.4)
    for beat, vel in ((0, 127), (0.5, 110)):
        for p in voicing('D', 50, 3):
            star_up.add(beat, 0.4, p, vel, tbn)
        star_up.add(beat, 0.4, 38, vel, tuba)
        star_up.add(beat, 0.5, None, vel, boom)
    star_up.add(0, 1, None, 118, brake)
    star_up.add(0, 4, None, 120, crash)
    evaded = Stem('evaded', wet=0.55)
    evaded.add(0, 6, 42, 70, cb_sus)
    for p in (54, 61, 66, 69):
        evaded.add(0, 6, p, 54, horn if p < 60 else cello_trem)
    for k, p in enumerate((57, 61, 66)):
        evaded.add(k * 0.5, 5, p, 58 - 4 * k, piano)
    wasted = Stem('wasted', wet=0.55)
    for p in (30, 42, 43, 49):
        wasted.add(0, 8, p, 118, piano)
    wasted.add(0, 8, 30, 96, cb_sus)
    wasted.add(0, 8, None, 90, gong)
    wasted.add(0, 1, None, 110, boom)

    stems = [drone, riff, skins, drums, metal, brass, high]
    render_cue('knuckles', BPM, BEATS, BARS, stems, {'in': hit, 'star_up': star_up, 'evaded': evaded, 'wasted': wasted}, IR,
               preview=a.preview, script='score_cues/knuckles.py', preview_levels=(1, 2, 3))


if __name__ == '__main__':
    main()
