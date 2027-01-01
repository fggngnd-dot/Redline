"""When each sound of a recorded line is said, so a face can say it too.

    python mouths.py line take.wav "Your price, my son." take.mouth    # one line
    blender -b --factory-startup -P mouths.py -- take take.wav "Your price, my son." ../../assets/voice/teo   # and the .flac beside it, named as the game looks for it
    python mouths.py train CORPUS_DIR...                              # remakes sounds.npz
    python mouths.py test TRAIN_DIR TEST_DIR                          # how far off, on a voice it never heard

Give it any recording of a person and the words that are said. The words become sounds through the CMU
Pronouncing Dictionary (cmudict.dict beside this file, downloaded by hand: see README.md), and a small model of
what each sound looks like in a spectrum finds the best moment for each, in order. The game reads the result
(game/src/VoiceFace.cpp) and works out the mouth from it. .flac needs Blender's Python (blender -b -P).

The .mouth file: one line per sound, "start end SOUND loudness", seconds, loudness 0..1 within the line.
"""
import glob
import os
import re
import sys
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
RATE, HOP, WIN, STATES = 16000, 80, 400, 3
SOUNDS = "pau aa ae ah ao aw ax ay b ch d dh eh er ey f g hh ih iy jh k l m n ng ow oy p r s sh t th uh uw v w y z zh".split()


