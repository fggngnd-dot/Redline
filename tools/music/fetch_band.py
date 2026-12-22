#!/usr/bin/env python3
"""Downloads every real recorded instrument the radio songs are played on (radio R2).

    python tools/music/fetch_band.py [DIR]          (default: out/instruments, ~14 GB)
    set FREESOUND_API_KEY=...  (Windows) / export FREESOUND_API_KEY=... first for the
    drum machines and synths (https://freesound.org/apiv2/apply, free)

The game never needs these: rendered songs are committed in assets/sounds/stations.
Only to change or add songs (tools/music/redline_band.py) do you need them.

Sources, all free for any use (licences checked, see assets/sounds/stations/CREDITS.md):
  - Karoryfer Lecolds libraries (CC0) and the Splendid Grand Piano (public domain),
    SFZ instruments on github.com/sfzinstruments
  - VSCO 2 Community Edition and VCSL by Versilian Studios (CC0): orchestra, latin
    percussion, harmonica, vibraphone, FM piano...
  - Freesound (CC0 only): real analog synthesizers multisampled note by note by
    Modular Samples (Roland Juno-6, Jupiter-4, JX-3P, JX-8P, SH-2, Moog Minitaur,
    Korg Mono/Poly...), real analog drum machines (Behringer RD-6, Korg Mini Pops 45,
    a Roland 808 boom, a modular drum kit).
"""
import json, os, re, subprocess, sys, time, urllib.error, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))

SFZ_REPOS = ['karoryfer.big-rusty-drums', 'karoryfer.unruly-drums', 'karoryfer.swirly-drums', 'karoryfer.gogodze-phu-vol-ii',
             'karoryfer.black-and-green-guitars', 'karoryfer.shinyguitar', 'karoryfer.growlybass', 'karoryfer.meatbass',
             'karoryfer.pastabass', 'karoryfer.swagbass', 'karoryfer.fashionbass', 'karoryfer.black-and-blue-basses',
             'karoryfer.ergo', 'karoryfer.bear-sax', 'SplendidGrandPiano']
SPARSE = {
    'VSCO-2-CE': ['/Strings/', '/Woodwinds/', '/Brass/', '/Percussion/Marimba/', '/Percussion/Glock/', '/LICENSE*', '/README*'],
    'VCSL': ['/Aerophones/Free Aerophones/Harmonica-Hohner-Special20-C/', '/Aerophones/Reed Aerophones/Tenor Saxophone/',
             '/Idiophones/Struck Idiophones/', '/Membranophones/Struck Membranophones/Bongos/',
             '/Membranophones/Struck Membranophones/Conga/', '/Electrophones/', '/Chordophones/Zithers/Upright Piano, Yamaha/',
             '/Chordophones/Zithers/Harpsichord, Flemish/', '/Chordophones/Composite Chordophones/Concert Harp/',
             '/LICENSE*', '/README*'],
}

# Freesound packs (CC0): folder name -> pack id. Synth packs name each note
# '... (Patch-NN-VV.aif)': NN the MIDI note, VV the velocity it was played at.
FREESOUND_PACKS = {
    'juno6_pulse_bass': 17476, 'juno6_open_pad': 17475, 'juno6_rich_pluck': 17478, 'juno6_saw_bass': 17479,
    'jupiter4_mellow_organ': 17502, 'jupiter4_pwm_strings': 17515, 'jupiter4_roger_piano': 17519, 'jupiter4_lead': 17500,
    'jupiter4_wibble_bass': 17537, 'jupiter4_baby_brass': 17484,
    'jx3p_snap_bass': 17564, 'jx3p_brassy': 17540, 'jx3p_dco_piano': 17542, 'jx3p_strings': 17554,
    'jx8p_dark_pad': 17573, 'jx8p_slow_bass': 17583,
    'sh2_two_finger_bass': 17608, 'sh2_simple_tone': 17606,
    'minitaur_saw': 17167, 'minitaur_detune': 17451,
    'monopoly_synth_bass': 17384, 'monopoly_sweet_lead': 17383, 'monopoly_strings': 17336,
    'polaris_gentlekeys': 17285,
    'modular_kicks': 18416, 'modular_snares': 18417, 'modular_hats': 18426, 'modular_toms': 18427, 'modular_bass_hits': 18622,
    'rd6_otoener': 31348, 'rd6_laffik': 35389, 'minipops45': 16510,
}
FREESOUND_SOUNDS = {'roland808_boom': [157245]}


def git(*args):
    subprocess.run(['git', '-c', 'core.autocrlf=false'] + list(args), check=True)


