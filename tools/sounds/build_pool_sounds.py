"""Cuts the bar pool sounds (assets/sounds/pool/*.flac) out of CC0 Freesound recordings of real
tables (gigs J7: activities/Pool.h). Only cut, faded and levelled; nothing is synthesised.

    FREESOUND_API_KEY=... python3 tools/sounds/build_pool_sounds.py [--cache DIR]

  pool/click_*   ball on ball: single knocks out of "Pool balls.wav" (bsumusictech, 62331),
                 "billiard ball clack" (Za-Games, 539854) and "Pool_Table_Ball_Hit" (AmberdeMeillon, 443067)
  pool/cue_*     the tip on the cue ball: "pool-ball-strike.wav" (mccarthy@bedmas.com, 42365)
  pool/cushion_* a ball off the rail: "pool-ball-bounce-off-rail.wav" (mccarthy@bedmas.com, 42364)
  pool/pocket_*  a ball dropping and running down the return: "B_1 pool ball falling.wav" (Yarmonics, 441857),
                 the sink at the end of "Pool_Table_Ball_Hit_Sink" (AmberdeMeillon, 443066)
  pool/break     "pool_break.wav" (reg7783, 204187)
  pool/dart_*    darts thudding into a bristle board: "dart hits.wav" (bsumusictech, 62455), "Darts.wav" (aidansamuel, 540132)
  pool/slide_*   a shuffleboard weight running down the board: the steadiest stretch of "Metal object sliding on
                 wood surface" (dynamique, 368654), dying away the way the weight slows
  pool/clack_*   weight on weight: "small-metal-hit-01/02/03" (newagesoup, 337854, 337851, 337852)
  pool/gutter_*  a weight dropping into the alley: "Small_Hard_Lay_Down_Wood_Table_02/11" (Joao_Janz, 552609, 552449)
  pool/cupshake_* five dice rattling in a closed cup: "Dice (6) shake in cup.wav" (2BACH, 185972)
  pool/cupslam_*  the cup slammed down: "Dice (6) slam on felt.wav", "Dice (3) slam on felt.wav" (2BACH, 185973, 185977)
  pool/bagboard_* a bag landing on a plywood deck (bags/cornhole): "FX_MARBLES_BAG_DROP_ON_WOOD.wav" (Olichite, 238886),
                  "Bag of pistachio shells - drops on wood (dry/close)" (Zabuhailo, 871411): pellet bags on wood
  pool/bagground_* a bag coming down in the grass: the drop in "sandbag pick up and drop.wav" (launchsite, 623691)
  pool/chess_*    park chess: wooden pieces set down and knocked off, "Chess Pieces Move (Close)" (JJTaynos, 733927);
                  the clock's button, "CLOCK PRESS Close-T001" (JJTaynos, 733930)
  pool/golf_putt_* a putter on a golf ball: "Minigolf putt, right into the hole!" (pfranzen, 512505), "Golf Ball Putt.wav" (lmbubec, 119451)
  pool/golf_cup_*  the ball dropping into the cup: the end of 512505, "Golf ball in hole.wav" (Scottrex05, 593482)
  pool/golf_splash a ball into the water: "Rock In Water Splash-Plop 1.aif" (jc144940, 178735)
  pool/bat_*       bat on ball in the cages: "Softball/Baseball Hit" (bowlingballout, 860786), "Bat Hit 1 FF103.aif" (martinimeniscus, 162863)
  pool/kart_idle   a rental kart's 6.5 hp four-stroke ticking over (a loop): the steady stretch after the second pull of
                   "Go kart start.wav" (Hanbaal, 178666); pitched up with the revs in the game
  pool/kart_track  karts lapping an outdoor track, heard from above it (a loop): "Go Kart Racing Outdoors - Constant
                   Traffic - Sparse Crowd Noise.wav" (OverlookHotelRecords, 317470)
  pool/kart_tyres_* a kart into the tyre wall: single hits from "Punching rubber tire.WAV" (DDT197, 445781)
  pool/skate_roll   a board rolling on smooth concrete (a loop): "skateboard rolling 1" (FOSSarts, 740123)
  pool/skate_pop_*  the tail snapping for an ollie, and pool/skate_land_* the four wheels coming back down: the two
                    halves of "Skateboard Ollie Interior 1 (1)/(2)/(3)" (Sheyvan, 568406, 568405, 568404)
  pool/skate_grind  trucks grinding a rail (a loop): the long grind in "Skateboarding Rail Slide" (C-V, 845524)
  pool/skate_lock_* trucks locking onto a rail: the hits in "skateboard grinding on metal rail.wav" (21100495, 655371)
The previews are the high-quality OGG previews Freesound serves through its API (the key stays in
the environment and is never written anywhere).
"""
import json, os, subprocess, sys, time, urllib.parse, urllib.request
import numpy as np

