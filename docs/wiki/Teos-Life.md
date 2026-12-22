# Teo's life

![Teo Marisol up close](../screenshots/latest/teo-close.jpg)

**Teo Marisol** is the one hero. His look changes through clothes, hair, tattoos and piercings, and
how he looks changes how people and the police read him.

## His body

`game/src/body/`. Three cores (health, stamina, focus) drain over game time and are filled by eating
and sleeping. Food and drink from counters, stores and carts (cheap street food can make him sick);
habits with real blood levels, dependence and withdrawal (nicotine, alcohol and made-up drugs), patches,
meetings and rehab; fitness and weight from what he eats and how much he runs and trains; sickness;
stress; and injuries (bleeding, bruises, broken bones, concussion) that heal slowly, faster in a
hospital cast or at a back-alley doc. Drunk, high or hurt shows on screen. Press **I** for the body
panel, **U** to use what's in his pocket.

## His looks

`game/src/body/` (Style, Ink, Jewels) and `game/src/looks/`. What he looks like is part of the game:
witnesses describe it, the police match it, and changing it cools his heat.

- **Barbers** (Hair Force One, Fade Runner Barbers, and the chair at Ink & Clippers; look for the
  spinning pole): 25 cuts, 11 beards, a shave and 10 hair colours. Hair grows on every part of his
  head on its own; a barber can only cut what has grown. Cuts happen on his real hair cards region
  by region (top, front, crown, upper and lower sides, nape), so a fade really fades and clippers
  show the scalp. Styles in another family (curls, coils, swept back, side part, long, cornrows,
  box braids, locs) swap in that family's base groom first; beards are their own cards on his face,
  trimmed per region (cheeks, chin, mustache, neck). Dye covers the ends and grows out from the roots.
- **Tattoo parlours** (Skin Deep, Lucky Needle, Ink & Clippers): 51 designs drawn in code, on 20
  places of his body, in three sizes and tilts. Fresh ink is sore and red for three days; laser
  removal takes a piece off. Scars from fights stay.
- **Piercings and jewelry** (Jewelers Throw and the parlours): 17 pieces in gold, silver or black.
  Chains, pendants and hoops are simulated: they swing, settle and rest on top of his shirt.
- **Hygiene**: sweat, grime and how long since he washed show and can be smelled by people nearby.

Test flags: `--haircut High_fade`, `--beard Full_beard`, `--dye Bleached_blond` (underscores for
spaces), `--tattoo DESIGN SPOT`, `--jewel PIECE METAL`.

## His phone

`game/src/phone/`. The **Plumm Ego** comes out of his pocket with the **Up arrow** and he really holds
it: calls (people call back and leave texts), Yapp texts, 911 (police, ambulance or fire; prank calls
get traced), settings, gig apps, and a **camera** with zoom, filters and selfies whose photos are real
JPEG files in `%APPDATA%\Redline\Photos`, browsed in the Pix gallery. Signal depends on where he is,
and holding it while driving is a ticket.

![Teo's phone out in his hand](../screenshots/latest/phone-home.jpg)

## His equipment

`game/src/gear/`. Hold **J** for the equipment wheel: binoculars with a rangefinder and tagging, a
flashlight with a strobe, masks, the duffel bag, break-in tools (each lock has its tool, its time and
its noise), first aid, a lighter, and a metal detector that reads what is really buried on the beaches
like a real VLF detector. The kit is modelled in Blender (`tools/blender/make_gear_kit.py`).

## On screen

- **The HUD** (`game/src/hud/`): health, stamina and focus top left; wanted stars and cash top right;
  a compass across the top; the minimap bottom left (flat or with 3D buildings: **,**); glows at the
  screen edge toward police and suspicious people; damage arrows.
- **The map** (**M**, `game/src/map/`): the whole island down to the streets, about 900 places with
  info cards and filters, waypoints and a GPS route over the roads.
- **Menus** (`game/src/ui/`): intro, title, main and pause menus over live camera tours of the city;
  settings for display, graphics (including DLSS), audio, controls, gameplay and accessibility
  (subtitles and sound captions with direction, colour-blind filters, high contrast, text size, an
  easy-to-read font, reduced motion, hold-or-toggle for every button, optional menu narration).
- **Saving** (`game/src/story/SaveGame.h`): one autosave and five manual slots in
  `%APPDATA%\Redline\saves`; sleeping in a bed saves too. Saving is refused during a mission or while
  wanted.

Checks: `RedlineBodyChecks`, `RedlinePhoneChecks`, `RedlineGearChecks`, `RedlineHudChecks`,
`RedlineMapChecks`, `RedlineLookChecks`, `RedlineHairChecks`.
