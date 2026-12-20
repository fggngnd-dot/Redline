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
The previews are the high-quality OGG previews Freesound serves through its API (the key stays in
the environment and is never written anywhere).
"""
import json, os, subprocess, sys, time, urllib.parse, urllib.request
import numpy as np

SR = 44100
UA = {'User-Agent': 'redline-sound-tool'}
OUT = os.path.join(os.path.dirname(__file__), '..', '..', 'assets', 'sounds', 'pool')
IDS = [62331, 539854, 443067, 42365, 42364, 441857, 443066, 204187, 62455, 540132]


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
    print('clicks', len(clicks), 'cues', len(cues), 'darts', len(darts))
    for i in IDS:
        m = meta[str(i)]
        print(f"| pool | [{m['name']}]({m['url']}) | {m['username']} | CC0 |")


main()
