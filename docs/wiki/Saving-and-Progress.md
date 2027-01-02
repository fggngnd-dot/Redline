# Saving and progress

Every save slot holds the whole game. The code is in `game/src/save/`, and the checks are in `tests/SaveChecks.cpp` (`RedlineSaveChecks`).

## Slots and keys

| Slot | Written by | File in `%APPDATA%\Redline\saves` |
| --- | --- | --- |
| AUTOSAVE, AUTOSAVE 2, AUTOSAVE 3 | after missions, and every 10 minutes of quiet free roam (the older two move down each time) | `slot0.sav`, `auto-1.sav`, `auto-2.sav` |
| QUICKSAVE | **F11** (Shift+F11 twice loads it) | `quick.sav` (+ `.bak`) |
| SLOT 1-12 | pause menu, Game, Save | `slot1.sav` ... `slot12.sav` (+ `.bak`) |

- You can't save during a mission, while wanted, or while flatlined or cuffed.
- Each save has a picture of the moment it was made (`slotN.jpg`), shown beside the list.
- **Del** (pad X) in the list deletes a save, along with its backup and its picture.
- `REDLINE_SAVE_DIR` points the game at another folder.

## The file

A save is plain text: a `meta` block (what the list shows), then one `[key version]` ... `[/key]` block per system, then a CRC-32 and byte count.
- A damaged file loads its `.bak`, or the autosave before it, and the list marks it as damaged.
- Blocks the game doesn't know (from a newer build, or a removed system) are kept and written back, so nothing is lost.
- Version 1 and 2 files (before the registry) still load.
- `tests/data/saves/golden-*.sav` are files from older builds that every build must still load.
- A car's odometer miles ride on its own line wherever a car is kept (the player's car, the garages, the big-vehicle garage, the impound lot). They are read only if present, so a save from before them still loads and its cars start on the miles their age gives them.

## Adding a system to the save

Register one block in `main.cpp`, next to `registerGameSections` (or inside `save/GameSave.cpp`):

```cpp
saves.addLines("gigs", 1, 1, write /* (std::ostream&) */, read /* (line, version) -> bool */,
               reset /* a new game */, sandbox::save::order::People + 50);
```

The rules:
- The key never changes.
- Bump the version when the lines change meaning, and keep reading the old ones.
- Save ids, never list positions.
- `reset()` must leave a new game. Every block is reset before a load.

**Owned vehicles** (cars, boats, aircraft) are saved one way: one block per family, with one line per vehicle:
`owned <uid> <model key> <paint> <damage> <fuel> <where> [key=value ...]`.
- `where` is `at <store key> <bay>`, `world x y z yaw` or `impound <lot>`.
- The uid and the model key are stable names, never indices.

## Stats and 100%

- `save::stats()` holds about 60 stats. `StatsTracker` counts most of them by watching each step: distances, top speed, time wanted, stars evaded, money in and out, and favourites. Other systems add their own, with `stats().add("money.gigs", pay)`.
- `save::completion()` is the 100% checklist (story, side jobs, strangers, bounties, jobs, homes, the Collection, legendary animals), weighted by category. The map's PROGRESS tab draws both.