# ---- sound in ----
def read(path):
    """Mono floats at 16 kHz."""
    if path.lower().endswith(".wav"):
        w = wave.open(path); n, c, r = w.getsampwidth(), w.getnchannels(), w.getframerate(); raw = w.readframes(w.getnframes())
        if n == 3: a = np.frombuffer(raw, np.uint8).reshape(-1, 3).astype(np.int32); x = ((a[:, 0] << 8 | a[:, 1] << 16 | a[:, 2] << 24) >> 8) / 2.0 ** 23
        else: x = np.frombuffer(raw, {2: "<i2", 4: "<i4"}[n]) / 2.0 ** (8 * n - 1)
        x = x.reshape(-1, c).mean(1)
    else:
        import aud
        s = aud.Sound(path); r = int(s.specs[0]); x = s.data().mean(1).astype(float)
    if r != RATE:
        F = np.fft.rfft(x); m = int(round(len(x) * RATE / r)); G = np.zeros(m // 2 + 1, complex); k = min(len(F), len(G)); G[:k] = F[:k]; x = np.fft.irfft(G, m) * m / len(x)
    return x


def features(x):
    """13 cepstra and how they change, one row each 5 ms, evened out over the line (so the voice and the room matter less)."""
    x = np.append(x[0], x[1:] - 0.97 * x[:-1]) + 1e-5 * np.random.RandomState(1).randn(len(x)); x = np.pad(x, WIN // 2)
    n = (len(x) - WIN) // HOP + 1; f = x[np.arange(WIN)[None] + HOP * np.arange(n)[:, None]] * np.hamming(WIN)
    P = np.abs(np.fft.rfft(f, 512)) ** 2; mel = lambda h: 1127 * np.log(1 + h / 700.0)                      # noqa: E731
    e = np.linspace(mel(80), mel(7600), 28); h = mel(np.arange(257) * RATE / 512.0)
    bank = np.array([np.clip(np.minimum((h - e[i]) / (e[i + 1] - e[i]), (e[i + 2] - h) / (e[i + 2] - e[i + 1])), 0, None) for i in range(26)])
    L = np.log(P @ bank.T + 1e-8); C = L @ np.cos(np.pi / 26 * (np.arange(26) + 0.5)[:, None] * np.arange(13)[None])
    C = (C - C.mean(0)) / (C.std(0) + 1e-6)
    def change(A, k=3): p = np.pad(A, ((k, k), (0, 0)), "edge"); return sum(j * (p[k + j:len(p) - k + j] - p[k - j:len(p) - k - j]) for j in range(1, k + 1)) / 10
    d = change(C); return np.hstack([C, d, change(d)])


# ---- words to sounds ----
def dictionary():
    D = {}
    for l in open(os.path.join(HERE, "cmudict.dict"), encoding="utf8"):
        w, *p = l.split("#")[0].split(); D.setdefault(re.sub(r"\(\d+\)$", "", w), []).append(["ax" if q == "AH0" else re.sub(r"\d", "", q).lower() for q in p])
    return D


def spell(w):
    """A name the dictionary hasn't got: read off its letters, roughly."""
    pairs = {"ch": "ch", "sh": "sh", "th": "th", "ph": "f", "ng": "ng", "ck": "k", "ee": "iy", "ea": "iy", "oo": "uw", "ou": "aw", "ow": "ow", "ai": "ey", "ay": "ey", "qu": "k w"}
    one = dict(zip("abcdefghijklmnopqrstuvwxyz", "ae b k d eh f g hh ih jh k l m n aa p k r s t ah v w,k_s,y,z".replace(",", " ").split())); out, i = [], 0
    while i < len(w):
        s = pairs.get(w[i:i + 2]); i += 2 if s else 1; s = s or one.get(w[i - 1], ""); out += s.replace("_", " ").split()
    return out


def sounds_of(text, D):
    """[[choices of pronunciation] per word]."""
    out = []
    for w in re.findall(r"[a-z']+", text.lower().replace("\u2019", "'").replace("-", " ")):
        w2 = w.strip("'"); got = D.get(w) or D.get(w2) or (w2.endswith("'s") and [p + ["z"] for p in D.get(w2[:-2], [])])
        if not got: print("not in the dictionary, spelled out:", w); got = [spell(w2)]
        out.append(got)
    return out


# ---- the model: each sound is three moments, each a bell curve over the features ----
def fit(groups):
    M = {}
    allx = np.vstack([np.vstack(v) for v in groups.values()]); whole = np.cov(allx.T)
    for k, v in groups.items():
        X = np.vstack(v); n = len(X); S = (np.cov(X.T) * n + whole * 60) / (n + 60) if n > 2 else whole; S = 0.9 * S + 0.1 * np.diag(np.diag(S))
        M[k] = (X.mean(0), np.linalg.inv(S), -0.5 * np.linalg.slogdet(S)[1])
    return M


def score(M, X, k):
    m, P, c = M[k]; d = X - m; return c - 0.5 * np.einsum("ij,jk,ik->i", d, P, d)


def best_path(M, X, words):
    """[(sound, first frame, end frame)]: every word in order, any pronunciation, a pause between words if there is one."""
    nodes, prev = [], []                                                       # each node one moment of one sound; prev: where it can come from
    def chain(ph, into):
        for p in ph:
            for s in range(STATES): nodes.append((p, s, len(nodes) if s == 0 else nodes[-1][2])); prev.append(list(into)); into = [len(nodes) - 1]
        return into
    ends = chain(["pau"], [-1])
    for alts in words:
        new = [e for a in alts for e in chain(a, ends)]; gap = chain(["pau"], new); ends = new + gap
    cache = {}; T, N = len(X), len(nodes); E = np.empty((N, T))
    for i, (p, s, _) in enumerate(nodes):
        if (p, s) not in cache: cache[p, s] = score(M, X, (p, s))
        E[i] = cache[p, s]
    V = np.full(N, -1e18); back = np.zeros((T, N), np.int32); V[[i for i in range(N) if -1 in prev[i]]] = 0; V += E[:, 0]
    width = max(map(len, prev)); Pm = np.array([[q if q >= 0 else N for q in p] + [N] * (width - len(p)) for p in prev])
    for t in range(1, T):
        W = np.append(V, -1e18); c = W[Pm] - 1.0; j = c.argmax(1); go = c[np.arange(N), j]; stay = V - 0.1
        back[t] = np.where(go > stay, Pm[np.arange(N), j], np.arange(N)); V = np.maximum(go, stay) + E[:, t]
    i = max(ends, key=lambda e: V[e]); path = [i]
    for t in range(T - 1, 0, -1): i = back[t][i]; path.append(i)
    path = path[::-1]; out = []
    for t, i in enumerate(path):
        p, s, first = nodes[i]
        if out and out[-1][3] == first: out[-1][2] = t + 1
        else: out.append([p, t, t + 1, first])
    return [(p, a, b) for p, a, b, _ in out], path, nodes


def corpus(folder):
    say = dict(re.findall(r'\(\s*(\S+)\s+"(.*)"\s*\)', open(os.path.join(folder, "etc", "txt.done.data")).read())); got = []
    for f in sorted(glob.glob(os.path.join(folder, "wav", "*.wav"))):
        n = os.path.basename(f)[:-4]; lab, t0 = [], 0.0
        if n not in say: continue
        for l in open(os.path.join(folder, "lab", n + ".lab")):
            q = l.split()
            if len(q) == 3: lab.append((q[2].replace("ssil", "pau"), t0, float(q[0]))); t0 = float(q[0])
        got.append((n, features(read(f)), say[n], lab))
    return got


def train(lines, D, rounds=3):
    G = {}
    for _, X, _, lab in lines:                                                 # first from the corpus's own labels, each sound cut in three
        for p, a, b in lab:
            c = np.linspace(a, b, STATES + 1) * RATE / HOP
            for s in range(STATES): x = X[int(c[s]):max(int(c[s + 1]), int(c[s]) + 1)]; p in SOUNDS and len(x) and G.setdefault((p, s), []).append(x)
    for p in SOUNDS:                                                           # one it never says: its nearest neighbour
        for s in range(STATES): G.setdefault((p, s), G.get(({"zh": "sh", "oy": "ao", "ax": "ah", "uh": "ax"}.get(p, "ax"), s)))
    M = fit(G)
    for _ in range(rounds):                                                    # then from where it finds them itself
        G = {}
        for _, X, text, _ in lines:
            _, path, nodes = best_path(M, X, sounds_of(text, D))
            for t, i in enumerate(path): G.setdefault(nodes[i][:2], []).append(X[t:t + 1])
        M.update(fit({k: v for k, v in G.items() if len(v) > 40}))
    return M


def line(take, text, out=None):
    Z = np.load(os.path.join(HERE, "sounds.npz")); M = {(p, s): (Z["m"][i, s], Z["P"][i, s], Z["c"][i, s]) for i, p in enumerate(SOUNDS) for s in range(STATES)}
    x = read(take); got, _, _ = best_path(M, features(x), sounds_of(text, dictionary()))
    p = np.pad(x, WIN // 2); loud = lambda a, b: np.sqrt((p[a * HOP:b * HOP + WIN] ** 2).mean()); L = np.array([loud(a, b) for _, a, b in got])  # noqa: E731
    vowels = np.array([q[0] in "aeiou" for q, _, _ in got]); top = np.percentile(L[vowels], 90); L = np.clip(L / top, 0, 1)
    rows = ["%.3f %.3f %s %.2f" % (a * HOP / RATE, b * HOP / RATE, q, l) for (q, a, b), l in zip(got, L)]
    if out: open(out, "w", newline="\n").write("# %s\n" % text + "\n".join(rows) + "\n")
    return rows


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    if a[0] == "line": print("\n".join(line(*a[1:])))
    if a[0] == "take":
        import aud
        slot = re.sub(r"[^a-z0-9]+", "_", a[2].lower().replace("'", "").replace("\u2019", "")).strip("_")[:48].rstrip("_"); os.makedirs(a[3], exist_ok=True); s = aud.Sound(a[1])
        s.write(os.path.join(a[3], slot + ".flac"), 48000, 1, aud.FORMAT_S16, aud.CONTAINER_FLAC, aud.CODEC_FLAC); line(a[1], a[2], os.path.join(a[3], slot + ".mouth")); print("take:", slot)
    if a[0] == "train":
        D = dictionary(); M = train([l for d in a[1:] for l in corpus(d)], D); g = lambda k: np.array([[M[p, s][k] for s in range(STATES)] for p in SOUNDS], "f4")  # noqa: E731
        np.savez_compressed(os.path.join(HERE, "sounds.npz"), m=g(0), P=g(1), c=g(2)); print("sounds.npz", os.path.getsize(os.path.join(HERE, "sounds.npz")))
    if a[0] == "test":
        D = dictionary(); M = train(corpus(a[1]), D); off, lips = [], []
        for n, X, text, lab in corpus(a[2]):
            got, _, _ = best_path(M, X, sounds_of(text, D)); mid = [(p, (s + e) / 2 * HOP / RATE) for p, s, e in got]
            for p, s, e in lab:
                c = [abs(t - (s + e) / 2) for q, t in mid if q == p]
                if p != "pau" and c: off.append(min(c)); p in "m b p f v" and lips.append(min(c))
        for k, v in (("all sounds", off), ("m b p f v", lips)): v = np.array(v) * 1000; print("%s: %d, middle off by %.0f ms at the median, 90%% within %.0f ms, %.1f%% beyond 80 ms" % (k, len(v), np.median(v), np.percentile(v, 90), 100 * (v > 80).mean()))