def clone_binary(url, path, sparse=None):
    """A clone whose files are never touched by line-ending rules: one Karoryfer
    repo says '* text eol=crlf', which would corrupt its WAVs."""
    if not os.path.isdir(os.path.join(path, '.git')):
        git('clone', '--no-checkout', '--depth', '1', '--filter=blob:none', url, path)
    os.makedirs(os.path.join(path, '.git', 'info'), exist_ok=True)
    with open(os.path.join(path, '.git', 'info', 'attributes'), 'w') as f:
        f.write('* -text -eol\n')
    if sparse:
        git('-C', path, 'sparse-checkout', 'init', '--no-cone')
        git('-C', path, 'sparse-checkout', 'set', *sparse)
    git('-C', path, 'checkout', 'HEAD')


def api(path, key, **p):
    p['token'] = key
    url = 'https://freesound.org/apiv2/' + path + '?' + urllib.parse.urlencode(p)
    for i in range(6):
        try:
            with urllib.request.urlopen(url, timeout=60) as r:
                return json.load(r)
        except urllib.error.HTTPError as e:
            if e.code in (403, 429, 500, 503):
                time.sleep(3 * (i + 1))
                continue
            raise
    raise RuntimeError('Freesound API failed: ' + path)


def download(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return
    for i in range(5):
        try:
            with urllib.request.urlopen(url, timeout=120) as r, open(path + '.part', 'wb') as f:
                f.write(r.read())
            os.replace(path + '.part', path)
            return
        except (urllib.error.URLError, TimeoutError):
            time.sleep(2 * (i + 1))
    raise RuntimeError('download failed: ' + url)


def safe(name):
    return re.sub(r'[^A-Za-z0-9_.#+-]+', '_', name).strip('_')


def fetch_freesound(root, key):
    base = os.path.join(root, 'freesound')
    os.makedirs(base, exist_ok=True)
    credits = []
    fields = 'id,name,username,license,previews,url'
    for folder, pid in FREESOUND_PACKS.items():
        d = os.path.join(base, folder)
        os.makedirs(d, exist_ok=True)
        page, sounds = 1, []
        while True:
            r = api(f'packs/{pid}/sounds/', key, fields=fields, page_size=150, page=page)
            sounds += r['results']
            if not r.get('next'):
                break
            page += 1
            time.sleep(1.0)
        jobs = []
        for s in sounds:
            if 'publicdomain/zero' not in s['license']:
                continue  # CC0 only
            jobs.append((s['previews']['preview-hq-ogg'], os.path.join(d, f"{s['id']}_{safe(s['name'])}.ogg")))
            credits.append((folder, s))
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(8) as ex:
            list(ex.map(lambda j: download(*j), jobs))
        print(f'  {folder}: {len(sounds)} sounds')
        time.sleep(1.0)
    for folder, ids in FREESOUND_SOUNDS.items():
        d = os.path.join(base, folder)
        os.makedirs(d, exist_ok=True)
        for sid in ids:
            s = api(f'sounds/{sid}/', key, fields=fields)
            if 'publicdomain/zero' in s['license']:
                download(s['previews']['preview-hq-ogg'], os.path.join(d, f"{s['id']}_{safe(s['name'])}.ogg"))
                credits.append((folder, s))
    with open(os.path.join(base, 'sources.json'), 'w', encoding='utf-8') as f:
        json.dump([{'folder': fo, 'id': s['id'], 'name': s['name'], 'user': s['username'], 'license': s['license'],
                    'url': s['url']} for fo, s in credits], f, indent=1)


def main():
    pos = [a for a in sys.argv[1:] if not a.startswith('--')]
    root = pos[0] if pos else os.environ.get('REDLINE_INSTRUMENTS', os.path.join(ROOT, 'out', 'instruments'))
    os.makedirs(root, exist_ok=True)
    only_freesound = '--freesound-only' in sys.argv
    if not only_freesound:
        for repo in SFZ_REPOS:
            clone_binary(f'https://github.com/sfzinstruments/{repo}.git', os.path.join(root, repo))
        for repo, folders in SPARSE.items():
            clone_binary(f'https://github.com/sgossner/{repo}.git', os.path.join(root, repo), folders)
    key = os.environ.get('FREESOUND_API_KEY', '')
    if key:
        fetch_freesound(root, key)
    else:
        print('FREESOUND_API_KEY not set: skipped the drum machines and synths')
    print('instruments ready in', root, '- set REDLINE_INSTRUMENTS to it (redline_band.py also finds out/instruments)')


if __name__ == '__main__':
    main()
