"""Builds the radio's DJ links, station IDs, ads, talk shows and news spots from REAL recorded takes.

    python tools/music/radio_voices.py sheet            # recording sheets: tools/music/recording/<script>.md
    python tools/music/radio_voices.py build            # every script that has takes
    python tools/music/radio_voices.py build blueline   # one station (or 'ads')
    python tools/music/radio_voices.py status           # how many lines are recorded, per script

No voice is generated. Every word on the radio is a person reading the scripts in tools/music/scripts
(project rule: assets are ethically sourced, no AI generation). Until a spot's lines are all recorded,
the spot is left out and the station simply plays music. The police dispatcher stays the only voice on
the police radio.

Takes: one file per spoken line, named by the line ID that the recording sheet prints:

    tools/music/takes/<script>/<LINE_ID>.wav    (or .flac; any rate, mono or stereo; best take only)
    tools/music/takes/<script>/performers.txt   "M = Jane Doe" per speaker code ("" = the main voice)

The raw takes stay out of git (.gitignore); the built MP3s and performers.txt are committed, so a fresh
clone needs neither. Record as in the Redline voice how-to: 48 kHz mono, no noise suppression, peaks
-12..-6 dB. This tool trims the silence, then puts every take through the same chain: a broadcast mic
chain, the phone-line filter for callers, the station sting (a chord on a real recorded instrument)
under IDs, and a stretch of one of our own songs under ads.

    pip install numpy scipy soundfile pyloudnorm   (and ffmpeg)

Script format (tools/music/scripts/<station>.txt; ads.txt for the shared ad breaks):

    cast = Deacon Ray Mudwater, man in his sixties, low, slow   # the main voice, for the sheet
    cast.B = MC Overdue, man, laid back   # a second voice: lines that start "B:"
    phone.C1 = 1                          # speaker C1 is a caller on the phone line
    sting = @vsco_horn 53 60 65 69        # a real-instrument chord under each station ID (program, MIDI notes)
    lang = es                             # the language the lines are read in (for the sheet)

    == id                      # one spot per block: id, link <tag>, ad <name>, show <name>, news <tag>
    Blue Line Blues, eighty-eight point five.
    == link time:morning       # tags: general, time:morning|day|evening|night, weather:rain|snow|storm|fog|clear,
    Morning, Shy Town.         #       intro:<song id> (said over that song's intro only)
    == ad sleep_o_rama | bed=polkadots/kielbasa_waltz
    M1: Is your mattress older than your car?

A blank line inside a block is a short pause; "(...)" is a longer one. Line IDs count blocks of the same
kind and tag in order, so add new blocks at the end of their group to keep earlier recordings matched.
"""
import glob, os, re, subprocess, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
STATIONS = os.path.join(REPO, 'assets', 'sounds', 'stations')
SCRIPTS = os.path.join(HERE, 'scripts')
TAKES = os.environ.get('REDLINE_TAKES', os.path.join(HERE, 'takes'))
SHEETS = os.path.join(HERE, 'recording')
SR = 48000

sys.path.insert(0, HERE)


def _band():
    import redline_band as band
    return band


def parse(path):
    head, blocks, cur = {}, [], None
    for raw in open(path, encoding='utf-8'):
        line = raw.rstrip('\n')
        if line.startswith('=='):
            fields = [f.strip() for f in line[2:].split('|')]
            kind, _, tag = fields[0].partition(' ')
            opts = dict(f.split('=', 1) for f in fields[1:] if '=' in f)
            cur = dict(kind=kind.strip(), tag=tag.strip(), opts=opts, lines=[])
            blocks.append(cur)
        elif cur is None:
            m = re.match(r'\s*([\w.]+)\s*=\s*(.*?)\s*(#.*)?$', line)
            if m:
                head[m.group(1)] = m.group(2)
        elif line.strip().startswith('#'):
            continue
        else:
            cur['lines'].append(line.strip())
    return head, blocks


def slug(s):
    return re.sub(r'[^a-z0-9]+', '_', s.lower()).strip('_')


def spots(name):
    """Every spot of a script: (spot id, block, [(line id, speaker code, text) or None for a pause])."""
    head, blocks = parse(os.path.join(SCRIPTS, name + '.txt'))
    counts, out = {}, []
    for blk in blocks:
        kind, tag = blk['kind'], blk['tag']
        if name == 'ads' or kind == 'show':
            sid = slug(tag)
        else:
            key = kind + '_' + (slug(tag) or 'any')
            counts[key] = counts.get(key, 0) + 1
            sid = f'{key}_{counts[key]:02d}'
        lines, n = [], 0
        for line in blk['lines']:
            if not line or line == '(...)':
                lines.append(('pause', 0.7 if line else 0.25))
                continue
            who = ''
            m = re.match(r'^([A-Z][A-Z0-9]{0,2}):\s*(.*)$', line)
            if m and ('cast.' + m.group(1)) in head:
                who, line = m.group(1), m.group(2)
            n += 1
            prefix = name.upper() + '_' + ('' if name == 'ads' else (('SHOW_' if kind == 'show' else '')))
            lines.append((f'{prefix}{sid.upper()}_L{n:02d}', who, line))
        out.append((sid, blk, lines))
    return head, out


