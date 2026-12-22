# The wind

Typhoon Wilda passes in the night, and from about ten o'clock you feel it. It leans on you
and everybody else, takes umbrellas, rocks the traffic, swings lanterns, knocks bins and
bicycles over, fills the air with paper, leaves, roof tiles and tin, and pulls neon signs
off the walls. `Night.h` says how hard it blows in the open; everything here starts from that.

| File | What it is |
|---|---|
| `src/tokyo/WindField.*` | What reaches a spot in the streets: lee, street canyons, corners, height, gusts that travel |
| `src/tokyo/Aero.*` | The sums: flat plates, people, vehicles, umbrellas, the bolts of a sign. No world in them |
| `src/tokyo/Gale.*`, `GaleBits.cpp` | You, walkers, traffic, lanterns, loose things; what flies and how it lands |
| `src/tokyo/Tear.*` | Which signs go, when, and their fall |
| `src/tokyo/Brolly.*` | Umbrellas inside out and broken |
| `tests/WindChecks.cpp` | `LoadedDeckWindChecks`: the sums against the measurements below, and the whole city's signs |

To see one fall: `LoadedDeck --shot a.bmp --hour 25.5 --tear 2` (or `--tear 2,roof`, `--tear 2,board`)
takes down the nearest sign two seconds in.

## What it does

- **The streets.** A 4 m map of roof heights gives each spot its lee and its street. Wind
  along a street keeps most of its strength; across one it rides over the roofs and a roller
  underneath blows back the other way at about a third. A gust travels: it reaches the
  far end of the street after it has passed you.
- **You** get used to a steady wind and lean on it. A gust gets in first and moves you a step.
  Walking into it slows you, and at 26 m/s you hardly move.
- **Walkers** the same, bent into it. Umbrellas tip to windward; cloth ones turn inside out, oiled
  paper tears, and what is left ends up in the street. Later in the night few still carry one.
- **Your car** is pushed on its side and turned a little off its line. Your hands take up most of a
  steady push, as a real driver's do; the gusts are yours to catch, worst on the open bridges. Other traffic rocks on
  its springs; scooters lean and wander.
- **Loose things** become real bodies when a gust beats their weight: bins, crates, boards,
  baskets, bicycles on their stands.
- **Signs.** Each has its own bolts, from its own seed. One in seven has some rust. Bolts go
  one at a time, each leaving more for the rest; the last holds it swinging until that goes
  too. It falls through the same air as everything else and lies in the road, where the
  traffic stops for it. After three minutes, once you are away, it has been dragged to the
  wall. Signs due to go while you are elsewhere are found on the ground.
- **The timetable's** `sign_falls` brings down the biggest sign by the Ginza crossing, or leaves
  it hanging by its cable, whichever the night says.

## Where the numbers come from

| What | Number | Source |
|---|---|---|
| Force on a flat plate by angle, where it acts, lift from spin | the paper's equations 1 to 4 | Holmes, Letchford and Lin, [Trajectories of windborne debris of the plate type](http://jdhconsult.com/index_htm_files/10ACWE%20Trajectories%20of%20windborne%20debris%20of%20the%20plate-type.pdf) |
| How far plates fly (the check) | Kx = 0.456(Kt)² − 0.148(Kt)³ + 0.024(Kt)⁴ − 0.0014(Kt)⁵ | Lin and others' fit, as given in [Wang and others 2023](https://doi.org/10.3390/infrastructures8120180) |
| Drag on a walker | 60 N at 15 m/s, so 0.44 m² | [PubMed 39024409](https://pubmed.ncbi.nlm.nih.gov/39024409/) |
| Sudden gusts unbalance people | 12 to 23 m/s in 2 to 3 s | National Research Council Canada, Ground-level winds around tall buildings |
| What each wind does to people, umbrellas, signs and tiles | umbrellas from 10 m/s, signs and tiles from 15 to 20 | The Japan Meteorological Agency's scale, through [Weathernews](https://weathernews.jp/news/202408/270165/) |
| Umbrella drag | 1.42 with the open side to the wind | Leicester, Journal of Physics Special Topics |
| Force on a projecting or rooftop sign | 1.2 times the wind's pressure on its face | Building Research Institute of Japan, by way of a search result; the document itself was not read |
| Rusted bolts are why signs fall | Sapporo 2015, Tokyo 1979 | [Kanban Nagasaki's list of accidents](http://www.kanban-nagasaki.net/new/check/jiko.html) |
| Sideways force on vehicles | grows evenly with the angle to 40 degrees, most near 60 | Barnard, Road Vehicle Aerodynamic Design |

**Tuned, not measured:** how much of a steady side wind the driver holds (85%), how much of the wind each street keeps, the roller's strength and the
corner's, what an umbrella stands (9 to 17 m/s), the weight of a sign (24 kg to the square metre,
34 on a roof), how many have rust and how much, how firmly wet paper sticks, and what each bin
or bicycle stands. No wind reading for Tokyo that night was found; the hours in `Night.h` are the game's.

## Sound

All recordings already in the game: `metal/tear`, `groaning`, `bang`, `crash`, `crunch`, `flapping`,
and `street/crockery` for tiles. There is no recording of breaking neon or of an umbrella
turning, so neither makes a sound of its own.
