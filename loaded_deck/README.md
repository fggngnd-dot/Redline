# Loaded Deck

*Working title.* A game of its own on the Redline engine. Tokyo, one night in September 1964, and a
typhoon coming in. You owe $25,000 to a man in Shimbashi and have $200. The only place that will let
you win it is the Fathom Club, the casino of a liner anchored in the bay, where the sea tilts the tables.

The city is open from the start. Dusk to dawn is about an hour of play.

## Build and run

    cmake --build out/build/x64-release --target LoadedDeck
    out/build/x64-release/bin/LoadedDeck.exe

It needs Windows and a Direct3D 12 card. Nothing in Redline's own `game/` changes for it.

## Keys

| Where | Keys |
|---|---|
| On foot | WASD, mouse, Shift to run, Space to jump, E to use, M for the map (wheel: closer) |
| Driving | W, S, A, D, Space handbrake, C camera, L lamps, E to get out |
| At a table | Click to bet, right click to take back, wheel for the chip, Space to play, hold Q to look round, E to leave |
| Roulette | R same again, F and G to time the ball and the zero |
| At the bar | B the book on the waves, G stand a drink |
| By a rival gambler | T stand them a whisky, Y borrow from the heir or pay him back |
| Captain's table | 1 fold, 2 check, call or buy chips, 3 raise, 4 all in, wheel for the amount, right click to study a face |

The line at the bottom of the screen always says which keys do something.

## Guides

| Guide | About |
|---|---|
| [DESIGN](docs/DESIGN.md) | What the game is, and the history behind it |
| [TIMETABLE](docs/TIMETABLE.md) | What happens when, all over the city |
| [ROOM](docs/ROOM.md) | How the casino reacts to you, the bar's book, dress |
| [HOUSE-GAMES](docs/HOUSE-GAMES.md), [POOL](docs/POOL.md) | The dice den, the card games, the pool table |
| [RIVALS](docs/RIVALS.md) | The five rival gamblers and the Captain's table |
| [LANDMARKS](docs/LANDMARKS.md), [STREET-KIT](docs/STREET-KIT.md), [VEHICLES](docs/VEHICLES.md) | The models |

## Testing without a window

A run with `--shot file.bmp` is hidden and silent. `--play "W=2; E; wait=1; snap=a.bmp"` plays it with
pretend keys (the steps are listed in `src/Script.h`). Options are at the top of `src/main.cpp`.

## Credits

- **Streets and buildings:** © OpenStreetMap contributors, [ODbL](https://opendatacommons.org/licenses/odbl/). See [assets/city/CREDITS.md](assets/city/CREDITS.md).
- **Strokes of the neon's kanji:** adapted from [KanjiVG](https://kanjivg.tagaini.net), © Ulrich Apel, [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). See [assets/data/CREDITS.md](assets/data/CREDITS.md).
- **Sounds:** real recordings, credited one by one in [assets/sounds/CREDITS.md](assets/sounds/CREDITS.md). Some are American or European recordings standing in for Japanese ones.
- **Models, signs and textures:** made for this game in Blender or in code. Every business, brand and person is invented.
