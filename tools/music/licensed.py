"""Adds licensed recordings to the radio stations: real songs by real bands, from the Free Music
Archive, taken only under licences that allow commercial use and changes with no share-alike:
CC BY 1.0 to 4.0, CC0 and the Public Domain Mark.

    python tools/music/licensed.py scan     # reads the licence of every FMA track (metadata only, ~2 min)
    python tools/music/licensed.py fetch    # downloads the picks below, levels them, writes the station lines
    python tools/music/licensed.py credits  # (also run by fetch) the licensed part of stations/CREDITS.md

Source: the Hugging Face dataset benjamin-paine/free-music-archive-full (the FMA's own MP3s and
metadata, ~107k tracks). Each pick is kept only if its licence is still one of the allowed ones, it
is not flagged explicit, and it is 1.5 to 7 minutes long. CC BY needs credit: every song line names
the artist, the licence and the FMA page, and CREDITS.md lists them all.

Needs: pip install pyarrow fsspec aiohttp pyloudnorm soundfile numpy, and ffmpeg."""
import json, os, re, subprocess, sys, tempfile, urllib.request
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
STATIONS = os.path.join(REPO, 'assets', 'sounds', 'stations')
CACHE = os.path.join(os.path.expanduser('~'), '.cache', 'redline-fma')
DATASET = 'https://huggingface.co/datasets/benjamin-paine/free-music-archive-full/resolve/main/data/train-{:05d}-of-00972.parquet'
SHARDS = 972
SR = 48000

LICENCES = {0: ('CC BY 1.0', 'https://creativecommons.org/licenses/by/1.0/'),
            1: ('CC BY 2.0', 'https://creativecommons.org/licenses/by/2.0/'),
            2: ('CC BY 2.5', 'https://creativecommons.org/licenses/by/2.5/'),
            3: ('CC BY 3.0', 'https://creativecommons.org/licenses/by/3.0/'),
            4: ('CC BY 4.0', 'https://creativecommons.org/licenses/by/4.0/'),
            30: ('CC0 1.0', 'https://creativecommons.org/publicdomain/zero/1.0/'),
            34: ('Public Domain Mark 1.0', 'https://creativecommons.org/publicdomain/mark/1.0/')}