def take_path(name, line_id):
    for ext in ('.wav', '.flac'):
        p = os.path.join(TAKES, name, line_id + ext)
        if os.path.exists(p):
            return p
    return None


def load_take(path):
    """A recorded take at 48 kHz mono, its silence trimmed (30 ms before the first word, 120 ms after)."""
    raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', path, '-f', 'f32le', '-ac', '1', '-ar', str(SR), '-'],
                         capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).copy()
    if len(x) == 0:
        return np.zeros((0, 2), np.float32)
    x -= x.mean()  # some USB mics carry a DC offset
    win = int(0.01 * SR)
    env = np.sqrt(np.convolve(x * x, np.ones(win) / win, 'same'))
    floor = np.percentile(env, 10)
    loud = np.nonzero(env > max(floor * 4, env.max() * 0.03))[0]
    if len(loud):
        x = x[max(0, loud[0] - int(0.03 * SR)):loud[-1] + int(0.12 * SR)]
    return np.stack([x, x], 1)


def voice_chain(x):
    """A broadcast mic chain: low cut, a little chest and presence, de-ess, compression."""
    band = _band()
    x = band.biquad(x, 'highpass', 85, 0.7)
    x = band.biquad(x, 'peak', 180, 0.8, 1.5)
    x = band.biquad(x, 'peak', 3200, 1.0, 2.5)
    x = band.biquad(x, 'peak', 7000, 2.0, -2.0)
    return band.compress(x, -20.0, 3.0, 0.005, 0.12)


def phone_line(x, seed):
    """A caller: telephone band, a little drive, a little line noise."""
    band = _band()
    x = band.biquad(band.biquad(x, 'highpass', 320, 0.8), 'lowpass', 3300, 0.8)
    x = band.biquad(x, 'peak', 1500, 1.0, 4.0)
    x = np.tanh(x * 2.5) / 2.5
    return x + np.random.default_rng(seed).normal(0, 0.002, x.shape).astype(np.float32)


def sting(spec):
    """A chord on a real recorded instrument, two and a half seconds."""
    band = _band()
    import sfz
    parts = spec.split()
    pl = sfz.Player(band.load_program(parts[0], band.sample_root()), seed=7)
    for k, n in enumerate(parts[1:]):
        pl.note(0.015 * k, int(n), 100, 1.6)
    x = pl.mix(int(2.6 * SR))
    sfz.forget()
    peak = np.abs(x).max()
    return x / peak * 0.5 if peak > 0 else x


def bed(spec, length):
    """The music under an ad: a stretch of one of the station songs (our own), fading in and out."""
    path = os.path.join(STATIONS, spec + '.mp3')
    raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-ss', '30', '-t', f'{length + 2:.2f}', '-i', path, '-f', 'f32le',
                          '-ac', '2', '-ar', str(SR), '-'], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).reshape(-1, 2).copy()
    fade = np.ones(len(x), np.float32)
    a, b = int(0.4 * SR), int(1.5 * SR)
    fade[:a] = np.linspace(0, 1, a)
    fade[-b:] = np.linspace(1, 0, b)
    return x * fade[:, None]


def assemble(name, head, blk, lines):
    """The spot from its takes, or None (and the missing line ids) when a line is not recorded yet."""
    missing = [l[0] for l in lines if l[0] != 'pause' and not take_path(name, l[0])]
    if missing:
        return None, missing
    band = _band()
    pieces = []
    for l in lines:
        if l[0] == 'pause':
            pieces.append(np.zeros((int(l[1] * SR), 2), np.float32))
            continue
        x = load_take(take_path(name, l[0]))
        if head.get('phone.' + l[1]):
            x = phone_line(x, len(l[2]))
        pieces.append(x)
        pieces.append(np.zeros((int(0.12 * SR), 2), np.float32))
    x = voice_chain(np.concatenate(pieces))
    x *= 10 ** ((-16.0 - band.loudness(x)) / 20)
    if blk['kind'] == 'id' and head.get('sting'):
        s = sting(head['sting'])
        lead = int(0.35 * SR)
        out = np.zeros((max(len(s), lead + len(x)), 2), np.float32)
        out[:len(s)] += s * 0.6
        out[lead:lead + len(x)] += x
        x = out
    if name == 'ads' and blk['opts'].get('bed'):
        b = bed(blk['opts']['bed'], len(x) / SR + 1.0)
        out = np.zeros((max(len(b), len(x) + int(0.6 * SR)), 2), np.float32)
        out[:len(b)] += b * 10 ** (-17 / 20)
        out[int(0.6 * SR):int(0.6 * SR) + len(x)] += x
        x = out
    return band.limit(x), []


