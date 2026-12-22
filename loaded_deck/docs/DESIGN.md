# Loaded Deck: design

*An open-world night in Tokyo, September 1964. A typhoon is coming, you owe nine
million yen by dawn, and the only honest money in town is on a ship where the
floor is part of the odds.*

Working title. A separate game from Redline, built on the Redline engine
(`engine/`). Nothing in `game/` changes for it. It uses `RedlineGame` only as a
library: people, clothes, motion, and whatever of its driving and boats fits.

## The idea

Thursday 24 September 1964, dusk. In sixteen days the Games open. Half of
Tokyo is scaffolding, the other half is neon, and a typhoon that came ashore in
the south this afternoon is on its way up the coast.

You owe $25,000 (nine million yen at the fixed rate of 360) to a man in Shimbashi
who wants it at first light. You have $200.

Casinos are illegal ashore. So the S.S. *Bellwether*, a tired liner, has dropped
anchor in the bay, past what her lawyers call the three-mile line, and opened her
last good room: the Fathom Club. A launch runs out to her from the pier.

- **The city** is open from the first minute: walk it, drive it, take a tram or a
  taxi. It is where the stake, the tips and the trouble come from.
- **The ship** is where the money is. Every game aboard is real physics in the
  ship's own frame. As the typhoon comes on she heels, "down" moves, and the odds
  move with it: the roulette ball leaves the rim on the uphill side, dice run
  long, the coin pusher's whole bed slides.
- **The weather joins them.** Rain empties the streets and lights them up. The sea
  that tilts the tables also stops the launch: at some point in the night you are
  on one side of the water or the other until dawn.

### Fact and invention

The typhoon (Wilda, landfall 24 September 1964, gales in Tokyo that night), the
exchange rate, the 31 m rooflines, the trams and Japan's three-mile limit (until
1977) are real. That the bay beyond three miles was fair game for a casino is the
ship's lawyers' story; the distance out is shortened to about a mile. People,
companies, brands and the ship are invented. No real brand, and no Olympic rings
or emblem, appears anywhere.

## The city

Real streets, 1:1, from OpenStreetMap: about 3 km by 3 km from the Hibiya moat to
the bay. Origin: the middle of the Ginza 4-chome crossing (35.67155 N,
139.76503 E). +X east, +Y up, +Z south, metres.

| District | What it is that night | What you do there |
|---|---|---|
| Ginza | Neon towers, department stores, trams down the middle, hostess bars in the back streets | Valet and taxi work, tips about the ship, the clock tower |
| Yurakucho | Food stalls under the railway arches | Eat, hear things, sell what you shouldn't have |
| Shimbashi | The lender's office, pawnshops, pachinko parlours | Pachinko, pawn, pay the debt |
| Tsukiji | The fish market, awake from 2 am | Night porter runs, ice trucks |
| Shiba | The tower on its hill, temples | The view: see the ship's lights and how she lies |
| Harumi and the piers | Warehouses, cranes, the launch | The way out to the ship; smuggled ballast tables |
| The bay | Tugs, lighters, the *Bellwether* | Launch, or a stolen boat when the launch stops |

