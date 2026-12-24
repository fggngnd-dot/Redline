#!/usr/bin/env python3
"""Writes SFZ programs for the CC0 Versilian libraries (VSCO 2 CE, VCSL), whose
instruments come as folders of WAVs named by note and dynamic (radio R2).

The Karoryfer libraries ship their own .sfz; these two don't, so this scans
each folder once and writes tools/music/programs/<name>.sfz: key ranges split
between recorded notes, velocity layers, round robins. Each folder's octave
naming is checked by measuring the pitch of its recordings (VSCO names some
instruments an octave low), so every note plays at its true pitch.

The programs' sample paths are relative to the sample folder (fetch_band.py),
so they open in any SFZ player (sforzando, LMMS's SF2/SFZ players...) given
that folder, and redline_band.py plays them as `program = "@name"`.

    python tools/music/programs.py            # (re)writes every program
"""
import os, re, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sfz  # noqa: E402

OUT = os.path.join(HERE, 'programs')
NOTE = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
DYN = {'ppp': 0, 'pp': 1, 'p': 2, 'mp': 3, 'mf': 4, 'f': 5, 'ff': 6, 'fff': 7,
       'soft': 1, 'quiet': 1, 'normal': 4, 'med': 4, 'loud': 6, 'hard': 6}

# name: (folder under the sample root, options)
PITCHED = {
    'vsco_violin_solo': ('VSCO-2-CE/Strings/Solo Violin/Arco Vib', dict(release=0.35, sustain=True)),
    'vsco_violin_solo_pizz': ('VSCO-2-CE/Strings/Solo Violin/Pizz', dict(release=0.2)),
    'vsco_violins': ('VSCO-2-CE/Strings/Violin Section/susVib', dict(release=0.5, sustain=True)),
    'vsco_violins_spic': ('VSCO-2-CE/Strings/Violin Section/Spic', dict(release=0.15)),
    'vsco_violins_pizz': ('VSCO-2-CE/Strings/Violin Section/Pizz', dict(release=0.2)),
    'vsco_violas': ('VSCO-2-CE/Strings/Viola Section/susvib', dict(release=0.5, sustain=True)),
    'vsco_cellos': ('VSCO-2-CE/Strings/Cello Section/susvib', dict(release=0.5, sustain=True)),
    'vsco_cellos_pizz': ('VSCO-2-CE/Strings/Cello Section/pizzT', dict(release=0.25)),
    'vsco_contrabass': ('VSCO-2-CE/Strings/Solo Contrabass/SusVib', dict(release=0.4, sustain=True)),
    'vsco_contrabass_pizz': ('VSCO-2-CE/Strings/Solo Contrabass/Pizz', dict(release=0.3, shift=12)),  # low notes fool the pitch check
    'vsco_harp': ('VSCO-2-CE/Strings/Harp', dict(release=1.5)),
    'vsco_clarinet': ('VSCO-2-CE/Woodwinds/Clarinet/susLong', dict(release=0.2, sustain=True)),
    'vsco_clarinet_stac': ('VSCO-2-CE/Woodwinds/Clarinet/stac', dict(release=0.12)),
    'vsco_flute': ('VSCO-2-CE/Woodwinds/Flute/susvib', dict(release=0.25, sustain=True)),
    'vsco_flute_stac': ('VSCO-2-CE/Woodwinds/Flute/stac', dict(release=0.12)),
    'vsco_oboe': ('VSCO-2-CE/Woodwinds/Oboe', dict(release=0.25, sustain=True, sub='sus')),
    'vsco_bassoon': ('VSCO-2-CE/Woodwinds/Bassoon', dict(release=0.25, sustain=True, sub='sus')),
    'vsco_trumpet': ('VSCO-2-CE/Brass/Trumpet/sus', dict(release=0.2, sustain=True)),
    'vsco_trumpet_stac': ('VSCO-2-CE/Brass/Trumpet/stac', dict(release=0.12)),
    'vsco_trumpet_mute': ('VSCO-2-CE/Brass/Trumpet/harmonM-sus', dict(release=0.2, sustain=True)),
    'vsco_trombone': ('VSCO-2-CE/Brass/Tenor Trombone/sus', dict(release=0.25, sustain=True)),
    'vsco_trombone_stac': ('VSCO-2-CE/Brass/Tenor Trombone/stac', dict(release=0.15)),
    'vsco_tuba': ('VSCO-2-CE/Brass/Tuba/sus', dict(release=0.25, sustain=True)),
    'vsco_tuba_stac': ('VSCO-2-CE/Brass/Tuba/stac', dict(release=0.15)),
    'vsco_horn': ('VSCO-2-CE/Brass/F Horn', dict(release=0.35, sustain=True, sub='sus')),
    'vsco_marimba': ('VSCO-2-CE/Percussion/Marimba', dict(release=0.6)),
    'vsco_glock': ('VSCO-2-CE/Percussion/Glock', dict(release=1.0)),
    'vcsl_vibes': ('VCSL/Idiophones/Struck Idiophones/Vibraphone/Soft Mallets', dict(release=1.2)),
    'vcsl_vibes_hard': ('VCSL/Idiophones/Struck Idiophones/Vibraphone/Hard Mallets', dict(release=1.2)),
    'vcsl_fm_piano': ('VCSL/Electrophones/TX81Z/FM Piano', dict(release=0.5)),
    'vcsl_harmonica': ('VCSL/Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/Sustains', dict(release=0.12, sustain=True, layers_by_folder={'Soft': 1, 'Normal': 4})),
    'vcsl_tenor_sax': ('VCSL/Aerophones/Reed Aerophones/Tenor Saxophone/Vibrato', dict(release=0.2, sustain=True)),
    'vcsl_upright_piano': ('VCSL/Chordophones/Zithers/Upright Piano, Yamaha', dict(release=0.4)),
    'vcsl_harpsichord': ('VCSL/Chordophones/Zithers/Harpsichord, Flemish', dict(release=0.3)),
    'vcsl_concert_harp': ('VCSL/Chordophones/Composite Chordophones/Concert Harp', dict(release=1.5)),
}