SR = 44100
UA = {'User-Agent': 'redline-sound-tool'}
OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'assets', 'sounds', 'pool')
IDS = [62331, 539854, 443067, 42365, 42364, 441857, 443066, 204187, 62455, 540132, 368654, 337851, 337854, 337852, 552609, 552449, 185972, 185973, 185977, 238886, 871411, 623691, 733927, 733930, 512505, 119451, 593482, 178735, 860786, 162863, 178666, 317470, 445781, 740123, 568404, 568405, 568406, 845524, 655371]


def api(path, params, key):
    url = 'https://freesound.org/apiv2/' + path + '?' + urllib.parse.urlencode(dict(params, token=key))
    for attempt in range(5):
        try:
            return json.load(urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60))
        except Exception as e:
            print('  retry', e)
            time.sleep(8 + attempt * 5)
    raise RuntimeError(path)


def fetch(cache, key):
    meta_path = os.path.join(cache, 'meta.json')
    meta = json.load(open(meta_path)) if os.path.exists(meta_path) else {}
    need = [i for i in IDS if str(i) not in meta or not os.path.exists(os.path.join(cache, f'{i}.ogg'))]
    if need:
        r = api('search/text/', {'filter': 'id:(' + ' OR '.join(map(str, need)) + ')', 'page_size': 30,
                                 'fields': 'id,name,license,username,url,previews'}, key)
        for s in r['results']:
            data = urllib.request.urlopen(urllib.request.Request(s['previews']['preview-hq-ogg'], headers=UA), timeout=60).read()
            open(os.path.join(cache, f"{s['id']}.ogg"), 'wb').write(data)
            meta[str(s['id'])] = {k: s[k] for k in ('name', 'license', 'username', 'url')}
            print('  got', s['id'], s['name'])
        json.dump(meta, open(meta_path, 'w'), indent=1)
    for i in IDS:
        if 'zero' not in meta[str(i)]['license']:
            raise SystemExit(f'{i}: not CC0')
    return meta