# Picks per station, in order of preference: (artist, title). The first ones that pass the checks
# are used, up to WANT per station. Chosen by genre tags and plays on the FMA, then by fit with the
# station (titles with swearing, slurs or real-world politics are left out).
WANT = 6
PICKS = {
    'blueline': [('Kevin MacLeod', 'DD Groove'), ('Kevin MacLeod', 'Slow Burn'), ('U.S. Army Blues', 'Walk That Dog'),
                 ('Arne Bang Huseby', 'Stormy Blues'), ('Sul Rebel', 'Rebel Blues'), ('U.S. Army Blues', 'BugaBlue'),
                 ('Stevie\'s Amp Shack', 'Blues Shuffle in A One Take Improv Exercise'), ('Doctor Turtle', 'Manly Nunn Steps Out')],
    'kaskaw': [('Jason Shaw', 'RUNNING WATERS'), ('The Trumpeteers', 'Little Wooden Church'),
               ('Doctor Turtle', 'Unexpected Hoedown In Bagging Area'), ('The Joy Drops', 'NotDrunk-mix-full-band-no-vocal'),
               ('Ryan Sheeler', 'Skies and Shadows'), ('Lucas Gonze', 'Death Valley Waltz'), ('Ryan Sheeler', 'Gold Wedding Band'),
               ('Jason Shaw', 'SOLO ACOUSTIC GUITAR'), ('Lucas Gonze', 'Frog In The Well'), ('The New Valleys', 'Sad Guitar')],
    'krust': [('Black Math', 'Suck City'), ('Room For A Ghost', 'No.02'), ('Noi', 'Everything Is Changing'),
              ('lo-fi is sci-fi', 'Phase IV'), ('Jesse Spillane', 'Call for Surrender'), ('The Moaners', 'Detroit'),
              ('Black Math', "This Love's Got to Change"), ('Lamprey', 'Happy'), ('Click Click Click', 'Crowd Pleaser')],
    'southside': [('Black Ant', 'Fater Lee'), ('Broke For Free', 'Something Elated'), ('Blank & Kytt', 'RSPN'),
                  ('Revolution Void', 'How Exciting'), ('C. Scott', 'Belview'), ('Wake', 'Steppin'),
                  ('Black Ant', 'Self Explainitory'), ('Kidkanevil & DZA', 'Nuff Stickers'), ('Asura', 'Whispering Through')],
    'deepdish': [('Pierlo', 'Barbarian'), ('Kevin MacLeod', 'Presenterator'), ('Broke For Free', 'The Great'),
                 ('UltraCat', 'Disco High'), ('Pierlo', 'Everybody Dance (All Night Luv Garage Edit)'),
                 ('Mike B. Fort', 'Fresh Dream'), ('Jason Shaw', 'Ecstasy X'), ('AT', 'Prophet')],
    'lakefront': [('Kevin MacLeod', 'Backed Vibes Clean'), ('Kevin MacLeod', 'Vibe Ace'), ('Tri-Tachyon', 'Little Lily Swing'),
                  ('Spinning Clocks', 'Lunar Dunes'), ('Spinning Clocks', 'Around the Mountain'),
                  ('Revolution Void', "Someone Else's Memories"), ('MrJuan', 'Do the Pump')],
    'pachanga': [('Kevin MacLeod', 'Quasi Motion'), ('Javomarin', 'El Juego'), ('Juanitos', 'Sambarama'),
                 ('Javomarin', 'Carnaval Sucuense'), ('Bohemios da Cidade', 'Lá Lá é Lé Lé'), ('Pistolera', 'Nuevos Ojos'),
                 ('Juanitos', 'Apprenons le Cha Cha Cha'), ('Luna y Delgado', 'Sal A Tus Puertas'), ('Sul Rebel', 'Airuma')],
    'wprt': [('Aaron Dunn', 'Sonatina No. 1 in C Major - I. Allegro'), ('David H. Porter', "Mozart's Rondo No. 3 in A Minor, K. 511"),
             ('Kevin MacLeod', 'Ghost Dance'), ('Peter Rudenko', 'Snowing'), ('Victor Herbert Orchestra', '1910 - The Prima Donna'),
             ('Skidmore College Orchestra', 'VIII. Catacombae. Sepulcrum romanum Largo'), ('Peter Rudenko', '5:00 AM'),
             ('Kai Engel', 'Snowmen')],
    'polkadots': [('Orkiestra Polska', 'Kochanie'), ('Strassmeir Dachaur Bauernkapelle', 'Werdenfelser Trompeten Landler'),
                  ('Kevin MacLeod', 'Baltic Levity'), ('Tres Tristes Tangos', 'Kölderen Polka'), ('Jockers Dance Orchestra', 'The Royal Vagabond'),
                  ('Victor Dance Orchestra', 'The Great One Step'), ('All-Star Trio', 'Oh! By Jingo!'), ('Columbia Orchestra', 'Musical Snapshots')],
}
LOUDNESS = {'wprt': -18.0, 'polkadots': -16.0, 'blueline': -16.0, 'lakefront': -16.0}  # else -14 LUFS


def https_fs():
    import fsspec
    return fsspec.filesystem('https', client_kwargs={'trust_env': True})


def scan():
    """Licence and tags of every FMA track, without the audio (column reads over HTTP ranges)."""
    import pyarrow.parquet as pq
    from concurrent.futures import ThreadPoolExecutor
    fs = https_fs()
    cols = ['title', 'url', 'artist', 'genres', 'listens', 'album_title', 'license', 'explicit', 'instrumental', 'artist_url']

    def shard(i):
        for _ in range(4):
            try:
                with fs.open(DATASET.format(i), block_size=1 << 18) as f:
                    rows = pq.ParquetFile(f).read(columns=cols).to_pylist()
                return [dict(r, shard=i, row=k) for k, r in enumerate(rows) if r['license'] in LICENCES]
            except Exception as e:  # network hiccup: try again
                err = e
        print('  ! shard', i, err)
        return []
    rows = []
    with ThreadPoolExecutor(12) as ex:
        for part in ex.map(shard, range(SHARDS)):
            rows += part
    os.makedirs(CACHE, exist_ok=True)
    with open(os.path.join(CACHE, 'licensed.json'), 'w', encoding='utf-8') as f:
        json.dump(rows, f, default=str)
    print(len(rows), 'tracks under an allowed licence')
    return rows


