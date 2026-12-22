"""Builds the Fathom Club kit (casino furniture and ship fittings) in Blender, headless.

    blender -b -P make_fathom_kit.py --                      everything
    blender -b -P make_fathom_kit.py -- roulette_bowl bar    only these texture sets, then the kit
    blender -b -P make_fathom_kit.py -- --pack               only gather what is already baked

Options: --size 2048 (texture size), --samples 32, --cache <folder> (default: build/fathom_kit),
--out <folder> (default: loaded_deck/assets/models).

Writes fathom_kit.gltf + .bin, three textures per set (<set>_color, _normal, _arm: ambient
occlusion, roughness, metalness) and fathom_kit.json: where everything goes (pivots,
wheel and reel positions, the printed bets' rectangles). All shapes, artwork and
surfaces are made here by code; the only outside files are the four openly licensed
typefaces in fonts/. Preview renders: preview_fathom_kit.py.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

from fk_build import build  # noqa: E402
from fk_kit import SETS  # noqa: E402
import fk_wheel, fk_tables, fk_machines, fk_bar, fk_ship  # noqa: E402,F401,E401

build("fathom_kit", SETS, "Loaded Deck, Fathom Club kit: sizes, pivots and printed positions.", "make_fathom_kit.py")
