"""Lip sync files for recorded voice lines, with Rhubarb Lip Sync (MIT).

    python tools/voice/make_lips.py TAKES.csv [--rhubarb PATH]

TAKES.csv has a header and one row per recorded take:

    file,cast,text
    takes/teo_0001.wav,teo,"Varrano's trucks fill up on 79th."

For each take it runs Rhubarb on the WAV (with the script line as its
dialog file, which makes it much more accurate) and writes
assets/voice/<cast>/<name>.lip, where <name> is a hash of the words
(the same as MissionVoice::lipName in game/src/story/MissionVoice.cpp).
The game reads that file while the line plays (voice/LipSync.h) instead of
guessing the mouth shapes from the sound. The .lip files are small text
files: commit them, so a fresh clone has them without Rhubarb.

Rhubarb is downloaded from its GitHub releases into tools/voice/.rhubarb
the first time (Windows or Linux build), unless --rhubarb points at one.
"""
import argparse
import csv
import io
import os
import platform
import stat
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

VERSION = '1.14.0'
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def lip_name(text):
    """FNV-1a over the lower-cased letters and digits (MissionVoice::lipName)."""
    h = 1469598103934665603
    for c in text:
        if c.isascii() and c.isalnum():
            h ^= ord(c.lower())
            h = (h * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return '%016x' % h


def find_rhubarb():
    system = 'Windows' if platform.system() == 'Windows' else 'macOS' if platform.system() == 'Darwin' else 'Linux'
    folder = os.path.join(HERE, '.rhubarb', VERSION)
    exe = 'rhubarb.exe' if system == 'Windows' else 'rhubarb'
    for dirpath, _dirs, files in os.walk(folder):
        if exe in files:
            return os.path.join(dirpath, exe)
    url = ('https://github.com/DanielSWolf/rhubarb-lip-sync/releases/download/v%s/Rhubarb-Lip-Sync-%s-%s.zip'
           % (VERSION, VERSION, system))
    print('Downloading', url)
    data = urllib.request.urlopen(url).read()
    zipfile.ZipFile(io.BytesIO(data)).extractall(folder)
    for dirpath, _dirs, files in os.walk(folder):
        if exe in files:
            path = os.path.join(dirpath, exe)
            os.chmod(path, os.stat(path).st_mode | stat.S_IEXEC)
            return path
    sys.exit('rhubarb not found in the download')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('takes')
    ap.add_argument('--rhubarb')
    ap.add_argument('--out', default=os.path.join(ROOT, 'assets', 'voice'))
    args = ap.parse_args()
    rhubarb = args.rhubarb or find_rhubarb()
    base = os.path.dirname(os.path.abspath(args.takes))
    with open(args.takes, newline='', encoding='utf-8') as f:
        rows = list(csv.DictReader(f))
    for row in rows:
        wav = row['file'] if os.path.isabs(row['file']) else os.path.join(base, row['file'])
        cast, text = row['cast'].strip(), row['text'].strip()
        out_dir = os.path.join(args.out, cast)
        os.makedirs(out_dir, exist_ok=True)
        out = os.path.join(out_dir, lip_name(text) + '.lip')
        with tempfile.NamedTemporaryFile('w', suffix='.txt', delete=False, encoding='utf-8') as dialog:
            dialog.write(text)
        try:
            subprocess.run([rhubarb, '-q', '-f', 'tsv', '--extendedShapes', 'GHX', '-d', dialog.name, '-o', out, wav],
                           check=True)
        finally:
            os.unlink(dialog.name)
        print('%-40s -> %s' % (os.path.basename(wav), os.path.relpath(out, ROOT)))


if __name__ == '__main__':
    main()
