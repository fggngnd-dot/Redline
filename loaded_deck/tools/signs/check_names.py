"""Checks the sign names in assets/data/signs.txt.

    python -I check_names.py <signs.txt> <JMdict_e.gz> [<register.zip>]

Readings: each name must split into words JMdict lists with that reading (first sound of a
later word may be voiced, as in tokei -> sakasa-dokei). What doesn't split is printed for a human.
Names: with Japan's corporate register (https://www.houjin-bangou.nta.go.jp/download/zenken/,
the nationwide Unicode CSV zip), no name, and no name without its trade word, may be registered.
Neither file is kept in the repository.
JMdict is the property of the Electronic Dictionary Research and Development Group.
"""
import csv
import gzip
import io
import re
import sys
import unicodedata
import zipfile

VOICED = str.maketrans("かきくけこさしすせそたちつてとはひふへほ", "がぎぐげござじずぜぞだぢづでどばびぶべぼ")
# Words in front of a name that say what the shop is.
TRADES = ("バー キャバレー 純喫茶 名曲喫茶 ジャズ喫茶 喫茶 クラブ サロン やきとり すし ふぐ うなぎ とんかつ 天ぷら 中華そば そば ビヤホール パチンコ "
          "麻雀 ボウリング 玉突 ホテル 旅館 質 映画 寄席 テーラー 真珠 楽器 レコード 果物 和菓子 玩具 理髪 パン 食堂 船具").split()

# Right, but beyond a word-by-word split. Each was read by hand.
KNOWN = {
    "hyakkan_store": "hyaku + kan is said hyakkan (as in the dictionary's hyakkaten)",
    "tobasare_hats": "tobasare is the passive of tobasu, to blow away",
}


def hira(text):
    return "".join(chr(ord(c) - 0x60) if "ァ" <= c <= "ヶ" else c for c in text)


def load_words(path):
    words = {}
    xml = gzip.open(path, "rt", encoding="utf8").read()
    for entry in re.findall(r"<entry>(.*?)</entry>", xml, re.S):
        readings = [hira(r) for r in re.findall(r"<reb>(.*?)</reb>", entry)]
        for word in re.findall(r"<keb>(.*?)</keb>", entry) + re.findall(r"<reb>(.*?)</reb>", entry):
            words.setdefault(word, set()).update(readings)
    return words


def split(name, reading, words, first=True):
    """The fewest dictionary words that spell the name with this reading, or None."""
    if not name:
        return [] if not reading else None
    best = None
    for n in range(len(name), 0, -1):
        part = name[:n]
        options = set(words.get(part, ()))
        if all("ぁ" <= c <= "ヶ" or c == "ー" for c in part):
            options.add(hira(part))
        for r in options:
            forms = {r} if first else {r, r[0].translate(VOICED) + r[1:]}
            for form in forms:
                if reading.startswith(form):
                    rest = split(name[n:], reading[len(form):], words, False)
                    if rest is not None and (best is None or len(rest) + 1 < len(best)):
                        best = [f"{part}={form}"] + rest
    return best


def main(signs, jmdict, register=None):
    names = []
    for line in open(signs, encoding="utf8"):
        if line.startswith("sign "):
            f = line[5:].strip().split("|")
            names.append((f[0], f[1], f[2]))
    words, bad = load_words(jmdict), 0
    for ident, name, reading in names:
        parts = split(name, hira(reading), words)
        fine = parts or ident in KNOWN
        print(f"{'ok  ' if fine else 'LOOK'} {ident}: {name} ({reading})  {' + '.join(parts) if parts else KNOWN.get(ident, '')}")
        bad += not fine
    if register:
        want = {}
        for ident, name, _ in names:
            if ident.startswith("w_"):
                continue
            want[name] = ident
            for trade in TRADES:
                if name.startswith(trade) and len(name) > len(trade):
                    want[name[len(trade):]] = ident
                    break
        kind = re.compile(r"(株式|有限|合同|合資|合名)会社|(一般|公益)(社団|財団)法人|[\s・]")
        archive, total = zipfile.ZipFile(register), 0
        for member in archive.namelist():
            if member.endswith(".csv"):
                for row in csv.reader(io.TextIOWrapper(archive.open(member), "utf8")):
                    total += 1
                    core = kind.sub("", unicodedata.normalize("NFKC", row[6]))
                    if core in want:
                        print(f"TAKEN {want[core]}: {core} is {row[6]}, {row[9]}{row[10]}")
                        bad += 1
        print(f"{len(want)} names against {total} registered bodies")
    print("all fine" if not bad else f"{bad} to look at")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
