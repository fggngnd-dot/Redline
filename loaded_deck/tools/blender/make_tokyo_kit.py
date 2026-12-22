"""Builds the Tokyo kit (the rooms ashore, the ship's piano, the kabufuda) in Blender, headless.

    blender -b -P make_tokyo_kit.py --                   everything
    blender -b -P make_tokyo_kit.py -- den_things piano  only these texture sets, then the kit
    blender -b -P make_tokyo_kit.py -- --pack            only gather what is already baked

Same options and outputs as make_fathom_kit.py (see fk_build.py), under the name tokyo_kit.
All shapes, pictures and surfaces are made here by code; the only outside files are
the openly licensed typefaces in fonts/. New Japanese words need subset_fonts.py run again.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True

from fk_build import build  # noqa: E402
from fk_kit import SETS  # noqa: E402
import tn_den, tn_bar, tn_bath, tn_cabaret, tn_piano, tn_cards  # noqa: E402,F401,E401

build("tokyo_kit", {k: v for k, v in SETS.items() if v.__module__.startswith("tn_")},
      "Loaded Deck, Tokyo kit: the dice den, the eight-seat bar, the bathhouse, the cabaret, the sliding piano and the kabufuda.", "make_tokyo_kit.py")