def slug(s):
    s = re.sub(r'[^a-z0-9]+', '_', s.lower()).strip('_')
    return s[:40] or 'track'


def decode(mp3_bytes):
    with tempfile.NamedTemporaryFile(suffix='.mp3', delete=False) as t:
        t.write(mp3_bytes)
    try:
        raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', t.name, '-f', 'f32le', '-ac', '2', '-ar', str(SR), '-'],
                             capture_output=True, check=True).stdout
    finally:
        os.unlink(t.name)
    return np.frombuffer(raw, np.float32).reshape(-1, 2).copy()


def cue_points(x):
    """Where the intro ends (the first time the song reaches its full level, capped at 15 s, so a DJ
    talks over the opening only) and where the outro starts (the level falls away for good)."""
    hop = SR // 10
    m = x.mean(1)
    n = len(m) // hop
    rms = np.sqrt(np.mean(m[:n * hop].reshape(n, hop) ** 2, 1) + 1e-12)
    db = 20 * np.log10(rms)
    full = np.percentile(db, 70)
    first = int(np.argmax(db > full - 4)) / 10.0
    loud = np.nonzero(db > full - 8)[0]
    last = (loud[-1] + 1) / 10.0 if len(loud) else len(m) / SR
    return round(min(15.0, max(0.0, first - 0.3)), 2), round(max(last - 8.0, len(m) / SR * 0.75), 2)


def tempo_and_energy(x):
    """A rough tempo (onset autocorrelation) and an energy class 1..3 for the format clock."""
    m = x.mean(1)[::4]
    sr = SR // 4
    hop = 128
    n = len(m) // hop
    frames = m[:n * hop].reshape(n, hop)
    env = np.maximum(0, np.diff(np.log(np.sqrt(np.mean(frames ** 2, 1)) + 1e-6)))
    env -= env.mean()
    ac = np.correlate(env, env, 'full')[len(env) - 1:]
    fps = sr / hop
    lo, hi = int(fps * 60 / 180), int(fps * 60 / 70)
    k = lo + int(np.argmax(ac[lo:hi]))
    # parabolic peak for a tempo finer than one frame
    a, b, c = ac[k - 1], ac[k], ac[k + 1]
    d = a - 2 * b + c
    lag = k + float(np.clip(0.5 * (a - c) / d, -0.5, 0.5)) if d < 0 else k  # only at a true peak
    bpm = int(round(60 * fps / lag))
    density = float(np.mean(env > env.std()))
    energy = 1 if bpm < 90 or density < 0.08 else (3 if bpm > 118 and density > 0.12 else 2)
    return bpm, energy


