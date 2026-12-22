"""Springfield's radio dial for the time travel game: fetches its recordings and writes its stations.

    python tools/music/springfield.py fetch     # downloads the recordings below, levels them, writes the stations
    python tools/music/springfield.py stations  # only rewrites the station files and SPRINGFIELD-CREDITS.md

Real recordings from the 1950s can't be used: a US record made from 1947 to 1956 is protected for 110
years. So the 1955 stations play later recordings, by real bands, of the kinds of music on the air then:
  * US Air Force and Army bands. Work by US service members on duty is in the public domain, and the
    tunes picked are the bandsmen's own or from before 1931.
  * Free Music Archive tracks under CC BY, CC0 or the Public Domain Mark.
  * Songs the other stations already have (reused, not copied).
Everything from the AM years is made mono, as AM was.

Sources: Wikimedia Commons (one file at a time, slowly) and the Hugging Face copy of the Free Music
Archive that licensed.py reads. Needs what licensed.py needs."""
import json, os, re, subprocess, sys, time, urllib.parse, urllib.request
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import licensed as lic  # noqa: E402
SR, STATIONS = lic.SR, lic.STATIONS
STORE = 'springfield'  # assets/sounds/stations/springfield/: this script's recordings
META = os.path.join(HERE, 'springfield_tracks.json')
AF = ' - United States Air Force Band'
HOA = ' - Dixie Players - United States Air Force Heritage of America Band.mp3'
WEST = ' - Dimensions in Blue - United States Air Force Band of the West.mp3'
NOTE, DIXIE, BLUE = 'The Airmen of Note', 'The Dixie Players', 'Dimensions in Blue'

# id: (source, title on the radio, artist, energy or None to measure it)
#   ('commons', file name) or ('fma', artist, title)
TRACKS = {
    'uno_mas': (('commons', 'Uno Mas - Airmen of Note' + AF + '.mp3'), 'Uno Mas', NOTE),
    'sheridan_square': (('commons', 'Sheridan Square - Airmen of Note' + AF + '.mp3'), 'Sheridan Square', NOTE),
    'crows_nest': (('commons', 'Crows Nest' + WEST), 'Crows Nest', BLUE),
    'mr_bo_hica': (('commons', 'Mr. Bo Hica' + WEST), 'Mr. Bo Hica', BLUE),
    'clarinet_marmalade': (('commons', 'Clarinet Marmalade' + HOA), 'Clarinet Marmalade', DIXIE),
    'panama': (('commons', 'Panama' + HOA), 'Panama', DIXIE),
    'da_da_strain': (('commons', 'That Da-Da Strain' + HOA), 'That Da-Da Strain', DIXIE),
    'tiger_rag': (('commons', 'Tiger Rag' + HOA), 'Tiger Rag', DIXIE),
    'swing_low': (('commons', 'Swing Low - Wild Blue Country - United States Air Force Academy Band.mp3'), 'Swing Low', 'Wild Blue Country'),
    'stardust': (('fma', 'U.S. Army Blues', 'Stardust'), 'Stardust', 'U.S. Army Blues'),
    'kellis_number': (('fma', 'U.S. Army Blues', "Kelli's Number"), "Kelli's Number", 'U.S. Army Blues'),
    'bugablue': (('fma', 'U.S. Army Blues', 'BugaBlue'), 'BugaBlue', 'U.S. Army Blues'),
    'not_on_the_bus': (('fma', 'U.S. Army Blues', 'Not On The Bus'), 'Not on the Bus', 'U.S. Army Blues'),
    'bayou_farewell': (('fma', 'U.S. Army Blues', 'Bayou Farewell'), 'Bayou Farewell', 'U.S. Army Blues'),
    'stargazer': (('fma', 'U.S. Army Blues', 'Dance Of The Stargazer'), 'Dance of the Stargazer', 'U.S. Army Blues'),
    'hoedown': (('fma', 'Jason Shaw', 'HOEDOWN'), 'Hoedown', 'Jason Shaw'),
    'tennessee_hayride': (('fma', 'Jason Shaw', 'TENNESEE HAYRIDE'), 'Tennessee Hayride', 'Jason Shaw'),
    'back_to_the_woods': (('fma', 'Jason Shaw', 'BACK TO THE WOODS'), 'Back to the Woods', 'Jason Shaw'),
    'pioneers': (('fma', 'Jason Shaw', 'PIONEERS'), 'Pioneers', 'Jason Shaw'),
    'travel_light': (('fma', 'Jason Shaw', 'TRAVEL LIGHT'), 'Travel Light', 'Jason Shaw'),
    'cryin_in_my_beer': (('fma', 'Jason Shaw', "CRYIN' IN MY BEER"), "Cryin' in My Beer", 'Jason Shaw'),
    'chasin_it': (('fma', 'Jason Shaw', "CHASIN' IT"), "Chasin' It", 'Jason Shaw'),
    'snappy': (('fma', 'Jason Shaw', 'SNAPPY'), 'Snappy', 'Jason Shaw'),
    'acoustic_blues': (('fma', 'Jason Shaw', 'ACOUSTIC BLUES'), 'Acoustic Blues', 'Jason Shaw'),
}

