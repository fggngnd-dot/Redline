# Street life

The people and animals you meet by name, or nearly, on Tokyo's streets: a bar
guitarist, a flower seller, the fire watch, the noodle rider, two lost
tourists, two office workers who missed the point of going home, five Ivy kids,
some cats, a great many rats, and one calico.

| File | What it is |
|---|---|
| `src/tokyo/StreetLife.*` | Who is out, where they go, what they make of you and the rain, what E does |
| `src/tokyo/Cast.*` | Their bodies and clothes, how they stand, and hands that hold what they carry |
| `src/tokyo/StreetProps.*` | What they carry, built in code |
| `src/tokyo/Beasts.*` | The cats and rats |
| `assets/data/street_lines.txt` | Every line, Japanese and English. Change it without rebuilding |
| `tools/street/StreetProbe.cpp` | Close-ups of all of them, in a hidden window: `StreetProbe <folder> [names...]` |

## What they do

| Who | When | To you | In the rain |
|---|---|---|---|
| Guitarist | `guitar_round` | $1 a song; a second song comes with news | Stops playing, hunches over the guitar and hurries |
| Flower seller | `flowers` | $1 a bunch, and news | Umbrella up |
| Fire watch, two | `fire_watch` | News for nothing. Two claps and the call every nine seconds | An umbrella for the lantern |
| Noodle rider | `noodle_rider` | Bell and a shout. Get in his way and seventeen suppers go down | Rides faster |
| Tourists | 6 pm to 11 | Show them the way: $5 | Umbrellas instead of the map |
| Office workers | 8 pm to 2 am | Point them to the station and one gives you the sushi meant for his wife | Don't notice |
| Ivy kids | `ivy_kids` | $2 for what they've seen; flowers for the girl buy it too | Umbrellas, and worry for the blazer |

- Everybody on foot looks at you when you're near, waits a moment if you stand in
  the way, then goes round. A car or somebody running straight at them makes them duck.
- **The Ivy kids** bolt if you run at them, and come back half a minute later. When
  `kids_moved_on` comes round two policemen walk up the street and they go for good;
  if the timetable says `one_caught`, one doesn't get away. Warn them first and it is called off.
- **News** is the timetable's: `Tonight::talk`, each item once.
- **The calico** sits in a lane behind Miyuki Street. Feed her (a dollar, or the
  sushi) and she walks in your footsteps for the rest of the night. `calicoFollows()`
  says so, and `drawCalico()` draws her sitting anywhere, such as on the ship.
- **Rats** come up a drain in a line and go down the next when the rain is heavy or a
  `flood` is on nearby. After half past one you may see one or two in any weather.

## Sound

`sound(Sound&)`, called between `begin()` and `end()`, plays what happened since the
last frame and empties `cues`:

| Moment | Recording |
|---|---|
| The clappers meet, twice, 0.9 s apart as in the recording | `street/clappers` |
| The call, a second later | `street/watch_call`, a real fire watch in Nagasaki |
| The rider wants you out of the way | `street/bicycle_bell` |
| The trays go down | `street/crockery`, pottery breaking |
| The calico is fed | `street/meow` |
| The guitarist plays | `street/guitar`, Agustin Barrios on a disc of 1912, with the top taken off to hide the needle |

Silent still: the rats, and everyone's lines. The Japanese of each line is in its
`Voice` cue for whoever records them. No free recording of a Japanese bar song was found,
so the guitarist plays a South American piece.

To check without a speaker: `--hear file.wav` beside `--shot`.

## What is known, and what is made up

Known, from the sources named:

- **The Ivy kids.** Slim button-down shirts, blazers, short khaki trousers and
  loafers; school uniforms carried in paper bags; Miyuki Street; about 200 rounded up
  on 19 September 1964 (W. David Marx, ivy-style.com). For the girls there is one
  weaker source: white blouses, long skirts, headscarves.
- **Noodle deliveries by bicycle**, trays stacked on one shoulder: photographs from
  1935 to 1959. Racks on motorcycles were replacing it by 1964 (Japanese Wikipedia, 出前機).
- **Bar guitarists** (nagashi) worked Ginza as well as Shinjuku (Japanese Wikipedia, 流し).
- **Flower sellers** went from bar to bar around Ginza 7-chome with a basket.
- **The fire watch**: clappers struck twice, and "hi no yojin", kept up by
  neighbourhood associations.

Guesses: what the guitarist, the rider and the fire watch wore; how many trays; what
a song cost. The bobtailed calico is a choice, not a record. The flower seller is a
grown woman here. No real brand, shop or person is meant.