# Hand percussion: (folder, [(file name start, key)]). Keys near General MIDI.
PERC = {
    'vcsl_latin': [
        ('VCSL/Membranophones/Struck Membranophones/Conga', [('Quinto_HitN', 61), ('Quinto_HitFM', 60), ('Conga_HitN', 63),
                                                           ('Conga_HitFM', 62), ('Tumba_HitN', 64), ('Tumba_HitFM', 65)]),
        ('VCSL/Membranophones/Struck Membranophones/Bongos', [('BongoH_Hit1', 66), ('BongoH_HitMuted', 67), ('BongoL_Hit1', 68),
                                                            ('BongoL_HitMuted', 69)]),
        ('VCSL/Idiophones/Struck Idiophones/Claves', [('Claves1_Hit', 75)]),
        ('VCSL/Idiophones/Struck Idiophones/Guiro', [('Guiro_Hit', 73), ('Guiro_Med', 74)]),
        ('VCSL/Idiophones/Struck Idiophones/Cowbells', [('Cowbell1_Hit', 56), ('Cowbell1_Muted', 57), ('Cowbell2_Normal', 58)]),
        ('VCSL/Idiophones/Struck Idiophones/Shaker, Small', [('Mid_ShakerHighFaster_Down', 70), ('Mid_ShakerHighFaster_Up', 71),
                                                           ('Mid_Shaker_Slap', 72)]),
        ('VCSL/Idiophones/Struck Idiophones/Claps', [('Clap_', 39), ('SoloClap', 40)]),
        ('VCSL/Idiophones/Struck Idiophones/Tambourine 1', [('Tamb1_Hit', 54), ('Tamb1_Shake', 53)]),
        ('VCSL/Idiophones/Struck Idiophones/Woodblock', [('wood_click', 76)]),
        ('VCSL/Idiophones/Struck Idiophones/Triangles', [('Triangle1_Hit_', 81), ('Triangle1_HitM', 80)]),
    ],
}


