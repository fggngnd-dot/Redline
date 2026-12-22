# Loaded Deck: design

*A casino on a ship in a storm, where the floor is part of the odds.*

Working title. A separate game from Redline, built on the Redline engine
(`engine/`). Nothing in `game/` changes for it. It uses `RedlineGame` only as a
library, for the people (bodies, clothes, motion capture).

## The idea

One night aboard the S.S. *Bellwether*, a 1950s liner whose last good room is a
casino, the Fathom Club. She is crossing into a storm. You have $200. You owe
$25,000 when she docks at dawn.

Every game in the room is real physics in the ship's own frame. When the ship
heels, "down" moves, and so does everything else: the roulette ball leaves the
rim on the uphill side more often than chance allows, dice run long, the coin
pusher's whole bed slides toward the edge. The house edge is real. So is yours,
if you can read the sea.

Two ways to win:

1. **Read her.** The brass clinometer over the bar, the swing of the
   chandeliers and the drinks in their glasses all tell you the heel. Her roll
   has a natural period of about 17 seconds. Bet when the wheel is leaning.
2. **Lean on her.** The heeling pump is two decks down, behind a crew door.
   Move ballast across and she takes a list that stays. The pit notices a list.
   So does security.

## The night

| Hour | Sea | What changes |
|---|---|---|
| 9 pm | Calm, 1 m | 1 degree of roll. The games are honest. The house wins. |
| 11 pm | Building, 3 m | 3 degrees. Wheel bias shows. Drinks slide. |
| 1 am | Gale, 6 m | 6 degrees. Chips walk. The pusher pours. |
| 3 am | Storm, 9 m | 10 degrees. The pit closes tables above its limit. |
| 6 am | Dawn, the breakwater | Pay the marker, or don't. |

One night is about 35 minutes of play.

## The games (rules and maths)

| Game | Rules | House edge, ship level |
|---|---|---|
| Roulette | Double zero, 38 pockets, the regulation clockwise order | 5.26% |
| Craps | Pass, don't pass, odds, field (2 pays 2:1, 12 pays 3:1), place 6 and 8 | 1.41% on pass |
| Blackjack | 6 decks, dealer stands on soft 17, 3:2, double after split | about 0.4% with basic strategy |
| Slots | Three mechanical reels, 22 stops, 64-stop virtual reel | about 5.5% |
| Coin pusher | A real bed of coins. No odds table: only the coins | depends on the heel |

No outcome is ever nudged. Roulette, dice and the pusher are decided by the
simulation; cards and reels by a fair generator. The tests check this over many
thousands of spins, level and heeled.

## Research behind it

- M. Small and C. K. Tse, *Predicting the outcome of roulette*, Chaos 22, 033150
  (2012), arXiv 1204.6412. The ball leaves the rim when its speed falls below
  `sqrt(g/r tan(a + d cos th))`, so a tilt of the wheel makes some drop points far
  likelier. They cite Thorp: 0.2 degrees was apparently enough. The paper gives no
  numbers for rim slope or friction; ours are tuned to look and time like a real
  spin and are marked as such in the code.
- Massachusetts 205 CMR 146: wheel at least 30 in across, ball 12/16 to 14/16 in,
  the number order, dice 0.750 to 0.775 in, craps table up to 14 ft, chips
  1 9/16 in and their colours by value ($1 white, $5 red, $25 green, $100 black,
  $500 purple, $1,000 fire orange).
- Wizard of Odds: slot weighting (64-stop virtual reels, a worked 94.5% machine),
  craps and blackjack edges.
- A published cruise ship simulation: natural roll period 17 s. Roll is worst
  when the waves arrive at that period. Older comfort guidance: 3 degrees.
- S.S. *United States* interiors (Marckwald and Urquhart): aluminium instead of
  wood, woven curtains, layered cove lighting.

## Look

Lacquer, brushed aluminium, brass, deep teal and oxblood. Neon everywhere, each
sign a bent-tube sign from `redline/Neon.h`. Black windows with rain and white
water going past. Interiors are lit by local lights only, with the engine's
ambient turned right down, so pools of light and dark corners are real.

60 fps at 1440p on an RTX 5060.

## Sound

Real recordings only (CC0, public domain or a licence that allows it). Every file
is credited in `assets/sounds/CREDITS.md`.

## Coordinates and asset contract

Ship frame, metres. +X starboard, +Y up, +Z aft. The casino deck is y = 0. The
hall runs x -11..11, z -20..20, ceiling 4.2.

Models: glTF, one kit per file, each prop its own named node, origin on the floor
at its middle, front facing +Z (the player's side), real size. Files live in
`loaded_deck/assets/models/`. The game draws its own code-built stand-in for any
node that is missing, so a kit can land at any time.

Sounds: `loaded_deck/assets/sounds/<group>/<name>_<take>.flac`, 48 kHz, takes
numbered from 1, trimmed, peak -3 dBFS, loops cut to loop.
