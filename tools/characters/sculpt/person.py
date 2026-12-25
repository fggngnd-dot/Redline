"""Who is being sculpted. REDLINE_PERSON picks: teo (as before) or mara, the first woman.

Everybody is worked in the same units: a person 1800 tall, eyes at 1684, so the bones, the texture charts, the paint
and the expressions line up from one to the next. The game scales the finished body to the person's real height.
Mara is 1.70 m, so 1.0588 units are one real millimetre of her.

Her sizes come from the 85 women in the US Army's ANSUR II survey who are 1.66-1.72 m, 56-66 kg and 20-34 years old
(real averages, mm): head 191 long, 147 wide, cheekbones 132, chin to nose root 113, pupils 62 apart, neck 320 round,
shoulders 374 between the bone tips and 437 over the muscle, hips 338 wide, crotch 819, hand 186, foot 251. Face heights
follow Farkas's young women: nose 49, upper lip 20, mouth line to chin 43, eye 30, nostrils 31 and mouth 50 wide.
"""
import os

from people import PEOPLE

NAME = os.environ.get("REDLINE_PERSON", "teo")
WHO = PEOPLE.get(NAME)                                          # one of the street's people (people.py), or None: Teo and Mara themselves
BASE = WHO["base"] if WHO else NAME
WOMAN = BASE == "mara"
FACE = os.environ.get("MARA_FACE", "G") if WOMAN else ""       # her face, saved step by step: A the first, B quieter lips and a finer nose tip, C a level mouth and rested eyes, D a slimmer jaw and lips and fuller hair, E rested lids, livelier skin, a black jacket, F right from a few steps away too, G the one in the game: the fuller, pinker lips of A again and a smile that leaves the cheeks smooth
FACE_B, FACE_C, FACE_D, FACE_E, FACE_F, FACE_G = (WOMAN and FACE >= k for k in "BCDEFG")
HEIGHT = WHO["height"] if WHO else 1.70 if WOMAN else 1.80
REAL = (1.70 if WOMAN else 1.80) / 1.80                                            # units -> real millimetres