def parse_note(fname):
    m = re.search(r'(?:^|[_\s-])([A-G])(#|b|s)?(-?\d)(?=[_\s.\-]|$)', fname)
    if not m:
        return None
    acc = {'#': 1, 's': 1, 'b': -1}.get(m.group(2), 0)
    return 12 * (int(m.group(3)) + 1) + NOTE[m.group(1)] + acc


def parse_layer(fname, rel):
    m = re.search(r'_v[l]?(\d+)', fname, re.I)
    if m:
        return int(m.group(1))
    for part in re.split(r'[_\s/\\.-]', rel.lower()):
        if part in DYN:
            return DYN[part]
    return 1


def parse_rr(fname):
    m = re.search(r'_rr(\d+)', fname, re.I)
    if m:
        return int(m.group(1))
    m = re.search(r'_(\d)\.wav$', fname, re.I)
    return int(m.group(1)) if m else 1


def yin(m, sr, fmin=30.0, fmax=2500.0, threshold=0.15):
    """The fundamental (Hz) of a pitched recording by the YIN method."""
    w = 2048
    tmax, tmin = int(sr / fmin), int(sr / fmax)
    x = m[:w + tmax]
    if len(x) < w + tmax:
        return None
    d = np.array([np.sum((x[:w] - x[t:t + w]) ** 2) for t in range(tmax)])
    cm = np.ones(tmax)
    cm[1:] = d[1:] * np.arange(1, tmax) / np.maximum(np.cumsum(d[1:]), 1e-12)
    for t in range(max(2, tmin), tmax - 1):
        if cm[t] < threshold and cm[t] <= cm[t + 1]:
            # parabolic refinement
            a, b, c = cm[t - 1], cm[t], cm[t + 1]
            off = 0.5 * (a - c) / max(a - 2 * b + c, 1e-12)
            return sr / (t + off)
    return None


def measured_shift(samples, root):
    """How far the folder's note names are from the true pitch (a multiple of 12):
    many libraries name middle C 'C3', others 'C4'."""
    votes = []
    for note, _, _, rel in sorted(samples, key=lambda s: abs(s[0] - 64))[:9]:
        try:
            x, sr, _ = sfz.load_sample(os.path.join(root, rel))
        except Exception:
            continue
        m = x.mean(1).astype(np.float64)
        if not np.any(m):
            continue
        a = int(np.argmax(np.abs(m) > np.abs(m).max() * 0.3))
        f = yin(m[a + int(0.06 * sr):], sr)
        if not f:
            continue
        diff = 69 + 12 * np.log2(f / 440.0) - note
        k = int(round(diff / 12.0)) * 12
        if abs(diff - k) < 1.0:
            votes.append(k)
    if not votes:
        return 0
    vals, counts = np.unique(votes, return_counts=True)
    return int(vals[np.argmax(counts)])


def scan(root, folder, opts):
    base = os.path.join(root, folder)
    found = []
    sub = opts.get('sub')
    for d, _, files in os.walk(base):
        reld = os.path.relpath(d, base)
        if sub and not any(p.lower().startswith(sub) for p in reld.split(os.sep)):
            continue
        for f in files:
            if not f.lower().endswith('.wav') or 'rel_' in f.lower() or 'legacy' in d.lower():
                continue
            n = parse_note(f)
            if n is None:
                continue
            rel = os.path.relpath(os.path.join(d, f), root).replace('\\', '/')
            layer = parse_layer(f, rel)
            lf = opts.get('layers_by_folder')
            if lf:
                top = reld.split(os.sep)[0]
                if top not in lf:
                    continue
                layer = lf[top]
            found.append((n, layer, parse_rr(f), rel))
    return found


