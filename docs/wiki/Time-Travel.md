# Time Travel

Redline hides a time car, the **Aeon Hourglass**, that takes Teo to older
versions of Shy Town and Kaskaw: the **1920s** (a June night in 1926) and
**1871**, the night the wooden city's great fire starts. They are our own city
in the past, never a copy of real Chicago: history sets how things looked and
worked, our own names and people fill it.

![The Loop in 1926](../screenshots/latest/loop-1920s.jpg)

## How it works

Only one era is ever in memory. A jump rebuilds the whole world in the other
era behind a white flash, the same way a new seed is built, and puts Teo back
where he stood (on the nearest street if that spot is a building in the other
era). The car he is sitting in comes with him.

| Step | What happens |
| --- | --- |
| Ask | The time car (or the dev menu, or `--era-jump-at`) calls `Simulation::requestTimeJump(era)`. |
| Flash | The screen fades to white over 0.45 s. |
| Swap | `swapEra` in `main.cpp` writes a save into memory, builds the new world (`makeWorld(seed, era)`), resets the streamer and the simulation, and reads Teo's own things back. |
| Arrive | The white clears over the new era, a card shows SHY TOWN and the date, and the clock and season jump to the era's own (June 14, 1926, 9 PM; October 8, 1871, 8 PM). |

What belongs to Teo travels with him: cash, guns, body, phone, gear, story.
What belongs to a city stays in its era: ruins, burnt-out stations, building
sites, the weather, what residents remember, detectives' cases, warrants and
memorials. They are kept per era while he is away and given back when he
returns. A mission in progress is dropped, and the wanted level is cleared.
A save records its era, and loading it rebuilds that era first.

## What each era builds

The generators read a table of rules for the era (`era::rules` in
[game/src/era/Era.cpp](../../game/src/era/Era.cpp)), so a new era is mostly a
new row.

| | Today | 1920s | 1871 |
| --- | --- | --- | --- |
| Tallest ordinary building | no limit | 22 storeys (the 1923 cornice line) | 6 storeys |
| Showpiece towers | yes | about 1 tall lot in 20, up to 40 storeys | none |
| Setbacks on tall buildings | some | every building of 14+ storeys | none |
| Glass curtain walls, bare concrete | yes | no (terracotta and stone instead) | no |
| Landmarks | all | the 1920s ones only (clock tower, newspaper tower, museum, fountain, pier, ballpark, stadium) | none |
| Expressways and tollways | yes | no | no (and no highways) |
| The El | yes | yes | no |

Coming next: period street furniture and signs, our own 1920s cars and
streetcars, period clothes, 1920s police and speakeasies; then the wooden 1871
city with plank sidewalks, gaslight, horses and the fire you have to escape.

## Trying it

- Start in another era: `--era 1920s` or `--era 1871`.
- Jump during a run: `--era-jump-at 3 1920s` (at frame 3).
- Dev menu (`~`), **WORLD**, **Time travel**: a button for each era.
- Checks: `RedlineEraChecks` builds all three cities and checks the rules above.

The code is in [game/src/era/](../../game/src/era/).
