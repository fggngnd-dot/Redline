# Races and building sites

Idea L of the plan: two street races to bet on, watch or be in, and two night
building sites with work, a book and something to climb.

| Files | What they do |
|---|---|
| `src/tokyo/Expressway.*` | The raised road at Shiba, taken over from the street builder and made solid enough to ride on |
| `src/tokyo/Motorbike.*` | How a 1964 twin rides, brakes, slides and falls |
| `src/tokyo/Race.*` | A course, its rivals and how they drive |
| `src/tokyo/Races.*`, `RacesView.cpp` | The gathering, the slate, the lantern, riding, watching, the money |
| `src/tokyo/Twins.*` | The motorbike model and its poses |
| `src/tokyo/Sites.*` | The sums: piles, the pile book, rivets, loose loads |
| `src/tokyo/Works.*`, `WorksPlan.*` | What happens on the sites, and where everything stands |
| `src/tokyo/WorksShapes.cpp`, `WorksView.cpp` | How they look and sound |
| `tests/RaceChecks.cpp`, `WorksChecks.cpp` | `LoadedDeckRaceChecks`, `LoadedDeckWorksChecks`: no window |

`main.cpp` and `timetable.txt` belong to the build thread. What they need is
`docs/wiring/races.patch`; apply it from the top of the repository with `git apply`.

## The races

**The expressway, at Shiba.** `race_meet`, then `race`, in the timetable. Five
riders on twins go out along the empty road, round the end of the barrier, and
home on the other deck.

**Round Ginza.** `race_ginza`, 25 to 30 minutes after the last tram. Five cars,
three laps.

- **Bet.** Talk to the man with the slate (E). 1 to 5 picks, A and D set the
  stake ($5 to $1,000), F bets. He never risks more than $2,500 on one bet.
- **Watch.** Once they are off, 1 to 5 follow a racer and C changes the camera.
- **Be in it.** R on the slate at Shiba borrows a twin: $20 in, $150 for first,
  your $20 back for second. At Ginza, drive onto the grid in whatever you have
  and press F: $50 in, $400 for first. Going before the lantern drops loses the
  entry.

The prices come from each racer's `chance` in `racers()`, with 18% kept by the
house. Shiba's chances are measured from 300 races
(`LoadedDeckRaceChecks odds 300 shiba`). **Ginza's are still placeholders of one
in five**; run `odds 300 ginza` on a quiet PC and put them in.

## The building sites

**Shiba** (`works_shiba`): a steel frame of four storeys, a pile rig and a hut.
**Gaslight Street** (`works_ginza`): a road gang's yard with a lorry.

- **Climb.** Cedar ramps go up two lanes to the top.
- **Catch rivets.** On the first deck, take the bucket (E) and move it with the
  mouse or W A S D. 20 rivets a shift at $2, $5 more for every fifth in a row.
  Four on the floor and you're off. Three shifts a night.
- **Bet on the pile.** The old man by the board takes $5 to $200 on how many
  blows the next pile needs. All of a night's piles share the ground, so the
  last two are worth watching: over 20,000 simulated nights, betting blind
  returns 84 cents on the dollar, and following the last two piles returns $1.17.
- **Haul spoil.** Bring a lorry or a three-wheeler into the yard, press F, and
  take the load to Harumi: $140 or $70, less whatever falls off. Four loads.
- **After the gale stops work** the site is dark and empty. Gusts push you about
  on the frame, and the foreman's pay tin ($120 to $240) is at the top.

## Testing without a window

    LoadedDeck.exe --shot x.bmp --race 0      the slate at Shiba (1: Ginza)
    LoadedDeck.exe --shot x.bmp --works 0     the gate; 1 rivets, 2 the pile book, 3 the top, 4 the yard

## What is real and what is made up

**Found in sources**

- The expressway from Hamazakibashi to Shibakoen, 1.4 km, opened on 1 October
  1964, a week after this night
  ([Metropolitan Expressway](https://www.shutoko.jp/lang/about/history/)). So it
  stood finished and unopened. That nobody guarded it is ours.
- The *kaminari-zoku*, the "thunder tribe" on loud motorbikes
  ([Wikipedia, Zoku](https://en.wikipedia.org/wiki/Zoku);
  [Sato](https://core.ac.uk/download/235727682.pdf)).
- The twin follows the Honda CB77: 305 cc,
  [28.5 hp at 9,000 rpm](https://www.motorcycleclassics.com/classic-japanese-motorcycles/1964-honda-superhawk-cb77/),
  [159 kg](https://en.wikipedia.org/wiki/Honda_CB77). Its name and badges are not used.
- Rivet gangs of heater, catcher, holder and driver, with the rivet thrown hot
  and caught in a bucket
  ([Fire Engineering](https://www.fireengineering.com/fire-safety/structural-steel-riveted-connections/),
  [Practical Machinist](https://www.practicalmachinist.com/forum/threads/hot-riveting-question.289326/)).
- A small diesel hammer strikes 45 to 60 times a minute with a stroke of up to
  2.5 m ([Kobe manual](https://vulcanhammer.info/wp-content/uploads/2017/08/kobe-fsm.pdf)).
  Ours strikes 45.

**Not sourced**

- The ram's weight, the ground under Shiba and the friction of wet spoil are
  estimates tuned until they behaved.
- Cedar-pole scaffolding is from general knowledge, not looked up.

**Invented:** both races, every racer, all pay, prizes and odds, betting on
piles, the two sites and the firms on them.

Sounds and their licences are in the sound credits (`race/`, `site/`). The
ground and planks use two Poly Haven scans (CC0) the game already carries,
`coast_sand_01` and `kitchen_wood`. Everything else on the sites is built in code.