def fetch():
    import pyarrow.parquet as pq
    import pyloudnorm
    sys.path.insert(0, HERE)
    import redline_band as band
    path = os.path.join(CACHE, 'licensed.json')
    rows = json.load(open(path, encoding='utf-8')) if os.path.exists(path) else scan()
    index = {}
    for r in rows:
        index.setdefault((r['artist'].strip().lower(), r['title'].strip().lower()), r)
    want = {}  # shard -> [(station, row)]
    for st, picks in PICKS.items():
        for artist, title in picks:
            r = index.get((artist.lower(), title.lower()))
            if r is None:
                print(f'  ! {st}: not found or not allowed: {artist} - {title}')
                continue
            if r['explicit'] == 1:
                continue
            want.setdefault(r['shard'], []).append((st, r))
    done = {st: [] for st in PICKS}
    meter = pyloudnorm.Meter(SR)
    for shard in sorted(want):
        if all(len(done[st]) >= WANT for st, _ in want[shard]):
            continue
        local = os.path.join(CACHE, f'shard{shard}.parquet')
        urllib.request.urlretrieve(DATASET.format(shard), local)
        table = pq.read_table(local, columns=['audio'])
        for st, r in want[shard]:
            if len(done[st]) >= WANT:
                continue
            x = decode(table.slice(r['row'], 1).to_pylist()[0]['audio']['bytes'])
            length = len(x) / SR
            if not 90 <= length <= 420:
                print(f'  - {st}: {r["artist"]} - {r["title"]}: {length:.0f} s, skipped')
                continue
            target = LOUDNESS.get(st, -14.0)
            x = x * 10 ** ((target - meter.integrated_loudness(x.astype(np.float64))) / 20)
            x = band.limit(x) if hasattr(band, 'limit') else np.clip(x, -0.89, 0.89)
            intro, outro = cue_points(x)
            bpm, energy = tempo_and_energy(x)
            sid = 'fma_' + slug(r['artist'])[:16] + '_' + slug(r['title'])[:24]
            band.write_audio(os.path.join(STATIONS, st, sid + '.mp3'), x)
            name, url = LICENCES[r['license']]
            info = dict(station=st, id=sid, title=r['title'].replace('|', '/'), artist=r['artist'].replace('|', '/'),
                        length=round(length, 2), intro=intro, outro=outro, bpm=bpm, energy=energy,
                        licence=f'{name} ({url}). By {r["artist"]}, from the Free Music Archive: {r["url"]}'.replace('|', '/'),
                        source=r['url'], licence_name=name, licence_url=url, artist_url=r.get('artist_url', ''))
            band.update_station(info)
            done[st].append(info)
            print(f'  {st}: {r["artist"]} - {r["title"]} ({name}, {length:.0f} s, intro {intro} s, {bpm} bpm)')
        del table
        os.unlink(local)
    with open(os.path.join(HERE, 'licensed_tracks.json'), 'w', encoding='utf-8', newline='\n') as f:
        json.dump(done, f, indent=1, ensure_ascii=False)
    for st, got in done.items():
        if len(got) < WANT:
            print(f'  ! {st}: only {len(got)} licensed tracks')
    credits()


def retag():
    """Measures tempo and energy again from the shipped MP3s (after a change to the estimate)."""
    sys.path.insert(0, HERE)
    import redline_band as band
    path = os.path.join(HERE, 'licensed_tracks.json')
    done = json.load(open(path, encoding='utf-8'))
    for st, got in done.items():
        for info in got:
            raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', os.path.join(STATIONS, st, info['id'] + '.mp3'), '-f', 'f32le',
                                  '-ac', '2', '-ar', str(SR), '-'], capture_output=True, check=True).stdout
            info['bpm'], info['energy'] = tempo_and_energy(np.frombuffer(raw, np.float32).reshape(-1, 2))
            band.update_station(info)
            print(f"  {st}: {info['artist']} - {info['title']}: {info['bpm']} bpm, energy {info['energy']}")
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(done, f, indent=1, ensure_ascii=False)


def credits():
    """Appends the licensed tracks to stations/CREDITS.md (after credits.py's part)."""
    path = os.path.join(HERE, 'licensed_tracks.json')
    if not os.path.exists(path):
        return
    done = json.load(open(path, encoding='utf-8'))
    out = os.path.join(STATIONS, 'CREDITS.md')
    text = open(out, encoding='utf-8').read() if os.path.exists(out) else '# Station music credits\n'
    text = text.split('\n## Licensed recordings')[0].rstrip('\n') + '\n'
    lines = ['', '## Licensed recordings', '',
             'Real recordings from the Free Music Archive, used under the licence each one names. Levels were',
             'matched to the station (volume only). CC BY tracks are credited here and on the radio\'s song banner.', '',
             '| Station | Title | Artist | Licence | Source |', '|---|---|---|---|---|']
    for st, got in done.items():
        for i in got:
            lines.append(f'| {st} | {i["title"]} | {i["artist"]} | [{i["licence_name"]}]({i["licence_url"]}) | [FMA]({i["source"]}) |')
    with open(out, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text + '\n'.join(lines) + '\n')


if __name__ == '__main__':
    cmd = sys.argv[1] if len(sys.argv) > 1 else 'fetch'
    {'scan': scan, 'fetch': fetch, 'retag': retag, 'credits': credits}[cmd]()
