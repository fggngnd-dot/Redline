# The night timetable

About sixty things happen in Tokyo and aboard the *Bellwether* between 6 pm and
6 am, whether or not the player is there. This is what decides when and where.
It draws nothing and plays nothing: the game reads it and stages what is near.

| File | What it is |
|---|---|
| `assets/data/timetable.txt` | The places and events. Change it without rebuilding (the build copies it) |
| `src/Timetable.h`, `.cpp` | The rules. `Timetable` is the file, `Tonight` is one night of it |
| `tests/TimetableChecks.cpp` | `LoadedDeckTimetableChecks`, no window needed |

`LoadedDeckTimetableChecks night 7` prints night 7 from start to finish.

## Using it

```cpp
Timetable table;                       // keep it as long as the Tonight
if (!table.load(redline::assetPath("deck/data/timetable.txt")))
    redline::log::error(table.error()); // says which line
Tonight tonight(table, nightSeed);

// Every frame, with the same hour that goes to weatherAt():
for (const Tonight::Change& c : tonight.advance(hour)) {
    const Tonight::Entry& x = tonight.entries()[size_t(c.entry)];
    const Event& e = tonight.eventOf(x);
    // c.to: Known, On (it starts), Over, Cleared (its traces go), Off (called off)
}
for (int i : tonight.onNear(player, 250.0f)) { /* put e.crowd people at where(i, hour) */ }
for (const Effect& f : tonight.effects()) { /* f.key "power_out", f.value "ginza" */ }
```

- **Skipping time** (the launch trip, a sleep): call `advance` once with the later
  hour. It gives every change in between, in order.
- **The last launch**: `tonight.last("launch_out")`. The wind decides it, so it is not
  the same every night. Nothing sails after it. -1 means every sailing was called off.
- **What people can tell you**: `talk("barman")`, soonest first. Tellers so far:
  `barman driver flower_seller guitarist labourer gambler croupier ivy_kid`.
- **The player's doing**: `callOff`, `endNow`, `bring` (move it), `settle` (how it came
  out). Whatever follows from the event moves or falls away with it.
- **Saving**: `save()` gives text; `restore()` puts it onto a `Tonight` of the same seed.
- **Another night, another storm**: pass your own `Storm` (mean wind by the hour).

A night is about an hour of play, so a minute here is 5 real seconds.

## What the words mean

A `place` is an id, a kind (`street`, `expressway`, `water` or `ship`), x and z in metres
and a name. Ashore that is the city's frame, aboard the ship's. `room` marks a place that
is inside a room of its own. An `event` has:

| Word | Meaning |
|---|---|
| `at p` / `along p q r` | Where. `along` moves from the first place to the last over its length |
| `start 21:00..21:30` | When, drawn once a night. After midnight is `0:15` |
| `lasts 20m..30m` | How long (`m` or `h`) |
| `chance 0.6` | How many nights have it. Without this, all of them |
| `every 30m until 5:30` | Repeats at that spacing. The time is the last one that may start |
| `after x end 5m..10m` | Follows `x`, from its `start` or `end`. Replaces `start`. No `x`, no event |
| `ends x` | Cuts `x` short when it starts |
| `stops 14..16` | Over for the night once the mean wind (m/s) reaches a limit drawn from this |
| `grounded 19..21` | No more start once the wind reaches the limit, but one under way finishes |
| `needs 21` | Waits for that much wind. Doesn't happen if `start` runs out first |
| `crowd 20` | People it brings |
| `heard 120` | Metres it carries |
| `known 1h barman driver` | Who can tell you, and how long before |
| `clears 30m` | How long its traces stay |
| `effect key value` | Something for the game to do while it is on |
| `outcome 3 name` | One way it can come out, by weight, if the player stays out of it |

An event can only name events above it. A mistake stops the file from loading, and
`error()` gives the line.

## Effects in use

`neon_wave`, `worksite` (gaslight, shiba), `shutters` (ginza), `taxi_fares` (double),
`expressway_closed`, `flood` (underpass, pier, dining), `road_blocked` (sukiya),
`sign_down` (crossing), `scaffold_down` (gaslight), `flying_tiles` (temple), `power_out`
(docks, tsukiji, shimbashi, ginza), `monorail_leaves`, `settle_wave_bets`,
`loose_glasses`, `lights_out` (hall), `piano_loose`, `tables_closed` (low).

An effect lasts as long as its event. Where something stays broken afterwards (the sign,
the scaffold), `clears` says until when: watch for `Over` and `Cleared`.

## On the streets

`src/tokyo/Happenings.h` stages the street events near you. Each event has a look: who comes, how
they stand (in groups, in a ring, crossing, spread along a street), what they do
with their arms, the line you read when you get close, and its name on the map while it is on.
A `power_out` event darkens its district: windows and lamps fail together, neon goes sign by sign.

`--event bars_close` starts a picture run standing by that event, `--night 7` picks the night.

An event without a look does nothing in the street. That is still true of: `race`,
`last_tram`, `ice_trucks`, `underpass_flood`, `sign_falls`, `scaffold_folds`, `surge`, `temple_bell`
and everything aboard. Outcomes are drawn but not shown. `guitar_round`, `flowers`, `fire_watch`,
`noodle_rider`, `ivy_kids` and `kids_moved_on` belong to the street characters.

## Still open


- **Rooms.** `den`, `cabaret`, `ballroom`, `dining` and `cabin` are not built. Their ship
  positions are guesses fore and aft of the hall.
- **Routes** are straight lines between places. Snap walkers and riders to the streets.
- **Titles** are plain descriptions for us, not lines for the player to read.
- **Times** are invented, apart from the few that the remarks in the file explain. The
  fish market's 1964 hours are not confirmed.
