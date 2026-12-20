#!/usr/bin/env python3
"""Fetches the real recorded instruments the score is rendered from (audio A5).

Two public-domain (CC0 1.0) sample libraries by Versilian Studios, only the
folders the score uses (a sparse git checkout, ~2 GB):
  VSCO 2 Community Edition  https://github.com/sgossner/VSCO-2-CE
  VCSL                      https://github.com/sgossner/VCSL

    python3 tools/music/fetch_samples.py DIR

The game never needs these: the rendered stems are committed in assets/sounds/score.
"""
import os, subprocess, sys

FOLDERS = {
    'VSCO-2-CE': ['Strings/Cello Section/spic/', 'Strings/Cello Section/susvib/', 'Strings/Solo Contrabass/Pizz/',
                  'Strings/Solo Contrabass/SusVib/', 'Strings/Violin Section/Spic/', 'Strings/Violin Section/Trem/',
                  'Strings/Violin Section/susVib/', 'Brass/F Horn/sus/', 'Brass/Tenor Trombone/', 'Brass/Trumpet/stac/',
                  'Brass/Tuba/', 'Percussion/Timpani/',
                  # A8 exploring cues:
                  'Strings/Harp/', 'Strings/Viola Section/susvib/', 'Strings/Viola Section/pizz/', 'Strings/Cello Section/trem/',
                  'Strings/Cello Section/pizzT/', 'Strings/Solo Contrabass/Trem/', 'Strings/Solo Violin/Arco Vib/',
                  'Percussion/Marimba/', 'Percussion/Glock/', 'LICENSE'],
    'VCSL': ['Membranophones/Struck Membranophones/Tom 1/', 'Membranophones/Struck Membranophones/Tom 2/',
             'Membranophones/Struck Membranophones/Snare Drum, Modern 1/', 'Membranophones/Struck Membranophones/Bass Drum 1/',
             'Idiophones/Struck Idiophones/Hi-Hat Cymbal/', 'Idiophones/Struck Idiophones/Suspended Cymbal 1/',
             'Idiophones/Struck Idiophones/Clash Cymbals 1/', 'Chordophones/Zithers/Grand Piano, Steinway B/',
             # A8 exploring cues:
             'Idiophones/Struck Idiophones/Vibraphone/', 'Idiophones/Struck Idiophones/Tubular Bells 1/',
             'Idiophones/Struck Idiophones/Shaker, Small/', 'Idiophones/Struck Idiophones/Gong 1/',
             'Idiophones/Struck Idiophones/Mark Trees/', 'Aerophones/Reed Aerophones/Tenor Saxophone/',
             'Electrophones/TX81Z/FM Piano/', 'Membranophones/Other Membranophones/Ocean Drum/',
             'Membranophones/Struck Membranophones/Snare Drum, Rope Tension/',
             # A9 stealth and fight cues:
             'Idiophones/Struck Idiophones/Woodblock/', 'Idiophones/Struck Idiophones/Claves/',
             'Idiophones/Struck Idiophones/Slit Drum/', 'Idiophones/Struck Idiophones/Anvil/',
             'Idiophones/Struck Idiophones/Brake Drum/', 'Idiophones/Struck Idiophones/Xylophone/',
             'Idiophones/Struck Idiophones/Cajon/', 'Idiophones/Struck Idiophones/Claps/',
             'Idiophones/Struck Idiophones/Ratchet/', 'Membranophones/Struck Membranophones/Frame Drum/',
             'Membranophones/Struck Membranophones/Bass Drum 2/', 'Membranophones/Struck Membranophones/Darbuka/',
             'Membranophones/Struck Membranophones/Snare Drum, Modern 2/', 'LICENSE'],
}


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/.cache/redline-instruments')
    os.makedirs(root, exist_ok=True)
    for repo, folders in FOLDERS.items():
        path = os.path.join(root, repo)
        if not os.path.isdir(os.path.join(path, '.git')):
            subprocess.run(['git', 'clone', '--filter=blob:none', '--no-checkout', '--depth', '1',
                            f'https://github.com/sgossner/{repo}.git', path], check=True)
        subprocess.run(['git', '-C', path, 'sparse-checkout', 'init', '--no-cone'], check=True)
        subprocess.run(['git', '-C', path, 'sparse-checkout', 'set'] + ['/' + f for f in folders], check=True)
        subprocess.run(['git', '-C', path, 'checkout', 'HEAD'], check=True)
        print(repo, 'ready in', path)


if __name__ == '__main__':
    main()