# The dial. Names and call signs are made up; the 1950s frequencies are the four Springfield's AM
# stations had. A song is one of TRACKS or 'station/id' from another station.
DIAL = [
    dict(id='sgf_barndance', name='Ozark Barn Dance', dial='560 AM', dj='Live from downtown', genre='Hillbilly & string bands', am=1, years=(1933, 1974), gap=400,
         songs=['hoedown', 'tennessee_hayride', 'back_to_the_woods', 'pioneers', 'travel_light', 'cryin_in_my_beer', 'chasin_it', 'snappy', 'swing_low',
                'kaskaw/gravel_road', 'kaskaw/last_call_silo', 'kaskaw/fma_lucas_gonze_death_valley_waltz', 'kaskaw/fma_doctor_turtle_unexpected_hoedown_in_ba']),
    dict(id='sgf_ballroom', name='Starlight Ballroom', dial='1260 AM', dj='Dancing till midnight', genre='Dance bands & Dixieland', am=1, years=(1932, 1974), gap=0,
         songs=['uno_mas', 'sheridan_square', 'crows_nest', 'mr_bo_hica', 'clarinet_marmalade', 'panama', 'da_da_strain', 'tiger_rag', 'stardust', 'kellis_number',
                'bugablue', 'not_on_the_bus', 'bayou_farewell', 'stargazer', 'blueline/fma_u_s_army_blues_walk_that_dog']),
    dict(id='sgf_nighttrain', name='Night Train', dial='1340 AM', dj='After dark in the Ozarks', genre='Rhythm & blues', am=1, years=(1947, 1974), gap=700,
         songs=['blueline/bait_shop', 'blueline/night_shift', 'blueline/slow_train', 'blueline/fma_arne_bang_huseby_stormy_blues', 'acoustic_blues',
                'blueline/fma_stevie_s_amp_sha_blues_shuffle_in_a_one_t']),
    dict(id='sgf_parade', name='Queen City Parade', dial='1400 AM', dj='Old favorites', genre='Waltzes, polkas & old records', am=1, years=(1942, 1974), gap=700,
         songs=['polkadots/kielbasa_waltz', 'polkadots/oberek_stan', 'polkadots/pierogi_pileup', 'polkadots/fma_strassmeir_dacha_werdenfelser_trompeten_l',
                'polkadots/fma_jockers_dance_or_the_royal_vagabond', 'polkadots/fma_victor_dance_orc_the_great_one_step', 'polkadots/fma_all_star_trio_oh_by_jingo',
                'wprt/fma_victor_herbert_o_1910_the_prima_donna']),
    dict(id='sgf_country', name='Ozark Country', dial='93.1 FM', dj='Country for the Queen City', genre='Country', am=0, years=(1975, 9999), gap=700,
         songs=['kaskaw/gravel_road', 'kaskaw/last_call_silo', 'kaskaw/truck_payment', 'kaskaw/fma_jason_shaw_running_waters', 'kaskaw/fma_doctor_turtle_unexpected_hoedown_in_ba',
                'hoedown', 'swing_low', 'travel_light']),
    dict(id='sgf_rock', name='Limestone Rock', dial='96.1 FM', dj='Loud from the quarry', genre='Rock', am=0, years=(1975, 9999), gap=700,
         songs=['krust/lake_effect', 'krust/overtime', 'krust/smokestack', 'krust/fma_the_moaners_detroit', 'krust/fma_room_for_a_ghost_no_02', 'krust/fma_lo_fi_is_sci_fi_phase_iv']),
    dict(id='sgf_jazz', name='Jordan Creek Jazz', dial='102.3 FM', dj='Easy listening', genre='Jazz & soul', am=0, years=(1975, 9999), gap=700,
         songs=['lakefront/breakwater', 'lakefront/marina_bossa', 'lakefront/velvet_rope', 'lakefront/fma_tri_tachyon_little_lily_swing', 'sheridan_square', 'uno_mas', 'stardust', 'kellis_number']),
    dict(id='sgf_beat', name='The Boonville Beat', dial='107.7 FM', dj='All request', genre='Hip-hop', am=0, years=(1992, 9999), gap=700,
         songs=['southside/corner_store', 'southside/lofi_lakeshore', 'southside/overdue', 'southside/fma_broke_for_free_something_elated', 'southside/fma_wake_steppin']),
]