def load(cache, i):
    raw = subprocess.run(['ffmpeg', '-v', 'quiet', '-i', os.path.join(cache, f'{i}.ogg'), '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(np.float64)


def save(name, x, peak=0.8):
    x = x * (peak / max(1e-6, float(np.abs(x).max())))
    path = os.path.join(OUT, name + '.flac')
    subprocess.run(['ffmpeg', '-v', 'quiet', '-y', '-f', 'f32le', '-ar', str(SR), '-ac', '1', '-i', '-', '-sample_fmt', 's16', path],
                   input=x.astype(np.float32).tobytes(), check=True)


def fade(x, head=0.002, tail=0.05):
    h, t = max(1, int(head * SR)), max(1, int(tail * SR))
    x = x.copy()
    x[:h] *= np.linspace(0.0, 1.0, h)
    x[-t:] *= np.linspace(1.0, 0.0, t) ** 2
    return x


def onsets(x, thresh=0.05, gap=0.08):
    """Clean single knocks: an attack well above the 8 ms before it, nothing else for `gap` after."""
    hop = int(SR * 0.002)
    n = len(x) // hop
    e = np.sqrt((x[:n * hop].reshape(n, hop) ** 2).mean(axis=1))
    e = e / max(1e-9, e.max())
    out, last = [], -1000
    for i in range(4, n):
        if e[i] > thresh and e[i] > 3.0 * e[i - 4:i].max() and i - last > gap / 0.002:
            out.append((i * hop, e[i]))
            last = i
    return out


def knocks(x, length=0.16, keep=6, thresh=0.05):
    found = []
    for (at, level) in onsets(x, thresh):
        a = max(0, at - int(0.003 * SR))
        seg = x[a:a + int(length * SR)]
        if len(seg) < int(length * SR):
            continue
        # One knock: most of the energy in the first 40 ms.
        head = float((seg[:int(0.04 * SR)] ** 2).sum()) / max(1e-12, float((seg ** 2).sum()))
        if head > 0.6:
            found.append((level, fade(seg)))
    found.sort(key=lambda f: -f[0])
    return [f[1] for f in found[:keep]]


def first_hit(x, length, thresh=0.1):
    """A recording of one hit: from just before its attack, `length` seconds, faded."""
    o = onsets(x, thresh)
    a = max(0, (o[0][0] if o else 0) - int(0.003 * SR))
    return fade(x[a:a + int(length * SR)], tail=min(0.1, length * 0.4))


def main():
    key = os.environ.get('FREESOUND_API_KEY', '')
    cache = sys.argv[sys.argv.index('--cache') + 1] if '--cache' in sys.argv else '/tmp/pool_sound_cache'
    os.makedirs(cache, exist_ok=True)
    os.makedirs(OUT, exist_ok=True)
    if not key and not all(os.path.exists(os.path.join(cache, f'{i}.ogg')) for i in IDS):
        raise SystemExit('Set FREESOUND_API_KEY (https://freesound.org/apiv2/apply) to download the recordings')
    meta = fetch(cache, key)
    clicks = knocks(load(cache, 62331), keep=4) + knocks(load(cache, 539854), keep=1) + knocks(load(cache, 443067), keep=2)
    for k, c in enumerate(clicks[:6]):
        save(f'click_{k + 1}', c, 0.8)
    cues = knocks(load(cache, 42365), length=0.2, keep=2, thresh=0.1)
    for k, c in enumerate(cues):
        save(f'cue_{k + 1}', c, 0.7)
    rail = load(cache, 42364)
    save('cushion_1', fade(rail[:int(0.45 * SR)], tail=0.12), 0.75)
    fall = load(cache, 441857)
    save('pocket_1', fade(fall, tail=0.15), 0.7)
    sink = load(cache, 443066)
    last = onsets(sink, 0.08)
    if last:
        a = max(0, last[-1][0] - int(0.01 * SR))
        save('pocket_2', fade(sink[a:a + int(1.2 * SR)], tail=0.3), 0.7)
    brk = load(cache, 204187)
    o = onsets(brk, 0.2)
    a = max(0, (o[0][0] if o else 0) - int(0.01 * SR))
    save('break', fade(brk[a:a + int(2.5 * SR)], tail=0.6), 0.85)
    darts = knocks(load(cache, 62455), length=0.22, keep=3, thresh=0.08) + knocks(load(cache, 540132), length=0.22, keep=2, thresh=0.08)
    for k, d in enumerate(darts):
        save(f'dart_{k + 1}', d, 0.75)
    # Shuffleboard: the slide is the loudest steady 4 s of the scrape, faded by the weight's slowing
    # (an even deceleration: speed, and so loudness, falls in a straight line to the stop).
    scrape = load(cache, 368654)
    win = int(4.0 * SR)
    hop = int(0.25 * SR)
    best, bestScore = 0, -1.0
    for a in range(0, len(scrape) - win, hop):
        seg = scrape[a:a + win]
        r = np.sqrt((seg.reshape(-1, int(0.1 * SR))[:, :] ** 2).mean(axis=1)) if win % int(0.1 * SR) == 0 else None
        if r is None:
            continue
        score = float(r.mean()) / (1.0 + 4.0 * float(r.std() / max(1e-9, r.mean())))  # loud and even
        if score > bestScore:
            best, bestScore = a, score
    slide = scrape[best:best + win] * np.linspace(1.0, 0.0, win) ** 0.7
    save('slide_1', fade(slide, head=0.03, tail=0.3), 0.7)
    clacks = []
    for i in (337854, 337851, 337852):
        clacks.append(first_hit(load(cache, i), 0.3))
    for k, c in enumerate(clacks):
        save(f'clack_{k + 1}', c, 0.75)
    drops = []
    for i in (552609, 552449):
        drops.append(first_hit(load(cache, i), 0.4))
    for k, d in enumerate(drops):
        save(f'gutter_{k + 1}', d, 0.75)
    # Bar dice: a second or so of steady rattle, and the slams (each a hit and the dice settling under the cup).
    rattle = load(cache, 185972)
    for k in range(2):
        a = int((2.0 + k * 3.0) * SR)
        save(f'cupshake_{k + 1}', fade(rattle[a:a + int(1.1 * SR)], head=0.04, tail=0.25), 0.6)
    slams = 0
    for i in (185973, 185977):
        x = load(cache, i)
        for (at, level) in onsets(x, 0.3, gap=0.8)[:2]:
            a = max(0, at - int(0.005 * SR))
            slams += 1
            save(f'cupslam_{slams}', fade(x[a:a + int(0.7 * SR)], tail=0.25), 0.8)
    print('slams', slams)
    bagboards = []
    for i in (238886, 871411):
        x = load(cache, i)
        for (at, level) in onsets(x, 0.25, gap=0.6)[:3]:
            a = max(0, at - int(0.004 * SR))
            bagboards.append(fade(x[a:a + int(0.45 * SR)], tail=0.15))
    for k, b in enumerate(bagboards):
        save(f'bagboard_{k + 1}', b, 0.8)
    g = load(cache, 623691)
    o = onsets(g, 0.3, gap=0.4)
    a = max(0, (o[-1][0] if o else 0) - int(0.004 * SR))  # the drop comes after the pick-up
    save('bagground_1', fade(g[a:a + int(0.5 * SR)], tail=0.2), 0.75)
    print('bagboards', len(bagboards))
    # Chess: single piece set-downs (the loudest clean knocks are the captures, the rest plain moves), clock presses.
    pieces = knocks(load(cache, 733927), length=0.25, keep=7, thresh=0.06)
    for k, c in enumerate(pieces[:2]):
        save(f'chess_capture_{k + 1}', c, 0.8)
    for k, c in enumerate(pieces[2:]):
        save(f'chess_piece_{k + 1}', c, 0.7)
    presses = knocks(load(cache, 733930), length=0.25, keep=3, thresh=0.06)
    for k, c in enumerate(presses):
        save(f'chess_clock_{k + 1}', c, 0.7)
    print('chess pieces', len(pieces), 'clock presses', len(presses))
    # Mini golf.
    mg = load(cache, 512505)
    o = onsets(mg, 0.15, gap=0.3)
    print('minigolf onsets', [(round(a / SR, 2), round(l, 2)) for a, l in o])
    save('golf_putt_1', fade(mg[max(0, o[0][0] - int(0.003 * SR)):][:int(0.3 * SR)], tail=0.12), 0.75)
    a = max(0, o[1][0] - int(0.005 * SR))  # the drop and its rattle round the cup
    save('golf_cup_1', fade(mg[a:a + int(1.0 * SR)], tail=0.3), 0.75)
    save('golf_putt_2', first_hit(load(cache, 119451), 0.3), 0.75)
    hole = load(cache, 593482)
    oh = onsets(hole, 0.2, gap=0.5)
    print('hole onsets', [(round(a / SR, 2), round(l, 2)) for a, l in oh])
    a = max(0, (oh[0][0] if oh else 0) - int(0.005 * SR))
    save('golf_cup_2', fade(hole[a:a + int(0.9 * SR)], tail=0.3), 0.75)
    save('golf_splash', first_hit(load(cache, 178735), 1.2, 0.15), 0.75)
    # Batting cages: the crack of the bat.
    bats = [first_hit(load(cache, 860786), 0.35, 0.2), first_hit(load(cache, 162863), 0.35, 0.2)]
    for k, b in enumerate(bats):
        save(f'bat_{k + 1}', b, 0.85)
    print('bats', len(bats))
    # Go-karts: the engine at idle and the track's bed as seamless loops, the tyre wall's thump.
    def loop(x, xfade):
        n = int(xfade * SR)
        t = np.linspace(0, 1, n)
        body = x[:-n].copy()
        body[:n] = body[:n] * np.sin(t * np.pi / 2) + x[-n:] * np.cos(t * np.pi / 2)
        return body
    idle = load(cache, 178666)
    save('kart_idle', loop(idle[int(8.0 * SR):int(30.0 * SR)], 0.4), 0.7)
    bed = load(cache, 317470)
    save('kart_track', loop(bed[int(14.0 * SR):int(44.0 * SR)], 1.5), 0.7)
    tyres = knocks(load(cache, 445781), length=0.4, keep=6, thresh=0.1)
    for k, c in enumerate(tyres):
        save(f'kart_tyres_{k + 1}', c, 0.85)
    print('tyres', len(tyres))
    # Skateboarding: the roll as a loop, each ollie recording split at the landing into the pop and the
    # landing, the grind as a loop, the trucks' clank locking onto the rail.
    roll = load(cache, 740123)
    save('skate_roll', loop(roll[int(0.25 * SR):int(2.3 * SR)], 0.25), 0.7)
    for k, i in enumerate([568406, 568405, 568404]):
        x = load(cache, i)
        o = onsets(x, 0.2, gap=0.2)
        land_at = next((a for (a, lv) in o if a > int(0.2 * SR)), int(0.33 * SR))
        save(f'skate_pop_{k + 1}', fade(x[:land_at - int(0.01 * SR)], tail=0.04), 0.85)
        a = max(0, land_at - int(0.004 * SR))
        save(f'skate_land_{k + 1}', fade(x[a:a + int(0.45 * SR)], tail=0.15), 0.85)
    grind = load(cache, 845524)
    save('skate_grind', loop(grind[int(3.6 * SR):int(7.4 * SR)], 0.3), 0.7)
    rail = load(cache, 655371)
    locks = [first_hit(rail[int(0.2 * SR):int(1.4 * SR)], 0.5, 0.3), first_hit(rail[int(11.6 * SR):int(12.9 * SR)], 0.5, 0.3)]
    for k, c in enumerate(locks):
        save(f'skate_lock_{k + 1}', c, 0.8)
    print('skate', 'pop/land 3, locks', len(locks))
    print('clicks', len(clicks), 'cues', len(cues), 'darts', len(darts), 'clacks', len(clacks), 'drops', len(drops))
    for i in IDS:
        m = meta[str(i)]
        print(f"| pool | [{m['name']}]({m['url']}) | {m['username']} | CC0 |")


main()