def write_pitched(name, folder, opts, root):
    found = scan(root, folder, opts)
    if not found:
        print(f'  ! {name}: nothing in {folder}')
        return None
    shift = opts['shift'] if 'shift' in opts else measured_shift(found, root)
    found = [(n + shift, l, r, p) for n, l, r, p in found]
    notes = sorted({n for n, _, _, _ in found})
    layers = sorted({l for _, l, _, _ in found})
    lines = [f'// {name}: generated by tools/music/programs.py from {folder}', f'// note names in the files shifted {shift:+d} (measured pitch)',
             '<control>', 'default_path=', '<global>',
             f'ampeg_release={opts.get("release", 0.3)}', 'ampeg_attack=0.002']
    if not opts.get('sustain'):
        lines.append('loop_mode=one_shot')
    for i, n in enumerate(notes):
        lo = 0 if i == 0 else (notes[i - 1] + n) // 2 + 1
        hi = 127 if i == len(notes) - 1 else (n + notes[i + 1]) // 2
        # never stretch a sample more than 7 semitones from where it was played
        lo, hi = max(lo, n - 7), min(hi, n + 7)
        here = [s for s in found if s[0] == n]
        lay = sorted({s[1] for s in here})
        for j, l in enumerate(lay):
            # velocity split between this note's layers, spaced like the whole set
            vlo = 1 if j == 0 else int(round(127 * j / len(lay))) + 1
            vhi = 127 if j == len(lay) - 1 else int(round(127 * (j + 1) / len(lay)))
            rrs = sorted([s for s in here if s[1] == l], key=lambda s: (s[2], s[3]))
            lines.append(f'<group> lokey={lo} hikey={hi} pitch_keycenter={n} lovel={vlo} hivel={vhi}' +
                         (f' seq_length={len(rrs)}' if len(rrs) > 1 else ''))
            for k, s in enumerate(rrs):
                lines.append(f'<region> sample={s[3]}' + (f' seq_position={k + 1}' if len(rrs) > 1 else ''))
    path = os.path.join(OUT, name + '.sfz')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'  {name}: {len(notes)} notes ({notes[0]}..{notes[-1]}), {len(layers)} layers, shift {shift:+d}')
    return path


def write_perc(name, groups, root):
    lines = [f'// {name}: generated by tools/music/programs.py (hand percussion, VCSL)', '<control>', 'default_path=',
             '<global>', 'loop_mode=one_shot', 'ampeg_release=0.1']
    for folder, maps in groups:
        base = os.path.join(root, folder)
        if not os.path.isdir(base):
            print(f'  ! {name}: no {folder}')
            continue
        files = sorted(f for f in os.listdir(base) if f.lower().endswith('.wav'))
        for start, key in maps:
            hits = [f for f in files if f.startswith(start)]
            if not hits:
                print(f'  ! {name}: no {start} in {folder}')
                continue
            layers = sorted({parse_layer(f, f) for f in hits})
            for j, l in enumerate(layers):
                vlo = 1 if j == 0 else int(round(127 * j / len(layers))) + 1
                vhi = 127 if j == len(layers) - 1 else int(round(127 * (j + 1) / len(layers)))
                rrs = [f for f in hits if parse_layer(f, f) == l]
                lines.append(f'<group> key={key} lovel={vlo} hivel={vhi}' + (f' seq_length={len(rrs)}' if len(rrs) > 1 else ''))
                for k, f in enumerate(rrs):
                    rel = os.path.relpath(os.path.join(base, f), root).replace('\\', '/')
                    lines.append(f'<region> sample={rel}' + (f' seq_position={k + 1}' if len(rrs) > 1 else ''))
    path = os.path.join(OUT, name + '.sfz')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'  {name}: {sum(1 for l in lines if l.startswith("<region>"))} hits')
    return path




# ---------------------------------------------------------------- Freesound (fetch_band.py)

