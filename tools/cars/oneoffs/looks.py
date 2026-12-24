"""Colours and materials (engine material ids; see engine/include/redline/Mesh.h)."""
from kit import look, PLAIN, EMIT, PAINT, METAL, GLASS, LAMP
PNT = look(PAINT, (1, 1, 1))
def tone(c, k=1.): return look(PLAIN, tuple(min(1, x * k) for x in c))
def metal(c, r): return look(METAL, c, r)
CHR = metal((.86, .87, .89), .05); NICK = metal((.80, .77, .70), .12); ALU = metal((.74, .75, .77), .28); BRUSH = metal((.70, .71, .73), .34)
STEEL = metal((.42, .42, .44), .38); IRON = metal((.24, .235, .23), .55); BRASS = metal((.83, .64, .30), .16); GOLD = metal((.95, .74, .30), .12); COPPER = metal((.80, .46, .30), .25)
BLK = tone((.024, .024, .026)); DARK = tone((.045, .045, .048)); RUB = tone((.050, .050, .052)); RUB2 = tone((.034, .034, .036)); GREY = tone((.20, .20, .21)); WHT = tone((.86, .86, .83)); CREAM = tone((.82, .77, .64))
WOOD = tone((.34, .17, .07)); WOOD2 = tone((.25, .115, .045)); OAK = tone((.52, .35, .17)); CANVAS = tone((.46, .40, .30)); CARB = metal((.055, .055, .06), .24)
GLS = look(GLASS, (.02, .02, .022)); HEAD = look(LAMP, (1, 1, 1), 0); TAIL = look(LAMP, (1, 1, 1), 1); REV = look(LAMP, (1, 1, 1), 2); IND = look(LAMP, (1, 1, 1), 3)
REDL = look(METAL, (.42, .015, .012), .08); AMBL = look(METAL, (.70, .30, .02), .08); MIR = metal((.90, .91, .92), .02); RED = tone((.62, .035, .03))