class SlowDown(Exception):
    """Wikimedia Commons is limiting requests."""


def commons(name):
    """A Commons file's bytes, its page and its licence as the page states it now."""
    head = {'User-Agent': 'game-audio-fetch/1.0'}
    q = urllib.parse.urlencode(dict(action='query', format='json', titles='File:' + name, prop='imageinfo', iiprop='url|extmetadata',
                                    iiextmetadatafilter='LicenseShortName|Artist'))
    for tries in range(8):
        try:
            page = next(iter(json.load(urllib.request.urlopen(urllib.request.Request('https://commons.wikimedia.org/w/api.php?' + q, headers=head), timeout=60))['query']['pages'].values()))
            info = page['imageinfo'][0]
            data = urllib.request.urlopen(urllib.request.Request(info['url'], headers=head), timeout=120).read()
            break
        except urllib.error.HTTPError as e:
            wait = int(e.headers.get('Retry-After') or 60)
            if e.code != 429:
                raise
            if tries == 7 or wait > 120:
                raise SlowDown(wait)
            time.sleep(wait + 10 * tries)  # as long as it asks for, and a little more each time
    time.sleep(8)
    meta = {k: re.sub('<[^>]+>', '', v['value']).strip() for k, v in info['extmetadata'].items()}
    if meta['LicenseShortName'] != 'Public domain':
        raise RuntimeError(f'{name}: {meta["LicenseShortName"]}')
    return data, info['descriptionurl'], 'Public domain (work of the US government)', ' '.join(meta.get('Artist', '').split())


def fma(rows, artist, title):
    import pyarrow.parquet as pq
    r = next(r for r in rows if r['artist'] == artist and r['title'] == title)
    os.makedirs(lic.CACHE, exist_ok=True)
    local = os.path.join(lic.CACHE, f'shard{r["shard"]}.parquet')
    if not os.path.exists(local):
        urllib.request.urlretrieve(lic.DATASET.format(r['shard']), local)
    data = pq.read_table(local, columns=['audio']).slice(r['row'], 1).to_pylist()[0]['audio']['bytes']
    name, url = lic.LICENCES[r['license']]
    return data, r['url'], f'{name} ({url})', artist