# Real analog synths, multisampled by Modular Samples: every file names its MIDI
# note and velocity ('... (Patch-NN-VV.aif)').
SYNTHS = {
    'juno6_pulse_bass': dict(release=0.15), 'juno6_saw_bass': dict(release=0.15),
    'juno6_open_pad': dict(release=1.2, sustain=True), 'juno6_rich_pluck': dict(release=0.4),
    'jupiter4_mellow_organ': dict(release=0.1, sustain=True), 'jupiter4_pwm_strings': dict(release=0.9, sustain=True),
    'jupiter4_roger_piano': dict(release=0.5), 'jupiter4_lead': dict(release=0.2, sustain=True),
    'jupiter4_wibble_bass': dict(release=0.15), 'jupiter4_baby_brass': dict(release=0.3, sustain=True),
    'jx3p_snap_bass': dict(release=0.12), 'jx3p_brassy': dict(release=0.3, sustain=True),
    'jx3p_dco_piano': dict(release=0.5), 'jx3p_strings': dict(release=0.9, sustain=True),
    'jx8p_dark_pad': dict(release=1.5, sustain=True), 'jx8p_slow_bass': dict(release=0.3),
    'sh2_two_finger_bass': dict(release=0.12), 'sh2_simple_tone': dict(release=0.2, sustain=True),
    'minitaur_saw': dict(release=0.12), 'minitaur_detune': dict(release=0.12),
    'monopoly_synth_bass': dict(release=0.12), 'monopoly_sweet_lead': dict(release=0.25, sustain=True),
    'monopoly_strings': dict(release=0.9, sustain=True), 'polaris_gentlekeys': dict(release=0.6),
}

# Real drum machines (named hits), by key: (folder, file name contains, key)
KITS = {
    'rd6_kit': [('rd6_otoener', 'BD_RD-6', 36), ('rd6_laffik', 'rd-6_kick', 35), ('rd6_otoener', 'SD_RD-6', 38),
                ('rd6_laffik', 'rd-6_snare', 40), ('rd6_otoener', 'CLAP_RD-6', 39), ('rd6_laffik', 'br110_clap', 39),
                ('rd6_otoener', 'CHH_RD-6', 42), ('rd6_laffik', 'c_hihat', 44), ('rd6_otoener', 'OHH_RD-6', 46),
                ('rd6_laffik', 'o_hihat', 46), ('rd6_otoener', 'LT_RD-6', 43), ('rd6_laffik', 'l_tom', 41),
                ('rd6_otoener', 'HT_RD-6', 47), ('rd6_laffik', 'h_tom', 48), ('rd6_otoener', 'CYMBAL_RD-6', 49),
                ('rd6_laffik', 'rd-6_cymbal', 51)],
    'minipops_kit': [('minipops45', '_kick.wav', 36), ('minipops45', 'kick_brillant', 35), ('minipops45', '_snare2', 38),
                     ('minipops45', '_snare3', 40), ('minipops45', 'little_snare', 37), ('minipops45', '_closed_hihat.wav', 42),
                     ('minipops45', '_open_hihat.wav', 46), ('minipops45', '_open_hihat2', 46), ('minipops45', '_fx3.wav', 39),
                     ('minipops45', '_fx1.wav', 75), ('minipops45', '_fx4.wav', 76)],
}