What is changed from today's map: land filled after 1964 is water again; streets
and blocks stay (Ginza's grid is from 1872); every building is ours, built from the
block outlines to 1964 heights: nothing over 31 m (the legal limit until 1963)
except the tower, the clock tower and rooftop neon. The raised expressways of 1959
to 1964 stay, newer ones go.

## The night

| Hour | City | Sea | Aboard |
|---|---|---|---|
| 6 pm | Dusk, neon coming on, crowds | Calm, 1 m | 1 degree of roll. The games are honest. The house wins. |
| 9 pm | First rain, umbrellas | 3 m | 3 degrees. Wheel bias shows. Drinks slide. |
| 12 am | Last trams, gale, signs swinging | 6 m | 6 degrees. Chips walk. The pusher pours. The launch stops soon. |
| 3 am | Typhoon: streets empty, power flickering | 9 m | 10 degrees. The pit closes tables above its limit. |
| 6 am | Washed clean, first light | Easing | Pay the man, or don't. |

One night is about an hour of play.

## Winning

1. **Read her.** The clinometer over the bar, the swing of the chandeliers and the
   drinks in their glasses tell you the heel. Her roll has a natural period of
   about 17 seconds. Bet when the wheel is leaning.
2. **Lean on her.** The heeling pump is two decks down behind a crew door. Move
   ballast across and she takes a list that stays. The pit notices. So does
   security.
3. **Work the town.** Driving, pachinko, pawning and errands make a stake, not nine
   million yen. What they buy is a way in: the storm's timing, a crew key, a
   friend on the launch.

## The games (rules and maths)

| Game | Rules | House edge, ship level |
|---|---|---|
| Roulette | Double zero, 38 pockets, the regulation clockwise order | 5.26% |
| Craps | Pass, don't pass, odds, field (2 pays 2:1, 12 pays 3:1), place 4 to 10 | 1.41% on pass |
| Blackjack | 6 decks, dealer stands on soft 17, 3:2, double after split | about 0.3% with basic strategy |
| Slots | Three mechanical reels, 22 stops, 64-stop virtual reel | about 5.5% |
| Coin pusher | A real bed of 250 silver dollars. No odds table: only the coins | about 10%; depends on the heel |
| Pachinko (ashore) | Steel balls through real pins | only the pins |

No outcome is ever nudged. Roulette, dice, the pusher and pachinko are decided by
the simulation; cards and reels by a fair generator. The tests check this over many
thousands of spins, level and heeled.

## Research behind it

- M. Small and C. K. Tse, *Predicting the outcome of roulette*, Chaos 22, 033150
  (2012), arXiv 1204.6412: a tilt of the wheel makes some drop points far likelier.
  They cite Thorp: 0.2 degrees was apparently enough. The paper gives no numbers
  for rim slope or friction; ours are tuned to look and time like a real spin and
  are marked as such in the code.
- Massachusetts 205 CMR 146: wheel, ball, number order, dice, craps table, chips
  1 9/16 in and their colours by value.
- Wizard of Odds: slot weighting (64-stop virtual reels, a worked 94.5% machine),
  craps and blackjack edges.
- A published cruise ship simulation: natural roll period 17 s.
- S.S. *United States* interiors (Marckwald and Urquhart): aluminium instead of
  wood, woven curtains, layered cove lighting.
- [Typhoon Wilda](https://en.wikipedia.org/wiki/Typhoon_Wilda_(1964)): landfall 24
  September 1964 at 940 hPa; gales damaged roofs at the Olympic Village and tore up
  trees two weeks before the Games.
- [Japan's 1977 territorial sea law](https://static.un.org/depts/los/LEGISLATIONANDTREATIES/PDFFILES/JPN_1977_Law.pdf):
  12 miles from 1977, 3 before.
- [Ginza town archive](https://smtrc.jp/town-archives/city/ginza/p09.html): the globe
  sign of 1953, the raised road of 1959, the glass cylinder building of 1963, the 31 m
  rule's end in 1963, the last Ginza tram in 1967.
- [Tokyo Tower](https://en.wikipedia.org/wiki/Tokyo_Tower): 333 m, decks at 150 m
  and (from 1967, so not yet) 250 m, orange and white, opened December 1958.

## Look

Ashore: wet asphalt, tram wires, hand-painted boards and neon stacked to the
rooflines, in Japanese. Aboard: lacquer, brushed aluminium, brass, deep teal and
oxblood. Each neon sign is a bent-tube sign from `redline/Neon.h`. Interiors are lit
by local lights only, with the engine's ambient turned right down.

60 fps at 1440p on an RTX 5060.

## Coordinates and asset contract

**City**: as above. **Ship frame**: +X starboard, +Y up, +Z aft; the casino deck is
y = 0; the hall runs x -11..11, z -20..20, ceiling 4.2. Aboard, the world is drawn in
the ship's frame and the sea and the city's lights tilt outside.

**Models**: glTF, one kit per file in `loaded_deck/assets/models/`, each prop its own
named node, real size, origin on the floor at its middle, front facing +Z. Vehicles:
origin on the ground under the middle, nose toward +Z, each wheel its own node with
its origin on its axle. The game draws a code-built stand-in for any node that is
missing, so a kit can land at any time.

**Sounds**: `loaded_deck/assets/sounds/<group>/<name>_<take>.flac`, mono 48 kHz, takes
numbered from 1, trimmed, peak -3 dBFS, loops cut to loop. Real recordings only (CC0,
public domain or CC BY), credited in `assets/sounds/CREDITS.md`.

**Districts** (the number in the city file and in every sign, crowd and lot table):
0 Ginza, 1 Yurakucho and Marunouchi, 2 Shimbashi, 3 Tsukiji, 4 Shiba, 5 Harumi and the
docks, 6 everywhere else. Streets keep their map names (中央通り, 晴海通り, 昭和通り,
外堀通り, 日比谷通り...). Lots know their district, height and which walls face a street
of what width; nothing is keyed to a street by name.

**Signs** (`loaded_deck/src/tokyo/Signs.h`, namespace `deck::tokyo`): signs are built in
their own space (metres, +X the reading direction, +Y up, facing +Z, origin at the
middle of the back) and the city places them. A plain catalogue:

```cpp
enum class SignShape : uint8_t { Fascia, Blade, Rooftop, Window };
// Fascia: wide, over a shopfront. Blade: upright, sticks out from the wall, both faces lit.
// Rooftop: big, on its own steel frame. Window: small, behind glass or by a door.
struct SignEntry {
    std::string id, japanese, reading, english;
    SignShape shape;
    glm::vec2 size;        // width, height (metres)
    uint32_t districts;    // bit per district number above
    float weight;          // how common, 1 = normal
};
const std::vector<SignEntry>& signCatalogue();
redline::neon::Sign buildSign(const SignEntry& entry, uint32_t seed); // transform left as identity
std::vector<std::vector<glm::vec3>> strokeJapanese(const std::string& utf8, float height, bool vertical, glm::vec2* sizeOut);
```

**Map data**: `loaded_deck/assets/city/tokyo.bin`, derived from OpenStreetMap, (c)
OpenStreetMap contributors, under the ODbL; made by `loaded_deck/tools/city/`.