def fetch():
    import pyloudnorm
    import redline_band as band
    done = json.load(open(META, encoding='utf-8')) if os.path.exists(META) else {}
    path = os.path.join(lic.CACHE, 'licensed.json')
    rows = json.load(open(path, encoding='utf-8')) if os.path.exists(path) else lic.scan()
    meter = pyloudnorm.Meter(SR)
    missed = []
    for sid, (src, title, artist) in sorted(TRACKS.items(), key=lambda t: t[1][0][0] == 'commons'):
        out = os.path.join(STATIONS, STORE, sid + '.mp3')
        if sid in done and os.path.exists(out):
            continue
        if src[0] == 'commons' and missed:
            missed.append(title)  # it's asked for a rest already
            continue
        try:
            data, page, licence, by = commons(src[1]) if src[0] == 'commons' else fma(rows, *src[1:])
        except SlowDown:
            missed.append(title)
            continue
        x = lic.decode(data).mean(1, keepdims=True).repeat(2, 1)  # mono, as AM was
        loud = np.nonzero(np.abs(x[:, 0]) > 0.003)[0]             # no dead air at the ends
        x = x[max(0, loud[0] - SR // 20):loud[-1] + SR // 4]
        x = band.limit(x * 10 ** ((-16.0 - meter.integrated_loudness(x.astype(np.float64))) / 20))
        intro, outro = lic.cue_points(x)
        bpm, energy = lic.tempo_and_energy(x)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '2', '-i', '-', '-ac', '1', '-c:a', 'libmp3lame', '-b:a', '96k', out],
                       input=np.clip(x, -1, 1).astype(np.float32).tobytes(), check=True)
        done[sid] = dict(title=title, artist=artist, length=round(len(x) / SR, 2), intro=intro, outro=outro, bpm=bpm, energy=energy, licence=licence, by=by, page=page)
        json.dump(done, open(META, 'w', encoding='utf-8', newline='\n'), indent=1, ensure_ascii=False)
        print(f'  {title} - {artist}: {len(x) / SR:.0f} s, {bpm} bpm, energy {energy}, {licence}', flush=True)
    if missed:
        sys.exit('Commons asked for a rest. Run fetch again later for: ' + ', '.join(missed))
    stations()


def stations():
    done = json.load(open(META, encoding='utf-8'))
    for st in DIAL:
        a, b = st['years']
        lines = [f'# {st["name"]}, {st["dial"]}: written by tools/music/springfield.py',
                 f'station | name={st["name"]} | dial={st["dial"]} | dj={st["dj"]} | genre={st["genre"]}' + (' | band=am' if st['am'] else '') +
                 f' | ads=0 | links=0 | artist_gap={st["gap"]} | town=springfield | from={a} | to={b}']
        for s in st['songs']:
            if '/' in s:
                other, sid = s.split('/')
                lines.append(next(l for l in open(os.path.join(STATIONS, other, 'station.txt'), encoding='utf-8').read().splitlines()
                                  if l.startswith('song') and f'file=stations/{s}.mp3 ' in l))
            elif s not in done:
                print(f'  ! {st["name"]}: {s} is not fetched yet')
            else:
                d = done[s]
                lines.append(f'song | file=stations/{STORE}/{s}.mp3 | title={d["title"]} | artist={d["artist"]} | length={d["length"]} | intro={d["intro"]} | outro={d["outro"]}'
                             f' | bpm={d["bpm"]} | energy={d["energy"]} | licence={d["licence"]}. {d["page"]}')
        os.makedirs(os.path.join(STATIONS, st['id']), exist_ok=True)
        with open(os.path.join(STATIONS, st['id'], 'station.txt'), 'w', encoding='utf-8', newline='\n') as f:
            f.write('\n'.join(lines) + '\n')
    with open(os.path.join(STATIONS, 'SPRINGFIELD-CREDITS.md'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('# Springfield radio credits\n\nWritten by `tools/music/springfield.py`. Changes made: mixed to mono, level matched, silence trimmed.\n'
                'Songs shared with the other stations are credited in [CREDITS.md](CREDITS.md).\n\n| Title | Artist | Credit | Licence | Source |\n|---|---|---|---|---|\n')
        for d in done.values():
            f.write(f'| {d["title"]} | {d["artist"]} | {d["by"].replace("|", "/")} | {d["licence"]} | [page](<{d["page"]}>) |\n')


if __name__ == '__main__':
    {'fetch': fetch, 'stations': stations}[sys.argv[1] if len(sys.argv) > 1 else 'fetch']()
