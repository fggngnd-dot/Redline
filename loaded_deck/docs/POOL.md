# Pool on the promenade

A billiard table on the starboard deck, 2.3 m by 1.3 m of slate, bolted down under a
lamp on rods. The balls roll on real physics in the ship's own gravity, so they lie still
while she is level and run downhill when she isn't. You play the second officer, Mr. Mori,
for money. The house takes no cut and doesn't watch.

| Files | What |
|---|---|
| `src/ship/PoolSea.h` | The balls: sliding, rolling, spin, cushions, pockets, on a bed that tilts; planning a stroke |
| `src/ship/PoolMatch.h` | "Sea rules", the shot clock, whose ball it was |
| `src/ship/Pool.h`, `PoolTable.cpp` | The table you sit down to: aim, stroke, camera, money, Mr. Mori |
| `src/ship/PoolThings.cpp` | Everything you see, made in code; also the door out to the deck |
| `assets/sounds/pool/` | Recordings, CC0; see `CREDITS.md` there |
| `tests/PoolChecks.cpp` | `LoadedDeckPoolChecks [games]` |

## Putting it aboard

`pool-wiring.patch`, next to this file, is everything outside the `Pool*` files:

    git apply --3way loaded_deck/docs/pool-wiring.patch

Delete the patch once it's in. What it does:

- `Hall.h`, `Hall.cpp`: `Thing::Pool` and `Thing::DeckDoor` at the end of their lists, so older `--sit`
  numbers still hold; the table's spot; both sides of the door at z = 0; and a deck, rail and ends to walk against.
- `Aboard.cpp`: makes the table, uses the door, and adds `showPool` for pictures.
- `Liner.cpp`: leaves out the liner's outside rail beside the hall. It ran straight through the promenade.
- `main.cpp`: `--pool seconds,lean,bow` (degrees) starts that far into a game.

The table draws the door and its lamps, so the spot and the door go in together.

## Sea rules

Fifteen balls, any order, no fouls to remember. What falls after your stroke is yours and you
shoot again. What falls with nobody's stroke behind it is the sea's. Sink the cue ball
and the balls of that stroke go to the sea too. You have 25 seconds to shoot. Most balls
wins; level, and stakes go back. The break changes hands each game.

Breaking first matters: whoever breaks won about seven of every ten decided games in the checks.

## How rough is it?

Nap and slate hold a ball still up to 1.12 degrees. Left alone for two minutes, a racked
table with the triangle off loses this many of its 15 balls to the sea:

| 6 pm | 8 pm | 10 pm | midnight | 2 am | 3 am |
|---|---|---|---|---|---|
| 0.0 | 1.8 | 5.8 | 9.7 | 12.8 | 13.5 |

The bull's-eye level on screen reads the bed's tilt and says whether the balls will lie.

## Cost

About 0.7 ms a frame standing beside it and 0.2 ms from the middle of the hall, on the RTX
5060 at 1920x1080: the best of three runs each, with and without. Other programs were using the
card, so take these as rough. Rolling balls cost 0.02 ms. Mr. Mori plans his strokes on another
thread: about 0.1 s, 1.7 s at worst on a loaded PC.

## Played by script

The door both ways, sitting down, racking, setting the cue ball down, the break (two balls down), giving up and
getting up all work by replayed keys (`--play`). Fine aiming, spin and a whole game haven't been played with a real mouse:

    --aboard 9.6,0,90 --hour 19 --play "W=0.5;E;wait=2;turn=70;W=1.1;E;wait=2;Space;wait=2;click=0.5,0.35;wait=1.5;Space=1.2;wait=12"
