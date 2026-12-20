"""Writes assets/sounds/stations/CREDITS.md: every recording the station songs are played on.

    python tools/music/credits.py            # reads <instruments>/freesound/sources.json

Run it after fetch_band.py and a render, so the Freesound list matches what was downloaded."""
import glob, json, os, re, sys, tomllib
from collections import defaultdict

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from redline_band import sample_root  # noqa: E402

LIBS = [  # (name in a program path, title, author, licence, link)
    ('karoryfer.big-rusty-drums', 'Big Rusty Drums', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.big-rusty-drums'),
    ('karoryfer.unruly-drums', 'Unruly Drums', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.unruly-drums'),
    ('karoryfer.swirly-drums', 'Swirly Drums', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.swirly-drums'),
    ('karoryfer.gogodze-phu-vol-ii', 'Gogodze Phu Vol. II', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.gogodze-phu-vol-ii'),
    ('karoryfer.black-and-green-guitars', 'Black and Green Guitars', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.black-and-green-guitars'),
    ('karoryfer.shinyguitar', 'Shiny Guitar', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.shinyguitar'),
    ('karoryfer.growlybass', 'Growlybass', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.growlybass'),
    ('karoryfer.pastabass', 'Pastabass', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.pastabass'),
    ('karoryfer.fashionbass', 'Fashionbass', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.fashionbass'),
    ('karoryfer.black-and-blue-basses', 'Black and Blue Basses', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.black-and-blue-basses'),
    ('karoryfer.ergo', 'Ergo (upright bass)', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.ergo'),
    ('karoryfer.bear-sax', 'Bear Sax', 'Karoryfer Samples', 'CC0', 'https://github.com/sfzinstruments/karoryfer.bear-sax'),
    ('SplendidGrandPiano', 'Splendid Grand Piano', 'Akai sample set, mapped by the sfzinstruments project', 'Public domain', 'https://github.com/sfzinstruments/SplendidGrandPiano'),
    ('@vsco', 'Versilian Community Sample Library (VSCO-2-CE)', 'Versilian Studios / Sam Gossner', 'CC0', 'https://github.com/sgossner/VSCO-2-CE'),
    ('@vcsl', 'Versilian Community Sample Library (VCSL)', 'Versilian Studios / Sam Gossner', 'CC0', 'https://github.com/sgossner/VCSL'),
]

NAMES = {'minipops45': 'Korg Mini Pops 45 (drum machine)', 'rd6_laffik': 'Behringer RD-6 (drum machine)',
         'rd6_otoener': 'Behringer RD-6 (drum machine)', 'roland808_boom': 'Roland TR-808 bass drum'}


def main():
    used = defaultdict(set)  # program -> songs
    for t in sorted(glob.glob(os.path.join(HERE, 'songs', '*', '*.toml'))):
        song = tomllib.load(open(t, 'rb'))
        sid = os.path.relpath(os.path.splitext(t)[0], os.path.join(HERE, 'songs')).replace('\\', '/')
        for track in song.get('track', {}).values():
            if isinstance(track, dict) and 'program' in track:
                used[track['program']].add(sid)
    # Freesound folders each program reads
    fs_folders = defaultdict(set)
    for prog, songs in used.items():
        if prog.startswith('@'):
            path = os.path.join(HERE, 'programs', prog[1:] + '.sfz')
            if os.path.exists(path):
                for folder in set(re.findall(r'freesound/([^/\s]+)/', open(path, encoding='utf-8').read())):
                    fs_folders[folder] |= songs
    out = ['# Station music credits', '',
           'Every station song is written as MIDI by Claude (tools/music/songs) and played on recordings of real',
           'instruments and real hardware synths and drum machines. Nothing here is synthesised in software.',
           'The rooms are the real impulse responses in assets/sounds/reverb (credited in assets/sounds/CREDITS.md).', '',
           '## Sample libraries', '', '| Library | By | Licence | Used in |', '|---|---|---|---|']
    for key, title, by, lic, url in LIBS:
        songs = sorted(set().union(*[s for p, s in used.items() if key in p] or [set()]))
        if songs:
            out.append(f'| [{title}]({url}) | {by} | {lic} | {", ".join(songs)} |')
    src = os.path.join(sample_root(), 'freesound', 'sources.json')
    sources = json.load(open(src, encoding='utf-8')) if os.path.exists(src) else []
    by_folder = defaultdict(list)
    for s in sources:
        by_folder[s['folder']].append(s)
    out += ['', '## Freesound recordings (all CC0)', '',
            'Multisampled real synthesizers (each note recorded from the hardware) and real drum machines.', '',
            '| Instrument | Recorded by | Sounds | Used in |', '|---|---|---|---|']
    for folder in sorted(fs_folders):
        items = by_folder.get(folder, [])
        if not items:
            continue
        users = sorted({s['user'] for s in items})
        name = NAMES.get(folder) or re.sub(r'\s*-\s*[A-G][#b]?-?\d.*$', '', items[0]['name']).strip() if len(items) > 3 else items[0]['name']
        links = ', '.join(f'[{s["id"]}]({s["url"]})' for s in sorted(items, key=lambda s: s['id']))
        out.append(f'| {name} | {", ".join(users)} | {links} | {", ".join(sorted(fs_folders[folder]))} |')
    out += ['', '## Voices', '',
            'No voice on the radio is generated. The DJs, station IDs, ads, talk shows and news are real people',
            'reading the scripts in tools/music/scripts, assembled by tools/music/radio_voices.py. Every product,',
            'company and person in them is made up. The stings and ad beds are the real-instrument recordings above.', '']
    readers = []
    for perf in sorted(glob.glob(os.path.join(HERE, 'takes', '*', 'performers.txt'))):
        import radio_voices
        script = os.path.basename(os.path.dirname(perf))
        for code, who in radio_voices.performers(script).items():
            readers.append(f'| {script} | {code or "main voice"} | {who} |')
    if readers:
        out += ['| Script | Part | Read by |', '| --- | --- | --- |'] + readers
    else:
        out.append('No lines are recorded yet, so the stations play music only. Recording sheets: tools/music/recording.')
    path = os.path.join(REPO, 'assets', 'sounds', 'stations', 'CREDITS.md')
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(out) + '\n')
    print(path, len(fs_folders), 'Freesound instruments')
    import licensed  # the licensed recordings' part
    licensed.credits()


if __name__ == '__main__':
    main()