def octave_below(found, root):
    """Many synth bass and pad patches sound an octave under the key that was played (a 16' sub
    oscillator, or the patch tuned down). Votes over mid-range samples: -12 when most of them carry
    more energy at half the named pitch than at the named pitch, else 0."""
    votes = []
    for n, _, _, rel in sorted(found, key=lambda s: abs(s[0] - 55))[:9]:
        try:
            x, sr, _ = sfz.load_sample(os.path.join(root, rel))
        except Exception:
            continue
        y = x.mean(1).astype(np.float64)
        if not np.any(y):
            continue
        a = int(np.argmax(np.abs(y) > np.abs(y).max() * 0.3))
        seg = y[a:a + sr // 2]
        seg = seg * np.hanning(len(seg))
        spec = np.abs(np.fft.rfft(seg, 1 << 16))
        freqs = np.fft.rfftfreq(1 << 16, 1 / sr)
        f0 = 440 * 2 ** ((n - 69) / 12)

        def energy(f):
            i = int(np.searchsorted(freqs, f))
            return spec[max(0, i - 10):i + 10].max()
        votes.append(energy(f0 / 2) > energy(f0))
    return -12 if votes and sum(votes) > len(votes) / 2 else 0


def cents_off(path, note, fmin=25.0, fmax=2500.0, until=0.6):
    """How far (cents) a recorded note sits from `note`: the median YIN pitch over the first
    `until` seconds after the attack, folded into one octave so a sub-octave reading can't count."""
    try:
        x, sr, _ = sfz.load_sample(path)
    except Exception:
        return 0.0
    m = x.mean(1).astype(np.float64)
    if not np.any(m):
        return 0.0
    a = int(np.argmax(np.abs(m) > np.abs(m).max() * 0.3)) + int(0.03 * sr)
    want = 440 * 2 ** ((note - 69) / 12)
    found = []
    for k in range(5):
        at = a + int(k * (until - 0.03) / 5 * sr)
        f = yin(m[at:], sr, fmin=max(fmin, want / 2.5), fmax=min(fmax, want * 2.5))
        if f:
            c = 1200 * np.log2(f / want)
            found.append((c + 600) % 1200 - 600)
    return float(np.median(found)) if len(found) >= 3 else 0.0


def write_synth(name, opts, root):
    folder = os.path.join(root, 'freesound', name)
    if not os.path.isdir(folder):
        print(f'  ! {name}: no {folder} (run fetch_band.py with FREESOUND_API_KEY)')
        return None
    found = []
    for f in sorted(os.listdir(folder)):
        if not f.endswith('.ogg'):
            continue
        rel = os.path.relpath(os.path.join(folder, f), root).replace('\\', '/')
        m = re.search(r'-(\d{1,3})-(\d{1,3})(?:-[A-Z0-9]{4})?\.(?:aif|wav)', f)
        if m:
            found.append((int(m.group(1)), int(m.group(2)), 1, rel))
            continue
        # Other packs name only the note, as "_-_E5_..." with middle C = C4 = 60 (checked against the
        # packs that carry both: "D6_86", "D#3_51", "E#4_65").
        m = re.search(r'_-_([A-G])([#b]?)(-?\d)_', f)
        if m:
            n = 'C D EF G A B'.index(m.group(1)) + {'#': 1, 'b': -1}.get(m.group(2), 0) + 12 * (int(m.group(3)) + 1)
            found.append((n, 127, 1, rel))
    if not found:
        print(f'  ! {name}: no notes')
        return None
    shift = opts.get('shift')
    if shift is None:
        shift = octave_below(found, root)
    if shift:
        found = [(n + shift, v, c, r) for n, v, c, r in found]
    notes = sorted({n for n, _, _, _ in found})
    lines = [f'// {name}: generated by tools/music/programs.py from Freesound (CC0, Modular Samples, real hardware)'
             + (f'; patch sounds {shift:+d} semitones from the note it was played on' if shift else ''),
             '<control>', 'default_path=', '<global>', f'ampeg_release={opts.get("release", 0.2)}', 'ampeg_attack=0.003']
    if not opts.get('sustain'):
        lines.append('loop_mode=one_shot')
    for i, n in enumerate(notes):
        lo = 0 if i == 0 else (notes[i - 1] + n) // 2 + 1
        hi = 127 if i == len(notes) - 1 else (n + notes[i + 1]) // 2
        lo, hi = max(lo, n - 12), min(hi, n + 12)
        vels = sorted({s[1] for s in found if s[0] == n})
        for j, v in enumerate(vels):
            vlo = 1 if j == 0 else (vels[j - 1] + 1)
            vhi = 127 if j == len(vels) - 1 else v
            takes = [s for s in found if s[0] == n and s[1] == v]  # several takes of one note: round robin
            for k, s in enumerate(takes):
                rr = f' seq_length={len(takes)} seq_position={k + 1}' if len(takes) > 1 else ''
                c = cents_off(os.path.join(root, s[3]), n)
                tune = f' tune={-round(c)}' if 15 <= abs(c) <= 150 else ''  # recorded a little off: play it in tune
                lines.append(f'<region> lokey={lo} hikey={hi} pitch_keycenter={n} lovel={vlo} hivel={vhi}{rr}{tune} sample={s[3]}')
    with open(os.path.join(OUT, name + '.sfz'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'  {name}: {len(notes)} notes ({notes[0]}..{notes[-1]})')


def write_kit(name, hits, root):
    lines = [f'// {name}: generated by tools/music/programs.py (real drum machine, Freesound CC0)', '<control>',
             'default_path=', '<global>', 'loop_mode=one_shot', 'ampeg_release=0.05', 'amp_veltrack=70']
    by_key = {}
    for folder, part, key in hits:
        d = os.path.join(root, 'freesound', folder)
        if not os.path.isdir(d):
            continue
        for f in sorted(os.listdir(d)):
            if part.lower() in f.lower() and f.endswith('.ogg'):
                by_key.setdefault(key, []).append(os.path.relpath(os.path.join(d, f), root).replace('\\', '/'))
                break
    for key, files in sorted(by_key.items()):
        lines.append(f'<group> key={key}' + (f' seq_length={len(files)}' if len(files) > 1 else '') +
                     (' group=1 off_by=2' if key == 46 else ' group=2' if key in (42, 44) else ''))
        for k, f in enumerate(files):
            lines.append(f'<region> sample={f}' + (f' seq_position={k + 1}' if len(files) > 1 else ''))
    with open(os.path.join(OUT, name + '.sfz'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    print(f'  {name}: keys {sorted(by_key)}')


def write_808(root):
    """The Roland TR-808 boom (Snapper4298's own 808): its measured pitch, played
    as a sub bass across two octaves either way (how 808 basses are played)."""
    d = os.path.join(root, 'freesound', 'roland808_boom')
    files = sorted(f for f in os.listdir(d) if f.endswith('.ogg')) if os.path.isdir(d) else []
    if not files:
        print('  ! roland808: not fetched')
        return
    rel = os.path.relpath(os.path.join(d, files[0]), root).replace('\\', '/')
    x, sr, _ = sfz.load_sample(os.path.join(d, files[0]))
    m = x.mean(1).astype(np.float64)
    a = int(np.argmax(np.abs(m) > np.abs(m).max() * 0.3))
    f0 = yin(m[a + int(0.08 * sr):], sr, fmin=25.0, fmax=200.0) or 49.0
    key = int(round(69 + 12 * np.log2(f0 / 440.0)))
    c = cents_off(os.path.join(d, files[0]), key, fmin=25.0, fmax=200.0)
    with open(os.path.join(OUT, 'roland808.sfz'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(f'// roland808: a real Roland TR-808 boom (Freesound CC0), measured at {f0:.1f} Hz\n'
                f'<control>\ndefault_path=\n<global>\nloop_mode=no_loop\nampeg_release=0.08\n'
                f'<region> lokey=0 hikey=127 pitch_keycenter={key} tune={-round(c)} sample={rel}\n')
    print(f'  roland808: {f0:.1f} Hz -> key {key}, {c:+.0f} cents')


def main_freesound(root):
    for name, opts in SYNTHS.items():
        write_synth(name, opts, root)
    for name, hits in KITS.items():
        write_kit(name, hits, root)
    write_808(root)


def main():
    import redline_band
    root = redline_band.sample_root()
    os.makedirs(OUT, exist_ok=True)
    only = set(sys.argv[1:])
    for name, (folder, opts) in PITCHED.items():
        if not only or name in only:
            write_pitched(name, folder, opts, root)
    for name, groups in PERC.items():
        if not only or name in only:
            write_perc(name, groups, root)
    if not only or 'freesound' in only:
        main_freesound(root)


if __name__ == '__main__':
    main()
