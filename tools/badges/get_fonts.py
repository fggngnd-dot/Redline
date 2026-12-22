"""Downloads the lettering faces the badges use (all SIL Open Font License) into tools/badges/.fonts.

Only needed to rebuild the badges (tools/badges/build.py, sheet.py): the game ships the letters as
outlines inside the badge packs, never the fonts. Each face comes from the google/fonts repository
on GitHub, pinned to a commit, with its OFL.txt beside it.
"""
import os
import urllib.request

COMMIT = 'main'
FACES = {
    'AlfaSlabOne': 'ofl/alfaslabone/AlfaSlabOne-Regular.ttf', 'Audiowide': 'ofl/audiowide/Audiowide-Regular.ttf',
    'BebasNeue': 'ofl/bebasneue/BebasNeue-Regular.ttf', 'BlackOpsOne': 'ofl/blackopsone/BlackOpsOne-Regular.ttf',
    'Bungee': 'ofl/bungee/Bungee-Regular.ttf', 'Cinzel': 'ofl/cinzel/Cinzel%5Bwght%5D.ttf',
    'GreatVibes': 'ofl/greatvibes/GreatVibes-Regular.ttf', 'Limelight': 'ofl/limelight/Limelight-Regular.ttf',
    'Lobster': 'ofl/lobster/Lobster-Regular.ttf', 'Marcellus': 'ofl/marcellus/Marcellus-Regular.ttf',
    'Michroma': 'ofl/michroma/Michroma-Regular.ttf', 'Orbitron': 'ofl/orbitron/Orbitron%5Bwght%5D.ttf',
    'Oswald': 'ofl/oswald/Oswald%5Bwght%5D.ttf', 'Pacifico': 'ofl/pacifico/Pacifico-Regular.ttf',
    'PlayfairDisplay': 'ofl/playfairdisplay/PlayfairDisplay%5Bwght%5D.ttf', 'PoiretOne': 'ofl/poiretone/PoiretOne-Regular.ttf',
    'RacingSansOne': 'ofl/racingsansone/RacingSansOne-Regular.ttf', 'RussoOne': 'ofl/russoone/RussoOne-Regular.ttf',
    'Saira': 'ofl/saira/Saira%5Bwdth,wght%5D.ttf', 'Yesteryear': 'ofl/yesteryear/Yesteryear-Regular.ttf',
    'ZenDots': 'ofl/zendots/ZenDots-Regular.ttf',
}


def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '.fonts')
    os.makedirs(out, exist_ok=True)
    base = 'https://raw.githubusercontent.com/google/fonts/%s/' % COMMIT
    for name, rel in FACES.items():
        dst = os.path.join(out, name + '.ttf')
        if not os.path.exists(dst):
            urllib.request.urlretrieve(base + rel, dst)
        lic = os.path.join(out, name + '.OFL.txt')
        if not os.path.exists(lic):
            urllib.request.urlretrieve(base + os.path.dirname(rel) + '/OFL.txt', lic)
        print('ok', name)


if __name__ == '__main__':
    main()