def performers(name):
    p = os.path.join(TAKES, name, 'performers.txt')
    out = {}
    if os.path.exists(p):
        for l in open(p, encoding='utf-8'):
            m = re.match(r'\s*([A-Z0-9]*)\s*=\s*(.+?)\s*$', l)
            if m and not l.lstrip().startswith('#'):
                out[m.group(1)] = m.group(2)
    return out


def build(name):
    band = _band()
    head, all_spots = spots(name)
    ads = name == 'ads'
    folder = os.path.join(STATIONS, 'ads' if ads else name)
    sub = '' if ads else 'dj/'
    lines, made, waiting = [], set(), 0
    who = performers(name)
    for sid, blk, spoken in all_spots:
        x, missing = assemble(name, head, blk, spoken)
        if x is None:
            waiting += 1
            continue
        readers = sorted({who.get(l[1], who.get('', '')) for l in spoken if l[0] != 'pause'} - {''})
        licence = 'Original (Redline). Read by ' + (', '.join(readers) or 'a Redline voice actor')
        if blk['kind'] == 'show':  # a whole talk segment: played like a song
            band.write_audio(os.path.join(STATIONS, name, sid + '.mp3'), x, 96)
            band.update_station(dict(station=name, id=sid, title=blk['opts'].get('title', blk['tag']),
                                     artist=blk['opts'].get('host', head.get('host', '')), length=round(len(x) / SR, 2),
                                     intro=0, outro=round(len(x) / SR, 2), bpm=0, energy=int(blk['opts'].get('energy', 2)),
                                     licence=licence))
            continue
        rel = f"stations/{'ads' if ads else name}/{sub}{sid}.mp3"
        band.write_audio(os.path.join(STATIONS, rel[len('stations/'):]), x, 128)
        made.add(rel)
        if ads:
            lines.append(f"spot | file={rel} | tag={blk['opts'].get('tag', 'general')} | length={len(x) / SR:.2f}")
        else:
            lines.append(f"spot | kind={blk['kind']} | tag={blk['tag']} | file={rel} | length={len(x) / SR:.2f}")
    print(f'  {name}: {len(all_spots) - waiting} spots built, {waiting} still waiting on takes')
    if not lines and not os.path.isdir(folder):
        return
    os.makedirs(folder, exist_ok=True)
    target = os.path.join(folder, 'ads.txt' if ads else 'station.txt')
    old = open(target, encoding='utf-8').read().splitlines() if os.path.exists(target) else []
    keep = [l for l in old if not l.startswith('spot')]
    if ads and not keep:
        keep = ['# Ad breaks shared by every music station: written in tools/music/scripts/ads.txt, read by real voices']
    for f in glob.glob(os.path.join(folder, sub, '*.mp3')) if sub else []:
        if f"stations/{name}/{sub}{os.path.basename(f)}" not in made:
            os.remove(f)  # a spot taken out of the script
    with open(target, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(keep + lines) + '\n')


def sheet(name):
    """A recording sheet: who reads what, every line with its ID, in script order."""
    head, all_spots = spots(name)
    title = open(os.path.join(SCRIPTS, name + '.txt'), encoding='utf-8').readline().lstrip('# ').strip()
    cast = {k[5:] if k.startswith('cast.') else '': v for k, v in head.items() if k == 'cast' or k.startswith('cast.')}
    out = [f'# Recording sheet: {name}', '', title, '',
           f'Save each line as `tools/music/takes/{name}/<LINE ID>.wav` (best take only), then run '
           f'`python tools/music/radio_voices.py build {name}`.', '', '## Cast', '']
    for code, desc in cast.items():
        phone = ' Heard on a phone line, so a plain room is fine.' if head.get('phone.' + code) else ''
        out.append(f"- **{code or 'main voice'}**: {desc}.{phone}")
    if head.get('lang'):
        out += ['', f"Read in language: {head['lang']}."]
    total = done = 0
    for sid, blk, spoken in all_spots:
        out += ['', f"## {blk['kind']} {blk['tag']}".rstrip() + (f" ({blk['opts']['title']})" if blk['opts'].get('title') else ''), '']
        for l in spoken:
            if l[0] == 'pause':
                continue
            total += 1
            ok = take_path(name, l[0]) is not None
            done += ok
            out.append(f"- [{'x' if ok else ' '}] `{l[0]}` **{l[1] or cast.get('', 'main').split(',')[0]}**: {l[2]}")
    out[3:3] = [f'{done} of {total} lines recorded.', '']
    os.makedirs(SHEETS, exist_ok=True)
    with open(os.path.join(SHEETS, name + '.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    return done, total


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'status'
    names = sys.argv[2:] or sorted(os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(SCRIPTS, '*.txt')))
    for n in names:
        if cmd == 'build':
            build(n)
        elif cmd in ('sheet', 'status'):
            done, total = sheet(n)
            print(f'  {n}: {done} of {total} lines recorded')
        else:
            sys.exit(__doc__)


if __name__ == '__main__':
    main()
