# Cho-han, oicho-kabu and stud

Rules, money and dice for three more games. No rooms, models or drawing yet: these
classes are what a `Table` for each would be built on, the way `Craps` and
`TableDice` are for the craps table.

| Files | What |
|---|---|
| `src/CupDice.h` | Two physical dice under a cup, and the trains that shake them |
| `src/Chohan.h` | Cho-han: the two sides, the house's cut, the regulars, the calls |
| `src/OichoKabu.h` | Oicho-kabu against the lender's man |
| `src/Stud.h` | Five-card stud with side pots, and rivals who can be read |
| `tests/HouseChecks.cpp` | `LoadedDeckHouseChecks [scale] [cup, chohan, oicho, hands, stud, rivals]` |

## Cho-han (the den under the arches)

One throw: `cup.shake(rng)`, then `cup.step(dt, gravity, trainShake(t, strength))` every
frame. The cup is down for good at `Phase::Covered`, about 3.3 s later. Let the room bet with
`game.guestBets()` every second or so (false: nobody else will) and `game.put(0, side, yen)`
for the player. Then `game.close()`, `cup.open()`, and at `Phase::Open`
`game.settle(faces)`, or `game.voidThrow()` if the dice don't count.

- **Yen, in markers of 100.** The rest of the game counts dollars: 360 to one.
- **Never draw or tell `faces()` before `Phase::Open`.** Keep the cup opaque.
- **The train.** Pass the seconds since its first axle; it lasts `trainLasts()`, about 13 s.
  Use the same function to shake the lamp and the camera. `takeKnocks()` says when and how
  hard the dice hit the mat, the cup and each other; `shifts()` counts dice gone over.
- **Needled dice.** `setNeedles(true)` gives the old swindle: `Knock::On::Needle` while
  the cup is pushed. One die scratching means han, none or both means cho. A hard train
  afterwards spoils it. It's there for the cheating idea; leave it off until then.
- **Seating.** Those betting cho sit on the nakabon's side, han on the thrower's.

The regulars match each other's money almost every time, as long as nobody at the mat is far
richer than the rest. When they can't, the house stands the difference. Let big winners go home.

House cut: 5% of what the winners win, 10% on doubles and on sevens. Both specials are
6 throws in 36 for their side, so either side costs exactly 3.33% of what you bet.

## Oicho-kabu (the lender's men)

`deal`, `put` on any of four fields, `dealSecond`, `choose` while `phase()` is `Draw`,
`dealerStep` until true, `settle`, then read `seats()[0].net`.

- A dealer's three of a kind costs **three times the bet, three threes five times**. `exposure(0)`
  is the most the player can lose, so either refuse the bet or let the lender lend it.
- `sees(seat, field)` says who may look at a face-down card.
- `Hand::yakuza()` is eight, nine and three in any order, for the line about it.
- Empty fields are dealt face up. A regular who should choose can use `advises()`.

House edge: 10.5% on a card picked at random, about 4.6% for someone who backs the best
card showing and draws well. An ace on its own is worth 2% to the player.

## Stud (the Captain's table)

Seat 0 is the player. `deal`, then while `phase()` is `Betting`: `act()` for the player, or for a
rival `think()`, let the face show for a moment, then `act()` with the move. `Deal` means
`dealStreet()`; `Showdown` means `settle()`. `shown(seat)` says whose hole card is turned over.
Stakes are only what's on the table; add chips between hands through `seats()`.

- **Faces out:** `look(seat)` after `think()` gives `face` and `hands`, each 0 (easy) to 1 (strained).
  Drive the expression and the chip handling from those.
- **Faces in:** `showPlayer({face, hands})` before `think()` is what the rivals see of the
  player: drink, hesitation, a hard grip. It's wiped every hand.
- **Rivals:** `captainsRegulars()` has the plan's five. The cook's face gives everything away;
  the film star acts with the face but not the hands; the heir worries at the chips; the card sharp's hands
  lie; the widow shows next to nothing. Put them in seats 1 to 5: seat 0's look belongs to the player.
- A rival decides from `View`, which holds only what that seat could see. A decision takes about 0.1 ms.
- No rake. The high card has to open for the minimum, then the best board speaks first.

## What is attested and what is ours

- Cho-han's order of play, matched sides, calls, names of throws, and the 5% and 10% cuts:
  [Japanese Wikipedia](https://ja.wikipedia.org/wiki/%E4%B8%81%E5%8D%8A), checked against
  [imidas](https://imidas.jp/jidaigeki/detail/L-57-136-08-04-G252.html), which gives 4% as the rule and
  10% on double six. Customs varied by house. Sources differ on which side is cho's; we use imidas's.
  Needled dice are from [imidas on cheating](https://imidas.jp/jidaigeki/detail/L-57-142-08-04-G252.html).
- Oicho-kabu: [Japanese Wikipedia](https://ja.wikipedia.org/wiki/%E3%81%8A%E3%81%84%E3%81%A1%E3%82%87%E3%81%8B%E3%81%B6).
  Ties usually stand off; that would hand a careful player 6%, so the lender plays the listed
  variant where the dealer takes them. The dealer drawing on four or less is ours.
- Stud: [Pagat](https://www.pagat.com/poker/variants/5stud.html), the older order where the best hand
  showing begins each round.
- Ours, by eye: the cup's size, the dice's bounce, the three pushes' timing, and the trains. The train's
  rhythm is worked out from eight 20 m cars at 45 km/h. Its **force is exaggerated**: a real viaduct
  would not turn a die over.
